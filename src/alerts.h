#pragma once

#include <QDBusMessage>
#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QQmlEngine>
#include <QSet>
#include <QStringList>
#include <QVariantMap>
#include <deque>
#include <functional>

// Desktop notifications when something needs a look: a program that keeps the processor
// busy, memory or a drive filling up, heat, a drive that's failing, a service that failed.
//
// The window and the background recorder can both do it; whoever holds the lock does, so
// nothing comes twice. What was sent is kept in ~/.local/share/mittari/alerts.json, which
// the window watches to list them.
//
// Settings are in the [alerts] group of mittari.conf. The recorder notices changes there by
// itself, because every QSettings looks whether the file has changed.
class Alerts : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("SystemMonitor.alerts")

    // Every setting by name, with its default where it isn't set; see kDefaults in alerts.cpp
    Q_PROPERTY(QVariantMap options READ options NOTIFY changed)
    // Newest first: [{time (ms), kind, title, text, page, detail, icon, unread}]
    Q_PROPERTY(QVariantList log READ log NOTIFY logChanged)
    Q_PROPERTY(int unread READ unread NOTIFY logChanged)

public:
    // What there is to check. Temperatures are -1 when unknown.
    struct Program { double cpu = 0, memory = 0; QString icon; bool game = false; };
    struct Now {
        double seconds = 0;                 // since the last time
        QHash<QString, Program> programs;
        double memoryPercent = 0;
        double cpuTemperature = -1;
        QList<QPair<QString, double>> gpus; // name, temperature
        QVariantList volumes;               // as SystemMonitor::volumes()
        QHash<QString, QVariantMap> health; // as Smart::health()
        QHash<QString, QString> models;     // drive → model
        std::function<QString(double)> bytes; // formats a size
    };

    explicit Alerts(QObject *parent = nullptr, bool background = false);
    ~Alerts() override;

    QVariantMap options() const;
    static QVariant option(const QString &key);
    Q_INVOKABLE void set(const QString &key, const QVariant &value);
    Q_INVOKABLE void ignore(const QString &program, bool on);
    Q_INVOKABLE void reset();

    QVariantList log() const;
    int unread() const;
    Q_INVOKABLE void markRead();
    Q_INVOKABLE void clearLog();
    // Sends one to see what they look like
    Q_INVOKABLE void test();

    // Whether check() would do anything: it's on, and nobody else is doing it
    bool active();
    void check(const Now &now);

signals:
    void changed();
    void logChanged();
    // A notification was clicked: go to a page (its key) and something on it
    void openRequested(const QString &page, const QString &detail);
    void testFailed(const QString &error);

public slots:
    // Over D-Bus, from the recorder, when a notification of its is clicked
    Q_SCRIPTABLE void Open(const QString &page, const QString &detail, const QString &token);

private slots:
    void actionInvoked(const QDBusMessage &m);
    void activationToken(const QDBusMessage &m);

private:
    struct Alert { QString kind, title, text, page, detail, icon; bool urgent = false; };
    // How long something has been the case, and whether it was reported
    struct State { qint64 since = 0, calm = 0, sent = 0; bool reported = false; };

    // bad: worth an alert once it has lasted `hold` ms. over: it's clearly past, so the next
    // time is a new one.
    void rule(const QString &key, bool bad, bool over, qint64 hold, const std::function<Alert()> &make);
    void send(const Alert &a, const std::function<void(const QString &error)> &done = {});
    void record(const Alert &a);
    void checkServices();
    void gotFailed(bool user, const QDBusMessage &reply);
    void load();
    void save();
    bool lock();
    static qint64 now();
    static double pace(); // MITTARI_ALERT_PACE: how much faster than normal, for testing

    QString m_dir;
    bool m_background;
    int m_lock = -1;
    QFileSystemWatcher m_watch;

    QHash<QString, State> m_states;
    QVariantList m_log;
    struct Slice { double seconds; QHash<QString, double> cpu; };
    std::deque<Slice> m_slices; // for the average of a program's processor use
    qint64 m_lastCheck = 0, m_lastServices = 0;
    bool m_loadedStates = false;

    struct Sent { QString page, detail, program; };
    QHash<uint, Sent> m_sent;  // notification id → what it was about
    QString m_token;           // lets the window come to the front, given with a click
};
