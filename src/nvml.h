#pragma once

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
    };

    Nvml();
    ~Nvml();
    Nvml(const Nvml &) = delete;
    Nvml &operator=(const Nvml &) = delete;

    bool available() const { return m_ok && m_count > 0; }
    int count() const { return int(m_count); }
    // Reads every GPU. Values the card doesn't report stay at -1.
    std::vector<Gpu> sample();

private:
    struct Api;
    void *m_lib = nullptr;
    Api *m_api = nullptr;
    bool m_ok = false;
    unsigned m_count = 0;
    std::vector<void *> m_devices;
    std::vector<QString> m_names;
};
