#include "startup.h"

#include "appindex.h"
#include "systemd.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QFileInfo>
#include <QSet>

#include <algorithm>

namespace {

const QString kService = QStringLiteral("org.freedesktop.systemd1");
const QString kPath = QStringLiteral("/org/freedesktop/systemd1");
const QString kManager = QStringLiteral("org.freedesktop.systemd1.Manager");
const QString kUnit = QStringLiteral("org.freedesktop.systemd1.Unit");
const QString kProperties = QStringLiteral("org.freedesktop.DBus.Properties");
constexpr int kAtOnce = 24; // questions; the bus only allows so many unanswered ones

void ask(QObject *owner, QDBusConnection bus, const QString &path, const QString &iface, const QString &method, const QVariantList &args,
         std::function<void(const QDBusMessage &)> done)
{
    QDBusMessage m = QDBusMessage::createMethodCall(kService, path, iface, method);
    m.setArguments(args);
    auto *w = new QDBusPendingCallWatcher(bus.asyncCall(m, 10000), owner);
    QObject::connect(w, &QDBusPendingCallWatcher::finished, owner, [w, done] {
        w->deleteLater();
        done(w->reply());
    });
}

QVariantMap mapOf(const QDBusMessage &m)
{
    if (m.type() != QDBusMessage::ReplyMessage || m.arguments().isEmpty())
        return {};
    return qdbus_cast<QVariantMap>(m.arguments().first().value<QDBusArgument>());
}

// What's worth knowing about the usual suspects
QString hintFor(const QString &name)
{
    if (name.endsWith(QLatin1String("-wait-online.service")))
        return QObject::tr("Waits until the network is up. Most computers can do without it, unless something like a network drive needs it.");
    if (name == QLatin1String("plymouth-quit-wait.service"))
        return QObject::tr("Waits for the login screen to take over from the boot picture. It isn't slow itself.");
    if (name == QLatin1String("systemd-udev-settle.service"))
        return QObject::tr("Waits until every device has been found. Hardly anything needs that any more.");
    if (name == QLatin1String("ldconfig.service") || name == QLatin1String("systemd-hwdb-update.service"))
        return QObject::tr("Only runs after an update.");
    if (name == QLatin1String("docker.service"))
        return QObject::tr("It can start when it's first used instead: turn this one off and docker.socket on.");
    return {};
}

} // namespace

Startup::Startup(QObject *parent)
    : QObject(parent)
{
    m_boot = { { QStringLiteral("state"), QString() } };
    // Editors write a file in several steps
    m_changed.setSingleShot(true);
    m_changed.setInterval(300);
    connect(&m_changed, &QTimer::timeout, this, [this] {
        if (m_active)
            readPrograms();
    });
    connect(&m_watch, &QFileSystemWatcher::directoryChanged, &m_changed, qOverload<>(&QTimer::start));
    connect(&m_watch, &QFileSystemWatcher::fileChanged, &m_changed, qOverload<>(&QTimer::start));
}

void Startup::setActive(bool a)
{
    if (a == m_active)
        return;
    m_active = a;
    emit activeChanged();
    if (!a)
        return;
    readPrograms();
    const QString state = m_boot.value(QStringLiteral("state")).toString();
    if (Systemd::present() && state != QLatin1String("ready") && state != QLatin1String("loading"))
        readBoot();
}

// ---- Programs ----

void Startup::readPrograms()
{
    m_entries = autostart::entries();
    m_compositor = autostart::compositor();

    m_programs.clear();
    for (const auto &e : std::as_const(m_entries)) {
        const auto *app = AppIndex::instance().forCommand(e.exec);
        m_programs << QVariantMap{ { QStringLiteral("id"), e.id }, { QStringLiteral("name"), e.name },
                                   { QStringLiteral("icon"), !e.icon.isEmpty() ? e.icon : app ? app->icon : QString() },
                                   { QStringLiteral("detail"), e.comment.isEmpty() ? e.exec : e.comment }, { QStringLiteral("on"), e.on },
                                   { QStringLiteral("own"), e.systemFile.isEmpty() }, { QStringLiteral("notHere"), e.notHere } };
    }
    m_commands.clear();
    bool dex = false;
    QStringList files;
    for (const auto &c : std::as_const(m_compositor.commands)) {
        const auto *app = AppIndex::instance().forCommand(c.command);
        const QString program = QFileInfo(AppIndex::program(c.command)).fileName();
        dex = dex || program == QLatin1String("dex") || program == QLatin1String("dex-autostart") || c.command.contains(QLatin1String("xdg-desktop-autostart.target"));
        m_commands << QVariantMap{ { QStringLiteral("title"), app ? app->name : !program.isEmpty() ? program : c.command.section(QLatin1Char(' '), 0, 0) },
                                   { QStringLiteral("icon"), app ? app->icon : QString() }, { QStringLiteral("command"), c.command },
                                   { QStringLiteral("file"), c.file }, { QStringLiteral("line"), c.line } };
        files << c.file;
    }

    // Kept up to date while the page shows
    const QStringList old = m_watch.files() + m_watch.directories();
    if (!old.isEmpty())
        m_watch.removePaths(old);
    files << m_compositor.file << autostart::folders();
    files.removeDuplicates();
    files.removeIf([](const QString &f) { return f.isEmpty() || !QFileInfo::exists(f); });
    if (!files.isEmpty())
        m_watch.addPaths(files);

    if (dex || autostart::desktopStartsEntries()) {
        m_started = QStringLiteral("yes");
    } else if (m_started.isEmpty() && Systemd::present()) {
        // The other way is a target of systemd's, which niri's session and uwsm start
        ask(this, QDBusConnection::sessionBus(), kPath, kManager, QStringLiteral("GetUnit"), { QStringLiteral("xdg-desktop-autostart.target") },
            [this](const QDBusMessage &r) {
                if (r.type() == QDBusMessage::ErrorMessage) {
                    // Not even loaded, if there's a systemd to say so
                    if (r.errorName() == QLatin1String("org.freedesktop.systemd1.NoSuchUnit")) {
                        m_started = QStringLiteral("no");
                        emit programsChanged();
                    }
                    return;
                }
                ask(this, QDBusConnection::sessionBus(), r.arguments().value(0).value<QDBusObjectPath>().path(), kProperties, QStringLiteral("Get"),
                    { kUnit, QStringLiteral("ActiveState") }, [this](const QDBusMessage &p) {
                        if (p.type() != QDBusMessage::ReplyMessage || p.arguments().isEmpty())
                            return;
                        const QString state = p.arguments().first().value<QDBusVariant>().variant().toString();
                        m_started = state == QLatin1String("active") ? QStringLiteral("yes") : QStringLiteral("no");
                        emit programsChanged();
                    });
            });
    }
    emit programsChanged();
}

QString Startup::setOn(const QString &id, bool on)
{
    for (const auto &e : std::as_const(m_entries))
        if (e.id == id) {
            const QString error = autostart::setOn(e, on);
            readPrograms();
            return error;
        }
    return tr("It isn't there any more.");
}

// ---- The boot ----

void Startup::readBoot()
{
    m_boot[QStringLiteral("state")] = QStringLiteral("loading");
    emit bootChanged();
    ask(this, QDBusConnection::systemBus(), kPath, kProperties, QStringLiteral("GetAll"), { kManager }, [this](const QDBusMessage &r) {
        const QVariantMap p = mapOf(r);
        auto at = [&](const char *key) { return double(p.value(QLatin1String(key)).toULongLong()); };
        m_finish = at("FinishTimestampMonotonic");
        if (p.isEmpty() || m_finish <= 0) {
            m_boot = { { QStringLiteral("state"), p.isEmpty() ? QString() : QStringLiteral("running") } };
            emit bootChanged();
            return;
        }
        // The firmware and the boot loader come before the kernel's clock starts, so theirs
        // count backwards from there. Only UEFI computers tell.
        const double firmware = at("FirmwareTimestampMonotonic"), loader = at("LoaderTimestampMonotonic");
        const double initrd = at("InitRDTimestampMonotonic"), userspace = at("UserspaceTimestampMonotonic");
        // In a container the kernel was there long before, and has no part in it
        const bool kernel = at("KernelTimestamp") > 0;
        QVariantList stages;
        auto stage = [&](const char *key, double us) {
            if (us > 0)
                stages << QVariantMap{ { QStringLiteral("key"), QString::fromLatin1(key) }, { QStringLiteral("seconds"), us / 1e6 } };
        };
        stage("firmware", kernel && firmware > 0 ? firmware - loader : 0);
        stage("loader", kernel ? loader : 0);
        stage("kernel", !kernel ? 0 : initrd > 0 ? initrd : userspace);
        stage("initrd", kernel && initrd > 0 ? userspace - initrd : 0);
        stage("services", m_finish - userspace);
        double total = 0;
        for (const QVariant &s : std::as_const(stages))
            total += s.toMap().value(QStringLiteral("seconds")).toDouble();
        m_boot = { { QStringLiteral("state"), QStringLiteral("loading") }, { QStringLiteral("stages"), stages }, { QStringLiteral("total"), total },
                   { QStringLiteral("began"), (kernel ? at("KernelTimestamp") - std::max(firmware, loader) : at("UserspaceTimestamp")) / 1000 } };
        emit bootChanged();
        readUnits();
    });
}

void Startup::readUnits()
{
    ask(this, QDBusConnection::systemBus(), kPath, kManager, QStringLiteral("ListUnits"), {}, [this](const QDBusMessage &r) {
        m_units.clear();
        m_toAsk.clear();
        if (r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty()) {
            const auto arg = r.arguments().first().value<QDBusArgument>();
            arg.beginArray();
            while (!arg.atEnd()) {
                QString name, description, load, active, sub, following, job;
                QDBusObjectPath unit, jobPath;
                uint jobId = 0;
                arg.beginStructure();
                arg >> name >> description >> load >> active >> sub >> following >> unit >> jobId >> job >> jobPath;
                arg.endStructure();
                static const QStringList kinds{ QStringLiteral("service"), QStringLiteral("mount"), QStringLiteral("swap"),
                                                QStringLiteral("target"), QStringLiteral("socket"), QStringLiteral("path"), QStringLiteral("timer") };
                if (load != QLatin1String("loaded") || !kinds.contains(name.section(QLatin1Char('.'), -1)))
                    continue;
                Unit u;
                u.name = name;
                u.description = description;
                u.path = unit.path();
                m_units.insert(name, u);
                m_toAsk << name;
            }
            arg.endArray();
        }
        if (m_toAsk.isEmpty())
            finish();
        for (int i = 0; i < kAtOnce; ++i)
            askNext();
    });
}

void Startup::askNext()
{
    if (m_toAsk.isEmpty())
        return;
    const QString name = m_toAsk.takeLast();
    ++m_asking;
    ask(this, QDBusConnection::systemBus(), m_units.value(name).path, kProperties, QStringLiteral("GetAll"), { kUnit }, [this, name](const QDBusMessage &r) {
        --m_asking;
        const QVariantMap p = mapOf(r);
        auto at = [&](const char *key) { return double(p.value(QLatin1String(key)).toULongLong()); };
        Unit &u = m_units[name];
        u.after = p.value(QStringLiteral("After")).toStringList();
        // As systemd-analyze has it: from starting to being ready, or to having ended for
        // one that does its work and is gone
        const double began = at("InactiveExitTimestampMonotonic"), active = at("ActiveEnterTimestampMonotonic"), ended = at("InactiveEnterTimestampMonotonic");
        const double ready = active >= began ? active : ended >= began ? ended : 0;
        if (began > 0 && ready > 0 && ready <= m_finish) { // later ones aren't part of the boot
            u.began = began;
            u.ready = ready;
            u.seconds = (ready - began) / 1e6;
        } else if (began == 0 && active > 0 && active <= m_finish) {
            u.ready = active;
        }
        if (!m_toAsk.isEmpty())
            askNext();
        else if (m_asking == 0)
            finish();
    });
}

void Startup::finish()
{
    // Back from the end: whichever unit was ready last of those the next one had to wait for
    QSet<QString> chain;
    QString at = m_units.value(QStringLiteral("graphical.target")).ready > 0 ? QStringLiteral("graphical.target") : QStringLiteral("multi-user.target");
    while (!at.isEmpty() && !chain.contains(at)) {
        chain.insert(at);
        const Unit &u = m_units[at];
        QString last;
        double ready = 0;
        for (const QString &a : u.after) {
            const auto it = m_units.constFind(a);
            if (it != m_units.constEnd() && it->ready > ready && it->ready <= u.ready && !chain.contains(a)) {
                last = a;
                ready = it->ready;
            }
        }
        at = last;
    }

    QList<Unit> units;
    for (const Unit &u : std::as_const(m_units)) {
        const QString kind = u.name.section(QLatin1Char('.'), -1);
        if (u.seconds >= 0.01 && (kind == QLatin1String("service") || kind == QLatin1String("mount") || kind == QLatin1String("swap")))
            units << u;
    }
    std::sort(units.begin(), units.end(), [](const Unit &a, const Unit &b) { return a.seconds > b.seconds; });
    m_slowest.clear();
    for (const Unit &u : std::as_const(units)) {
        if (m_slowest.size() >= 40)
            break;
        m_slowest << QVariantMap{ { QStringLiteral("name"), u.name },
                                  { QStringLiteral("title"), u.name.endsWith(QLatin1String(".service")) ? u.name.chopped(8) : u.description },
                                  { QStringLiteral("description"), u.name.endsWith(QLatin1String(".service")) ? u.description : u.name },
                                  { QStringLiteral("seconds"), u.seconds }, { QStringLiteral("waited"), chain.contains(u.name) },
                                  { QStringLiteral("hint"), hintFor(u.name) } };
    }
    m_units.clear();
    m_boot[QStringLiteral("state")] = QStringLiteral("ready");
    emit bootChanged();
}
