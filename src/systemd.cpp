#include "systemd.h"

#include "nix.h"

#include <QDBusArgument>
#include <QDBusPendingCallWatcher>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSet>

#include <algorithm>

namespace {

const QString kService = QStringLiteral("org.freedesktop.systemd1");
const QString kPath = QStringLiteral("/org/freedesktop/systemd1");
const QString kManager = QStringLiteral("org.freedesktop.systemd1.Manager");
const QString kProperties = QStringLiteral("org.freedesktop.DBus.Properties");

// Description= of a unit file, for services that aren't loaded
QString readDescription(const QString &file)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    while (!f.atEnd()) {
        const QByteArray line = f.readLine(4096).trimmed();
        if (line.startsWith("Description="))
            return QString::fromUtf8(line.mid(12)).trimmed();
    }
    return {};
}

} // namespace

bool Systemd::present()
{
    // What sd_booted() checks
    return QFileInfo(QStringLiteral("/run/systemd/system")).isDir();
}

Systemd::Systemd(bool user, QObject *parent)
    : QObject(parent)
    , m_user(user)
    , m_bus(user ? QDBusConnection::sessionBus() : QDBusConnection::systemBus())
{
}

void Systemd::call(const QString &path, const QString &iface, const QString &method, const QVariantList &args, Reply done,
                   bool interactive)
{
    QDBusMessage m = QDBusMessage::createMethodCall(kService, path, iface, method);
    m.setArguments(args);
    m.setInteractiveAuthorizationAllowed(interactive);
    // With a password prompt in between, the answer can take minutes
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(m, interactive ? 5 * 60 * 1000 : 10000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, done] {
        w->deleteLater();
        done(w->reply());
    });
}

void Systemd::manager(const QString &method, const QVariantList &args, Reply done, bool interactive)
{
    call(kPath, kManager, method, args, std::move(done), interactive);
}

QString Systemd::explain(const QDBusMessage &e) const
{
    const QString n = e.errorName();
    if (n.endsWith(QLatin1String("InteractiveAuthorizationRequired")))
        return tr("This needs your password, but nothing is running that can ask for it (a polkit agent).");
    if (n.endsWith(QLatin1String("AccessDenied")))
        return tr("Permission wasn't given.");
    if (n.endsWith(QLatin1String("NoReply")) || n.endsWith(QLatin1String("Timeout")) || n.endsWith(QLatin1String("TimedOut")))
        return tr("systemd didn't answer in time.");
    if (n.endsWith(QLatin1String("ServiceUnknown")) || n.endsWith(QLatin1String("Disconnected")))
        return m_user ? tr("Your user's systemd isn't running.") : tr("Can't reach systemd.");
    return e.errorMessage();
}

void Systemd::setWatching(bool on)
{
    if (on == m_watching)
        return;
    m_watching = on;
    if (!m_bus.isConnected())
        return;
    // Asks systemd to send signals, which it doesn't do when nobody listens
    manager(on ? QStringLiteral("Subscribe") : QStringLiteral("Unsubscribe"), {}, [](const QDBusMessage &) {});
    if (on) {
        m_bus.connect(kService, kPath, kManager, QStringLiteral("JobRemoved"), this,
                      SLOT(jobRemoved(QDBusMessage)));
        m_bus.connect(kService, kPath, kManager, QStringLiteral("UnitFilesChanged"), this, SLOT(filesChanged()));
    } else {
        // Jobs still running are left to finish; what became of them shows in the next refresh
        m_bus.disconnect(kService, kPath, kManager, QStringLiteral("JobRemoved"), this,
                         SLOT(jobRemoved(QDBusMessage)));
        m_bus.disconnect(kService, kPath, kManager, QStringLiteral("UnitFilesChanged"), this, SLOT(filesChanged()));
        m_busy.clear();
        m_jobs.clear();
        m_removed.clear();
        m_filesStale = true;
    }
}

void Systemd::filesChanged() { refresh(true); }

void Systemd::refresh(bool files)
{
    if (!m_bus.isConnected()) {
        m_error = m_user ? tr("Can't reach your session's D-Bus.") : tr("Can't reach the system's D-Bus.");
        m_loaded = true;
        emit changed();
        return;
    }
    // systemd looks through every unit folder for this, so not each time
    if (files || m_filesStale || !m_filesAge.isValid() || m_filesAge.elapsed() > 60000) {
        m_filesStale = false;
        m_filesAge.start();
        manager(QStringLiteral("ListUnitFilesByPatterns"), { QStringList(), QStringList{ QStringLiteral("*.service") } },
                [this](const QDBusMessage &r) { gotFiles(r); });
    }
    if (m_asking)
        return; // the previous question isn't answered yet
    m_asking = true;
    manager(QStringLiteral("ListUnitsByPatterns"), { QStringList(), QStringList{ QStringLiteral("*.service") } },
            [this](const QDBusMessage &r) { m_asking = false; gotUnits(r); });
}

void Systemd::gotUnits(const QDBusMessage &reply)
{
    if (reply.type() == QDBusMessage::ErrorMessage || reply.arguments().isEmpty()) {
        m_error = explain(reply);
        m_loaded = true;
        m_units.clear();
        emit changed();
        return;
    }
    m_error.clear();
    m_live.clear();
    QSet<QString> running;
    // a(ssssssouso): name, description, load, active, sub, following, object, job id, job type, job
    const QDBusArgument a = reply.arguments().first().value<QDBusArgument>();
    a.beginArray();
    while (!a.atEnd()) {
        Unit u;
        QString following, jobType;
        QDBusObjectPath path, job;
        uint jobId = 0;
        a.beginStructure();
        a >> u.name >> u.description >> u.load >> u.active >> u.sub >> following >> path >> jobId >> jobType >> job;
        a.endStructure();
        u.path = path.path();
        if (jobId != 0)
            running.insert(job.path());
        m_live.insert(u.name, u);
    }
    a.endArray();
    // Should the signal that a job is over ever get lost, its absence says the same
    for (const QString &job : m_jobs.keys()) {
        Job &j = m_jobs[job];
        if (running.contains(job) || ++j.missing < 2)
            continue;
        const Job over = m_jobs.take(job);
        jobEnded(over.verb, over.name, m_live.value(over.name).active == QLatin1String("failed") ? QStringLiteral("failed") : QStringLiteral("done"));
    }
    if (m_haveFiles)
        merge();
}

void Systemd::gotFiles(const QDBusMessage &reply)
{
    m_files.clear();
    if (reply.type() != QDBusMessage::ErrorMessage && !reply.arguments().isEmpty()) {
        const QDBusArgument a = reply.arguments().first().value<QDBusArgument>();
        a.beginArray();
        while (!a.atEnd()) {
            File f;
            a.beginStructure();
            a >> f.path >> f.state;
            a.endStructure();
            m_files.insert(f.path.section(QLatin1Char('/'), -1), f);
        }
        a.endArray();
    }
    m_haveFiles = true;
    if (!m_live.isEmpty())
        merge();
}

void Systemd::merge()
{
    QHash<QString, Unit> all;
    for (Unit u : std::as_const(m_live)) {
        // Mentioned by another unit, but not installed
        if (u.load == QLatin1String("not-found") && u.active != QLatin1String("failed") && u.active != QLatin1String("active"))
            continue;
        auto f = m_files.constFind(u.name);
        if (f == m_files.constEnd() && u.name.contains(QLatin1Char('@'))) // getty@tty1 comes from getty@
            f = m_files.constFind(u.name.section(QLatin1Char('@'), 0, 0) + QStringLiteral("@.service"));
        if (f != m_files.constEnd())
            u.fileState = f->state;
        all.insert(u.name, u);
    }
    for (auto f = m_files.cbegin(); f != m_files.cend(); ++f) {
        // Templates can't run by themselves, and an alias is another service's second name
        if (all.contains(f.key()) || f.key().endsWith(QLatin1String("@.service")) || f->state == QLatin1String("alias"))
            continue;
        if (m_live.contains(f.key()))
            continue;
        Unit u;
        u.name = f.key();
        u.active = QStringLiteral("inactive");
        u.sub = QStringLiteral("dead");
        u.load = f->state.startsWith(QLatin1String("masked")) ? QStringLiteral("masked") : QStringLiteral("loaded");
        u.fileState = f->state;
        auto d = m_descriptions.constFind(f->path);
        if (d == m_descriptions.constEnd())
            d = m_descriptions.insert(f->path, readDescription(f->path));
        u.description = *d;
        all.insert(u.name, u);
    }
    m_units = all;
    m_loaded = true;
    emit changed();
}

void Systemd::run(const QString &verb, const QString &name)
{
    if (m_busy.contains(name)) {
        // Only a start that's under way can be interrupted, by stopping. Its job then ends
        // as cancelled, which needn't be told.
        const auto job = std::find_if(m_jobs.begin(), m_jobs.end(), [&](const Job &j) { return j.name == name; });
        if (verb != QLatin1String("stop") || job == m_jobs.end())
            return;
        m_jobs.erase(job);
    }
    m_busy.insert(name, verb);
    emit changed();

    if (verb == QLatin1String("reset")) {
        manager(QStringLiteral("ResetFailedUnit"), { name }, [this, verb, name](const QDBusMessage &r) {
            m_busy.remove(name);
            emit finished(verb, name, r.type() == QDBusMessage::ErrorMessage ? explain(r) : QString());
            refresh();
        }, true);
        return;
    }
    const QString method = verb == QLatin1String("start") ? QStringLiteral("StartUnit")
                         : verb == QLatin1String("stop") ? QStringLiteral("StopUnit")
                         : verb == QLatin1String("reload") ? QStringLiteral("ReloadUnit") : QStringLiteral("RestartUnit");
    manager(method, { name, QStringLiteral("replace") }, [this, verb, name](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ErrorMessage || r.arguments().isEmpty()) {
            m_busy.remove(name);
            emit finished(verb, name, explain(r));
            refresh();
            return;
        }
        // systemd now works on it as a "job" and says when that's over
        const QString job = r.arguments().first().value<QDBusObjectPath>().path();
        const auto over = m_removed.constFind(job);
        if (over != m_removed.constEnd()) {
            const QString result = *over;
            m_removed.remove(job);
            jobEnded(verb, name, result);
        } else if (m_watching) {
            m_jobs.insert(job, { verb, name });
        }
        refresh();
    }, true);
}

void Systemd::jobRemoved(const QDBusMessage &m)
{
    // id, job, unit, result
    const QVariantList args = m.arguments();
    if (args.size() < 4)
        return;
    const QString job = args[1].value<QDBusObjectPath>().path(), unit = args[2].toString(), result = args[3].toString();
    const auto it = m_jobs.constFind(job);
    if (it != m_jobs.constEnd()) {
        const Job j = *it;
        m_jobs.remove(job);
        jobEnded(j.verb, j.name, result);
    } else if (m_busy.contains(unit)) {
        m_removed.insert(job, result);
    }
    if (unit.endsWith(QLatin1String(".service")))
        refresh();
}

void Systemd::jobEnded(const QString &verb, const QString &name, const QString &result)
{
    m_busy.remove(name);
    QString error;
    if (result == QLatin1String("timeout"))
        error = tr("It took too long.");
    else if (result == QLatin1String("dependency"))
        error = tr("Something it depends on couldn't start.");
    else if (result == QLatin1String("canceled"))
        error = tr("Something else changed it at the same time.");
    else if (result == QLatin1String("skipped"))
        error = tr("systemd skipped it: nothing to do in its current state.");
    else if (result != QLatin1String("done"))
        error = tr("It failed. Its log may say why.");
    emit finished(verb, name, error);
}

void Systemd::setEnabled(const QString &name, bool on)
{
    if (m_busy.contains(name))
        return;
    const QString verb = on ? QStringLiteral("enable") : QStringLiteral("disable");
    m_busy.insert(name, verb);
    emit changed();
    // systemctl rather than D-Bus: over D-Bus this takes two steps (link the files, reload
    // systemd), each of which asks for the password
    auto *p = new QProcess(this);
    auto end = [this, p, verb, name](const QString &error) {
        p->deleteLater();
        m_busy.remove(name);
        emit finished(verb, name, error);
        refresh(true);
    };
    connect(p, &QProcess::finished, this, [this, p, end](int code, QProcess::ExitStatus status) {
        if (status == QProcess::NormalExit && code == 0)
            return end({});
        if (!m_user && code == 126)
            return end(tr("Permission wasn't given."));
        const QString said = QString::fromUtf8(p->readAllStandardError()).trimmed();
        if (!m_user && code == 127)
            return end(tr("This needs your password, but nothing is running that can ask for it (a polkit agent)."));
        end(said.isEmpty() ? tr("systemctl failed.") : said.section(QLatin1Char('\n'), -1));
    });
    connect(p, &QProcess::errorOccurred, this, [this, end](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            end(m_user ? tr("systemctl couldn't be started.") : tr("pkexec couldn't be started (it's part of polkit)."));
    });
    if (m_user)
        p->start(nix::tool(QStringLiteral("systemctl")), { QStringLiteral("--user"), verb, QStringLiteral("--"), name });
    else
        p->start(nix::tool(QStringLiteral("pkexec")), { QStringLiteral("systemctl"), verb, QStringLiteral("--"), name });
}

void Systemd::properties(const QString &name, std::function<void(const QVariantMap &)> done)
{
    // Loads the unit if it isn't, which only reads its file
    manager(QStringLiteral("LoadUnit"), { name }, [this, done](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ErrorMessage || r.arguments().isEmpty())
            return done({});
        const QString path = r.arguments().first().value<QDBusObjectPath>().path();
        // An empty interface name means the properties of all of them
        call(path, kProperties, QStringLiteral("GetAll"), { QString() }, [done](const QDBusMessage &p) {
            if (p.type() == QDBusMessage::ErrorMessage || p.arguments().isEmpty())
                return done({});
            done(qdbus_cast<QVariantMap>(p.arguments().first().value<QDBusArgument>()));
        });
    });
}
