#pragma once

#include <QString>
#include <QtGlobal>
#include <deque>
#include <vector>

// How often the processor has slowed itself down because of heat, from the counters Intel's
// driver keeps in /sys/devices/system/cpu/cpu*/thermal_throttle (AMD has no such counters).
//
// The kernel counts each time it *starts*; there are separate counters per core and for the
// whole package, and one hot moment usually bumps several of them. So an "event" here is the
// biggest step any single counter took, not the sum, which would count one moment many times.
class Throttle
{
public:
    Throttle();

    bool supported() const { return !m_cpus.empty(); }
    void sample(qint64 nowMs); // nowMs: milliseconds since the epoch

    int lastMinute() const;
    int sinceStart() const { return m_sinceStart; }     // since Mittari started
    double sinceBoot() const { return m_sinceBoot; }
    double secondsSinceBoot() const { return m_seconds; } // time spent slowed down, -1 if unknown
    qint64 lastTime() const { return m_last; }            // of the last event seen, 0 if none

private:
    struct Cpu { QString dir; double core = -1, package = -1; };
    std::vector<Cpu> m_cpus;
    std::deque<std::pair<qint64, int>> m_events; // the last minute's
    qint64 m_now = 0, m_last = 0;
    int m_sinceStart = 0;
    double m_sinceBoot = 0, m_seconds = -1;
};
