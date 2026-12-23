#include "throttle.h"

#include "sysfs.h"

#include <QFileInfo>
#include <algorithm>
#include <unistd.h>

Throttle::Throttle()
{
    const long n = sysconf(_SC_NPROCESSORS_CONF);
    for (long i = 0; i < n; ++i) {
        const QString dir = sysfs::path(QStringLiteral("/sys/devices/system/cpu/cpu%1/thermal_throttle/").arg(i));
        if (QFileInfo::exists(dir + QStringLiteral("core_throttle_count")))
            m_cpus.push_back({ dir });
    }
}

void Throttle::sample(qint64 nowMs)
{
    m_now = nowMs;
    double step = 0, boot = 0, ms = -1;
    for (Cpu &c : m_cpus) {
        const double core = sysfs::number(c.dir + QStringLiteral("core_throttle_count"));
        const double package = sysfs::number(c.dir + QStringLiteral("package_throttle_count"));
        // -1 means not read yet (or the thread was offline): that's a baseline, not an event
        if (c.core >= 0 && core > c.core)
            step = std::max(step, core - c.core);
        if (c.package >= 0 && package > c.package)
            step = std::max(step, package - c.package);
        c.core = core;
        c.package = package;
        boot = std::max({ boot, core, package });
        ms = std::max({ ms, sysfs::number(c.dir + QStringLiteral("core_throttle_total_time_ms")),
                        sysfs::number(c.dir + QStringLiteral("package_throttle_total_time_ms")) });
    }
    m_sinceBoot = boot;
    m_seconds = ms < 0 ? -1 : ms / 1000;
    if (step > 0) {
        m_events.emplace_back(nowMs, int(step));
        m_sinceStart += int(step);
        m_last = nowMs;
    }
    while (!m_events.empty() && nowMs - m_events.front().first > 60000)
        m_events.pop_front();
}

int Throttle::lastMinute() const
{
    int n = 0;
    for (const auto &e : m_events)
        n += e.second;
    return n;
}
