#include "gpus.h"

#include "appindex.h"
#include "sysfs.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cstring>
#include <dirent.h>
#include <unistd.h>

namespace {

// The marketing name from the PCI id database (the hwdata package),
// e.g. 1002:744c → "Radeon RX 7900 XT/7900 XTX/7900M".
QString pciName(const QString &vendorId, const QString &deviceId)
{
    static const QByteArray db = [] {
        for (const char *p : { PCI_IDS, "/usr/share/hwdata/pci.ids", "/usr/share/misc/pci.ids", "/usr/share/pci.ids" }) {
            if (!*p)
                continue;
            QFile f(QString::fromLatin1(p));
            if (f.open(QIODevice::ReadOnly))
                return f.readAll();
        }
        return QByteArray();
    }();
    const QByteArray v = vendorId.mid(2).toLower().toLatin1();
    const QByteArray d = deviceId.mid(2).toLower().toLatin1();
    if (db.isEmpty() || v.size() != 4 || d.size() != 4)
        return {};
    int pos = db.startsWith(v + "  ") ? 0 : db.indexOf("\n" + v + "  ");
    if (pos < 0)
        return {};
    pos = db.indexOf('\n', pos + 1);
    while (pos >= 0 && pos + 1 < db.size()) {
        const int end = db.indexOf('\n', pos + 1);
        const QByteArray line = db.mid(pos + 1, end < 0 ? -1 : end - pos - 1);
        if (!line.startsWith('\t') && !line.startsWith('#') && !line.isEmpty())
            break; // next vendor
        if (line.startsWith("\t" + d + "  ")) {
            QString name = QString::fromUtf8(line.mid(7)).trimmed();
            static const QRegularExpression bracket(QStringLiteral("\\[([^\\]]+)\\]\\s*$"));
            const auto m = bracket.match(name);
            if (m.hasMatch())
                name = m.captured(1);
            return name;
        }
        pos = end;
    }
    return {};
}

// "16.0 GT/s PCIe" and "16" → "PCIe 4.0 ×16"
QString pcieText(const QString &speed, const QString &width)
{
    const double gt = speed.section(QLatin1Char(' '), 0, 0).toDouble();
    if (gt <= 0)
        return {};
    const int gen = gt >= 64 ? 6 : gt >= 32 ? 5 : gt >= 16 ? 4 : gt >= 8 ? 3 : gt >= 5 ? 2 : 1;
    QString out = QStringLiteral("PCIe %1.0").arg(gen);
    if (width.toInt() > 0)
        out += QStringLiteral(" ×") + width;
    return out;
}

// Highest clock in an amdgpu pp_dpm_* table ("2: 2500Mhz *")
double dpmMax(const QString &file)
{
    double best = -1;
    for (const QByteArray &line : sysfs::read(file).split('\n')) {
        static const QRegularExpression mhz(QStringLiteral("(\\d+)\\s*[Mm][Hh]z"));
        const auto m = mhz.match(QString::fromLatin1(line));
        if (m.hasMatch())
            best = std::max(best, m.captured(1).toDouble());
    }
    return best;
}

QString firstSubdir(const QString &dir)
{
    const QStringList l = QDir(dir).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::System);
    return l.isEmpty() ? QString() : dir + QLatin1Char('/') + l.first();
}

// Friendly engine names across drivers (i915, xe, amdgpu)
QString engineName(const QString &raw)
{
    static const QHash<QString, QString> names = {
        { QStringLiteral("render"), QStringLiteral("3D") }, { QStringLiteral("gfx"), QStringLiteral("3D") },
        { QStringLiteral("rcs"), QStringLiteral("3D") },
        { QStringLiteral("copy"), QStringLiteral("Copy") }, { QStringLiteral("bcs"), QStringLiteral("Copy") },
        { QStringLiteral("video"), QStringLiteral("Video") }, { QStringLiteral("vcs"), QStringLiteral("Video") },
        { QStringLiteral("dec"), QStringLiteral("Video decode") },
        { QStringLiteral("enc"), QStringLiteral("Video encode") },
        { QStringLiteral("video-enhance"), QStringLiteral("Video enhance") }, { QStringLiteral("vecs"), QStringLiteral("Video enhance") },
        { QStringLiteral("compute"), QStringLiteral("Compute") }, { QStringLiteral("ccs"), QStringLiteral("Compute") },
        { QStringLiteral("jpeg"), QStringLiteral("JPEG") },
    };
    return names.value(raw, raw);
}

bool isRender(const QString &raw)
{
    return raw == QLatin1String("render") || raw == QLatin1String("gfx") || raw == QLatin1String("rcs");
}

// "123 KiB" → bytes
double memValue(const QString &v)
{
    const QStringList p = v.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    double n = p.value(0).toDouble();
    const QString u = p.value(1);
    if (u == QLatin1String("KiB")) n *= 1024;
    else if (u == QLatin1String("MiB")) n *= 1024 * 1024;
    else if (u == QLatin1String("GiB")) n *= 1024.0 * 1024 * 1024;
    return n;
}

struct ProcName { QString name, icon; };
ProcName procName(int pid)
{
    const QString base = QStringLiteral("/proc/%1/").arg(pid);
    const QString comm = QString::fromUtf8(sysfs::read(base + QStringLiteral("comm")).trimmed());
    char link[4096];
    const ssize_t n = readlink(QFile::encodeName(base + QStringLiteral("exe")).constData(), link, sizeof link - 1);
    QString exe;
    if (n > 0) {
        link[n] = 0;
        exe = QFileInfo(QString::fromLocal8Bit(link)).fileName();
    }
    if (const AppIndex::App *app = AppIndex::instance().match(QString(), exe, comm, exe))
        return { app->name, app->icon };
    return { comm.isEmpty() ? QString::number(pid) : comm, QString() };
}

} // namespace

// An NVIDIA card allowed to power down when unused (laptops). An open NVML keeps it on.
static bool nvidiaMaySleep()
{
    const QString base = sysfs::path(QStringLiteral("/sys/bus/pci/drivers/nvidia/"));
    for (const QString &d : QDir(base).entryList({ QStringLiteral("????:*") }, QDir::Dirs | QDir::System))
        if (sysfs::text(base + d + QStringLiteral("/power/control")) == QLatin1String("auto"))
            return true;
    return false;
}

Gpus::Gpus(bool background)
    : m_nvml(std::make_unique<Nvml>(!background || !nvidiaMaySleep()))
    , m_background(background)
{
    enumerate();
}

Gpus::~Gpus() = default;

void Gpus::enumerate()
{
    const QString drm = sysfs::path(QStringLiteral("/sys/class/drm/"));
    static const QRegularExpression cardRe(QStringLiteral("^card\\d+$"));
    QSet<QString> seen;
    std::vector<bool> nvmlUsed(std::max(0, m_nvml->count()), false);

    for (const QString &card : QDir(drm).entryList(QDir::Dirs | QDir::System | QDir::NoDotAndDotDot)) {
        if (!cardRe.match(card).hasMatch())
            continue;
        const QString dev = drm + card + QStringLiteral("/device");
        QString slot = QFileInfo(QFileInfo(dev).canonicalFilePath()).fileName();
        if (slot.isEmpty())
            slot = card;
        if (seen.contains(slot))
            continue;
        seen.insert(slot);

        Gpu g;
        g.id = slot;
        g.card = drm + card;
        g.sysDevice = dev;
        g.driver = QFileInfo(QFileInfo(dev + QStringLiteral("/driver")).canonicalFilePath()).fileName();
        if (g.driver.isEmpty())
            g.driver = QFileInfo(QFileInfo(dev + QStringLiteral("/driver")).symLinkTarget()).fileName();
        const QString vendorId = sysfs::text(dev + QStringLiteral("/vendor")).toLower();
        const QString deviceId = sysfs::text(dev + QStringLiteral("/device")).toLower();
        g.vendor = vendorId == QLatin1String("0x10de") ? QStringLiteral("NVIDIA")
                 : vendorId == QLatin1String("0x1002") ? QStringLiteral("AMD")
                 : vendorId == QLatin1String("0x8086") ? QStringLiteral("Intel") : vendorId;
        if (g.vendor.isEmpty())
            continue; // not a PCI GPU (e.g. a virtual display)
        g.hwmon = firstSubdir(dev + QStringLiteral("/hwmon"));

        QString name = pciName(vendorId, deviceId);
        if (g.vendor == QLatin1String("NVIDIA") && g.driver == QLatin1String("nvidia")) {
            for (int i = 0; i < m_nvml->count(); ++i)
                if (!nvmlUsed[i] && m_nvml->pciAddress(i).compare(slot, Qt::CaseInsensitive) == 0)
                    g.nvmlIndex = i;
            for (int i = 0; g.nvmlIndex < 0 && i < m_nvml->count(); ++i)
                if (!nvmlUsed[i])
                    g.nvmlIndex = i; // no PCI info from NVML: take them in order
            if (g.nvmlIndex >= 0) {
                nvmlUsed[g.nvmlIndex] = true;
                name = m_nvml->name(g.nvmlIndex);
                g.driverVersion = m_nvml->driverVersion();
            }
        }
        if (name.isEmpty())
            name = QStringLiteral("GPU");
        if (!name.startsWith(g.vendor))
            name = g.vendor + QLatin1Char(' ') + name;
        g.name = name;
        if (g.driverVersion.isEmpty())
            g.driverVersion = sysfs::text(QStringLiteral("/sys/module/") + g.driver + QStringLiteral("/version"));

        if (g.vendor == QLatin1String("Intel"))
            g.integrated = slot.section(QLatin1Char(':'), 1, 1) == QLatin1String("00");
        else if (g.vendor == QLatin1String("AMD")) {
            const double vram = sysfs::number(dev + QStringLiteral("/mem_info_vram_total"), 0);
            g.integrated = vram > 0 && vram <= 2.0 * 1024 * 1024 * 1024; // APUs carve out a little
        }
        g.pcieMax = pcieText(sysfs::text(dev + QStringLiteral("/max_link_speed")), sysfs::text(dev + QStringLiteral("/max_link_width")));
        if (g.integrated)
            g.pcieMax.clear();
        if (g.vendor == QLatin1String("AMD")) {
            g.clockMax = dpmMax(dev + QStringLiteral("/pp_dpm_sclk"));
            g.memClockMax = dpmMax(dev + QStringLiteral("/pp_dpm_mclk"));
        }
        m_gpus.push_back(g);
    }

    std::stable_sort(m_gpus.begin(), m_gpus.end(), [](const Gpu &a, const Gpu &b) {
        if (a.integrated != b.integrated)
            return !a.integrated;
        return a.id < b.id;
    });
    m_processes.resize(m_gpus.size());
}

void Gpus::sample(double dt, bool detail)
{
    bool needFdinfo = false;
    for (Gpu &g : m_gpus) {
        if (m_background && sysfs::asleep(g.sysDevice)) {
            g.usage = 0;
            g.power = g.temperature = g.memUsed = -1;
            continue;
        }
        if (!g.integrated && !g.pcieMax.isEmpty())
            g.pcieCurrent = pcieText(sysfs::text(g.sysDevice + QStringLiteral("/current_link_speed")),
                                     sysfs::text(g.sysDevice + QStringLiteral("/current_link_width")));
        if (g.nvmlIndex >= 0)
            sampleNvidia(g);
        else if (g.driver == QLatin1String("amdgpu"))
            sampleAmd(g);
        else if (g.driver == QLatin1String("i915") || g.driver == QLatin1String("xe"))
            sampleIntel(g, dt);
        else
            sampleNouveau(g);
        if (g.vendor == QLatin1String("Intel") || (detail && g.nvmlIndex < 0))
            needFdinfo = true;
    }
    if (needFdinfo)
        scanDrmClients(detail);

    if (detail) {
        for (size_t i = 0; i < m_gpus.size(); ++i) {
            if (m_gpus[i].nvmlIndex < 0)
                continue;
            QVariantList list;
            for (const Nvml::Process &p : m_nvml->processes(m_gpus[i].nvmlIndex)) {
                const ProcName pn = procName(int(p.pid));
                list << QVariantMap{ { QStringLiteral("pid"), int(p.pid) }, { QStringLiteral("name"), pn.name },
                                     { QStringLiteral("icon"), pn.icon }, { QStringLiteral("memory"), p.memory },
                                     { QStringLiteral("usage"), -1.0 } };
            }
            std::sort(list.begin(), list.end(), [](const QVariant &a, const QVariant &b) {
                return a.toMap().value(QStringLiteral("memory")).toDouble() > b.toMap().value(QStringLiteral("memory")).toDouble();
            });
            m_processes[i] = list;
        }
    }
}

void Gpus::sampleNvidia(Gpu &g)
{
    const Nvml::Gpu n = m_nvml->sampleOne(g.nvmlIndex);
    g.usage = n.usage;
    g.memBusy = n.memUsage;
    g.memUsed = n.memUsed;
    g.memTotal = n.memTotal;
    g.temperature = n.temperature;
    g.power = n.power;
    g.powerLimit = n.powerLimit;
    g.clock = n.clock;
    g.clockMax = n.clockMax;
    g.memClock = n.memClock;
    g.memClockMax = n.memClockMax;
    g.fan = n.fan;
    g.encoder = n.encoder;
    g.decoder = n.decoder;
}

void Gpus::sampleAmd(Gpu &g)
{
    const QString d = g.sysDevice + QLatin1Char('/');
    g.usage = sysfs::number(d + QStringLiteral("gpu_busy_percent"));
    g.memBusy = sysfs::number(d + QStringLiteral("mem_busy_percent"));
    g.memUsed = sysfs::number(d + QStringLiteral("mem_info_vram_used"));
    g.memTotal = sysfs::number(d + QStringLiteral("mem_info_vram_total"));
    g.sharedUsed = sysfs::number(d + QStringLiteral("mem_info_gtt_used"));
    g.sharedTotal = sysfs::number(d + QStringLiteral("mem_info_gtt_total"));
    if (g.hwmon.isEmpty())
        return;
    const QString h = g.hwmon + QLatin1Char('/');
    for (int i = 1; i <= 4; ++i) {
        const double t = sysfs::number(h + QStringLiteral("temp%1_input").arg(i));
        if (t < 0)
            continue;
        const QString label = sysfs::text(h + QStringLiteral("temp%1_label").arg(i));
        if (label == QLatin1String("junction")) g.hotspot = t / 1000;
        else if (label == QLatin1String("mem")) g.memTemperature = t / 1000;
        else if (label == QLatin1String("edge") || g.temperature < 0) g.temperature = t / 1000;
    }
    double p = sysfs::number(h + QStringLiteral("power1_average"));
    if (p < 0)
        p = sysfs::number(h + QStringLiteral("power1_input"));
    g.power = p >= 0 ? p / 1e6 : -1;
    const double cap = sysfs::number(h + QStringLiteral("power1_cap"));
    g.powerLimit = cap > 0 ? cap / 1e6 : -1;
    g.fanRpm = sysfs::number(h + QStringLiteral("fan1_input"));
    const double pwm = sysfs::number(h + QStringLiteral("pwm1"));
    const double pwmMax = sysfs::number(h + QStringLiteral("pwm1_max"), 255);
    g.fan = pwm >= 0 && pwmMax > 0 ? 100 * pwm / pwmMax : -1;
    const double sclk = sysfs::number(h + QStringLiteral("freq1_input"));
    const double mclk = sysfs::number(h + QStringLiteral("freq2_input"));
    g.clock = sclk > 0 ? sclk / 1e6 : -1;
    g.memClock = mclk > 0 ? mclk / 1e6 : -1;
}

void Gpus::sampleIntel(Gpu &g, double dt)
{
    // Clocks: i915 keeps them on the card, xe under the GT
    const QString c = g.card + QLatin1Char('/');
    const QString xe = g.sysDevice + QStringLiteral("/tile0/gt0/freq0/");
    double cur = sysfs::number(c + QStringLiteral("gt_act_freq_mhz"));
    if (cur < 0) cur = sysfs::number(c + QStringLiteral("gt_cur_freq_mhz"));
    if (cur < 0) cur = sysfs::number(xe + QStringLiteral("act_freq"));
    if (cur < 0) cur = sysfs::number(xe + QStringLiteral("cur_freq"));
    g.clock = cur;
    if (g.clockMax < 0) {
        double mx = sysfs::number(c + QStringLiteral("gt_RP0_freq_mhz"));
        if (mx < 0) mx = sysfs::number(c + QStringLiteral("gt_max_freq_mhz"));
        if (mx < 0) mx = sysfs::number(xe + QStringLiteral("rp0_freq"));
        if (mx < 0) mx = sysfs::number(xe + QStringLiteral("max_freq"));
        g.clockMax = mx;
    }
    // Discrete Arc cards have a hwmon with temperature, fan and power or energy
    if (g.hwmon.isEmpty())
        return;
    const QString h = g.hwmon + QLatin1Char('/');
    const double t = sysfs::number(h + QStringLiteral("temp1_input"));
    g.temperature = t >= 0 ? t / 1000 : -1;
    g.fanRpm = sysfs::number(h + QStringLiteral("fan1_input"));
    const double p = sysfs::number(h + QStringLiteral("power1_input"));
    if (p >= 0) {
        g.power = p / 1e6;
    } else {
        const double e = sysfs::number(h + QStringLiteral("energy1_input"));
        if (e >= 0 && g.energyPrev >= 0 && dt > 0 && e >= g.energyPrev)
            g.power = (e - g.energyPrev) / dt / 1e6;
        g.energyPrev = e;
    }
    double lim = sysfs::number(h + QStringLiteral("power1_max"));
    if (lim <= 0) lim = sysfs::number(h + QStringLiteral("power1_crit"));
    g.powerLimit = lim > 0 ? lim / 1e6 : -1;
}

void Gpus::sampleNouveau(Gpu &g)
{
    if (g.hwmon.isEmpty())
        return;
    const QString h = g.hwmon + QLatin1Char('/');
    const double t = sysfs::number(h + QStringLiteral("temp1_input"));
    g.temperature = t >= 0 ? t / 1000 : -1;
    g.fanRpm = sysfs::number(h + QStringLiteral("fan1_input"));
    const double p = sysfs::number(h + QStringLiteral("power1_input"));
    g.power = p >= 0 ? p / 1e6 : -1;
}

QHash<QString, QHash<int, double>> Gpus::takeBusy()
{
    const double seconds = m_busyClock.isValid() ? m_busyClock.elapsed() / 1000.0 : 0;
    m_busyClock.start();
    // Only read along with the rest for Intel; an AMD card counts just as well over a longer time
    if (std::any_of(m_gpus.begin(), m_gpus.end(), [this](const Gpu &g) {
            return g.nvmlIndex < 0 && g.vendor != QLatin1String("Intel") && !(m_background && sysfs::asleep(g.sysDevice)); }))
        scanDrmClients(false);
    QHash<QString, QHash<int, double>> out;
    if (seconds > 0)
        for (auto gpu = m_busy.cbegin(); gpu != m_busy.cend(); ++gpu)
            for (auto it = gpu->cbegin(); it != gpu->cend(); ++it)
                if (it.value() > 0)
                    out[gpu.key()][it.key()] = std::min(100.0, it.value() / seconds);
    m_busy.clear();
    for (const Gpu &g : m_gpus)
        if (g.nvmlIndex >= 0 && !(m_background && sysfs::asleep(g.sysDevice)))
            out.insert(g.id, m_nvml->busy(g.nvmlIndex));
    return out;
}

void Gpus::scanDrmClients(bool detail)
{
    const double dt = m_drmClock.isValid() ? m_drmClock.elapsed() / 1000.0 : 0;
    m_drmClock.start();
    // Which open files are GPU devices, refreshed every few samples (readlink on every
    // file descriptor of every process is the expensive part).
    if (m_fdScanTick++ % 5 == 0) {
        m_drmFds.clear();
        // MITTARI_PROC: a fake /proc for testing, like MITTARI_SYSFS
        static const QByteArray procRoot = qEnvironmentVariableIsSet("MITTARI_PROC") ? qgetenv("MITTARI_PROC") : QByteArray("/proc");
        if (DIR *proc = opendir(procRoot.constData())) {
            while (dirent *e = readdir(proc)) {
                const int pid = atoi(e->d_name);
                if (pid <= 0)
                    continue;
                const QByteArray fdDir = procRoot + '/' + e->d_name + "/fd";
                DIR *fds = opendir(fdDir.constData());
                if (!fds)
                    continue; // not ours
                while (dirent *f = readdir(fds)) {
                    if (f->d_name[0] == '.')
                        continue;
                    char link[64];
                    const ssize_t n = readlink((fdDir + '/' + f->d_name).constData(), link, sizeof link - 1);
                    if (n > 9 && strncmp(link, "/dev/dri/", 9) == 0)
                        m_drmFds.push_back({ pid, atoi(f->d_name) });
                }
                closedir(fds);
            }
            closedir(proc);
        }
    }

    struct Busy { double ns = 0; double cycles = 0, totalCycles = 0; int capacity = 1; };
    QHash<QString, QHash<QString, Busy>> perGpu;                // pdev → engine → busy
    QHash<QString, double> gpuMem;                             // pdev → bytes
    QHash<QString, QHash<int, QPair<double, double>>> perProc; // pdev → pid → (busy ns or %, bytes)
    QSet<QString> seen;

    for (const DrmFd &fd : std::as_const(m_drmFds)) {
        static const QString procRoot = qEnvironmentVariableIsSet("MITTARI_PROC") ? qEnvironmentVariable("MITTARI_PROC") : QStringLiteral("/proc");
        const QByteArray info = sysfs::read(QStringLiteral("%1/%2/fdinfo/%3").arg(procRoot).arg(fd.pid).arg(fd.fd), 8192);
        QString pdev, client;
        QHash<QString, double> engines, cycles, totalCycles;
        QHash<QString, int> capacity;
        double residentMem = -1, totalMem = -1;
        for (const QByteArray &raw : info.split('\n')) {
            const int colon = raw.indexOf(':');
            if (colon < 0 || !raw.startsWith("drm-"))
                continue;
            const QString key = QString::fromLatin1(raw.left(colon));
            const QString val = QString::fromLatin1(raw.mid(colon + 1)).trimmed();
            if (key == QLatin1String("drm-pdev")) pdev = val;
            else if (key == QLatin1String("drm-client-id")) client = val;
            else if (key.startsWith(QLatin1String("drm-engine-capacity-"))) capacity.insert(key.mid(20), val.toInt());
            else if (key.startsWith(QLatin1String("drm-engine-"))) engines.insert(key.mid(11), val.section(QLatin1Char(' '), 0, 0).toDouble());
            else if (key.startsWith(QLatin1String("drm-total-cycles-"))) totalCycles.insert(key.mid(17), val.toDouble());
            else if (key.startsWith(QLatin1String("drm-cycles-"))) cycles.insert(key.mid(11), val.toDouble());
            else if (key.contains(QLatin1String("vram")) || key.contains(QLatin1String("local"))) {
                // GPU memory: amdgpu drm-memory-vram, i915 drm-*-local0, xe drm-*-vram0
                if (key.startsWith(QLatin1String("drm-resident-")) || key.startsWith(QLatin1String("drm-memory-")))
                    residentMem = std::max(0.0, residentMem) + memValue(val);
                else if (key.startsWith(QLatin1String("drm-total-")))
                    totalMem = std::max(0.0, totalMem) + memValue(val);
            }
        }
        if (pdev.isEmpty() || client.isEmpty())
            continue;
        const QString id = pdev + QLatin1Char('|') + client;
        if (seen.contains(id))
            continue; // the same client through another descriptor
        seen.insert(id);

        ClientPrev &prev = m_clientPrev[id];
        double procBusy = 0;
        for (auto it = engines.cbegin(); it != engines.cend(); ++it) {
            Busy &b = perGpu[pdev][it.key()];
            b.capacity = std::max(1, capacity.value(it.key(), 1));
            if (prev.engines.contains(it.key()) && dt > 0) {
                const double d = std::max(0.0, it.value() - prev.engines.value(it.key()));
                b.ns += d;
                if (isRender(it.key()))
                    procBusy += d / (dt * 1e9) * 100 / b.capacity;
            }
            prev.engines.insert(it.key(), it.value());
        }
        for (auto it = cycles.cbegin(); it != cycles.cend(); ++it) {
            Busy &b = perGpu[pdev][it.key()];
            const double tot = totalCycles.value(it.key());
            if (prev.cycles.contains(it.key())) {
                const double dc = std::max(0.0, it.value() - prev.cycles.value(it.key()));
                const double dtot = std::max(0.0, tot - prev.totalCycles.value(it.key()));
                b.cycles += dc;
                b.totalCycles = std::max(b.totalCycles, dtot);
                if (isRender(it.key()) && dtot > 0)
                    procBusy += 100 * dc / dtot;
            }
            prev.cycles.insert(it.key(), it.value());
            prev.totalCycles.insert(it.key(), tot);
        }
        const double mem = residentMem >= 0 ? residentMem : totalMem;
        if (mem >= 0)
            gpuMem[pdev] += mem;
        if (procBusy > 0)
            m_busy[pdev][fd.pid] += procBusy * dt;
        if (detail) {
            auto &pp = perProc[pdev][fd.pid];
            pp.first += procBusy;
            pp.second += std::max(0.0, mem);
        }
    }
    for (auto it = m_clientPrev.begin(); it != m_clientPrev.end();) {
        if (!seen.contains(it.key()))
            it = m_clientPrev.erase(it);
        else
            ++it;
    }

    for (size_t i = 0; i < m_gpus.size(); ++i) {
        Gpu &g = m_gpus[i];
        if (g.nvmlIndex >= 0)
            continue;
        const auto engines = perGpu.value(g.id);
        QVariantList list;
        double render = -1, top = -1;
        QHash<QString, double> merged; // friendly name → %
        for (auto it = engines.cbegin(); it != engines.cend(); ++it) {
            const Busy &b = it.value();
            double pct = 0;
            if (b.totalCycles > 0)
                pct = 100 * b.cycles / b.totalCycles;
            else if (dt > 0)
                pct = 100 * b.ns / (dt * 1e9) / b.capacity;
            pct = std::clamp(pct, 0.0, 100.0);
            const QString name = engineName(it.key());
            merged[name] = std::max(merged.value(name), pct);
            if (isRender(it.key()))
                render = std::max(render, pct);
            top = std::max(top, pct);
        }
        QStringList names = merged.keys();
        std::sort(names.begin(), names.end());
        if (names.removeOne(QStringLiteral("3D")))
            names.prepend(QStringLiteral("3D"));
        for (const QString &n : names)
            list << QVariantMap{ { QStringLiteral("name"), n }, { QStringLiteral("value"), merged.value(n) } };
        g.engines = list;
        if (g.vendor == QLatin1String("Intel")) {
            g.usage = engines.isEmpty() ? 0 : (render >= 0 ? render : top);
            if (!g.integrated && gpuMem.contains(g.id))
                g.memUsed = gpuMem.value(g.id);
        }
        if (detail) {
            QVariantList procs;
            const auto pp = perProc.value(g.id);
            for (auto it = pp.cbegin(); it != pp.cend(); ++it) {
                const ProcName pn = procName(it.key());
                procs << QVariantMap{ { QStringLiteral("pid"), it.key() }, { QStringLiteral("name"), pn.name },
                                      { QStringLiteral("icon"), pn.icon },
                                      { QStringLiteral("memory"), g.integrated ? -1.0 : it.value().second },
                                      { QStringLiteral("usage"), std::min(100.0, it.value().first) } };
            }
            std::sort(procs.begin(), procs.end(), [](const QVariant &a, const QVariant &b) {
                const QVariantMap x = a.toMap(), y = b.toMap();
                const double ux = x.value(QStringLiteral("usage")).toDouble(), uy = y.value(QStringLiteral("usage")).toDouble();
                if (ux != uy) return ux > uy;
                return x.value(QStringLiteral("memory")).toDouble() > y.value(QStringLiteral("memory")).toDouble();
            });
            m_processes[i] = procs;
        }
    }
}

QVariantList Gpus::processes(int i) const
{
    return i >= 0 && i < int(m_processes.size()) ? m_processes[i] : QVariantList();
}

QVariantMap Gpus::toMap(const Gpu &g)
{
    return {
        { QStringLiteral("id"), g.id }, { QStringLiteral("vendor"), g.vendor }, { QStringLiteral("name"), g.name },
        { QStringLiteral("driver"), g.driver }, { QStringLiteral("driverVersion"), g.driverVersion },
        { QStringLiteral("integrated"), g.integrated },
        { QStringLiteral("pcieCurrent"), g.pcieCurrent }, { QStringLiteral("pcieMax"), g.pcieMax },
        { QStringLiteral("usage"), g.usage }, { QStringLiteral("memBusy"), g.memBusy },
        { QStringLiteral("memUsed"), g.memUsed }, { QStringLiteral("memTotal"), g.memTotal },
        { QStringLiteral("sharedUsed"), g.sharedUsed }, { QStringLiteral("sharedTotal"), g.sharedTotal },
        { QStringLiteral("temperature"), g.temperature }, { QStringLiteral("hotspot"), g.hotspot },
        { QStringLiteral("memTemperature"), g.memTemperature },
        { QStringLiteral("power"), g.power }, { QStringLiteral("powerLimit"), g.powerLimit },
        { QStringLiteral("clock"), g.clock }, { QStringLiteral("clockMax"), g.clockMax },
        { QStringLiteral("memClock"), g.memClock }, { QStringLiteral("memClockMax"), g.memClockMax },
        { QStringLiteral("fan"), g.fan }, { QStringLiteral("fanRpm"), g.fanRpm },
        { QStringLiteral("encoder"), g.encoder }, { QStringLiteral("decoder"), g.decoder },
        { QStringLiteral("engines"), g.engines },
    };
}
