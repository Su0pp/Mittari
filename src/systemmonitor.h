#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>
#include <memory>
#include <vector>

#include "gpus.h"
#include "alerts.h"
#include "history.h"
#include "netapps.h"
#include "power.h"
#include "smart.h"
#include "throttle.h"
#include "sensors.h"
#include "series.h"

// Everything on the overview, read from /proc, /sys and NVML once per interval.
// Values that change every sample share one notify signal, `sampled`.
class SystemMonitor : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // Sampling
    Q_PROPERTY(int interval READ interval WRITE setInterval NOTIFY intervalChanged)
    Q_PROPERTY(bool paused READ paused WRITE setPaused NOTIFY pausedChanged)
    Q_PROPERTY(int historyLength READ historyLength CONSTANT)
    // How far back the detail pages' graphs reach, in seconds (remembered)
    Q_PROPERTY(History *history READ history CONSTANT)
    Q_PROPERTY(Alerts *alerts READ alerts CONSTANT)
    Q_PROPERTY(int range READ range WRITE setRange NOTIFY rangeChanged)
    // That range in samples at the current interval, capped by the history kept
    Q_PROPERTY(int rangeSamples READ rangeSamples NOTIFY rangeChanged)

    // System
    Q_PROPERTY(QString hostName READ hostName CONSTANT)
    Q_PROPERTY(QString osName READ osName CONSTANT)
    Q_PROPERTY(QString kernel READ kernel CONSTANT)
    Q_PROPERTY(double uptime READ uptime NOTIFY sampled)

    // CPU
    Q_PROPERTY(QString cpuName READ cpuName CONSTANT)
    Q_PROPERTY(int threadCount READ threadCount CONSTANT)          // logical CPUs
    Q_PROPERTY(QVariantList coreKinds READ coreKinds CONSTANT)     // "P", "E" or "" per logical CPU
    Q_PROPERTY(double cpuUsage READ cpuUsage NOTIFY sampled)
    Q_PROPERTY(QVariantList coreUsages READ coreUsages NOTIFY sampled)
    Q_PROPERTY(double cpuFrequency READ cpuFrequency NOTIFY sampled)   // MHz, average
    Q_PROPERTY(double cpuMaxFrequency READ cpuMaxFrequency CONSTANT)
    Q_PROPERTY(double cpuTemperature READ cpuTemperature NOTIFY sampled) // °C, -1 if unknown
    Q_PROPERTY(QString loadAverage READ loadAverage NOTIFY sampled)
    Q_PROPERTY(int processCount READ processCount NOTIFY sampled)
    Q_PROPERTY(int taskCount READ taskCount NOTIFY sampled)              // all threads
    Q_PROPERTY(Series *cpuHistory READ cpuHistory CONSTANT)
    // Static facts: vendor, cores, sockets, caches, frequencies, driver, virtualization…
    Q_PROPERTY(QVariantMap cpuInfo READ cpuInfo CONSTANT)
    // Where the time went, in % of all CPU: user, nice, system, iowait, irq, steal
    Q_PROPERTY(QVariantMap cpuTimes READ cpuTimes NOTIFY sampled)
    Q_PROPERTY(QVariantList coreFrequencies READ coreFrequencies NOTIFY sampled) // MHz per thread
    Q_PROPERTY(QVariantList cpuTemperatures READ cpuTemperatures NOTIFY sampled) // [{label, value}]
    Q_PROPERTY(QString cpuGovernor READ cpuGovernor NOTIFY sampled)
    Q_PROPERTY(QString cpuEnergyPreference READ cpuEnergyPreference NOTIFY sampled)
    // Slowdowns because of heat: {supported, lastMinute, sinceStart, sinceBoot, seconds, last}
    Q_PROPERTY(QVariantMap throttling READ throttling NOTIFY sampled)
    Q_PROPERTY(double contextSwitches READ contextSwitches NOTIFY sampled) // per second
    Q_PROPERTY(double interrupts READ interrupts NOTIFY sampled)           // per second
    Q_PROPERTY(double forks READ forks NOTIFY sampled)                     // new processes per second

    // Memory (bytes)
    Q_PROPERTY(double memTotal READ memTotal NOTIFY sampled)
    Q_PROPERTY(double memUsed READ memUsed NOTIFY sampled)
    Q_PROPERTY(double memCache READ memCache NOTIFY sampled)     // reclaimable: available − free
    Q_PROPERTY(double memFree READ memFree NOTIFY sampled)
    Q_PROPERTY(double swapTotal READ swapTotal NOTIFY sampled)
    Q_PROPERTY(double swapUsed READ swapUsed NOTIFY sampled)
    Q_PROPERTY(Series *memHistory READ memHistory CONSTANT)
    Q_PROPERTY(Series *swapHistory READ swapHistory CONSTANT)
    // /proc/meminfo in bytes, camelCase keys (shmem, buffers, cached, slabReclaimable…)
    Q_PROPERTY(QVariantMap memInfo READ memInfo NOTIFY sampled)
    // [{name, type, size, used, priority, zram: {algorithm, original, compressed, memory}}]
    Q_PROPERTY(QVariantList swaps READ swaps NOTIFY sampled)
    Q_PROPERTY(QStringList swapNames READ swapNames NOTIFY namesChanged)

    // GPU: the chosen one (gpuIndex), discrete cards first
    Q_PROPERTY(bool gpuAvailable READ gpuAvailable CONSTANT)
    Q_PROPERTY(int gpuIndex READ gpuIndex WRITE setGpuIndex NOTIFY gpuIndexChanged)
    Q_PROPERTY(QStringList gpuNames READ gpuNames CONSTANT)
    // Every GPU with all its readings (see Gpus::toMap)
    Q_PROPERTY(QVariantList gpus READ gpus NOTIFY sampled)
    // Programs using the chosen GPU, while `gpuDetail` is on: [{pid, name, icon, memory, usage}]
    Q_PROPERTY(QVariantList gpuProcesses READ gpuProcesses NOTIFY sampled)
    Q_PROPERTY(bool gpuDetail READ gpuDetail WRITE setGpuDetail NOTIFY gpuDetailChanged)
    Q_PROPERTY(QString gpuName READ gpuName NOTIFY gpuIndexChanged)
    Q_PROPERTY(double gpuUsage READ gpuUsage NOTIFY sampled)
    Q_PROPERTY(double gpuMemUsed READ gpuMemUsed NOTIFY sampled)
    Q_PROPERTY(double gpuMemTotal READ gpuMemTotal NOTIFY sampled)
    Q_PROPERTY(double gpuTemperature READ gpuTemperature NOTIFY sampled)
    Q_PROPERTY(double gpuPower READ gpuPower NOTIFY sampled)
    Q_PROPERTY(double gpuPowerLimit READ gpuPowerLimit NOTIFY sampled)
    Q_PROPERTY(double gpuClock READ gpuClock NOTIFY sampled)
    Q_PROPERTY(double gpuFan READ gpuFan NOTIFY sampled)
    Q_PROPERTY(Series *gpuHistory READ gpuHistory CONSTANT)

    // Power: the computer's batteries, wireless devices' batteries, charger, CPU package
    // power (RAPL, -1 when not readable) and the power profile (power-profiles-daemon)
    Q_PROPERTY(QVariantList batteries READ batteries NOTIFY sampled)
    Q_PROPERTY(QVariantList deviceBatteries READ deviceBatteries NOTIFY sampled)
    Q_PROPERTY(QStringList batteryNames READ batteryNames NOTIFY namesChanged)
    Q_PROPERTY(bool acOnline READ acOnline NOTIFY sampled)
    Q_PROPERTY(bool hasAc READ hasAc NOTIFY sampled)
    Q_PROPERTY(double cpuPower READ cpuPower NOTIFY sampled)
    Q_PROPERTY(QString powerProfile READ powerProfile NOTIFY sampled)
    Q_PROPERTY(QStringList powerProfiles READ powerProfiles NOTIFY sampled)
    // Whether the Power page has anything to show
    Q_PROPERTY(bool hasPowerInfo READ hasPowerInfo NOTIFY namesChanged)

    // Sensors: [{id, title, detail, readings: [{key, kind, label, value, crit}]}]
    Q_PROPERTY(QVariantList sensors READ sensors NOTIFY sampled)
    Q_PROPERTY(QStringList sensorNames READ sensorNames NOTIFY namesChanged)

    // Disks (bytes/s)
    Q_PROPERTY(double diskRead READ diskRead NOTIFY sampled)
    Q_PROPERTY(double diskWrite READ diskWrite NOTIFY sampled)
    Q_PROPERTY(QVariantList volumes READ volumes NOTIFY volumesChanged) // {mount, device, used, total}
    Q_PROPERTY(Series *diskReadHistory READ diskReadHistory CONSTANT)
    Q_PROPERTY(Series *diskWriteHistory READ diskWriteHistory CONSTANT)
    // One entry per drive: name, model, kind, size, removable, read, write, busy, iops,
    // readTotal, writeTotal, temperature, volumes
    Q_PROPERTY(QVariantList disks READ disks NOTIFY sampled)
    // Just the names, changing only when a drive comes or goes (for stable QML repeaters)
    Q_PROPERTY(QStringList diskNames READ diskNames NOTIFY namesChanged)
    // Drive health from udisks2 by drive name (see Smart), and why it's missing if it is
    Q_PROPERTY(QVariantMap diskHealth READ diskHealth NOTIFY healthChanged)
    Q_PROPERTY(QString healthNote READ healthNote NOTIFY healthChanged)

    // Network (bytes/s; totals since boot)
    Q_PROPERTY(double netDown READ netDown NOTIFY sampled)
    Q_PROPERTY(double netUp READ netUp NOTIFY sampled)
    Q_PROPERTY(double netTotalDown READ netTotalDown NOTIFY sampled)
    Q_PROPERTY(double netTotalUp READ netTotalUp NOTIFY sampled)
    Q_PROPERTY(QString netInterface READ netInterface NOTIFY sampled)
    Q_PROPERTY(Series *netDownHistory READ netDownHistory CONSTANT)
    Q_PROPERTY(Series *netUpHistory READ netUpHistory CONSTANT)
    // One entry per interface: name, kind, up, physical, isDefault, mac, speed, ipv4, ipv6,
    // down, upRate, rxTotal, txTotal, rxPackets, txPackets, errors, drops, signal
    Q_PROPERTY(QVariantList interfaces READ interfaces NOTIFY sampled)
    Q_PROPERTY(QStringList interfaceNames READ interfaceNames NOTIFY namesChanged)
    // Interfaces that aren't hardware (VPNs, bridges, containers)
    Q_PROPERTY(QStringList virtualInterfaces READ virtualInterfaces NOTIFY namesChanged)
    // Programs using the network (see NetApps), worked out only while `netDetail` is on
    Q_PROPERTY(bool netDetail READ netDetail WRITE setNetDetail NOTIFY netDetailChanged)
    Q_PROPERTY(QVariantList netApps READ netApps NOTIFY sampled)
    Q_PROPERTY(QString netAppsError READ netAppsError NOTIFY sampled)

public:
    // background: only what the history needs, now and then, without a window (--record)
    explicit SystemMonitor(QObject *parent = nullptr, bool background = false);

    int interval() const { return m_timer.interval(); }
    void setInterval(int ms);
    bool paused() const { return m_paused; }
    void setPaused(bool p);
    int historyLength() const { return kHistory; }
    int range() const { return m_range; }
    void setRange(int seconds);
    // What graphs take as their span: samples, or for longer than 2 h minus the minutes of
    // long-term history
    int rangeSamples() const { return m_range > 7200 ? -m_range / 60 : std::min(kHistory, std::max(2, m_range * 1000 / std::max(1, m_timer.interval()))); }

    QString hostName() const { return m_hostName; }
    QString osName() const { return m_osName; }
    QString kernel() const { return m_kernel; }
    double uptime() const { return m_uptime; }

    QString cpuName() const { return m_cpuName; }
    int threadCount() const { return m_threads; }
    QVariantList coreKinds() const { return m_coreKinds; }
    double cpuUsage() const { return m_cpuUsage; }
    QVariantList coreUsages() const { return m_coreUsages; }
    double cpuFrequency() const { return m_cpuFreq; }
    double cpuMaxFrequency() const { return m_cpuMaxFreq; }
    double cpuTemperature() const { return m_cpuTemp; }
    QString loadAverage() const { return m_loadAvg; }
    int processCount() const { return m_processes; }
    int taskCount() const { return m_tasks; }
    Series *cpuHistory() const { return m_cpuHistory; }
    QVariantMap cpuInfo() const { return m_cpuInfo; }
    QVariantMap cpuTimes() const { return m_cpuTimes; }
    QVariantList coreFrequencies() const { return m_coreFreqs; }
    QVariantList cpuTemperatures() const { return m_cpuTemps; }
    QString cpuGovernor() const { return m_governor; }
    QString cpuEnergyPreference() const { return m_epp; }
    QVariantMap throttling() const { return m_throttling; }
    double contextSwitches() const { return m_ctxtRate; }
    double interrupts() const { return m_intrRate; }
    double forks() const { return m_forkRate; }

    double memTotal() const { return m_memTotal; }
    double memUsed() const { return m_memUsed; }
    double memCache() const { return m_memCache; }
    double memFree() const { return m_memFree; }
    double swapTotal() const { return m_swapTotal; }
    double swapUsed() const { return m_swapUsed; }
    Series *memHistory() const { return m_memHistory; }
    Series *swapHistory() const { return m_swapHistory; }
    QVariantMap memInfo() const { return m_memInfo; }
    QVariantList swaps() const { return m_swaps; }

    bool gpuAvailable() const { return !m_gpus->list().empty(); }
    int gpuIndex() const { return m_gpuIndex; }
    void setGpuIndex(int i);
    QStringList gpuNames() const;
    QVariantList gpus() const { return m_gpuList; }
    QVariantList gpuProcesses() const { return m_gpus->processes(m_gpuIndex); }
    bool gpuDetail() const { return m_gpuDetail; }
    void setGpuDetail(bool d);
    QString gpuName() const { return gpu() ? gpu()->name : QString(); }
    double gpuUsage() const { return gpu() ? std::max(0.0, gpu()->usage) : 0; }
    double gpuMemUsed() const { return gpu() ? gpu()->memUsed : -1; }
    double gpuMemTotal() const { return gpu() ? gpu()->memTotal : -1; }
    double gpuTemperature() const { return gpu() ? gpu()->temperature : -1; }
    double gpuPower() const { return gpu() ? gpu()->power : -1; }
    double gpuPowerLimit() const { return gpu() ? gpu()->powerLimit : -1; }
    double gpuClock() const { return gpu() ? gpu()->clock : -1; }
    double gpuFan() const { return gpu() ? gpu()->fan : -1; }
    Series *gpuHistory() const { return m_gpuHistory; }

    double diskRead() const { return m_diskRead; }
    double diskWrite() const { return m_diskWrite; }
    QVariantList volumes() const { return m_volumes; }
    Series *diskReadHistory() const { return m_diskReadHistory; }
    Series *diskWriteHistory() const { return m_diskWriteHistory; }
    QVariantList disks() const { return m_diskList; }
    QStringList diskNames() const { return m_diskNames; }
    QVariantMap diskHealth() const;
    QString healthNote() const { return m_smart->unavailableReason(); }
    QStringList interfaceNames() const { return m_ifaceNames; }
    QStringList swapNames() const { return m_swapNames; }
    QStringList virtualInterfaces() const { return m_virtualNames; }
    bool netDetail() const { return m_netDetail; }
    void setNetDetail(bool d);
    QVariantList netApps() const { return m_netAppList; }
    QString netAppsError() const { return m_netApps.error(); }

    double netDown() const { return m_netDown; }
    double netUp() const { return m_netUp; }
    double netTotalDown() const { return m_netTotalDown; }
    double netTotalUp() const { return m_netTotalUp; }
    QString netInterface() const { return m_netIface; }
    Series *netDownHistory() const { return m_netDownHistory; }
    Series *netUpHistory() const { return m_netUpHistory; }
    QVariantList interfaces() const { return m_ifaceList; }
    QVariantList sensors() const { return m_sensorList; }
    QVariantList batteries() const { return m_batteryList; }
    QVariantList deviceBatteries() const { return m_deviceBatteryList; }
    QStringList batteryNames() const { return m_batteryNames; }
    bool acOnline() const { return m_power->acOnline(); }
    bool hasAc() const { return m_power->hasAc(); }
    double cpuPower() const { return m_power->cpuPower(); }
    QString powerProfile() const { return m_power->profile(); }
    QStringList powerProfiles() const { return m_power->profiles(); }
    bool hasPowerInfo() const { return !m_batteryNames.isEmpty() || m_power->hasProfiles() || m_power->cpuPower() >= 0; }
    // Returns "" or an error to show.
    Q_INVOKABLE QString setPowerProfile(const QString &name);
    QStringList sensorNames() const { return m_sensorNames; }

    // Per-device history: "core:3", "disk:nvme0n1:read" / ":write" / ":busy",
    // "net:wlan0:down" / ":up". Null until the device has been seen.
    History *history() const { return m_history; }
    Alerts *alerts() const { return m_alerts; }
    Q_INVOKABLE Series *series(const QString &key) const { return m_series.value(key); }

    // "1.4 GB", "512 KB" (binary units, as most Linux tools show)
    // Hands memory that was freed back to the system, which glibc otherwise holds on to
    Q_INVOKABLE void releaseMemory();
    Q_INVOKABLE QString formatBytes(double bytes, int precision = 1) const;
    Q_INVOKABLE QString formatRate(double bytesPerSecond) const;
    // "3 d 4 h", "2 h 15 min", "12 min"
    Q_INVOKABLE QString formatDuration(double seconds) const;

signals:
    void sampled();
    void intervalChanged();
    void rangeChanged();
    void namesChanged();
    void healthChanged();
    void netDetailChanged();
    void gpuIndexChanged();
    void gpuDetailChanged();
    void pausedChanged();
    void volumesChanged();

private:
    static constexpr int kHistory = 7200; // 1 h at 0.5 s, 2 h at 1 s

    void recallRecent(bool respace = false);
    void sample();
    void readCpu();
    void readFrequency();
    void readMemory();
    void readGpu();
    void checkAlerts();
    void readDisks(double dt);
    void readNetwork(double dt);
    void readVolumes();
    void readMisc();
    void findCpuSensor();
    void findCoreKinds();
    void readCpuInfo();
    void readSwaps();
    void refreshDiskInfo();
    void refreshInterfaceInfo();
    Series *seriesFor(const QString &key);

    QTimer m_timer;
    QElapsedTimer m_clock;
    qint64 m_lastSampleMs = -1;
    qint64 m_prevSampleMs = -1;
    bool m_paused = false;
    int m_range = 120;
    int m_tick = 0;

    QString m_hostName, m_osName, m_kernel;
    double m_uptime = 0;

    // CPU
    QString m_cpuName;
    int m_threads = 0;
    QVariantList m_coreKinds;
    struct Ticks { quint64 busy = 0, total = 0; };
    std::vector<Ticks> m_prevTicks; // [0] = all CPUs, then one per CPU
    double m_cpuUsage = 0;
    QVariantList m_coreUsages;
    double m_cpuFreq = 0, m_cpuMaxFreq = 0, m_cpuTemp = -1;
    QString m_cpuTempPath;
    QVariantMap m_cpuInfo, m_cpuTimes;
    QVariantList m_coreFreqs, m_cpuTemps;
    QList<QPair<QString, QString>> m_cpuTempInputs; // label, path
    QString m_governor, m_epp;
    quint64 m_prevCtxt = 0, m_prevIntr = 0, m_prevForks = 0;
    double m_ctxtRate = 0, m_intrRate = 0, m_forkRate = 0;
    std::vector<quint64> m_prevTimes; // user nice system idle iowait irq softirq steal
    QString m_loadAvg;
    int m_processes = 0, m_tasks = 0;

    // Memory
    double m_memTotal = 0, m_memUsed = 0, m_memCache = 0, m_memFree = 0;
    double m_swapTotal = 0, m_swapUsed = 0;
    QVariantMap m_memInfo;
    QVariantList m_swaps;

    // GPU
    std::unique_ptr<Gpus> m_gpus;
    int m_gpuIndex = 0;
    bool m_gpuDetail = false;
    QVariantList m_gpuList;
    const Gpus::Gpu *gpu() const
    {
        const auto &l = m_gpus->list();
        return m_gpuIndex >= 0 && m_gpuIndex < int(l.size()) ? &l[m_gpuIndex] : nullptr;
    }

    Throttle m_throttle;
    QVariantMap m_throttling;
    Smart *m_smart;
    NetApps m_netApps;
    bool m_netDetail = false;
    QVariantList m_netAppList;

    // Power
    std::unique_ptr<Power> m_power;
    QVariantList m_batteryList, m_deviceBatteryList;
    QStringList m_batteryNames;
    bool m_hadPowerInfo = false;
    void readPower(double dt);

    // Sensors
    std::unique_ptr<Sensors> m_sensors;
    QVariantList m_sensorList;
    QStringList m_sensorNames;
    void readSensors();

    // Disks
    QStringList m_disks; // whole block devices, e.g. nvme0n1, sda
    quint64 m_prevRead = 0, m_prevWrite = 0;
    bool m_haveDisk = false;
    double m_diskRead = 0, m_diskWrite = 0;
    QVariantList m_volumes;
    struct DiskState {
        QString model, kind, tempPath;
        double size = 0;
        bool removable = false;
        quint64 rd = 0, wr = 0, ios = 0, busyMs = 0;
        bool have = false;
        double rdRate = 0, wrRate = 0, iops = 0, busy = 0;
    };
    QHash<QString, DiskState> m_diskState;
    QVariantList m_diskList;

    // Network
    quint64 m_prevRx = 0, m_prevTx = 0;
    bool m_haveNet = false;
    double m_netDown = 0, m_netUp = 0, m_netTotalDown = 0, m_netTotalUp = 0;
    QString m_netIface;
    struct IfaceState {
        QString kind, mac;
        QStringList ipv4, ipv6;
        bool physical = false;
        quint64 rx = 0, tx = 0, rxp = 0, txp = 0;
        bool have = false;
        double down = 0, up = 0, rxpRate = 0, txpRate = 0;
    };
    QHash<QString, IfaceState> m_ifaceState;
    QVariantList m_ifaceList;
    QHash<QString, Series *> m_series;
    History *m_history;
    Alerts *m_alerts;
    int m_alertTick = 0;
    bool m_background;
    QStringList m_diskNames, m_ifaceNames, m_swapNames, m_virtualNames;
    void updateNames();

    Series *m_cpuHistory, *m_memHistory, *m_swapHistory, *m_gpuHistory;
    Series *m_diskReadHistory, *m_diskWriteHistory, *m_netDownHistory, *m_netUpHistory;
};
