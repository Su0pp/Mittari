#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>
#include <memory>
#include <vector>

#include "nvml.h"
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

    // Memory (bytes)
    Q_PROPERTY(double memTotal READ memTotal NOTIFY sampled)
    Q_PROPERTY(double memUsed READ memUsed NOTIFY sampled)
    Q_PROPERTY(double memCache READ memCache NOTIFY sampled)     // reclaimable: available − free
    Q_PROPERTY(double memFree READ memFree NOTIFY sampled)
    Q_PROPERTY(double swapTotal READ swapTotal NOTIFY sampled)
    Q_PROPERTY(double swapUsed READ swapUsed NOTIFY sampled)
    Q_PROPERTY(Series *memHistory READ memHistory CONSTANT)

    // GPU (the first NVIDIA card)
    Q_PROPERTY(bool gpuAvailable READ gpuAvailable CONSTANT)
    Q_PROPERTY(QString gpuName READ gpuName CONSTANT)
    Q_PROPERTY(double gpuUsage READ gpuUsage NOTIFY sampled)
    Q_PROPERTY(double gpuMemUsed READ gpuMemUsed NOTIFY sampled)
    Q_PROPERTY(double gpuMemTotal READ gpuMemTotal NOTIFY sampled)
    Q_PROPERTY(double gpuTemperature READ gpuTemperature NOTIFY sampled)
    Q_PROPERTY(double gpuPower READ gpuPower NOTIFY sampled)
    Q_PROPERTY(double gpuPowerLimit READ gpuPowerLimit NOTIFY sampled)
    Q_PROPERTY(double gpuClock READ gpuClock NOTIFY sampled)
    Q_PROPERTY(double gpuFan READ gpuFan NOTIFY sampled)
    Q_PROPERTY(Series *gpuHistory READ gpuHistory CONSTANT)

    // Disks (bytes/s)
    Q_PROPERTY(double diskRead READ diskRead NOTIFY sampled)
    Q_PROPERTY(double diskWrite READ diskWrite NOTIFY sampled)
    Q_PROPERTY(QVariantList volumes READ volumes NOTIFY volumesChanged) // {mount, device, used, total}
    Q_PROPERTY(Series *diskReadHistory READ diskReadHistory CONSTANT)
    Q_PROPERTY(Series *diskWriteHistory READ diskWriteHistory CONSTANT)

    // Network (bytes/s; totals since boot)
    Q_PROPERTY(double netDown READ netDown NOTIFY sampled)
    Q_PROPERTY(double netUp READ netUp NOTIFY sampled)
    Q_PROPERTY(double netTotalDown READ netTotalDown NOTIFY sampled)
    Q_PROPERTY(double netTotalUp READ netTotalUp NOTIFY sampled)
    Q_PROPERTY(QString netInterface READ netInterface NOTIFY sampled)
    Q_PROPERTY(Series *netDownHistory READ netDownHistory CONSTANT)
    Q_PROPERTY(Series *netUpHistory READ netUpHistory CONSTANT)

public:
    explicit SystemMonitor(QObject *parent = nullptr);

    int interval() const { return m_timer.interval(); }
    void setInterval(int ms);
    bool paused() const { return m_paused; }
    void setPaused(bool p);
    int historyLength() const { return kHistory; }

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

    double memTotal() const { return m_memTotal; }
    double memUsed() const { return m_memUsed; }
    double memCache() const { return m_memCache; }
    double memFree() const { return m_memFree; }
    double swapTotal() const { return m_swapTotal; }
    double swapUsed() const { return m_swapUsed; }
    Series *memHistory() const { return m_memHistory; }

    bool gpuAvailable() const { return m_nvml->available(); }
    QString gpuName() const { return m_gpuName; }
    double gpuUsage() const { return m_gpu.usage; }
    double gpuMemUsed() const { return m_gpu.memUsed; }
    double gpuMemTotal() const { return m_gpu.memTotal; }
    double gpuTemperature() const { return m_gpu.temperature; }
    double gpuPower() const { return m_gpu.power; }
    double gpuPowerLimit() const { return m_gpu.powerLimit; }
    double gpuClock() const { return m_gpu.clock; }
    double gpuFan() const { return m_gpu.fan; }
    Series *gpuHistory() const { return m_gpuHistory; }

    double diskRead() const { return m_diskRead; }
    double diskWrite() const { return m_diskWrite; }
    QVariantList volumes() const { return m_volumes; }
    Series *diskReadHistory() const { return m_diskReadHistory; }
    Series *diskWriteHistory() const { return m_diskWriteHistory; }

    double netDown() const { return m_netDown; }
    double netUp() const { return m_netUp; }
    double netTotalDown() const { return m_netTotalDown; }
    double netTotalUp() const { return m_netTotalUp; }
    QString netInterface() const { return m_netIface; }
    Series *netDownHistory() const { return m_netDownHistory; }
    Series *netUpHistory() const { return m_netUpHistory; }

    // "1.4 GB", "512 KB" (binary units, as most Linux tools show)
    Q_INVOKABLE QString formatBytes(double bytes, int precision = 1) const;
    Q_INVOKABLE QString formatRate(double bytesPerSecond) const;
    // "3 d 4 h", "2 h 15 min", "12 min"
    Q_INVOKABLE QString formatDuration(double seconds) const;

signals:
    void sampled();
    void intervalChanged();
    void pausedChanged();
    void volumesChanged();

private:
    static constexpr int kHistory = 120;

    void sample();
    void readCpu();
    void readFrequency();
    void readMemory();
    void readGpu();
    void readDisks(double dt);
    void readNetwork(double dt);
    void readVolumes();
    void readMisc();
    void findCpuSensor();
    void findCoreKinds();

    QTimer m_timer;
    QElapsedTimer m_clock;
    qint64 m_lastSampleMs = -1;
    bool m_paused = false;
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
    QString m_loadAvg;
    int m_processes = 0, m_tasks = 0;

    // Memory
    double m_memTotal = 0, m_memUsed = 0, m_memCache = 0, m_memFree = 0;
    double m_swapTotal = 0, m_swapUsed = 0;

    // GPU
    std::unique_ptr<Nvml> m_nvml;
    QString m_gpuName;
    Nvml::Gpu m_gpu;

    // Disks
    QStringList m_disks; // whole block devices, e.g. nvme0n1, sda
    quint64 m_prevRead = 0, m_prevWrite = 0;
    bool m_haveDisk = false;
    double m_diskRead = 0, m_diskWrite = 0;
    QVariantList m_volumes;

    // Network
    quint64 m_prevRx = 0, m_prevTx = 0;
    bool m_haveNet = false;
    double m_netDown = 0, m_netUp = 0, m_netTotalDown = 0, m_netTotalUp = 0;
    QString m_netIface;

    Series *m_cpuHistory, *m_memHistory, *m_gpuHistory;
    Series *m_diskReadHistory, *m_diskWriteHistory, *m_netDownHistory, *m_netUpHistory;
};
