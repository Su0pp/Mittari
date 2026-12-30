#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QString>
#include <QVariantList>
#include <memory>
#include <vector>

#include "nvml.h"

// Every GPU in the machine, whoever made it:
//  - NVIDIA through NVML (the proprietary driver),
//  - AMD through the amdgpu driver's files in /sys,
//  - Intel through i915/xe's files in /sys, with usage worked out from the DRM
//    usage counters programs expose in /proc/<pid>/fdinfo.
// Discrete cards come first.
class Gpus
{
public:
    struct Gpu {
        QString id;            // PCI address, "0000:01:00.0"
        QString vendor;        // NVIDIA, AMD, Intel, or the PCI vendor id
        QString name;
        QString driver;        // nvidia, amdgpu, i915, xe, nouveau…
        QString driverVersion;
        bool integrated = false;
        QString pcieCurrent, pcieMax; // "PCIe 4.0 ×16"

        double usage = -1;       // %
        double memBusy = -1;     // % of time the memory controller was busy
        double memUsed = -1;     // bytes of its own memory (VRAM)
        double memTotal = -1;
        double sharedUsed = -1;  // bytes of system memory it's using (GTT)
        double sharedTotal = -1;
        double temperature = -1, hotspot = -1, memTemperature = -1; // °C
        double power = -1, powerLimit = -1;                         // W
        double clock = -1, clockMax = -1, memClock = -1, memClockMax = -1; // MHz
        double fan = -1;     // %
        double fanRpm = -1;
        double encoder = -1, decoder = -1; // %
        QVariantList engines; // [{name, value}] busy % per engine, from fdinfo

        // where to read it
        QString sysDevice; // /sys/…/device
        QString hwmon;     // its hwmon directory
        QString card;      // /sys/class/drm/cardN
        int nvmlIndex = -1;
        double energyPrev = -1; // µJ, for cards that only report energy
    };

    // background: don't keep cards awake that sleep when unused
    explicit Gpus(bool background = false);
    ~Gpus();

    const std::vector<Gpu> &list() const { return m_gpus; }
    // Reads every GPU. With `detail`, also which programs use them.
    void sample(double dt, bool detail);
    // Which processes kept each GPU busy since the last call: id → pid → average %.
    // Programs of other users don't tell on AMD and Intel.
    QHash<QString, QHash<int, double>> takeBusy();
    // Programs using GPU i: [{pid, name, icon, memory, usage}]; filled when sampled with detail.
    QVariantList processes(int i) const;

    static QVariantMap toMap(const Gpu &g);

private:
    void enumerate();
    void sampleAmd(Gpu &g);
    void sampleIntel(Gpu &g, double dt);
    void sampleNvidia(Gpu &g);
    void sampleNouveau(Gpu &g);
    void scanDrmClients(bool detail);

    std::vector<Gpu> m_gpus;
    std::unique_ptr<Nvml> m_nvml;
    bool m_background;

    // DRM clients from fdinfo
    struct DrmFd { int pid; int fd; };
    std::vector<DrmFd> m_drmFds;
    int m_fdScanTick = 0;
    struct ClientPrev { QHash<QString, double> engines; QHash<QString, double> cycles, totalCycles; };
    QHash<QString, ClientPrev> m_clientPrev;     // "pdev|client-id" → last counters
    QElapsedTimer m_drmClock;                    // since the last scan of them
    // For takeBusy(): GPU → pid → % × seconds
    QHash<QString, QHash<int, double>> m_busy;
    QElapsedTimer m_busyClock;
    std::vector<QVariantList> m_processes;       // per GPU
};
