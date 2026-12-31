#include "alerts.h"

#include "nix.h"
#include "systemd.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

namespace {

const QString kNotify = QStringLiteral("org.freedesktop.Notifications");
const QString kNotifyPath = QStringLiteral("/org/freedesktop/Notifications");
const QString kWindow = QStringLiteral("io.github.su0pp.Mittari"); // the window's name on the session bus
constexpr int kLog = 50;                      // alerts kept
constexpr qint64 kAgain = 30 * 60 * 1000;     // the same thing at most this often
constexpr qint64 kCalm = 2 * 60 * 1000;       // it has to be over for this long to count as over
constexpr qint64 kServices = 60 * 1000;       // between two looks at the services

const QVariantMap &defaults()
{
    static const QVariantMap d{
        { QStringLiteral("enabled"), true },
        { QStringLiteral("program"), true }, { QStringLiteral("programPercent"), 50 }, { QStringLiteral("programMinutes"), 10 },
        { QStringLiteral("programGames"), false }, { QStringLiteral("ignored"), QStringList() },
        { QStringLiteral("memory"), true }, { QStringLiteral("memoryPercent"), 90 },
        { QStringLiteral("cpuHeat"), true }, { QStringLiteral("cpuDegrees"), 95 },
        { QStringLiteral("gpuHeat"), true }, { QStringLiteral("gpuDegrees"), 90 },
        { QStringLiteral("space"), true }, { QStringLiteral("spacePercent"), 90 },
        { QStringLiteral("health"), true },
        { QStringLiteral("services"), true },
    };
    return d;
}

QString degrees(double c)
{
    const bool f = QSettings().value(QStringLiteral("tempUnit")).toString() == QLatin1String("F");
    return f ? QStringLiteral("%1 °F").arg(qRound(c * 9 / 5 + 32)) : QStringLiteral("%1 °C").arg(qRound(c));
}

} // namespace

qint64 Alerts::now() { return QDateTime::currentMSecsSinceEpoch(); }

double Alerts::pace()
{
    static const double p = std::max(1.0, qEnvironmentVariable("MITTARI_ALERT_PACE").toDouble());
    return p;
}

Alerts::Alerts(QObject *parent, bool background)
    : QObject(parent)
    , m_dir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/mittari"))
    , m_background(background)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.connect(kNotify, kNotifyPath, kNotify, QStringLiteral("ActionInvoked"), this, SLOT(actionInvoked(QDBusMessage)));
    bus.connect(kNotify, kNotifyPath, kNotify, QStringLiteral("ActivationToken"), this, SLOT(activationToken(QDBusMessage)));
    if (background)
        return;
    // So a click on one of the recorder's notifications comes to a window that's open
    if (bus.registerService(kWindow))
        bus.registerObject(QStringLiteral("/"), kWindow, this, QDBusConnection::ExportScriptableSlots);
    load();
    if (QDir().mkpath(m_dir))
        m_watch.addPath(m_dir);
    connect(&m_watch, &QFileSystemWatcher::directoryChanged, this, [this] {
        if (m_lock < 0) // otherwise it's our own
            load();
    });
}

Alerts::~Alerts()
{
    if (m_lock >= 0)
        ::close(m_lock);
}

// ---- Settings ----

QVariant Alerts::option(const QString &key)
{
    const QVariant fallback = defaults().value(key);
    QVariant v = QSettings().value(QStringLiteral("alerts/") + key, fallback);
    v.convert(fallback.metaType()); // the file only has text
    return v;
}

QVariantMap Alerts::options() const
{
    QVariantMap m;
    for (auto it = defaults().cbegin(); it != defaults().cend(); ++it)
        m.insert(it.key(), option(it.key()));
    return m;
}

void Alerts::set(const QString &key, const QVariant &value)
{
    if (!defaults().contains(key) || option(key) == value)
        return;
    QSettings().setValue(QStringLiteral("alerts/") + key, value);
    emit changed();
}

void Alerts::ignore(const QString &program, bool on)
{
    QStringList l = option(QStringLiteral("ignored")).toStringList();
    l.removeAll(program);
    if (on)
        l << program;
    l.sort(Qt::CaseInsensitive);
    set(QStringLiteral("ignored"), l);
}

void Alerts::reset()
{
    QSettings s;
    for (auto it = defaults().cbegin(); it != defaults().cend(); ++it)
        s.remove(QStringLiteral("alerts/") + it.key());
    emit changed();
}

// ---- What was sent ----

void Alerts::load()
{
    QFile f(m_dir + QStringLiteral("/alerts.json"));
    QVariantMap m;
    if (f.open(QIODevice::ReadOnly))
        m = QJsonDocument::fromJson(f.readAll()).object().toVariantMap();
    const QVariantList log = m.value(QStringLiteral("log")).toList();
    if (log != m_log) {
        m_log = log;
        emit logChanged();
    }
    // Things that stay as they are, like a full drive, are only reported once, also after a restart
    if (m_loadedStates)
        return;
    const QVariantMap standing = m.value(QStringLiteral("standing")).toMap();
    for (auto it = standing.cbegin(); it != standing.cend(); ++it) {
        State &s = m_states[it.key()];
        s.reported = true;
        s.sent = it.value().toLongLong();
    }
}

void Alerts::save()
{
    QVariantMap standing;
    for (auto it = m_states.cbegin(); it != m_states.cend(); ++it)
        if (it->reported && (it.key().startsWith(QLatin1String("space:")) || it.key().startsWith(QLatin1String("health:"))
                             || it.key().startsWith(QLatin1String("service:"))))
            standing.insert(it.key(), it->sent);
    if (!QDir().mkpath(m_dir))
        return;
    QSaveFile f(m_dir + QStringLiteral("/alerts.json"));
    if (!f.open(QIODevice::WriteOnly))
        return;
    f.write(QJsonDocument(QJsonObject{ { QStringLiteral("log"), QJsonArray::fromVariantList(m_log) },
                                       { QStringLiteral("standing"), QJsonObject::fromVariantMap(standing) } }).toJson());
    f.commit();
}

// The window can't change the file while the recorder has it, so what was read and cleared
// is kept in the settings, as moments
QVariantList Alerts::log() const
{
    const QSettings s;
    const qint64 seen = s.value(QStringLiteral("alerts/seen")).toLongLong(), cleared = s.value(QStringLiteral("alerts/cleared")).toLongLong();
    QVariantList out;
    for (const QVariant &v : m_log) {
        QVariantMap m = v.toMap();
        const qint64 t = m.value(QStringLiteral("time")).toLongLong();
        if (t <= cleared)
            continue;
        m.insert(QStringLiteral("unread"), t > seen);
        out << m;
    }
    return out;
}

int Alerts::unread() const
{
    const QVariantList l = log();
    return int(std::count_if(l.begin(), l.end(), [](const QVariant &v) { return v.toMap().value(QStringLiteral("unread")).toBool(); }));
}

void Alerts::markRead()
{
    if (unread() == 0)
        return;
    QSettings().setValue(QStringLiteral("alerts/seen"), now());
    emit logChanged();
}

void Alerts::clearLog()
{
    QSettings().setValue(QStringLiteral("alerts/cleared"), now());
    emit logChanged();
}

void Alerts::record(const Alert &a)
{
    const qint64 cleared = QSettings().value(QStringLiteral("alerts/cleared")).toLongLong();
    m_log.removeIf([&](const QVariant &v) { return v.toMap().value(QStringLiteral("time")).toLongLong() <= cleared; });
    m_log.prepend(QVariantMap{ { QStringLiteral("time"), double(now()) }, { QStringLiteral("kind"), a.kind }, { QStringLiteral("title"), a.title },
                               { QStringLiteral("text"), a.text }, { QStringLiteral("page"), a.page }, { QStringLiteral("detail"), a.detail },
                               { QStringLiteral("icon"), a.icon } });
    while (m_log.size() > kLog)
        m_log.removeLast();
    emit logChanged();
}

// ---- Sending ----

void Alerts::send(const Alert &a, const std::function<void(const QString &)> &done)
{
    QStringList actions{ QStringLiteral("default"), tr("Show") };
    const bool program = a.kind == QLatin1String("program");
    if (program)
        actions << QStringLiteral("ignore") << tr("Not for this program");
    QVariantMap hints{ { QStringLiteral("desktop-entry"), QStringLiteral("mittari") },
                       { QStringLiteral("urgency"), QVariant::fromValue(uchar(a.urgent ? 2 : 1)) } };
    QDBusMessage m = QDBusMessage::createMethodCall(kNotify, kNotifyPath, kNotify, QStringLiteral("Notify"));
    // The text may contain simple HTML, so anything that looks like it has to be escaped
    m.setArguments({ QStringLiteral("Mittari"), uint(0), a.icon.isEmpty() ? QStringLiteral("mittari") : a.icon, a.title,
                     a.text.toHtmlEscaped(), actions, hints, -1 });
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, 10000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, a, done, program] {
        w->deleteLater();
        const QDBusMessage r = w->reply();
        if (r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty())
            m_sent.insert(r.arguments().first().toUInt(), { a.page, a.detail, program ? a.detail : QString() });
        if (done)
            done(r.type() == QDBusMessage::ErrorMessage ? r.errorMessage() : QString());
    });
}

void Alerts::test()
{
    send({ QStringLiteral("test"), tr("Alerts work"), tr("This is what one looks like. Clicking it opens Mittari."), QStringLiteral("overview"), {}, {} },
         [this](const QString &error) {
             if (!error.isEmpty())
                 emit testFailed(error);
         });
}

// The token comes just before the click it belongs to
void Alerts::activationToken(const QDBusMessage &m)
{
    if (m.arguments().size() >= 2 && m_sent.contains(m.arguments().at(0).toUInt()))
        m_token = m.arguments().at(1).toString();
}

void Alerts::actionInvoked(const QDBusMessage &m)
{
    if (m.arguments().size() < 2)
        return;
    const auto it = m_sent.constFind(m.arguments().at(0).toUInt());
    if (it == m_sent.constEnd())
        return; // another program's
    const Sent s = *it;
    const QString token = std::exchange(m_token, QString());
    if (m.arguments().at(1).toString() == QLatin1String("ignore")) {
        ignore(s.program, true);
        return;
    }
    if (!m_background) {
        Open(s.page, s.detail, token);
        return;
    }
    // The recorder: hand it to the window, or open one
    QDBusMessage open = QDBusMessage::createMethodCall(kWindow, QStringLiteral("/"), kWindow, QStringLiteral("Open"));
    open.setArguments({ s.page, s.detail, token });
    open.setAutoStartService(false);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(open, 3000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, s, token] {
        w->deleteLater();
        if (w->reply().type() == QDBusMessage::ReplyMessage)
            return;
        // As a unit of its own: a child of the recorder's service would end along with it
        QStringList args{ QStringLiteral("--user"), QStringLiteral("--collect"), QStringLiteral("--quiet"),
                          QStringLiteral("--description=Mittari") };
        if (!token.isEmpty())
            args << QStringLiteral("--setenv=XDG_ACTIVATION_TOKEN=") + token;
        args << QStringLiteral("--") << nix::ownProgram() << QStringLiteral("--") + s.page;
        if (!s.detail.isEmpty())
            args << QStringLiteral("--show=") + s.detail;
        QProcess::startDetached(nix::tool(QStringLiteral("systemd-run")), args);
    });
}

void Alerts::Open(const QString &page, const QString &detail, const QString &token)
{
    if (!token.isEmpty())
        qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8()); // Qt uses it when the window asks to come to the front
    emit openRequested(page, detail);
}

// ---- Checking ----

bool Alerts::lock()
{
    if (m_lock >= 0)
        return true;
    if (!QDir().mkpath(m_dir))
        return false;
    m_lock = ::open(QFile::encodeName(m_dir + QStringLiteral("/alerts.lock")).constData(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (m_lock >= 0 && ::flock(m_lock, LOCK_EX | LOCK_NB) != 0) {
        ::close(m_lock);
        m_lock = -1;
    }
    if (m_lock < 0)
        return false;
    // What the one before us had reported
    m_states.clear();
    m_loadedStates = false;
    load();
    m_loadedStates = true;
    return true;
}

bool Alerts::active()
{
    if (option(QStringLiteral("enabled")).toBool())
        return lock();
    m_slices.clear();
    return false;
}

void Alerts::rule(const QString &key, bool bad, bool over, qint64 hold, const std::function<Alert()> &make)
{
    const qint64 t = now();
    if (!bad && !m_states.contains(key))
        return;
    State &s = m_states[key];
    if (bad) {
        s.calm = 0;
        if (s.since == 0)
            s.since = t;
        if (s.reported || t - s.since < hold / pace() || (s.sent > 0 && t - s.sent < kAgain / pace()))
            return;
        s.reported = true;
        s.sent = t;
        const Alert a = make();
        record(a);
        save();
        send(a);
        return;
    }
    s.since = 0;
    if (!over)
        return;
    if (s.calm == 0)
        s.calm = t;
    if (s.reported && t - s.calm >= kCalm / pace()) {
        s.reported = false;
        save();
    }
}

void Alerts::check(const Now &n)
{
    const qint64 t = now();
    // Asleep or paused in between: nothing has lasted that long
    if (m_lastCheck > 0 && (t - m_lastCheck > 90000 || t < m_lastCheck)) {
        m_slices.clear();
        for (State &s : m_states)
            s.since = 0;
    }
    m_lastCheck = t;
    const QVariantMap o = options();
    auto on = [&](const char *k) { return o.value(QLatin1String(k)).toBool(); };
    auto number = [&](const char *k) { return o.value(QLatin1String(k)).toDouble(); };

    // The program using most, to say what's behind the rest
    auto most = [&](auto value) {
        QString name;
        double best = 0;
        for (auto it = n.programs.cbegin(); it != n.programs.cend(); ++it)
            if (value(*it) > best) {
                best = value(*it);
                name = it.key();
            }
        return QPair<QString, double>(name, best);
    };
    const auto busiest = [&] { return most([](const Program &p) { return p.cpu; }); };

    // ---- A program that keeps the processor busy ----
    if (on("program")) {
        Slice slice{ n.seconds, {} };
        for (auto it = n.programs.cbegin(); it != n.programs.cend(); ++it)
            if (it->cpu >= 1)
                slice.cpu.insert(it.key(), it->cpu);
        m_slices.push_back(slice);
        const double wanted = number("programMinutes") * 60 / pace(), limit = number("programPercent");
        double seconds = 0;
        for (const Slice &s : m_slices)
            seconds += s.seconds;
        while (m_slices.size() > 1 && seconds - m_slices.front().seconds >= wanted) {
            seconds -= m_slices.front().seconds;
            m_slices.pop_front();
        }
        QHash<QString, double> average;
        for (const Slice &s : m_slices)
            for (auto it = s.cpu.cbegin(); it != s.cpu.cend(); ++it)
                average[it.key()] += it.value() * s.seconds / seconds;
        const QStringList ignored = o.value(QStringLiteral("ignored")).toStringList();
        QSet<QString> names;
        for (auto it = average.cbegin(); it != average.cend(); ++it)
            names.insert(it.key());
        for (auto it = m_states.cbegin(); it != m_states.cend(); ++it)
            if (it.key().startsWith(QLatin1String("program:")))
                names.insert(it.key().mid(8));
        for (const QString &name : std::as_const(names)) {
            const Program p = n.programs.value(name);
            const double avg = average.value(name);
            const bool bad = seconds >= wanted && avg >= limit && p.cpu >= limit / 2 && !ignored.contains(name) && (!p.game || on("programGames"));
            rule(QStringLiteral("program:") + name, bad, avg < limit * 0.7, 0, [&]() -> Alert {
                const int minutes = o.value(QStringLiteral("programMinutes")).toInt();
                return { QStringLiteral("program"), tr("%1 keeps the processor busy").arg(name),
                         minutes == 1 ? tr("It used %1 % of the processor over the last minute.").arg(qRound(avg))
                                      : tr("It used %1 % of the processor over the last %2 minutes.").arg(qRound(avg)).arg(minutes),
                         QStringLiteral("processes"), name, p.icon };
            });
        }
    } else {
        m_slices.clear();
    }

    // ---- Memory ----
    if (on("memory")) {
        const double limit = number("memoryPercent");
        rule(QStringLiteral("memory"), n.memoryPercent >= limit, n.memoryPercent < limit - 5, 30000, [&]() -> Alert {
            const auto top = most([](const Program &p) { return p.memory; });
            QString text = tr("%1 % is in use.").arg(qRound(n.memoryPercent));
            if (!top.first.isEmpty())
                text += QLatin1Char(' ') + tr("%1 uses the most, %2.").arg(top.first, n.bytes(top.second));
            return { QStringLiteral("memory"), tr("Memory is almost full"), text, QStringLiteral("memory"), {}, {}, true };
        });
    }

    // ---- Heat ----
    if (on("cpuHeat") && n.cpuTemperature >= 0) {
        const double limit = number("cpuDegrees");
        rule(QStringLiteral("heat:cpu"), n.cpuTemperature >= limit, n.cpuTemperature < limit - 5, 60000, [&]() -> Alert {
            const auto top = busiest();
            QString text = tr("It has been at %1 or more for a minute.").arg(degrees(limit));
            if (top.second >= 5)
                text += QLatin1Char(' ') + tr("%1 is using it the most.").arg(top.first);
            return { QStringLiteral("heat"), tr("The processor is hot"), text, QStringLiteral("cpu"), {}, {} };
        });
    }
    if (on("gpuHeat")) {
        const double limit = number("gpuDegrees");
        for (const auto &[name, temperature] : n.gpus)
            if (temperature >= 0)
                rule(QStringLiteral("heat:") + name, temperature >= limit, temperature < limit - 5, 60000, [&, name = name]() -> Alert {
                    return { QStringLiteral("heat"), tr("The graphics card is hot"), tr("%1 has been at %2 or more for a minute.").arg(name, degrees(limit)),
                             QStringLiteral("gpu"), {}, {} };
                });
    }

    // ---- Drives ----
    if (on("space")) {
        const double limit = number("spacePercent");
        const QStringList hidden = QSettings().value(QStringLiteral("hiddenDisks")).toStringList();
        for (const QVariant &v : n.volumes) {
            const QVariantMap m = v.toMap();
            const double total = m.value(QStringLiteral("total")).toDouble(), used = m.value(QStringLiteral("used")).toDouble();
            const QString mount = m.value(QStringLiteral("mount")).toString(), disk = m.value(QStringLiteral("disk")).toString();
            // Read-only ones are images, which are always full
            if (total <= 0 || hidden.contains(disk) || m.value(QStringLiteral("readOnly")).toBool())
                continue;
            const double percent = 100 * used / total;
            rule(QStringLiteral("space:") + mount, percent >= limit, percent < limit - 1, 30000, [&]() -> Alert {
                return { QStringLiteral("space"), mount == QLatin1String("/") ? tr("The system drive is almost full") : tr("%1 is almost full").arg(mount),
                         tr("%1 of %2 is free.").arg(n.bytes(total - used), n.bytes(total)), QStringLiteral("disks"), disk, {} };
            });
        }
    }
    if (on("health"))
        for (auto it = n.health.cbegin(); it != n.health.cend(); ++it) {
            const QString status = it->value(QStringLiteral("status")).toString();
            for (const QString &s : { QStringLiteral("warning"), QStringLiteral("failing") })
                rule(QStringLiteral("health:%1:%2").arg(it.key(), s), status == s, status == QLatin1String("good"), 0, [&]() -> Alert {
                    const QString model = n.models.value(it.key(), it.key());
                    const bool failing = s == QLatin1String("failing");
                    const QStringList problems = it->value(QStringLiteral("problems")).toStringList();
                    return { QStringLiteral("health"), failing ? tr("%1 is failing").arg(model) : tr("Keep an eye on %1").arg(model),
                             (problems.isEmpty() ? QString() : problems.join(QStringLiteral(". ")) + QStringLiteral(". "))
                                 + (failing ? tr("Copy what's on it somewhere safe now.") : tr("Make sure what's on it is backed up.")),
                             QStringLiteral("disks"), it.key(), {}, failing };
                });
        }

    if (on("services") && t - m_lastServices >= kServices / pace() && Systemd::present()) {
        m_lastServices = t;
        checkServices();
    }
}

void Alerts::checkServices()
{
    for (const bool user : { false, true }) {
        QDBusConnection bus = user ? QDBusConnection::sessionBus() : QDBusConnection::systemBus();
        QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.systemd1"), QStringLiteral("/org/freedesktop/systemd1"),
                                                        QStringLiteral("org.freedesktop.systemd1.Manager"), QStringLiteral("ListUnitsFiltered"));
        m.setArguments({ QStringList{ QStringLiteral("failed") } });
        auto *w = new QDBusPendingCallWatcher(bus.asyncCall(m, 10000), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, user] {
            w->deleteLater();
            if (w->reply().type() == QDBusMessage::ReplyMessage)
                gotFailed(user, w->reply());
        });
    }
}

void Alerts::gotFailed(bool user, const QDBusMessage &reply)
{
    if (reply.arguments().isEmpty() || m_lock < 0)
        return;
    const QString scope = user ? QStringLiteral("user") : QStringLiteral("system"), prefix = QStringLiteral("service:%1:").arg(scope);
    const qint64 t = now();
    QHash<QString, QString> failed; // name → description
    const auto arg = reply.arguments().first().value<QDBusArgument>();
    arg.beginArray();
    while (!arg.atEnd()) {
        QString name, description, load, active, sub, following, job;
        QDBusObjectPath unit, jobPath;
        uint jobId = 0;
        arg.beginStructure();
        arg >> name >> description >> load >> active >> sub >> following >> unit >> jobId >> job >> jobPath;
        arg.endStructure();
        if (name.endsWith(QLatin1String(".service")))
            failed.insert(name, description);
    }
    arg.endArray();

    bool changed = false;
    QStringList fresh;
    for (auto it = failed.cbegin(); it != failed.cend(); ++it) {
        State &s = m_states[prefix + it.key()];
        // One that keeps being restarted and failing isn't news each time
        if (!s.reported && (s.sent == 0 || t - s.sent >= kAgain / pace())) {
            s.sent = t;
            fresh << it.key();
        }
        changed = changed || !s.reported;
        s.reported = true;
    }
    for (auto it = m_states.begin(); it != m_states.end(); ++it)
        if (it->reported && it.key().startsWith(prefix) && !failed.contains(it.key().mid(prefix.size()))) {
            it->reported = false;
            changed = true;
        }
    if (!fresh.isEmpty()) {
        fresh.sort(Qt::CaseInsensitive);
        Alert a{ QStringLiteral("service"), {}, {}, QStringLiteral("services"), {}, {} };
        if (fresh.size() == 1) {
            a.title = tr("%1 has failed").arg(fresh.first().chopped(8));
            a.text = failed.value(fresh.first());
            a.detail = scope + QLatin1Char(':') + fresh.first();
        } else {
            QStringList names;
            for (const QString &f : std::as_const(fresh))
                names << f.chopped(8);
            a.title = tr("%1 services have failed").arg(fresh.size());
            a.text = names.join(QStringLiteral(", "));
        }
        record(a);
        send(a);
    }
    if (changed)
        save();
}
