#include "systemmonitor.h"

#include "alerts.h"
#include "appusage.h"
#include "settings.h"
#include "sysfs.h"

#include <QCollator>
#include <QDateTime>
#include <QDir>
#include <QNetworkInterface>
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

#ifdef __GLIBC__
#include <malloc.h>
#endif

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

SystemMonitor::SystemMonitor(QObject *parent, bool background)
    : QObject(parent)
    , m_gpus(std::make_unique<Gpus>(background))
    , m_smart(new Smart(this))
    , m_power(std::make_unique<Power>())
    , m_sensors(std::make_unique<Sensors>(background))
    , m_history(new History(this, background))
    , m_alerts(new Alerts(this, background))
    , m_background(background)
{
    m_cpuHistory = new Series(kHistory, this);
    m_memHistory = new Series(kHistory, this);
    m_swapHistory = new Series(kHistory, this);
    m_gpuHistory = new Series(kHistory, this);
    m_diskReadHistory = new Series(kHistory, this);
    m_diskWriteHistory = new Series(kHistory, this);
    m_netDownHistory = new Series(kHistory, this);
    m_netUpHistory = new Series(kHistory, this);
    for (auto [series, key] : { std::pair{ m_cpuHistory, "cpu" }, { m_memHistory, "memory" }, { m_swapHistory, "swap" },
                                { m_diskReadHistory, "total:disk:read" }, { m_diskWriteHistory, "total:disk:write" },
                                { m_netDownHistory, "total:net:down" }, { m_netUpHistory, "total:net:up" } }) {
        series->setKey(QString::fromLatin1(key));
        m_history->track(series);
    }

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
    readCpuInfo();
    for (int i = 0; i < m_threads; ++i)
        seriesFor(QStringLiteral("core:%1").arg(i)); // exist before QML asks for them

    for (const auto &g : m_gpus->list())
        for (const char *k : { "usage", "memory", "temp", "power" })
            seriesFor(QStringLiteral("gpu:%1:%2").arg(g.id, QLatin1String(k)));
    seriesFor(QStringLiteral("power:cpu")); // before QML asks for it, even if RAPL comes later
    for (const auto &c : m_sensors->chips())
        for (const auto &r : c.readings)
            seriesFor(QStringLiteral("sensor:") + r.key)->setKey(QStringLiteral("sensor:") + r.lasting);

    refreshDiskInfo();
    refreshInterfaceInfo();
    connect(m_smart, &Smart::changed, this, &SystemMonitor::healthChanged);

    QSettings settings;
    m_timer.setInterval(std::clamp(settings.value(QStringLiteral("interval"), 1000).toInt(), 250, 10000));
    if (background) {
        m_timer.setInterval(10000);
        m_smart->stop();
    }
    m_range = std::clamp(settings.value(QStringLiteral("range"), 120).toInt(), 60, 7 * 86400);
    m_gpuIndex = std::clamp(settings.value(QStringLiteral("gpu"), 0).toInt(), 0, std::max(0, int(m_gpus->list().size()) - 1));
    connect(&m_timer, &QTimer::timeout, this, &SystemMonitor::sample);
    m_clock.start();

    connect(m_history, &History::ready, this, [this] { recallRecent(); });

    // Prime the counters, then take the first real sample soon so the window isn't empty.
    sample();
    QTimer::singleShot(300, this, [this] {
        sample();
        m_timer.start();
    });
}

// The graphs start with what was recorded before this window opened
void SystemMonitor::recallRecent(bool respace)
{
    const int minutes = kHistory * m_timer.interval() / 60000 + 1;
    const auto recent = m_history->recent(minutes);
    const qint64 end = QDateTime::currentMSecsSinceEpoch() / 60000;
    QSet<Series *> all{ m_cpuHistory, m_memHistory, m_swapHistory, m_diskReadHistory, m_diskWriteHistory, m_netDownHistory, m_netUpHistory };
    for (Series *s : std::as_const(m_series))
        all.insert(s);
    for (Series *s : std::as_const(all)) {
        if (respace)
            s->respace(m_timer.interval());
        const auto it = recent.constFind(s->key());
        if (it != recent.constEnd())
            s->prependMinutes(*it, end, m_timer.interval());
    }
    if (const auto *g = gpu())
        m_gpuHistory->copyFrom(*seriesFor(QStringLiteral("gpu:%1:usage").arg(g->id)));
}

void SystemMonitor::setInterval(int ms)
{
    ms = std::clamp(ms, 250, 10000);
    if (ms == m_timer.interval())
        return;
    m_timer.setInterval(ms);
    QSettings().setValue(QStringLiteral("interval"), ms);
    recallRecent(true);
    emit intervalChanged();
    emit rangeChanged();
}

void SystemMonitor::setGpuIndex(int i)
{
    i = std::clamp(i, 0, std::max(0, int(m_gpus->list().size()) - 1));
    if (i == m_gpuIndex)
        return;
    m_gpuIndex = i;
    QSettings().setValue(QStringLiteral("gpu"), i);
    // The overview's GPU graph follows the chosen card
    m_gpuHistory->copyFrom(*seriesFor(QStringLiteral("gpu:%1:usage").arg(m_gpus->list()[i].id)));
    emit gpuIndexChanged();
    emit sampled();
}

void SystemMonitor::setGpuDetail(bool d)
{
    if (d == m_gpuDetail)
        return;
    m_gpuDetail = d;
    emit gpuDetailChanged();
}

QStringList SystemMonitor::gpuNames() const
{
    QStringList out;
    for (const auto &g : m_gpus->list())
        out << g.name;
    return out;
}

void SystemMonitor::readSensors()
{
    m_sensors->sample();
    QVariantList list;
    QStringList names;
    for (const auto &c : m_sensors->chips()) {
        list << Sensors::toMap(c);
        names << c.id;
    }
    // NVIDIA's driver has no hwmon; add its readings from NVML as a chip of its own
    for (const auto &g : m_gpus->list()) {
        if (g.nvmlIndex < 0)
            continue;
        QVariantList r;
        auto add = [&](const char *key, const QString &kind, const QString &label, double v, double crit = -1) {
            if (v >= 0)
                r << QVariantMap{ { QStringLiteral("key"), QStringLiteral("nvml%1:%2").arg(g.nvmlIndex).arg(QLatin1String(key)) },
                                  { QStringLiteral("kind"), kind }, { QStringLiteral("label"), label },
                                  { QStringLiteral("value"), v }, { QStringLiteral("crit"), crit } };
        };
        add("temp", QStringLiteral("temp"), tr("GPU"), g.temperature);
        add("fan", QStringLiteral("fanPercent"), tr("Fan"), g.fan);
        add("power", QStringLiteral("power"), tr("Board power"), g.power);
        if (r.isEmpty())
            continue;
        const QString id = QStringLiteral("nvml%1").arg(g.nvmlIndex);
        list << QVariantMap{ { QStringLiteral("id"), id }, { QStringLiteral("name"), QStringLiteral("nvidia") },
                             { QStringLiteral("title"), tr("NVIDIA graphics") }, { QStringLiteral("detail"), g.name },
                             { QStringLiteral("readings"), r } };
        names << id;
    }
    m_sensorList = list;
    if (names != m_sensorNames) {
        m_sensorNames = names;
        emit namesChanged();
    }
}

void SystemMonitor::setNetDetail(bool d)
{
    if (d == m_netDetail)
        return;
    m_netDetail = d;
    m_netApps.reset();
    m_netAppList.clear();
    if (d)
        m_netApps.sample(0); // baseline, so the first real sample has rates
    emit netDetailChanged();
}

QVariantMap SystemMonitor::diskHealth() const
{
    QVariantMap out;
    for (auto it = m_smart->health().cbegin(); it != m_smart->health().cend(); ++it)
        out.insert(it.key(), it.value());
    return out;
}

void SystemMonitor::readPower(double dt)
{
    m_power->sample(dt);
    QVariantList sys, dev;
    QStringList names;
    for (const auto &b : m_power->batteries()) {
        if (b.device) {
            dev << Power::toMap(b);
        } else {
            sys << Power::toMap(b);
            names << b.name;
            for (const char *k : { "percent", "power" })
                seriesFor(QStringLiteral("battery:%1:%2").arg(b.name, QLatin1String(k)));
        }
    }
    m_batteryList = sys;
    m_deviceBatteryList = dev;
    if (m_power->cpuPower() >= 0)
        seriesFor(QStringLiteral("power:cpu"));
    if (names != m_batteryNames || hasPowerInfo() != m_hadPowerInfo) {
        m_batteryNames = names;
        m_hadPowerInfo = hasPowerInfo();
        emit namesChanged();
    }
}

QString SystemMonitor::setPowerProfile(const QString &name)
{
    const QString err = m_power->setProfile(name);
    emit sampled();
    return err;
}

void SystemMonitor::setRange(int seconds)
{
    seconds = std::clamp(seconds, 60, 7 * 86400);
    if (seconds == m_range)
        return;
    m_range = seconds;
    QSettings().setValue(QStringLiteral("range"), seconds);
    emit rangeChanged();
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
        m_prevSampleMs = -1;
        m_prevCtxt = m_prevIntr = m_prevForks = 0;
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
    m_prevSampleMs = m_lastSampleMs;
    m_lastSampleMs = now;

    if (m_tick % 10 == 9)
        refreshDiskInfo();
    if (m_tick % 5 == 4)
        refreshInterfaceInfo();
    readCpu();
    readFrequency();
    if (m_throttle.supported())
        m_throttle.sample(QDateTime::currentMSecsSinceEpoch());
    m_throttling = QVariantMap{
        { QStringLiteral("supported"), m_throttle.supported() },
        { QStringLiteral("lastMinute"), m_throttle.lastMinute() },
        { QStringLiteral("sinceStart"), m_throttle.sinceStart() },
        { QStringLiteral("sinceBoot"), m_throttle.sinceBoot() },
        { QStringLiteral("seconds"), m_throttle.secondsSinceBoot() },
        { QStringLiteral("last"), double(m_throttle.lastTime()) },
    };
    readMemory();
    readSwaps();
    readGpu();
    readSensors();
    readPower(dt);
    if (m_netDetail) {
        m_netApps.sample(dt);
        QVariantList apps;
        for (const auto &a : m_netApps.apps())
            apps << NetApps::toMap(a);
        m_netAppList = apps;
    }
    readDisks(dt);
    readNetwork(dt);
    readMisc();
    if (m_tick++ % 5 == 0 && !m_background)
        readVolumes();

    if (priming)
        return;

    m_cpuHistory->push(m_cpuUsage);
    m_memHistory->push(m_memTotal > 0 ? 100.0 * m_memUsed / m_memTotal : 0);
    m_gpuHistory->push(gpuUsage());
    for (const auto &g : m_gpus->list()) {
        seriesFor(QStringLiteral("gpu:%1:usage").arg(g.id))->push(std::max(0.0, g.usage));
        seriesFor(QStringLiteral("gpu:%1:memory").arg(g.id))->push(std::max(0.0, g.memUsed));
        if (g.temperature >= 0)
            seriesFor(QStringLiteral("gpu:%1:temp").arg(g.id))->push(g.temperature);
        if (g.power >= 0)
            seriesFor(QStringLiteral("gpu:%1:power").arg(g.id))->push(g.power);
    }
    for (const QVariant &chip : std::as_const(m_sensorList))
        for (const QVariant &r : chip.toMap().value(QStringLiteral("readings")).toList()) {
            const QVariantMap m = r.toMap();
            if (m.value(QStringLiteral("ok"), true).toBool()) // no line for what can't be measured
                seriesFor(QStringLiteral("sensor:") + m.value(QStringLiteral("key")).toString())->push(m.value(QStringLiteral("value")).toDouble());
        }
    m_diskReadHistory->push(m_diskRead);
    m_diskWriteHistory->push(m_diskWrite);
    m_netDownHistory->push(m_netDown);
    m_netUpHistory->push(m_netUp);
    m_swapHistory->push(m_swapTotal > 0 ? 100.0 * m_swapUsed / m_swapTotal : 0);
    for (const QVariant &v : std::as_const(m_batteryList)) {
        const QVariantMap b = v.toMap();
        const QString n = b.value(QStringLiteral("name")).toString();
        seriesFor(QStringLiteral("battery:%1:percent").arg(n))->push(std::max(0.0, b.value(QStringLiteral("percent")).toDouble()));
        seriesFor(QStringLiteral("battery:%1:power").arg(n))->push(std::max(0.0, b.value(QStringLiteral("power")).toDouble()));
    }
    if (m_power->cpuPower() >= 0)
        seriesFor(QStringLiteral("power:cpu"))->push(m_power->cpuPower());
    updateNames();
    for (int i = 0; i < m_coreUsages.size(); ++i)
        seriesFor(QStringLiteral("core:%1").arg(i))->push(m_coreUsages[i].toDouble());
    for (auto it = m_diskState.cbegin(); it != m_diskState.cend(); ++it) {
        seriesFor(QStringLiteral("disk:%1:read").arg(it.key()))->push(it->rdRate);
        seriesFor(QStringLiteral("disk:%1:write").arg(it.key()))->push(it->wrRate);
        seriesFor(QStringLiteral("disk:%1:busy").arg(it.key()))->push(it->busy);
    }
    for (auto it = m_ifaceState.cbegin(); it != m_ifaceState.cend(); ++it) {
        seriesFor(QStringLiteral("net:%1:down").arg(it.key()))->push(it->down);
        seriesFor(QStringLiteral("net:%1:up").arg(it.key()))->push(it->up);
    }
    QList<History::Battery> batteries;
    for (const auto &b : m_power->batteries())
        if (!b.device)
            batteries << History::Battery{ b.name, b.energyFull > 0 && b.energyDesign > 0 ? 100 * b.energyFull / b.energyDesign : -1.0, b.cycles, b.energyFull, b.energyDesign };
    m_history->setBatteries(batteries);
    // Not in the first moments, while the window is still being put together
    if (m_background || m_tick > 3)
        if (m_history->usage().sample(*m_gpus) && m_alerts->active())
            checkAlerts();
    m_history->tick();
    emit sampled();
}

void SystemMonitor::readCpu()
{
    const QList<QByteArray> lines = readFile(QStringLiteral("/proc/stat")).split('\n');
    std::vector<Ticks> now;
    now.reserve(m_threads + 1);
    const double dt = m_lastSampleMs >= 0 && m_prevSampleMs >= 0 ? (m_lastSampleMs - m_prevSampleMs) / 1000.0 : 0;
    for (const QByteArray &line : lines) {
        if (line.startsWith("ctxt ") || line.startsWith("intr ") || line.startsWith("processes ")) {
            const quint64 v = line.mid(line.indexOf(' ') + 1).split(' ').value(0).toULongLong();
            quint64 &prev = line.startsWith("ctxt") ? m_prevCtxt : line.startsWith("intr") ? m_prevIntr : m_prevForks;
            double &rate = line.startsWith("ctxt") ? m_ctxtRate : line.startsWith("intr") ? m_intrRate : m_forkRate;
            if (prev && dt > 0 && v >= prev)
                rate = (v - prev) / dt;
            prev = v;
            continue;
        }
        if (!line.startsWith("cpu"))
            continue;
        const QList<QByteArray> f = line.simplified().split(' ');
        if (f.size() < 9)
            continue;
        Ticks t;
        for (int i = 1; i <= 8; ++i) // user nice system idle iowait irq softirq steal
            t.total += f[i].toULongLong();
        t.busy = t.total - f[4].toULongLong() - f[5].toULongLong();
        if (now.empty()) {
            // Where the time went, from the all-CPU line
            std::vector<quint64> times;
            for (int i = 1; i <= 8; ++i)
                times.push_back(f[i].toULongLong());
            if (m_prevTimes.size() == times.size()) {
                quint64 d[8], sum = 0;
                for (int i = 0; i < 8; ++i) { d[i] = times[i] - m_prevTimes[i]; sum += d[i]; }
                auto pc = [&](quint64 v) { return sum ? 100.0 * double(v) / double(sum) : 0.0; };
                m_cpuTimes = QVariantMap{
                    { QStringLiteral("user"), pc(d[0]) }, { QStringLiteral("nice"), pc(d[1]) },
                    { QStringLiteral("system"), pc(d[2]) }, { QStringLiteral("iowait"), pc(d[4]) },
                    { QStringLiteral("irq"), pc(d[5] + d[6]) }, { QStringLiteral("steal"), pc(d[7]) },
                };
            }
            m_prevTimes = times;
        }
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
    m_cpuTemps.clear();
    for (const auto &[label, path] : m_cpuTempInputs) {
        const double v = readNumber(path);
        if (v > -1)
            m_cpuTemps << QVariantMap{ { QStringLiteral("label"), label }, { QStringLiteral("value"), v / 1000 } };
    }
}

void SystemMonitor::readFrequency()
{
    double sum = 0;
    int n = 0;
    m_coreFreqs.clear();
    for (int i = 0; i < m_threads; ++i) {
        const double khz = readNumber(QStringLiteral("/sys/devices/system/cpu/cpu%1/cpufreq/scaling_cur_freq").arg(i));
        m_coreFreqs << (khz > 0 ? khz / 1000 : 0.0);
        if (khz > 0) {
            sum += khz;
            ++n;
        }
    }
    m_cpuFreq = n ? sum / n / 1000 : 0;
    if (m_tick % 5 == 0) {
        const QString base = QStringLiteral("/sys/devices/system/cpu/cpu0/cpufreq/");
        m_governor = QString::fromLatin1(readFile(base + QStringLiteral("scaling_governor")).trimmed());
        m_epp = QString::fromLatin1(readFile(base + QStringLiteral("energy_performance_preference")).trimmed());
    }
}

void SystemMonitor::readMemory()
{
    double total = 0, avail = 0, free = 0, swapTotal = 0, swapFree = 0;
    // meminfo name → key for QML
    static const QHash<QByteArray, QString> keys = {
        { "MemTotal", QStringLiteral("total") }, { "MemFree", QStringLiteral("free") },
        { "MemAvailable", QStringLiteral("available") }, { "Buffers", QStringLiteral("buffers") },
        { "Cached", QStringLiteral("cached") }, { "SwapCached", QStringLiteral("swapCached") },
        { "Active", QStringLiteral("active") }, { "Inactive", QStringLiteral("inactive") },
        { "Shmem", QStringLiteral("shmem") }, { "AnonPages", QStringLiteral("anon") },
        { "Mapped", QStringLiteral("mapped") }, { "Slab", QStringLiteral("slab") },
        { "SReclaimable", QStringLiteral("slabReclaimable") }, { "SUnreclaim", QStringLiteral("slabUnreclaimable") },
        { "KernelStack", QStringLiteral("kernelStack") }, { "PageTables", QStringLiteral("pageTables") },
        { "Dirty", QStringLiteral("dirty") }, { "Writeback", QStringLiteral("writeback") },
        { "Committed_AS", QStringLiteral("committed") }, { "CommitLimit", QStringLiteral("commitLimit") },
        { "VmallocUsed", QStringLiteral("vmalloc") }, { "AnonHugePages", QStringLiteral("anonHuge") },
        { "HugePages_Total", QStringLiteral("hugePages") }, { "Hugepagesize", QStringLiteral("hugePageSize") },
        { "SwapTotal", QStringLiteral("swapTotal") }, { "SwapFree", QStringLiteral("swapFree") },
        { "Zswap", QStringLiteral("zswap") }, { "Zswapped", QStringLiteral("zswapped") },
    };
    QVariantMap info;
    for (const QByteArray &line : readFile(QStringLiteral("/proc/meminfo")).split('\n')) {
        const int colon = line.indexOf(':');
        if (colon < 0)
            continue;
        const QByteArray key = line.left(colon);
        const double kb = line.mid(colon + 1).trimmed().split(' ').value(0).toDouble();
        auto k = keys.constFind(key);
        if (k != keys.constEnd())
            info.insert(k.value(), key == "HugePages_Total" ? kb : kb * 1024);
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
    info.insert(QStringLiteral("used"), m_memUsed);
    m_memInfo = info;
}

void SystemMonitor::readSwaps()
{
    QVariantList out;
    const QList<QByteArray> lines = readFile(QStringLiteral("/proc/swaps")).split('\n');
    for (int i = 1; i < lines.size(); ++i) {
        const QList<QByteArray> f = lines[i].simplified().split(' ');
        if (f.size() < 5)
            continue;
        const QString name = QString::fromUtf8(f[0]).replace(QStringLiteral("\\040"), QStringLiteral(" "));
        QVariantMap m{
            { QStringLiteral("name"), name },
            { QStringLiteral("type"), QString::fromLatin1(f[1]) },
            { QStringLiteral("size"), f[2].toDouble() * 1024 },
            { QStringLiteral("used"), f[3].toDouble() * 1024 },
            { QStringLiteral("priority"), f[4].toInt() },
        };
        // zram: compressed swap in memory; mm_stat has original and compressed sizes
        if (name.startsWith(QLatin1String("/dev/zram"))) {
            const QString dev = QStringLiteral("/sys/block/") + name.mid(5);
            const QList<QByteArray> mm = readFile(dev + QStringLiteral("/mm_stat")).simplified().split(' ');
            QString algo = QString::fromLatin1(readFile(dev + QStringLiteral("/comp_algorithm")).trimmed());
            static const QRegularExpression chosen(QStringLiteral("\\[([^\\]]+)\\]"));
            const auto mt = chosen.match(algo);
            if (mt.hasMatch())
                algo = mt.captured(1);
            if (mm.size() >= 3)
                m.insert(QStringLiteral("zram"), QVariantMap{
                    { QStringLiteral("algorithm"), algo },
                    { QStringLiteral("original"), mm[0].toDouble() },
                    { QStringLiteral("compressed"), mm[1].toDouble() },
                    { QStringLiteral("memory"), mm[2].toDouble() },
                });
        }
        out << m;
    }
    m_swaps = out;
}

void SystemMonitor::checkAlerts()
{
    if (m_background) {
        // Only read here for these
        if (m_alertTick % 6 == 0 && Alerts::option(QStringLiteral("space")).toBool())
            readVolumes();
        // udisks2 has them ready, so this doesn't wake a drive
        if (m_alertTick % 60 == 0 && Alerts::option(QStringLiteral("health")).toBool())
            m_smart->refresh();
        ++m_alertTick;
    }
    Alerts::Now n;
    n.seconds = m_history->usage().seconds();
    for (auto it = m_history->usage().latest().cbegin(); it != m_history->usage().latest().cend(); ++it)
        n.programs.insert(it.key(), { it->cpu, it->memory, it->icon, it->game });
    n.memoryPercent = m_memTotal > 0 ? 100.0 * m_memUsed / m_memTotal : 0;
    n.cpuTemperature = m_cpuTemp;
    for (const auto &g : m_gpus->list())
        n.gpus.append({ g.name, g.temperature });
    n.volumes = m_volumes;
    n.health = m_smart->health();
    for (auto it = m_diskState.cbegin(); it != m_diskState.cend(); ++it)
        n.models.insert(it.key(), it->model.trimmed().isEmpty() ? it.key() : it->model.trimmed());
    n.bytes = [this](double b) { return formatBytes(b); };
    m_alerts->check(n);
}

void SystemMonitor::readGpu()
{
    const double dt = m_lastSampleMs >= 0 && m_prevSampleMs >= 0 ? (m_lastSampleMs - m_prevSampleMs) / 1000.0 : 0;
    m_gpus->sample(dt, m_gpuDetail);
    QVariantList list;
    for (const auto &g : m_gpus->list())
        list << Gpus::toMap(g);
    m_gpuList = list;
}

void SystemMonitor::readDisks(double dt)
{
    quint64 read = 0, written = 0;
    for (const QByteArray &line : readFile(QStringLiteral("/proc/diskstats")).split('\n')) {
        const QList<QByteArray> f = line.simplified().split(' ');
        if (f.size() < 13)
            continue;
        const QString name = QString::fromLatin1(f[2]);
        auto st = m_diskState.find(name);
        if (st == m_diskState.end())
            continue;
        const quint64 rd = f[5].toULongLong() * 512; // diskstats always counts 512-byte sectors
        const quint64 wr = f[9].toULongLong() * 512;
        const quint64 ios = f[3].toULongLong() + f[7].toULongLong();
        const quint64 busyMs = f[12].toULongLong();
        if (st->have && dt > 0) {
            st->rdRate = rd >= st->rd ? (rd - st->rd) / dt : 0;
            st->wrRate = wr >= st->wr ? (wr - st->wr) / dt : 0;
            st->iops = ios >= st->ios ? (ios - st->ios) / dt : 0;
            st->busy = busyMs >= st->busyMs ? std::min(100.0, (busyMs - st->busyMs) / (dt * 10)) : 0;
        }
        st->rd = rd; st->wr = wr; st->ios = ios; st->busyMs = busyMs;
        st->have = true;
        read += rd;
        written += wr;
    }
    if (m_haveDisk && dt > 0) {
        m_diskRead = read >= m_prevRead ? (read - m_prevRead) / dt : 0;
        m_diskWrite = written >= m_prevWrite ? (written - m_prevWrite) / dt : 0;
    }
    m_prevRead = read;
    m_prevWrite = written;
    m_haveDisk = true;

    // The list for the Disks page, with each drive's mounted volumes
    QHash<QString, QVariantList> volumesByDisk;
    for (const QVariant &v : std::as_const(m_volumes)) {
        const QVariantMap m = v.toMap();
        volumesByDisk[m.value(QStringLiteral("disk")).toString()] << m;
    }
    QVariantList list;
    QStringList names = m_diskState.keys();
    std::sort(names.begin(), names.end());
    for (const QString &name : std::as_const(names)) {
        const DiskState &d = m_diskState[name];
        list << QVariantMap{
            { QStringLiteral("name"), name }, { QStringLiteral("model"), d.model },
            { QStringLiteral("kind"), d.kind }, { QStringLiteral("size"), d.size },
            { QStringLiteral("removable"), d.removable },
            { QStringLiteral("read"), d.rdRate }, { QStringLiteral("write"), d.wrRate },
            { QStringLiteral("iops"), d.iops }, { QStringLiteral("busy"), d.busy },
            { QStringLiteral("readTotal"), double(d.rd) }, { QStringLiteral("writeTotal"), double(d.wr) },
            { QStringLiteral("temperature"), d.tempPath.isEmpty() ? -1.0 : readNumber(d.tempPath) / 1000 },
            { QStringLiteral("volumes"), volumesByDisk.value(name) },
        };
    }
    m_diskList = list;
}

namespace {
// The drive a block device lives on: nvme0n1p2 → nvme0n1, dm-0 (LUKS, LVM) → what it's built on.
QString diskOf(const QString &devicePath)
{
    QString b = QFileInfo(QFileInfo(devicePath).canonicalFilePath()).fileName();
    for (int guard = 0; guard < 8 && !b.isEmpty(); ++guard) {
        const QString sys = QStringLiteral("/sys/class/block/") + b;
        if (QFileInfo::exists(sys + QStringLiteral("/partition"))) {
            b = QFileInfo(QFileInfo(sys).canonicalFilePath()).dir().dirName();
            continue;
        }
        const QStringList slaves = QDir(sys + QStringLiteral("/slaves")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        if (!slaves.isEmpty()) {
            b = slaves.first();
            continue;
        }
        break;
    }
    return b;
}

QString firstHwmonTemp(const QString &dir)
{
    // hwmon sits under the device, sometimes one level deeper (hwmon/hwmonN)
    for (const QString &pattern : { dir + QStringLiteral("/hwmon*"), dir + QStringLiteral("/hwmon/hwmon*") }) {
        const QFileInfo pi(pattern);
        for (const QString &h : QDir(pi.path()).entryList({ pi.fileName() }, QDir::Dirs | QDir::System)) {
            const QString input = pi.path() + QLatin1Char('/') + h + QStringLiteral("/temp1_input");
            if (QFileInfo::exists(input))
                return input;
        }
    }
    return {};
}
} // namespace

void SystemMonitor::refreshDiskInfo()
{
    static const QRegularExpression virtualDisk(QStringLiteral("^(loop|ram|zram|dm-|md|sr|fd|nbd)"));
    const QStringList blocks = QDir(QStringLiteral("/sys/block")).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::System);
    QSet<QString> present;
    for (const QString &b : blocks) {
        const QString sys = QStringLiteral("/sys/block/") + b;
        const double size = readNumber(sys + QStringLiteral("/size"), 0) * 512;
        if (virtualDisk.match(b).hasMatch() || size <= 0) // empty card readers report 0
            continue;
        present.insert(b);
        if (m_diskState.contains(b))
            continue;
        DiskState d;
        d.size = size;
        d.removable = readNumber(sys + QStringLiteral("/removable"), 0) > 0;
        QString vendor = QString::fromUtf8(readFile(sys + QStringLiteral("/device/vendor")).trimmed());
        d.model = QString::fromUtf8(readFile(sys + QStringLiteral("/device/model")).trimmed());
        if (!vendor.isEmpty() && vendor != QLatin1String("ATA") && !d.model.startsWith(vendor))
            d.model = vendor + QLatin1Char(' ') + d.model;
        if (d.model.isEmpty())
            d.model = b;
        const QString path = QFileInfo(sys).canonicalFilePath();
        if (path.contains(QLatin1String("/usb")))
            d.kind = QStringLiteral("USB");
        else if (b.startsWith(QLatin1String("nvme")))
            d.kind = QStringLiteral("NVMe");
        else if (b.startsWith(QLatin1String("mmcblk")))
            d.kind = QStringLiteral("SD card");
        else if (readNumber(sys + QStringLiteral("/queue/rotational"), 0) > 0)
            d.kind = QStringLiteral("HDD");
        else
            d.kind = QStringLiteral("SSD");
        d.tempPath = firstHwmonTemp(sys + QStringLiteral("/device"));
        m_diskState.insert(b, d);
        for (const char *k : { "read", "write", "busy" })
            seriesFor(QStringLiteral("disk:%1:%2").arg(b, QLatin1String(k)));
    }
    for (auto it = m_diskState.begin(); it != m_diskState.end();) {
        if (!present.contains(it.key()))
            it = m_diskState.erase(it);
        else
            ++it;
    }
    m_disks = QStringList(present.begin(), present.end());
}

void SystemMonitor::readNetwork(double dt)
{
    // The interface the default route goes through, for the label
    if (m_tick % 5 == 0) {
        m_netIface.clear();
        for (const QByteArray &line : readFile(QStringLiteral("/proc/net/route")).split('\n')) {
            const QList<QByteArray> f = line.simplified().split(' ');
            if (f.size() > 2 && f[1] == "00000000") {
                m_netIface = QString::fromLatin1(f[0]);
                break;
            }
        }
    }

    // Totals only count real hardware: virtual links (bridges, VPNs, containers)
    // would count the same traffic twice.
    quint64 rx = 0, tx = 0;
    QHash<QString, QList<QByteArray>> raw;
    const QList<QByteArray> lines = readFile(QStringLiteral("/proc/net/dev")).split('\n');
    for (int i = 2; i < lines.size(); ++i) {
        const QByteArray &line = lines[i];
        const int colon = line.indexOf(':');
        if (colon < 0)
            continue;
        const QString name = QString::fromLatin1(line.left(colon).trimmed());
        const QList<QByteArray> f = line.mid(colon + 1).simplified().split(' ');
        if (f.size() < 16)
            continue;
        raw.insert(name, f);
        auto st = m_ifaceState.find(name);
        if (st == m_ifaceState.end())
            continue;
        const quint64 r = f[0].toULongLong(), t = f[8].toULongLong();
        const quint64 rp = f[1].toULongLong(), tp = f[9].toULongLong();
        if (st->have && dt > 0) {
            st->down = r >= st->rx ? (r - st->rx) / dt : 0;
            st->up = t >= st->tx ? (t - st->tx) / dt : 0;
            st->rxpRate = rp >= st->rxp ? (rp - st->rxp) / dt : 0;
            st->txpRate = tp >= st->txp ? (tp - st->txp) / dt : 0;
        }
        st->rx = r; st->tx = t; st->rxp = rp; st->txp = tp;
        st->have = true;
        if (st->physical) {
            rx += r;
            tx += t;
        }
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

    // Wi-Fi signal level in dBm
    QHash<QString, double> signal;
    const QList<QByteArray> wl = readFile(QStringLiteral("/proc/net/wireless")).split('\n');
    for (int i = 2; i < wl.size(); ++i) {
        const int colon = wl[i].indexOf(':');
        if (colon < 0)
            continue;
        const QList<QByteArray> f = wl[i].mid(colon + 1).simplified().split(' ');
        if (f.size() >= 3)
            signal.insert(QString::fromLatin1(wl[i].left(colon).trimmed()), f[2].chopped(f[2].endsWith('.') ? 1 : 0).toDouble());
    }

    // The list for the Network page: physical first, the default route at the top
    QStringList names = m_ifaceState.keys();
    std::sort(names.begin(), names.end(), [this](const QString &a, const QString &b) {
        const IfaceState &x = m_ifaceState[a], &y = m_ifaceState[b];
        if ((a == m_netIface) != (b == m_netIface)) return a == m_netIface;
        if (x.physical != y.physical) return x.physical;
        return a < b;
    });
    QVariantList list;
    for (const QString &name : std::as_const(names)) {
        const IfaceState &st = m_ifaceState[name];
        const QString sys = QStringLiteral("/sys/class/net/") + name;
        const QString oper = QString::fromLatin1(readFile(sys + QStringLiteral("/operstate")).trimmed());
        const bool flagsUp = readFile(sys + QStringLiteral("/flags")).trimmed().toUInt(nullptr, 16) & 1;
        const bool up = oper == QLatin1String("up") || (oper == QLatin1String("unknown") && flagsUp);
        if (!st.physical && !up)
            continue; // a down virtual link is noise
        const QList<QByteArray> f = raw.value(name);
        const double speed = up ? readNumber(sys + QStringLiteral("/speed")) : -1;
        list << QVariantMap{
            { QStringLiteral("name"), name }, { QStringLiteral("kind"), st.kind },
            { QStringLiteral("up"), up }, { QStringLiteral("physical"), st.physical },
            { QStringLiteral("isDefault"), name == m_netIface },
            { QStringLiteral("mac"), st.mac },
            { QStringLiteral("speed"), speed > 0 && speed < 1e6 ? speed : -1.0 },
            { QStringLiteral("ipv4"), st.ipv4 }, { QStringLiteral("ipv6"), st.ipv6 },
            { QStringLiteral("down"), st.down }, { QStringLiteral("upRate"), st.up },
            { QStringLiteral("rxTotal"), double(st.rx) }, { QStringLiteral("txTotal"), double(st.tx) },
            { QStringLiteral("rxPackets"), st.rxpRate }, { QStringLiteral("txPackets"), st.txpRate },
            { QStringLiteral("errors"), f.size() >= 16 ? f[2].toDouble() + f[10].toDouble() : 0.0 },
            { QStringLiteral("drops"), f.size() >= 16 ? f[3].toDouble() + f[11].toDouble() : 0.0 },
            { QStringLiteral("signal"), signal.contains(name) ? signal.value(name) : 1.0 }, // 1 = none
        };
    }
    m_ifaceList = list;
}

void SystemMonitor::refreshInterfaceInfo()
{
    const QString base = QStringLiteral("/sys/class/net/");
    QSet<QString> present;
    for (const QString &name : QDir(base).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::System)) {
        if (name == QLatin1String("lo") || name.startsWith(QLatin1String("veth")))
            continue;
        present.insert(name);
        seriesFor(QStringLiteral("net:%1:down").arg(name));
        seriesFor(QStringLiteral("net:%1:up").arg(name));
        IfaceState &st = m_ifaceState[name];
        const QString sys = base + name;
        st.physical = QFileInfo::exists(sys + QStringLiteral("/device"));
        const int type = int(readNumber(sys + QStringLiteral("/type"), 1));
        if (QFileInfo::exists(sys + QStringLiteral("/wireless")) || QFileInfo::exists(sys + QStringLiteral("/phy80211")))
            st.kind = QStringLiteral("Wi-Fi");
        else if (QFileInfo::exists(sys + QStringLiteral("/bridge")))
            st.kind = QStringLiteral("Bridge");
        else if (type == 65534 || name.startsWith(QLatin1String("wg")) || name.startsWith(QLatin1String("tun")))
            st.kind = QStringLiteral("VPN");
        else if (st.physical)
            st.kind = QFileInfo(sys + QStringLiteral("/device")).canonicalFilePath().contains(QLatin1String("/usb"))
                    ? QStringLiteral("USB Ethernet") : QStringLiteral("Ethernet");
        else
            st.kind = QStringLiteral("Virtual");
        st.mac = QString::fromLatin1(readFile(sys + QStringLiteral("/address")).trimmed());
        if (st.mac == QLatin1String("00:00:00:00:00:00"))
            st.mac.clear();
        st.ipv4.clear();
        st.ipv6.clear();
        const QNetworkInterface ni = QNetworkInterface::interfaceFromName(name);
        for (const QNetworkAddressEntry &e : ni.addressEntries()) {
            const QHostAddress a = e.ip();
            const QString text = a.toString().section(QLatin1Char('%'), 0, 0) + QLatin1Char('/') + QString::number(e.prefixLength());
            if (a.protocol() == QAbstractSocket::IPv4Protocol)
                st.ipv4 << text;
            else if (a.protocol() == QAbstractSocket::IPv6Protocol)
                st.ipv6 << text;
        }
    }
    for (auto it = m_ifaceState.begin(); it != m_ifaceState.end();) {
        if (!present.contains(it.key()))
            it = m_ifaceState.erase(it);
        else
            ++it;
    }
}

void SystemMonitor::updateNames()
{
    auto names = [](const QVariantList &list) {
        QStringList out;
        for (const QVariant &v : list)
            out << v.toMap().value(QStringLiteral("name")).toString();
        return out;
    };
    const QStringList d = names(m_diskList), i = names(m_ifaceList), s = names(m_swaps);
    QStringList v;
    for (const QVariant &x : std::as_const(m_ifaceList))
        if (!x.toMap().value(QStringLiteral("physical")).toBool())
            v << x.toMap().value(QStringLiteral("name")).toString();
    if (d != m_diskNames || i != m_ifaceNames || s != m_swapNames || v != m_virtualNames) {
        m_diskNames = d;
        m_ifaceNames = i;
        m_swapNames = s;
        m_virtualNames = v;
        emit namesChanged();
    }
}

Series *SystemMonitor::seriesFor(const QString &key)
{
    Series *&s = m_series[key];
    if (!s) {
        s = new Series(kHistory, this);
        s->setKey(key);
        m_history->track(s);
    }
    return s;
}

void SystemMonitor::readVolumes()
{
    // One entry per real device: btrfs subvolumes (/, /home…) share a device and its space.
    struct Vol { QString mount, device, fs; double used, total; bool readOnly; };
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
            same->readOnly = same->readOnly && s.isReadOnly(); // NixOS has /nix/store once more, read-only
            continue;
        }
        vols.push_back({ mount, dev, fs, double(s.bytesTotal() - s.bytesAvailable()), double(s.bytesTotal()), s.isReadOnly() });
    }
    std::sort(vols.begin(), vols.end(), [](const Vol &a, const Vol &b) {
        if (a.mount == QLatin1String("/")) return true;
        if (b.mount == QLatin1String("/")) return false;
        return a.mount < b.mount;
    });

    QVariantList out;
    for (const Vol &v : vols)
        out << QVariantMap{ { QStringLiteral("mount"), v.mount }, { QStringLiteral("device"), v.device },
                            { QStringLiteral("fs"), v.fs }, { QStringLiteral("disk"), diskOf(v.device) },
                            { QStringLiteral("used"), v.used }, { QStringLiteral("total"), v.total },
                            { QStringLiteral("readOnly"), v.readOnly } };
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
        QString first, main;
        for (int i = 1; i < 256; ++i) {
            const QString input = dir + QStringLiteral("temp%1_input").arg(i);
            if (!QFileInfo::exists(input))
                continue;
            if (first.isEmpty())
                first = input;
            const QByteArray label = readFile(dir + QStringLiteral("temp%1_label").arg(i)).trimmed();
            m_cpuTempInputs.append({ label.isEmpty() ? tr("Sensor %1").arg(i) : QString::fromUtf8(label), input });
            if (main.isEmpty() && (label.startsWith("Package id") || label == "Tctl" || label == "Tdie"))
                main = input;
        }
        // Package first, then cores in number order (Core 2 before Core 10)
        std::sort(m_cpuTempInputs.begin(), m_cpuTempInputs.end(), [&](const auto &a, const auto &b) {
            const bool pa = a.second == main, pb = b.second == main;
            if (pa != pb) return pa;
            return sysfs::naturalLess(a.first, b.first);
        });
        if (!first.isEmpty()) {
            m_cpuTempPath = main.isEmpty() ? first : main;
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

namespace {
double cacheSize(const QByteArray &s) // "48K", "30M"
{
    const QByteArray t = s.trimmed();
    if (t.isEmpty()) return 0;
    const char u = t.back();
    const double v = t.left(t.size() - (std::isdigit(static_cast<unsigned char>(u)) ? 0 : 1)).toDouble();
    return u == 'K' ? v * 1024 : u == 'M' ? v * 1024 * 1024 : u == 'G' ? v * 1024 * 1024 * 1024 : v;
}
} // namespace

void SystemMonitor::readCpuInfo()
{
    QString vendor, microcode, flags;
    QHash<int, QString> coreOf; // logical CPU → "socket:core"
    QSet<QString> sockets;
    int proc = -1;
    QString phys;
    for (const QByteArray &line : readFile(QStringLiteral("/proc/cpuinfo")).split('\n')) {
        const int colon = line.indexOf(':');
        if (colon < 0)
            continue;
        const QByteArray key = line.left(colon).trimmed();
        const QString val = QString::fromUtf8(line.mid(colon + 1).trimmed());
        if (key == "processor") proc = val.toInt();
        else if (key == "vendor_id") vendor = val;
        else if (key == "microcode") microcode = val;
        else if (key == "flags" && flags.isEmpty()) flags = QLatin1Char(' ') + val + QLatin1Char(' ');
        else if (key == "physical id") { phys = val; sockets.insert(val); }
        else if (key == "core id" && proc >= 0) coreOf.insert(proc, phys + QLatin1Char(':') + val);
    }
    QSet<QString> cores, pCores, eCores;
    for (auto it = coreOf.cbegin(); it != coreOf.cend(); ++it) {
        cores.insert(it.value());
        const QString kind = m_coreKinds.value(it.key()).toString();
        if (kind == QLatin1String("P")) pCores.insert(it.value());
        else if (kind == QLatin1String("E")) eCores.insert(it.value());
    }

    // Caches: each level's size × how many separate copies there are
    QStringList caches;
    const QString cache0 = QStringLiteral("/sys/devices/system/cpu/cpu0/cache/");
    for (const QString &idx : QDir(cache0).entryList({ QStringLiteral("index*") }, QDir::Dirs)) {
        const QString level = QString::fromLatin1(readFile(cache0 + idx + QStringLiteral("/level")).trimmed());
        const QByteArray type = readFile(cache0 + idx + QStringLiteral("/type")).trimmed();
        const double size = cacheSize(readFile(cache0 + idx + QStringLiteral("/size")));
        if (level.isEmpty() || size <= 0)
            continue;
        QSet<QByteArray> copies;
        for (int i = 0; i < m_threads; ++i) {
            const QByteArray shared = readFile(QStringLiteral("/sys/devices/system/cpu/cpu%1/cache/%2/shared_cpu_list").arg(i).arg(idx)).trimmed();
            if (!shared.isEmpty())
                copies.insert(shared);
        }
        const QString name = QStringLiteral("L") + level + (type == "Data" ? QStringLiteral("d") : type == "Instruction" ? QStringLiteral("i") : QString());
        caches << QStringLiteral("%1 %2").arg(name, formatBytes(size * std::max(1, int(copies.size())), 0));
    }

    const QString f0 = QStringLiteral("/sys/devices/system/cpu/cpu0/cpufreq/");
    QString virt;
    if (flags.contains(QLatin1String(" vmx "))) virt = QStringLiteral("VT-x");
    else if (flags.contains(QLatin1String(" svm "))) virt = QStringLiteral("AMD-V");
    m_cpuInfo = QVariantMap{
        { QStringLiteral("vendor"), vendor == QLatin1String("GenuineIntel") ? QStringLiteral("Intel")
                                  : vendor == QLatin1String("AuthenticAMD") ? QStringLiteral("AMD") : vendor },
        { QStringLiteral("architecture"), QSysInfo::currentCpuArchitecture() },
        { QStringLiteral("sockets"), std::max(1, int(sockets.size())) },
        { QStringLiteral("cores"), cores.isEmpty() ? m_threads : int(cores.size()) },
        { QStringLiteral("performanceCores"), int(pCores.size()) },
        { QStringLiteral("efficientCores"), int(eCores.size()) },
        { QStringLiteral("threads"), m_threads },
        { QStringLiteral("caches"), caches.join(QStringLiteral("  ·  ")) },
        { QStringLiteral("minFrequency"), readNumber(f0 + QStringLiteral("cpuinfo_min_freq"), 0) / 1000 },
        { QStringLiteral("baseFrequency"), readNumber(f0 + QStringLiteral("base_frequency"), 0) / 1000 },
        { QStringLiteral("maxFrequency"), m_cpuMaxFreq },
        { QStringLiteral("driver"), QString::fromLatin1(readFile(f0 + QStringLiteral("scaling_driver")).trimmed()) },
        { QStringLiteral("virtualization"), virt },
        { QStringLiteral("microcode"), microcode },
    };
}

void SystemMonitor::findCoreKinds()
{
    // Intel hybrid CPUs list their performance and efficient cores separately.
    const QSet<int> pCores = parseCpuList(readFile(QStringLiteral("/sys/devices/cpu_core/cpus")));
    const QSet<int> eCores = parseCpuList(readFile(QStringLiteral("/sys/devices/cpu_atom/cpus")));
    for (int i = 0; i < m_threads; ++i)
        m_coreKinds << (pCores.contains(i) ? QStringLiteral("P") : eCores.contains(i) ? QStringLiteral("E") : QString());
}

void SystemMonitor::releaseMemory()
{
#ifdef __GLIBC__
    malloc_trim(0);
#endif
}

QString SystemMonitor::formatBytes(double bytes, int precision) const
{
    // Settings → Units: 1024 with KB/MB (default), 1000 with kB/MB, or 1024 with KiB/MiB
    const QString mode = Settings::instance() ? Settings::instance()->sizeUnits()
                       : QSettings().value(QStringLiteral("sizeUnits"), QStringLiteral("binary")).toString(); // the recorder
    static const char *binary[] = { "B", "KB", "MB", "GB", "TB", "PB" };
    static const char *decimal[] = { "B", "kB", "MB", "GB", "TB", "PB" };
    static const char *iec[] = { "B", "KiB", "MiB", "GiB", "TiB", "PiB" };
    const char **units = mode == QLatin1String("decimal") ? decimal : mode == QLatin1String("iec") ? iec : binary;
    const double step = mode == QLatin1String("decimal") ? 1000 : 1024;
    double v = std::max(0.0, bytes);
    int u = 0;
    while (v >= 1000 && u < 5) { // 1000 not 1024, so it never shows "1012 KB"
        v /= step;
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
        return m ? tr("%1 h %2 min").arg(h).arg(m) : tr("%1 h").arg(h);
    return tr("%1 min").arg(m);
}
