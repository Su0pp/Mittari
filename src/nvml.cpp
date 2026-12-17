#include "nvml.h"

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
};

Nvml::Nvml()
{
    m_lib = dlopen("libnvidia-ml.so.1", RTLD_LAZY | RTLD_LOCAL);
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
    }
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
    if (!available())
        return out;
    for (size_t i = 0; i < m_devices.size(); ++i) {
        Gpu g;
        g.name = m_names[i];
        nvmlDevice_t dev = m_devices[i];
        if (dev) {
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
            unsigned v = 0;
            if (m_api->getTemp && m_api->getTemp(dev, NVML_TEMPERATURE_GPU, &v) == NVML_SUCCESS)
                g.temperature = v;
            if (m_api->getPower && m_api->getPower(dev, &v) == NVML_SUCCESS)
                g.power = v / 1000.0;
            if (m_api->getPowerLimit && m_api->getPowerLimit(dev, &v) == NVML_SUCCESS)
                g.powerLimit = v / 1000.0;
            if (m_api->getClock && m_api->getClock(dev, NVML_CLOCK_GRAPHICS, &v) == NVML_SUCCESS)
                g.clock = v;
            if (m_api->getFan && m_api->getFan(dev, &v) == NVML_SUCCESS)
                g.fan = v;
        }
        out.push_back(g);
    }
    return out;
}
