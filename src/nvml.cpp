#include "nvml.h"

#include <algorithm>
#include <dlfcn.h>

namespace {
// The few NVML types and calls used, copied from nvml.h so no SDK is needed to build.
using nvmlReturn_t = int;
using nvmlDevice_t = void *;
constexpr nvmlReturn_t NVML_SUCCESS = 0;
constexpr int NVML_TEMPERATURE_GPU = 0;
constexpr int NVML_CLOCK_GRAPHICS = 0;
struct nvmlUtilization_t { unsigned gpu; unsigned memory; };
struct nvmlMemory_t { unsigned long long total; unsigned long long free; unsigned long long used; };
struct nvmlPciInfo_t {
    char busIdLegacy[16];
    unsigned domain, bus, device, pciDeviceId, pciSubSystemId;
    char busId[32];
};
// nvmlProcessInfo_v2_t / v3: pid, used memory, then MIG instance ids
struct nvmlProcessInfo_t { unsigned pid; unsigned long long usedGpuMemory; unsigned gpuInstanceId; unsigned computeInstanceId; };
struct nvmlProcessUtilizationSample_t { unsigned pid; unsigned long long timeStamp; unsigned smUtil, memUtil, encUtil, decUtil; };
constexpr int NVML_CLOCK_MEM = 2;
constexpr unsigned long long NVML_VALUE_NOT_AVAILABLE = ~0ULL;
constexpr nvmlReturn_t NVML_ERROR_INSUFFICIENT_SIZE = 7;
} // namespace

struct Nvml::Api {
    nvmlReturn_t (*init)() = nullptr;
    nvmlReturn_t (*shutdown)() = nullptr;
    nvmlReturn_t (*getCount)(unsigned *) = nullptr;
    nvmlReturn_t (*getHandle)(unsigned, nvmlDevice_t *) = nullptr;
    nvmlReturn_t (*getName)(nvmlDevice_t, char *, unsigned) = nullptr;
    nvmlReturn_t (*getUtil)(nvmlDevice_t, nvmlUtilization_t *) = nullptr;
    nvmlReturn_t (*getMem)(nvmlDevice_t, nvmlMemory_t *) = nullptr;
    nvmlReturn_t (*getTemp)(nvmlDevice_t, int, unsigned *) = nullptr;
    nvmlReturn_t (*getPower)(nvmlDevice_t, unsigned *) = nullptr;
    nvmlReturn_t (*getPowerLimit)(nvmlDevice_t, unsigned *) = nullptr;
    nvmlReturn_t (*getClock)(nvmlDevice_t, int, unsigned *) = nullptr;
    nvmlReturn_t (*getFan)(nvmlDevice_t, unsigned *) = nullptr;
    nvmlReturn_t (*getMaxClock)(nvmlDevice_t, int, unsigned *) = nullptr;
    nvmlReturn_t (*getEncoder)(nvmlDevice_t, unsigned *, unsigned *) = nullptr;
    nvmlReturn_t (*getDecoder)(nvmlDevice_t, unsigned *, unsigned *) = nullptr;
    nvmlReturn_t (*getPci)(nvmlDevice_t, nvmlPciInfo_t *) = nullptr;
    nvmlReturn_t (*getDriverVersion)(char *, unsigned) = nullptr;
    nvmlReturn_t (*getGraphicsProcs)(nvmlDevice_t, unsigned *, nvmlProcessInfo_t *) = nullptr;
    nvmlReturn_t (*getComputeProcs)(nvmlDevice_t, unsigned *, nvmlProcessInfo_t *) = nullptr;
    nvmlReturn_t (*getProcessUtil)(nvmlDevice_t, nvmlProcessUtilizationSample_t *, unsigned *, unsigned long long) = nullptr;
};

Nvml::Nvml(bool load)
{
    if (!load)
        return;
    m_lib = dlopen("libnvidia-ml.so.1", RTLD_LAZY | RTLD_LOCAL);
    if (!m_lib) // where NixOS keeps the driver, which it doesn't search by itself
        m_lib = dlopen("/run/opengl-driver/lib/libnvidia-ml.so.1", RTLD_LAZY | RTLD_LOCAL);
    if (!m_lib)
        return;
    m_api = new Api;
    auto sym = [this](const char *name) { return dlsym(m_lib, name); };
    m_api->init = reinterpret_cast<decltype(m_api->init)>(sym("nvmlInit_v2"));
    m_api->shutdown = reinterpret_cast<decltype(m_api->shutdown)>(sym("nvmlShutdown"));
    m_api->getCount = reinterpret_cast<decltype(m_api->getCount)>(sym("nvmlDeviceGetCount_v2"));
    m_api->getHandle = reinterpret_cast<decltype(m_api->getHandle)>(sym("nvmlDeviceGetHandleByIndex_v2"));
    m_api->getName = reinterpret_cast<decltype(m_api->getName)>(sym("nvmlDeviceGetName"));
    m_api->getUtil = reinterpret_cast<decltype(m_api->getUtil)>(sym("nvmlDeviceGetUtilizationRates"));
    m_api->getMem = reinterpret_cast<decltype(m_api->getMem)>(sym("nvmlDeviceGetMemoryInfo"));
    m_api->getTemp = reinterpret_cast<decltype(m_api->getTemp)>(sym("nvmlDeviceGetTemperature"));
    m_api->getPower = reinterpret_cast<decltype(m_api->getPower)>(sym("nvmlDeviceGetPowerUsage"));
    m_api->getPowerLimit = reinterpret_cast<decltype(m_api->getPowerLimit)>(sym("nvmlDeviceGetEnforcedPowerLimit"));
    m_api->getClock = reinterpret_cast<decltype(m_api->getClock)>(sym("nvmlDeviceGetClockInfo"));
    m_api->getFan = reinterpret_cast<decltype(m_api->getFan)>(sym("nvmlDeviceGetFanSpeed"));
    m_api->getMaxClock = reinterpret_cast<decltype(m_api->getMaxClock)>(sym("nvmlDeviceGetMaxClockInfo"));
    m_api->getEncoder = reinterpret_cast<decltype(m_api->getEncoder)>(sym("nvmlDeviceGetEncoderUtilization"));
    m_api->getDecoder = reinterpret_cast<decltype(m_api->getDecoder)>(sym("nvmlDeviceGetDecoderUtilization"));
    m_api->getPci = reinterpret_cast<decltype(m_api->getPci)>(sym("nvmlDeviceGetPciInfo_v3"));
    m_api->getDriverVersion = reinterpret_cast<decltype(m_api->getDriverVersion)>(sym("nvmlSystemGetDriverVersion"));
    m_api->getProcessUtil = reinterpret_cast<decltype(m_api->getProcessUtil)>(sym("nvmlDeviceGetProcessUtilization"));
    // Newest process-list entry points first; their entries share the layout above.
    for (const char *n : { "nvmlDeviceGetGraphicsRunningProcesses_v3", "nvmlDeviceGetGraphicsRunningProcesses_v2" })
        if (!m_api->getGraphicsProcs)
            m_api->getGraphicsProcs = reinterpret_cast<decltype(m_api->getGraphicsProcs)>(sym(n));
    for (const char *n : { "nvmlDeviceGetComputeRunningProcesses_v3", "nvmlDeviceGetComputeRunningProcesses_v2" })
        if (!m_api->getComputeProcs)
            m_api->getComputeProcs = reinterpret_cast<decltype(m_api->getComputeProcs)>(sym(n));

    if (!m_api->init || !m_api->getCount || !m_api->getHandle || m_api->init() != NVML_SUCCESS)
        return;
    m_ok = true;
    if (m_api->getCount(&m_count) != NVML_SUCCESS)
        m_count = 0;
    for (unsigned i = 0; i < m_count; ++i) {
        nvmlDevice_t dev = nullptr;
        if (m_api->getHandle(i, &dev) != NVML_SUCCESS)
            dev = nullptr;
        m_devices.push_back(dev);
        char name[96] = {};
        if (dev && m_api->getName && m_api->getName(dev, name, sizeof name) == NVML_SUCCESS)
            m_names.push_back(QString::fromUtf8(name));
        else
            m_names.push_back(QStringLiteral("NVIDIA GPU"));
        nvmlPciInfo_t pci{};
        if (dev && m_api->getPci && m_api->getPci(dev, &pci) == NVML_SUCCESS)
            m_pci.push_back(QString::asprintf("%04x:%02x:%02x.0", pci.domain, pci.bus, pci.device));
        else
            m_pci.push_back(QString());
    }
    char ver[96] = {};
    if (m_api->getDriverVersion && m_api->getDriverVersion(ver, sizeof ver) == NVML_SUCCESS)
        m_driverVersion = QString::fromLatin1(ver);
}

Nvml::~Nvml()
{
    if (m_ok && m_api->shutdown)
        m_api->shutdown();
    delete m_api;
    if (m_lib)
        dlclose(m_lib);
}

std::vector<Nvml::Gpu> Nvml::sample()
{
    std::vector<Gpu> out;
    for (int i = 0; available() && i < int(m_devices.size()); ++i)
        out.push_back(sampleOne(i));
    return out;
}

Nvml::Gpu Nvml::sampleOne(int i)
{
    Gpu g;
    if (!available() || i < 0 || i >= int(m_devices.size()))
        return g;
    g.name = m_names[i];
    nvmlDevice_t dev = m_devices[i];
    if (!dev)
        return g;
    nvmlUtilization_t u{};
    if (m_api->getUtil && m_api->getUtil(dev, &u) == NVML_SUCCESS) {
        g.usage = u.gpu;
        g.memUsage = u.memory;
    }
    nvmlMemory_t m{};
    if (m_api->getMem && m_api->getMem(dev, &m) == NVML_SUCCESS) {
        g.memUsed = double(m.used);
        g.memTotal = double(m.total);
    }
    unsigned v = 0, period = 0;
    if (m_api->getTemp && m_api->getTemp(dev, NVML_TEMPERATURE_GPU, &v) == NVML_SUCCESS)
        g.temperature = v;
    if (m_api->getPower && m_api->getPower(dev, &v) == NVML_SUCCESS)
        g.power = v / 1000.0;
    if (m_api->getPowerLimit && m_api->getPowerLimit(dev, &v) == NVML_SUCCESS)
        g.powerLimit = v / 1000.0;
    if (m_api->getClock && m_api->getClock(dev, NVML_CLOCK_GRAPHICS, &v) == NVML_SUCCESS)
        g.clock = v;
    if (m_api->getClock && m_api->getClock(dev, NVML_CLOCK_MEM, &v) == NVML_SUCCESS)
        g.memClock = v;
    if (m_api->getMaxClock && m_api->getMaxClock(dev, NVML_CLOCK_GRAPHICS, &v) == NVML_SUCCESS)
        g.clockMax = v;
    if (m_api->getMaxClock && m_api->getMaxClock(dev, NVML_CLOCK_MEM, &v) == NVML_SUCCESS)
        g.memClockMax = v;
    if (m_api->getFan && m_api->getFan(dev, &v) == NVML_SUCCESS)
        g.fan = v;
    if (m_api->getEncoder && m_api->getEncoder(dev, &v, &period) == NVML_SUCCESS)
        g.encoder = v;
    if (m_api->getDecoder && m_api->getDecoder(dev, &v, &period) == NVML_SUCCESS)
        g.decoder = v;
    return g;
}

QHash<int, double> Nvml::busy(int i)
{
    QHash<int, double> out;
    if (!available() || i < 0 || i >= int(m_devices.size()) || !m_devices[i] || !m_api->getProcessUtil)
        return out;
    unsigned long long &seen = m_busySeen[i];
    unsigned count = 0;
    // Asked without room for them, it says how many there are
    if (m_api->getProcessUtil(m_devices[i], nullptr, &count, seen) != NVML_ERROR_INSUFFICIENT_SIZE || count == 0 || count > 65536)
        return out;
    std::vector<nvmlProcessUtilizationSample_t> buf(count);
    if (m_api->getProcessUtil(m_devices[i], buf.data(), &count, seen) != NVML_SUCCESS)
        return out;
    QHash<int, int> samples;
    for (unsigned k = 0; k < count && k < buf.size(); ++k) {
        const auto &s = buf[k];
        if (s.pid == 0 || s.smUtil > 100 || s.timeStamp <= seen)
            continue; // the driver leaves unused entries empty
        out[int(s.pid)] += s.smUtil;
        ++samples[int(s.pid)];
    }
    for (unsigned k = 0; k < count && k < buf.size(); ++k)
        if (buf[k].pid != 0)
            seen = std::max(seen, buf[k].timeStamp);
    for (auto it = out.begin(); it != out.end(); ++it)
        it.value() /= samples.value(it.key(), 1);
    return out;
}

std::vector<Nvml::Process> Nvml::processes(int i)
{
    std::vector<Process> out;
    if (!available() || i < 0 || i >= int(m_devices.size()) || !m_devices[i])
        return out;
    auto collect = [&](auto fn) {
        if (!fn)
            return;
        unsigned count = 64;
        std::vector<nvmlProcessInfo_t> buf(count);
        nvmlReturn_t r = fn(m_devices[i], &count, buf.data());
        if (r == NVML_ERROR_INSUFFICIENT_SIZE && count > 0 && count < 4096) {
            buf.resize(count);
            r = fn(m_devices[i], &count, buf.data());
        }
        if (r != NVML_SUCCESS)
            return;
        for (unsigned k = 0; k < count && k < buf.size(); ++k) {
            const auto &p = buf[k];
            auto same = std::find_if(out.begin(), out.end(), [&](const Process &o) { return o.pid == p.pid; });
            const double mem = p.usedGpuMemory == NVML_VALUE_NOT_AVAILABLE ? -1.0 : double(p.usedGpuMemory);
            if (same != out.end())
                same->memory = std::max(same->memory, mem);
            else
                out.push_back({ p.pid, mem });
        }
    };
    collect(m_api->getGraphicsProcs);
    collect(m_api->getComputeProcs);
    return out;
}
