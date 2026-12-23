#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QVariantMap>
#include <functional>

// One systemd manager (the system's, or the user's own) over D-Bus: the services it knows,
// and starting, stopping and enabling them. Everything is asynchronous. The system's manager
// asks for permission through polkit, so a password prompt appears when one is needed.
class Systemd : public QObject
{
    Q_OBJECT

public:
    struct Unit {
        QString name;        // sshd.service
        QString description;
        QString load;        // loaded, masked, not-found…
        QString active;      // active, inactive, failed, activating, deactivating, reloading
        QString sub;         // running, exited, dead, auto-restart…
        QString path;        // D-Bus object, empty when it isn't loaded
        QString fileState;   // enabled, disabled, static, masked…
    };

    Systemd(bool user, QObject *parent);

    // Whether this machine runs systemd at all
    static bool present();

    bool user() const { return m_user; }
    bool loaded() const { return m_loaded; }
    QString error() const { return m_error; } // why there's no list, or ""
    const QHash<QString, Unit> &units() const { return m_units; }
    // "start", "stop"… while a job for this service is running, else ""
    QString busy(const QString &name) const { return m_busy.value(name); }

    void setWatching(bool on);
    // Units' states; also which start at boot, when that may have changed
    void refresh(bool files = false);
    // verb: start, stop, restart, reload, reset (forget a failure)
    void run(const QString &verb, const QString &name);
    void setEnabled(const QString &name, bool on);
    // All properties of a service. The answer is empty when it couldn't be read.
    void properties(const QString &name, std::function<void(const QVariantMap &)> done);

signals:
    void changed();
    // error: "" when it worked, otherwise what to tell the user
    void finished(const QString &verb, const QString &name, const QString &error);

private slots:
    void jobRemoved(const QDBusMessage &m);
    void filesChanged();

private:
    using Reply = std::function<void(const QDBusMessage &)>;
    void call(const QString &path, const QString &iface, const QString &method, const QVariantList &args, Reply done,
              bool interactive = false);
    void manager(const QString &method, const QVariantList &args, Reply done, bool interactive = false);
    void gotUnits(const QDBusMessage &reply);
    void gotFiles(const QDBusMessage &reply);
    void merge();
    void jobEnded(const QString &verb, const QString &name, const QString &result);
    QString explain(const QDBusMessage &error) const;

    bool m_user;
    QDBusConnection m_bus;
    bool m_loaded = false, m_watching = false, m_asking = false;
    QString m_error;
    QHash<QString, Unit> m_units, m_live;
    struct File { QString path, state; };
    QHash<QString, File> m_files;
    bool m_haveFiles = false, m_filesStale = true;
    QElapsedTimer m_filesAge;
    QHash<QString, QString> m_descriptions; // unit file → its Description=
    QHash<QString, QString> m_busy;
    struct Job { QString verb, name; int missing = 0; };
    QHash<QString, Job> m_jobs;         // job object → what it is
    QHash<QString, QString> m_removed;  // jobs that ended before we heard their name
};
