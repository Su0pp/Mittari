#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QString>
#include <QVariantMap>
#include <deque>
#include <vector>

#include "netapps.h"
#include "processtable.h"

class Gpus;

// Which programs were using the computer, minute by minute: behind a click on a graph.
//
// Every ten seconds or so it looks at all processes, gathered by app like on the process
// page, and at the end of a minute keeps the average of the few that used most of each kind:
//   cpu (%), memory (bytes), disk:read, disk:write, net:down, net:up (bytes/s), gpu:ID:usage (%)
//
// The minutes since the start are in memory, those of the last week in History's folder:
//   2026-12-23.apps      one per day (UTC), see appusage.cpp for the format
class AppUsage
{
public:
    // Looks at everything if it's time to: ten seconds have passed, or the minute is over.
    // Call it before endMinute().
    // True when there's something new in latest().
    bool sample(Gpus &gpus);
    // What each program used between the last two samples
    struct Latest { double cpu = 0, memory = 0; QString icon; bool game = false; };
    const QHash<QString, Latest> &latest() const { return m_latest; }
    double seconds() const { return m_table.interval(); }
    // Closes the minute that was being measured
    void endMinute();

    // Writes what isn't in the files yet. Only for the Mittari that holds History's lock.
    // partly: also the minute that isn't over, which is written again when it is
    void write(const QString &dir, bool partly);
    void clear();

    // {measured: bool, apps: [{name, icon, value}]}, most first. What the few don't add up
    // to comes last, without a name.
    QVariantMap at(const QString &dir, const QString &kind, quint32 minute) const;

    static QString fileName(quint32 minute);

private:
    struct Use { QString name, icon; float value; };
    struct Kind { QString kind; std::vector<Use> uses; };
    struct Minute { quint32 at = 0; std::vector<Kind> kinds; };
    struct Sum { QString icon; double value = 0; };
    struct DayFile { qint64 size = -1; quint32 last = 0; QHash<QString, quint16> ids; };

    void count(const QString &kind, const QString &name, const QString &icon, double value);
    Minute current() const;
    template <typename Row> static DayFile scan(const QByteArray &data, Row row);

    ProcessTable m_table;
    NetApps m_net;
    QElapsedTimer m_last;
    quint32 m_minute = 0;                            // the one being measured
    double m_seconds = 0;                            // measured of it
    QHash<QString, QHash<QString, Sum>> m_sums;      // kind → app → value × seconds
    QHash<QString, Latest> m_latest;
    std::deque<Minute> m_minutes;
    quint32 m_written = 0;                           // the newest whole minute in the files
};
