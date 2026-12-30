#pragma once

#include <QHash>
#include <QString>
#include <vector>

// NVIDIA GPUs through NVML, the library nvidia-smi uses. It's opened at run time,
// so Mittari starts fine on machines without the NVIDIA driver; `available()` is then false.
class Nvml
{
public:
    struct Gpu {
        QString name;
        double usage = 0;          // %
        double memUsage = 0;       // % of time the memory controller was busy
        double memUsed = 0;        // bytes
        double memTotal = 0;       // bytes
        double temperature = -1;   // °C
        double power = -1;         // W
        double powerLimit = -1;    // W
        double clock = -1;         // MHz, graphics clock
        double fan = -1;           // %
        double clockMax = -1;      // MHz
        double memClock = -1;      // MHz
        double memClockMax = -1;   // MHz
        double encoder = -1;       // %
        double decoder = -1;       // %
    };
    struct Process {
        unsigned pid = 0;
        double memory = -1; // bytes, -1 when the driver doesn't say
    };

    explicit Nvml(bool load = true); // false: as if there were no NVIDIA driver
    ~Nvml();
    Nvml(const Nvml &) = delete;
    Nvml &operator=(const Nvml &) = delete;

    bool available() const { return m_ok && m_count > 0; }
    int count() const { return int(m_count); }
    // Reads every GPU. Values the card doesn't report stay at -1.
    std::vector<Gpu> sample();
    // PCI address of GPU i as "0000:01:00.0", to match it with /sys/class/drm.
    QString pciAddress(int i) const { return i >= 0 && i < int(m_pci.size()) ? m_pci[i] : QString(); }
    QString name(int i) const { return i >= 0 && i < int(m_names.size()) ? m_names[i] : QString(); }
    QString driverVersion() const { return m_driverVersion; }
    // Programs using GPU i (graphics and compute)
    std::vector<Process> processes(int i);
    // Which processes kept GPU i busy since the last call: pid → average %. Empty for cards
    // whose driver doesn't say (older than Maxwell).
    QHash<int, double> busy(int i);
    // Sample just one GPU
    Gpu sampleOne(int i);

private:
    struct Api;
    void *m_lib = nullptr;
    Api *m_api = nullptr;
    bool m_ok = false;
    unsigned m_count = 0;
    std::vector<void *> m_devices;
    QHash<int, unsigned long long> m_busySeen; // GPU → newest sample already counted, µs
    std::vector<QString> m_names;
    std::vector<QString> m_pci;
    QString m_driverVersion;
};
