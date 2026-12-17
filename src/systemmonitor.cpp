#include "systemmonitor.h"

#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QRegularExpression>
#include <QSettings>
#include <QStorageInfo>
#include <QSysInfo>
#include <QSet>

#include <cctype>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

namespace {

// /proc and /sys files report a size of 0, so read until the end.
QByteArray readFile(const QString &path)
{
    const QByteArray p = QFile::encodeName(path);
    const int fd = ::open(p.constData(), O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return {};
    QByteArray out;
    char buf[8192];
    ssize_t n;
    while ((n = ::read(fd, buf, sizeof buf)) > 0)
        out.append(buf, int(n));
    ::close(fd);
    return out;
}

double readNumber(const QString &path, double fallback = -1)
{
    bool ok = false;
    const double v = readFile(path).trimmed().toDouble(&ok);
    return ok ? v : fallback;
}

// "0-7,16,18-19" → {0..7, 16, 18, 19}
QSet<int> parseCpuList(const QByteArray &text)
{
    QSet<int> out;
    for (const QByteArray &part : text.trimmed().split(',')) {
        const QList<QByteArray> r = part.split('-');
        bool ok1 = false, ok2 = false;
        const int a = r.value(0).toInt(&ok1);
        const int b = r.size() > 1 ? r.value(1).toInt(&ok2) : a;
        if (ok1 && (r.size() == 1 || ok2))
            for (int i = a; i <= b; ++i)
                out.insert(i);
    }
    return out;
}

// "13th Gen Intel(R) Core(TM) i7-13700K" → "13th Gen Intel Core i7-13700K"
QString tidyCpuName(QString s)
{
    s.remove(QStringLiteral("(R)"), Qt::CaseInsensitive);
    s.remove(QStringLiteral("(TM)"), Qt::CaseInsensitive);
    s.remove(QRegularExpression(QStringLiteral("\\s+CPU\\s+@.*$")));
    s.remove(QRegularExpression(QStringLiteral("\\s+\\d+-Core Processor$")));
    s.remove(QRegularExpression(QStringLiteral("\\s+Processor$")));
    return s.simplified();
}

bool isNumeric(const char *s)
{
    if (!*s)
        return false;
    for (; *s; ++s)
        if (!std::isdigit(static_cast<unsigned char>(*s)))
            return false;
    return true;
}

} // namespace

SystemMonitor::SystemMonitor(QObject *parent)
    : QObject(parent)
    , m_nvml(std::make_unique<Nvml>())
{
    m_cpuHistory = new Series(kHistory, this);
    m_memHistory = new Series(kHistory, this);
    m_gpuHistory = new Series(kHistory, this);
    m_diskReadHistory = new Series(kHistory, this);
    m_diskWriteHistory = new Series(kHistory, this);
    m_netDownHistory = new Series(kHistory, this);
    m_netUpHistory = new Series(kHistory, this);

    m_hostName = QSysInfo::machineHostName();
    m_osName = QSysInfo::prettyProductName();
    m_kernel = QSysInfo::kernelVersion();

    // CPU name and how many logical CPUs there are
    for (const QByteArray &line : readFile(QStringLiteral("/proc/cpuinfo")).split('\n')) {
        if (line.startsWith("model name")) {
            m_cpuName = tidyCpuName(QString::fromUtf8(line.mid(line.indexOf(':') + 1)));
            break;
        }
    }
    if (m_cpuName.isEmpty())
        m_cpuName = QSysInfo::currentCpuArchitecture();
    m_threads = int(sysconf(_SC_NPROCESSORS_CONF));
    for (int i = 0; i < m_threads; ++i)
        m_cpuMaxFreq = std::max(m_cpuMaxFreq,
            readNumber(QStringLiteral("/sys/devices/system/cpu/cpu%1/cpufreq/cpuinfo_max_freq").arg(i), 0) / 1000);
    findCoreKinds();
    findCpuSensor();

    if (m_nvml->available()) {
        const auto gpus = m_nvml->sample();
        if (!gpus.empty()) {
            m_gpuName = gpus.front().name;
            m_gpuName.remove(QStringLiteral("NVIDIA "));
        }
    }

    const QStringList blocks = QDir(QStringLiteral("/sys/block")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    static const QRegularExpression virtualDisk(QStringLiteral("^(loop|ram|zram|dm-|md|sr|fd)"));
    for (const QString &b : blocks)
        if (!virtualDisk.match(b).hasMatch())
            m_disks << b;

    QSettings settings;
    m_timer.setInterval(std::clamp(settings.value(QStringLiteral("interval"), 1000).toInt(), 250, 10000));
    connect(&m_timer, &QTimer::timeout, this, &SystemMonitor::sample);
    m_clock.start();

    // Prime the counters, then take the first real sample soon so the window isn't empty.
    sample();
    QTimer::singleShot(300, this, [this] {
        sample();
        m_timer.start();
    });
}

void SystemMonitor::setInterval(int ms)
{
    ms = std::clamp(ms, 250, 10000);
    if (ms == m_timer.interval())
        return;
    m_timer.setInterval(ms);
    QSettings().setValue(QStringLiteral("interval"), ms);
    emit intervalChanged();
}

void SystemMonitor::setPaused(bool p)
{
    if (p == m_paused)
        return;
    m_paused = p;
    if (p) {
        m_timer.stop();
    } else {
        // Measure from now on, not across the pause.
        m_lastSampleMs = -1;
        m_tick = 0;
        sample();
        m_timer.start();
    }
    emit pausedChanged();
}

void SystemMonitor::sample()
{
    const qint64 now = m_clock.elapsed();
    const bool priming = m_lastSampleMs < 0;
    const double dt = priming ? 0 : (now - m_lastSampleMs) / 1000.0;
    m_lastSampleMs = now;

    readCpu();
    readFrequency();
    readMemory();
    readGpu();
    readDisks(dt);
    readNetwork(dt);
    readMisc();
    if (m_tick++ % 5 == 0)
        readVolumes();

    if (priming)
        return;

    m_cpuHistory->push(m_cpuUsage);
    m_memHistory->push(m_memTotal > 0 ? 100.0 * m_memUsed / m_memTotal : 0);
    m_gpuHistory->push(m_gpu.usage);
    m_diskReadHistory->push(m_diskRead);
    m_diskWriteHistory->push(m_diskWrite);
    m_netDownHistory->push(m_netDown);
    m_netUpHistory->push(m_netUp);
    emit sampled();
}

void SystemMonitor::readCpu()
{
    const QList<QByteArray> lines = readFile(QStringLiteral("/proc/stat")).split('\n');
    std::vector<Ticks> now;
    now.reserve(m_threads + 1);
    for (const QByteArray &line : lines) {
        if (!line.startsWith("cpu"))
            break;
        const QList<QByteArray> f = line.simplified().split(' ');
        if (f.size() < 9)
            continue;
        Ticks t;
        for (int i = 1; i <= 8; ++i) // user nice system idle iowait irq softirq steal
            t.total += f[i].toULongLong();
        t.busy = t.total - f[4].toULongLong() - f[5].toULongLong();
        now.push_back(t);
    }

    const bool havePrev = m_prevTicks.size() == now.size();
    auto usage = [&](size_t i) {
        if (!havePrev)
            return 0.0;
        const quint64 dTotal = now[i].total - m_prevTicks[i].total;
        const quint64 dBusy = now[i].busy - m_prevTicks[i].busy;
        return dTotal ? std::clamp(100.0 * double(dBusy) / double(dTotal), 0.0, 100.0) : 0.0;
    };
    if (!now.empty())
        m_cpuUsage = usage(0);
    m_coreUsages.clear();
    for (size_t i = 1; i < now.size(); ++i)
        m_coreUsages << usage(i);
    m_prevTicks = std::move(now);

    if (!m_cpuTempPath.isEmpty())
        m_cpuTemp = readNumber(m_cpuTempPath) / 1000;
}

void SystemMonitor::readFrequency()
{
    double sum = 0;
    int n = 0;
    for (int i = 0; i < m_threads; ++i) {
        const double khz = readNumber(QStringLiteral("/sys/devices/system/cpu/cpu%1/cpufreq/scaling_cur_freq").arg(i));
        if (khz > 0) {
            sum += khz;
            ++n;
        }
    }
    m_cpuFreq = n ? sum / n / 1000 : 0;
}

void SystemMonitor::readMemory()
{
    double total = 0, avail = 0, free = 0, swapTotal = 0, swapFree = 0;
    for (const QByteArray &line : readFile(QStringLiteral("/proc/meminfo")).split('\n')) {
        const int colon = line.indexOf(':');
        if (colon < 0)
            continue;
        const QByteArray key = line.left(colon);
        const double kb = line.mid(colon + 1).trimmed().split(' ').value(0).toDouble();
        if (key == "MemTotal") total = kb;
        else if (key == "MemAvailable") avail = kb;
        else if (key == "MemFree") free = kb;
        else if (key == "SwapTotal") swapTotal = kb;
        else if (key == "SwapFree") swapFree = kb;
    }
    m_memTotal = total * 1024;
    m_memUsed = (total - avail) * 1024;
    m_memFree = free * 1024;
    m_memCache = std::max(0.0, (avail - free) * 1024);
    m_swapTotal = swapTotal * 1024;
    m_swapUsed = (swapTotal - swapFree) * 1024;
}

void SystemMonitor::readGpu()
{
    if (!m_nvml->available())
        return;
    const auto gpus = m_nvml->sample();
    if (!gpus.empty())
        m_gpu = gpus.front();
}

void SystemMonitor::readDisks(double dt)
{
    quint64 read = 0, written = 0;
    for (const QByteArray &line : readFile(QStringLiteral("/proc/diskstats")).split('\n')) {
        const QList<QByteArray> f = line.simplified().split(' ');
        if (f.size() < 10 || !m_disks.contains(QString::fromLatin1(f[2])))
            continue;
        read += f[5].toULongLong() * 512; // diskstats always counts 512-byte sectors
        written += f[9].toULongLong() * 512;
    }
    if (m_haveDisk && dt > 0) {
        m_diskRead = read >= m_prevRead ? (read - m_prevRead) / dt : 0;
        m_diskWrite = written >= m_prevWrite ? (written - m_prevWrite) / dt : 0;
    }
    m_prevRead = read;
    m_prevWrite = written;
    m_haveDisk = true;
}

void SystemMonitor::readNetwork(double dt)
{
    // The interface the default route goes through, for the label
    if (m_tick % 5 == 0) {
        for (const QByteArray &line : readFile(QStringLiteral("/proc/net/route")).split('\n')) {
            const QList<QByteArray> f = line.simplified().split(' ');
            if (f.size() > 2 && f[1] == "00000000") {
                m_netIface = QString::fromLatin1(f[0]);
                break;
            }
        }
    }

    // Only real hardware: virtual links (bridges, VPNs, containers) would count traffic twice.
    quint64 rx = 0, tx = 0;
    const QList<QByteArray> lines = readFile(QStringLiteral("/proc/net/dev")).split('\n');
    for (int i = 2; i < lines.size(); ++i) {
        const QByteArray &line = lines[i];
        const int colon = line.indexOf(':');
        if (colon < 0)
            continue;
        const QString name = QString::fromLatin1(line.left(colon).trimmed());
        if (name == QLatin1String("lo") || !QFileInfo::exists(QStringLiteral("/sys/class/net/") + name + QStringLiteral("/device")))
            continue;
        const QList<QByteArray> f = line.mid(colon + 1).simplified().split(' ');
        if (f.size() < 9)
            continue;
        rx += f[0].toULongLong();
        tx += f[8].toULongLong();
    }
    if (m_haveNet && dt > 0) {
        m_netDown = rx >= m_prevRx ? (rx - m_prevRx) / dt : 0;
        m_netUp = tx >= m_prevTx ? (tx - m_prevTx) / dt : 0;
    }
    m_prevRx = rx;
    m_prevTx = tx;
    m_netTotalDown = double(rx);
    m_netTotalUp = double(tx);
    m_haveNet = true;
}

void SystemMonitor::readVolumes()
{
    // One entry per real device: btrfs subvolumes (/, /home…) share a device and its space.
    struct Vol { QString mount, device; double used, total; };
    QList<Vol> vols;
    for (const QStorageInfo &s : QStorageInfo::mountedVolumes()) {
        const QString dev = QString::fromUtf8(s.device());
        const QString mount = s.rootPath();
        if (!s.isValid() || !s.isReady() || !dev.startsWith(QLatin1String("/dev/")) || s.bytesTotal() <= 0)
            continue;
        if (mount.startsWith(QLatin1String("/boot")) || mount.startsWith(QLatin1String("/efi"))
            || mount.startsWith(QLatin1String("/snap")) || mount.startsWith(QLatin1String("/var/lib/")))
            continue;
        const QString fs = QString::fromUtf8(s.fileSystemType());
        if (fs == QLatin1String("squashfs") || fs == QLatin1String("iso9660"))
            continue;
        auto same = std::find_if(vols.begin(), vols.end(), [&](const Vol &v) { return v.device == dev; });
        if (same != vols.end()) {
            if (mount.size() < same->mount.size())
                same->mount = mount;
            continue;
        }
        vols.push_back({ mount, dev, double(s.bytesTotal() - s.bytesAvailable()), double(s.bytesTotal()) });
    }
    std::sort(vols.begin(), vols.end(), [](const Vol &a, const Vol &b) {
        if (a.mount == QLatin1String("/")) return true;
        if (b.mount == QLatin1String("/")) return false;
        return a.mount < b.mount;
    });

    QVariantList out;
    for (const Vol &v : vols)
        out << QVariantMap{ { QStringLiteral("mount"), v.mount }, { QStringLiteral("device"), v.device },
                            { QStringLiteral("used"), v.used }, { QStringLiteral("total"), v.total } };
    if (out != m_volumes) {
        m_volumes = out;
        emit volumesChanged();
    }
}

void SystemMonitor::readMisc()
{
    m_uptime = readFile(QStringLiteral("/proc/uptime")).split(' ').value(0).toDouble();

    const QList<QByteArray> load = readFile(QStringLiteral("/proc/loadavg")).split(' ');
    if (load.size() >= 4) {
        m_loadAvg = QStringLiteral("%1  %2  %3").arg(QString::fromLatin1(load[0]), QString::fromLatin1(load[1]),
                                                     QString::fromLatin1(load[2]));
        m_tasks = load[3].split('/').value(1).toInt();
    }

    int procs = 0;
    if (DIR *d = opendir("/proc")) {
        while (dirent *e = readdir(d))
            if (isNumeric(e->d_name))
                ++procs;
        closedir(d);
    }
    m_processes = procs;
}

void SystemMonitor::findCpuSensor()
{
    // Intel: coretemp "Package id 0"; AMD: k10temp "Tctl" / zenpower "Tdie".
    const QString base = QStringLiteral("/sys/class/hwmon/");
    const QStringList hwmons = QDir(base).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::System);
    for (const QString &h : hwmons) {
        const QString dir = base + h + QLatin1Char('/');
        const QByteArray name = readFile(dir + QStringLiteral("name")).trimmed();
        if (name != "coretemp" && name != "k10temp" && name != "zenpower")
            continue;
        QString first;
        for (int i = 1; i < 64; ++i) {
            const QString input = dir + QStringLiteral("temp%1_input").arg(i);
            if (!QFileInfo::exists(input))
                continue;
            if (first.isEmpty())
                first = input;
            const QByteArray label = readFile(dir + QStringLiteral("temp%1_label").arg(i)).trimmed();
            if (label.startsWith("Package id") || label == "Tctl" || label == "Tdie") {
                m_cpuTempPath = input;
                return;
            }
        }
        if (!first.isEmpty()) {
            m_cpuTempPath = first;
            return;
        }
    }
    // Fallback: the x86 package thermal zone
    const QString tz = QStringLiteral("/sys/class/thermal/");
    for (const QString &z : QDir(tz).entryList({ QStringLiteral("thermal_zone*") }, QDir::Dirs | QDir::System)) {
        if (readFile(tz + z + QStringLiteral("/type")).trimmed() == "x86_pkg_temp") {
            m_cpuTempPath = tz + z + QStringLiteral("/temp");
            return;
        }
    }
}

void SystemMonitor::findCoreKinds()
{
    // Intel hybrid CPUs list their performance and efficient cores separately.
    const QSet<int> pCores = parseCpuList(readFile(QStringLiteral("/sys/devices/cpu_core/cpus")));
    const QSet<int> eCores = parseCpuList(readFile(QStringLiteral("/sys/devices/cpu_atom/cpus")));
    for (int i = 0; i < m_threads; ++i)
        m_coreKinds << (pCores.contains(i) ? QStringLiteral("P") : eCores.contains(i) ? QStringLiteral("E") : QString());
}

QString SystemMonitor::formatBytes(double bytes, int precision) const
{
    static const char *units[] = { "B", "KB", "MB", "GB", "TB", "PB" };
    double v = std::max(0.0, bytes);
    int u = 0;
    while (v >= 1000 && u < 5) { // 1000 not 1024, so it never shows "1012 KB"
        v /= 1024;
        ++u;
    }
    const int digits = u == 0 ? 0 : (v >= 100 ? 0 : precision);
    return QLocale().toString(v, 'f', digits) + QLatin1Char(' ') + QLatin1String(units[u]);
}

QString SystemMonitor::formatRate(double bytesPerSecond) const
{
    return formatBytes(bytesPerSecond, bytesPerSecond < 1000 * 1024 ? 0 : 1) + QStringLiteral("/s");
}

QString SystemMonitor::formatDuration(double seconds) const
{
    const qint64 s = qint64(seconds);
    const qint64 d = s / 86400, h = (s % 86400) / 3600, m = (s % 3600) / 60;
    if (d > 0)
        return tr("%1 d %2 h").arg(d).arg(h);
    if (h > 0)
        return tr("%1 h %2 min").arg(h).arg(m);
    return tr("%1 min").arg(m);
}
