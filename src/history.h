#pragma once

#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>
#include <functional>
#include <memory>
#include <vector>

class AppUsage;
class Series;
class QProcess;

// The long-term history behind the 24 h and 7 days views: one average per minute for every
// graph, kept on disk for a week, and each battery's health once a day, kept for good.
//
// Files in ~/.local/share/mittari/history:
//   2026-12-23.minutes   one per day (UTC), see history.cpp for the format
//   2026-12-23.apps      which programs used most, see appusage.cpp
//   battery.csv          date, battery, health %, charge cycles, capacity and design capacity (Wh)
//   lock                 held by the one Mittari that writes
//   wanted               made by a Mittari that has just started: write out what you have
//
// Mittari can only record while it runs. For a history without gaps, `mittari --record` does
// the same without a window, started by a systemd user service that setRecorder() installs.
// When both run, whoever holds the lock writes.
class History : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("SystemMonitor.history")

    // Off: nothing is written, and what was stays until clear()
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    Q_PROPERTY(bool recorder READ recorder NOTIFY changed)       // the background service is set up
    Q_PROPERTY(bool recorderBusy READ recorderBusy NOTIFY changed)
    Q_PROPERTY(double bytes READ bytes NOTIFY changed)           // on disk
    Q_PROPERTY(double since READ since NOTIFY changed)           // first minute on disk, ms; 0 = none
    Q_PROPERTY(double lastMinute READ lastMinute NOTIFY minuteAdded) // right edge of the graphs, ms

public:
    static constexpr int kMinutes = 7 * 24 * 60;

    explicit History(QObject *parent = nullptr, bool background = false);
    ~History() override;
    static History *instance() { return s_instance; }

    bool enabled() const { return m_enabled; }
    void setEnabled(bool on);
    bool recorder() const;
    bool recorderBusy() const { return m_recorderProcess; }
    double bytes() const;
    double since() const;
    double lastMinute() const { return double(m_end) * 60000; }

    // Every series with a key is recorded
    void track(Series *s);
    // Once per sample; closes the minute when it's over
    void tick();
    struct Battery { QString name; double health, cycles, full, design; };
    void setBatteries(const QList<Battery> &b)
    {
        const bool first = m_batteries.isEmpty() && !b.isEmpty();
        m_batteries = b;
        if (first)
            emit batteryLogged();
    }
    // partly: also the minute that isn't over yet, which is written again when it is
    void flush(bool partly = false);

    // What's on disk for the last `minutes`, up to and including this one: a value per
    // minute, NaN where nothing was recorded
    QHash<QString, std::vector<float>> recent(int minutes) const;

    // Which programs used most of `kind` (see AppUsage) in the minute around a moment (ms):
    // {measured: bool, from: ms, apps: [{name, icon, value}]}
    Q_INVOKABLE QVariantMap usedBy(const QString &kind, double ms) const;
    AppUsage &usage() { return *m_usage; }

    // The last week of one key, a value per minute, NaN where nothing was recorded
    Series *longTerm(const QString &key);

    // A battery's health: one value per day up to today
    Q_INVOKABLE Series *batteryHealth(const QString &name);
    // {days: recorded, span: days shown, since: ms, health, cycles: first recorded} or {}
    Q_INVOKABLE QVariantMap batteryStart(const QString &name);

    Q_INVOKABLE void refreshInfo() { emit changed(); }
    Q_INVOKABLE void clear();
    Q_INVOKABLE void setRecorder(bool on);

signals:
    // The files are up to date with everything measured before this Mittari started. Comes
    // once, soon after the start.
    void ready();
    void changed();
    void minuteAdded();
    void batteryLogged();
    void recorderFinished(bool on, const QString &error); // error is "" when it worked

private:
    struct Minute { quint32 at; std::vector<std::pair<QString, float>> values; };
    struct DayFile { qint64 size = -1; quint32 last = 0; QHash<QString, quint16> ids; };
    struct BatteryDay { qint64 day; double health, cycles; };

    QString file(const QString &name) const { return m_dir + QLatin1Char('/') + name; }
    static QString dayName(quint32 minute);
    template <typename Row> static DayFile scan(const QByteArray &data, Row row);
    void load();
    void put(const Minute &m);
    void advance(quint32 end);
    bool lock();
    void unlock();
    void logBatteries();
    std::vector<BatteryDay> readBattery(const QString &name);
    void removeOld();
    bool recorderOutdated() const;
    void askForFlush();
    void answerFlush();
    void becomeReady();
    static QString unitPath();
    static bool writeUnit();
    void systemctl(const QStringList &args, std::function<void(const QString &error)> done);

    QString m_dir;
    std::unique_ptr<AppUsage> m_usage;
    bool m_enabled = true;
    int m_lock = -1;

    QList<QPointer<Series>> m_tracked;
    quint32 m_minute = 0;          // the one being measured
    std::vector<Minute> m_pending; // not on disk yet
    int m_sinceFlush = 0;

    // The week in memory, once a graph asks for it
    bool m_loaded = false;
    quint32 m_end = 0; // newest minute in it
    QHash<QString, std::vector<float>> m_week;
    QHash<QString, Series *> m_long;
    QTimer m_reload;

    // For another Mittari to write out what it still holds: a file it watches for
    QFileSystemWatcher m_watch;
    QTimer m_patience;
    bool m_asking = false, m_ready = false;

    QList<Battery> m_batteries;
    QHash<QString, Series *> m_health;
    QProcess *m_recorderProcess = nullptr;
    static History *s_instance;
};
