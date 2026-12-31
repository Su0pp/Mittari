#include "services.h"

#include "nix.h"
#include "sysfs.h"

#include <QDateTime>
#include <QSet>

#include <algorithm>
#include <csignal>
#include <cstring>
#include <limits>

namespace {

QString titleOf(const QString &name)
{
    return name.endsWith(QLatin1String(".service")) ? name.chopped(8) : name;
}

// One word for how it is, used for colours and sorting
QString stateOf(const Systemd::Unit &u)
{
    if (u.active == QLatin1String("failed")) return QStringLiteral("failed");
    if (u.sub == QLatin1String("auto-restart")) return QStringLiteral("changing");
    if (u.active == QLatin1String("active")) return u.sub == QLatin1String("exited") ? QStringLiteral("done") : QStringLiteral("running");
    if (u.active == QLatin1String("inactive")) return QStringLiteral("stopped");
    return QStringLiteral("changing");
}

QString stateText(const Systemd::Unit &u)
{
    if (u.active == QLatin1String("failed")) return QObject::tr("Failed");
    if (u.sub == QLatin1String("auto-restart")) return QObject::tr("Restarting");
    if (u.active == QLatin1String("active")) return u.sub == QLatin1String("exited") ? QObject::tr("Finished") : QObject::tr("Running");
    if (u.active == QLatin1String("activating")) return QObject::tr("Starting");
    if (u.active == QLatin1String("deactivating")) return QObject::tr("Stopping");
    if (u.active == QLatin1String("reloading")) return QObject::tr("Reloading");
    if (u.load == QLatin1String("masked")) return QObject::tr("Blocked");
    return QObject::tr("Stopped");
}

bool startsAtBoot(const Systemd::Unit &u) { return u.fileState.startsWith(QLatin1String("enabled")); }

// Can "start at boot" be switched? The others are started by something else, or generated.
bool canToggle(const QString &s)
{
    return s.startsWith(QLatin1String("enabled")) || s == QLatin1String("disabled") || s.startsWith(QLatin1String("linked"));
}

QString bootText(const QString &s)
{
    if (s.startsWith(QLatin1String("enabled"))) return QObject::tr("Yes");
    if (s == QLatin1String("disabled") || s.startsWith(QLatin1String("linked"))) return QObject::tr("No");
    if (s == QLatin1String("static") || s == QLatin1String("indirect")) return QObject::tr("When needed");
    if (s.startsWith(QLatin1String("masked"))) return QObject::tr("Blocked");
    if (s == QLatin1String("generated")) return QObject::tr("Generated");
    return QStringLiteral("–");
}

int stateOrder(const QString &s)
{
    static const QStringList order = { QStringLiteral("failed"), QStringLiteral("changing"), QStringLiteral("running"),
                                       QStringLiteral("done"), QStringLiteral("stopped") };
    return int(order.indexOf(s));
}

int bootOrder(const QString &s)
{
    return s.startsWith(QLatin1String("enabled")) ? 0 : canToggle(s) ? 1 : s.startsWith(QLatin1String("masked")) ? 3 : 2;
}

// Unset numbers are the largest possible one
double number(const QVariantMap &p, const char *key)
{
    const QVariant v = p.value(QLatin1String(key));
    if (!v.isValid())
        return -1;
    const quint64 n = v.toULongLong();
    return n == std::numeric_limits<quint64>::max() ? -1 : double(n);
}

// Why it failed, in words
QString whyFailed(const QVariantMap &p)
{
    const QString r = p.value(QStringLiteral("Result")).toString();
    const int status = p.value(QStringLiteral("ExecMainStatus")).toInt();
    if (r == QLatin1String("exit-code")) {
        if (status == 203) return QObject::tr("Its program couldn't be started: it's missing or not executable.");
        if (status == 217) return QObject::tr("The user it should run as doesn't exist.");
        return status > 0 ? QObject::tr("It ended with an error (exit code %1).").arg(status) : QObject::tr("It ended with an error.");
    }
    if (r == QLatin1String("signal")) return QObject::tr("It was ended by a signal (%1).").arg(QString::fromLatin1(strsignal(status)));
    if (r == QLatin1String("core-dump")) return QObject::tr("It crashed (%1).").arg(QString::fromLatin1(strsignal(status)));
    if (r == QLatin1String("timeout")) return QObject::tr("It took too long to start or stop.");
    if (r == QLatin1String("oom-kill")) return QObject::tr("It was ended because memory ran out.");
    if (r == QLatin1String("start-limit-hit")) return QObject::tr("It failed several times in a row, so systemd stopped trying.");
    if (r == QLatin1String("watchdog")) return QObject::tr("It stopped responding.");
    if (r == QLatin1String("protocol")) return QObject::tr("It never reported that it was ready.");
    if (r == QLatin1String("resources")) return QObject::tr("systemd couldn't set up what it needs to run.");
    return QObject::tr("Its log may say why.");
}

} // namespace

Services::Services(QObject *parent)
    : QAbstractListModel(parent)
    , m_available(Systemd::present())
    , m_system(false, this)
    , m_user(true, this)
    , m_scope(&m_system)
{
    m_timer.setInterval(2500);
    connect(&m_timer, &QTimer::timeout, this, [this] {
        m_scope->refresh();
        readSelected();
    });
    for (Systemd *s : { &m_system, &m_user }) {
        connect(s, &Systemd::changed, this, [this, s] {
            if (s == m_scope) {
                rebuild(true);
                updateSelected();
            }
            if (m_system.loaded() && m_user.loaded())
                emit listed();
        });
        connect(s, &Systemd::finished, this, [this, s](const QString &verb, const QString &name, const QString &error) {
            if (error.isEmpty() && (verb == QLatin1String("start") || verb == QLatin1String("restart"))) {
                // For most services "started" only means the program was launched: look
                // again in a moment, in case it gave up at once
                QTimer::singleShot(900, this, [this, s, verb, name] {
                    const Systemd::Unit u = s->units().value(name);
                    const bool gaveUp = u.active == QLatin1String("failed") || u.sub == QLatin1String("auto-restart");
                    emit finished(verb, titleOf(name), gaveUp ? tr("It failed right after starting. Its log may say why.") : QString());
                });
                QTimer::singleShot(500, s, [s] { s->refresh(); });
            } else {
                emit finished(verb, titleOf(name), error);
            }
            if (s == m_scope && name == m_selectedName)
                readSelected();
        });
    }
}

int Services::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : count(); }

QHash<int, QByteArray> Services::roleNames() const
{
    // Not "state" or "name" alone where a delegate has its own property of that name
    return { { NameRole, "unit" }, { TitleRole, "title" }, { DescriptionRole, "description" }, { StateRole, "condition" },
             { StateTextRole, "stateText" }, { BootRole, "boot" }, { BootTextRole, "bootText" }, { BusyRole, "busy" } };
}

QVariant Services::data(const QModelIndex &index, int role) const
{
    const QString name = m_rows.value(index.row());
    const auto it = m_scope->units().constFind(name);
    const bool gone = it == m_scope->units().constEnd();
    switch (role) {
    case NameRole: return name;
    case TitleRole: return titleOf(name);
    case DescriptionRole: return gone ? QString() : it->description;
    case StateRole: return gone ? QStringLiteral("stopped") : stateOf(*it);
    case StateTextRole: return gone ? QString() : stateText(*it);
    case BootRole: return !gone && startsAtBoot(*it);
    case BootTextRole: return gone ? QString() : bootText(it->fileState);
    case BusyRole: return !m_scope->busy(name).isEmpty();
    }
    return {};
}

void Services::setActive(bool a)
{
    if (a == m_active || !m_available)
        return;
    m_active = a;
    m_system.setWatching(a);
    m_user.setWatching(a);
    if (a) {
        m_scope->refresh();
        m_timer.start();
        readSelected();
    } else {
        m_timer.stop();
    }
    followLog();
    emit activeChanged();
}

void Services::setScope(const QString &s)
{
    Systemd *next = s == QLatin1String("user") ? &m_user : &m_system;
    if (next == m_scope)
        return;
    select({});
    m_scope = next;
    rebuild(false);
    emit viewChanged();
    if (m_active)
        m_scope->refresh();
}

void Services::setShow(const QString &s)
{
    if (s == m_show)
        return;
    m_show = s;
    rebuild(false);
    emit viewChanged();
}

void Services::setFilterText(const QString &t)
{
    if (t == m_filter)
        return;
    m_filter = t;
    rebuild(false);
    emit viewChanged();
}

void Services::sortBy(const QString &key)
{
    m_desc = key == m_sortKey && !m_desc;
    m_sortKey = key;
    rebuild(false);
    emit viewChanged();
}

bool Services::matches(const Systemd::Unit &u, const QString &show) const
{
    if (show == QLatin1String("running")) return stateOf(u) == QLatin1String("running") || stateOf(u) == QLatin1String("changing");
    if (show == QLatin1String("failed")) return u.active == QLatin1String("failed");
    if (show == QLatin1String("boot")) return startsAtBoot(u);
    return true;
}

void Services::rebuild(bool keepRows)
{
    const auto &units = m_scope->units();
    QVariantMap counts;
    for (const char *k : { "all", "running", "failed", "boot" }) {
        const QString key = QString::fromLatin1(k);
        counts.insert(key, int(std::count_if(units.begin(), units.end(), [&](const auto &u) { return matches(u, key); })));
    }
    m_counts = counts;

    QStringList rows;
    const QStringList words = m_filter.toLower().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (const Systemd::Unit &u : units) {
        // A service being changed stays put until that's over, so it doesn't vanish mid-click
        if (!matches(u, m_show) && !(keepRows && !m_scope->busy(u.name).isEmpty() && m_rows.contains(u.name)))
            continue;
        const QString text = (titleOf(u.name) + QLatin1Char(' ') + u.description).toLower();
        if (std::all_of(words.begin(), words.end(), [&](const QString &w) { return text.contains(w); }))
            rows << u.name;
    }
    std::sort(rows.begin(), rows.end(), [&](const QString &a, const QString &b) {
        const Systemd::Unit &x = *units.constFind(a), &y = *units.constFind(b);
        int d = 0;
        if (m_sortKey == QLatin1String("state"))
            d = stateOrder(stateOf(x)) - stateOrder(stateOf(y));
        else if (m_sortKey == QLatin1String("boot"))
            d = bootOrder(x.fileState) - bootOrder(y.fileState);
        if (d != 0)
            return m_desc ? d > 0 : d < 0;
        const bool byName = m_sortKey == QLatin1String("name");
        const QString s = titleOf(a), t = titleOf(b);
        return byName && m_desc ? sysfs::naturalLess(t, s) : sysfs::naturalLess(s, t);
    });

    if (!keepRows || m_rows.isEmpty()) {
        beginResetModel();
        m_rows = rows;
        endResetModel();
    } else if (rows != m_rows) {
        // Step by step, so the list keeps its place
        const QSet<QString> keep(rows.begin(), rows.end());
        for (int i = count() - 1; i >= 0; --i) {
            if (keep.contains(m_rows[i]))
                continue;
            beginRemoveRows({}, i, i);
            m_rows.removeAt(i);
            endRemoveRows();
        }
        for (int i = 0; i < rows.size(); ++i) {
            if (i < m_rows.size() && m_rows[i] == rows[i])
                continue;
            const int j = int(m_rows.indexOf(rows[i], i));
            if (j < 0) {
                beginInsertRows({}, i, i);
                m_rows.insert(i, rows[i]);
                endInsertRows();
            } else {
                beginMoveRows({}, j, j, {}, i);
                m_rows.move(j, i);
                endMoveRows();
            }
        }
    }
    if (!m_rows.isEmpty())
        emit dataChanged(index(0), index(count() - 1));
    emit countsChanged();
    emit selectedChanged(); // its row may have moved
}

void Services::load()
{
    if (!m_available)
        return;
    m_system.refresh();
    m_user.refresh();
}

QVariantList Services::all() const
{
    QVariantList out;
    for (const Systemd *s : { &m_system, &m_user })
        for (const Systemd::Unit &u : s->units())
            out << QVariantMap{ { QStringLiteral("name"), u.name }, { QStringLiteral("title"), titleOf(u.name) },
                                { QStringLiteral("description"), u.description }, { QStringLiteral("stateText"), stateText(u) },
                                { QStringLiteral("scope"), s->user() ? QStringLiteral("user") : QStringLiteral("system") } };
    return out;
}

void Services::reveal(const QString &scope, const QString &name)
{
    setScope(scope);
    setFilterText({});
    setShow(QStringLiteral("all"));
    select(name);
}

bool Services::vital(const QString &name) const
{
    static const QStringList list = {
        QStringLiteral("dbus"), QStringLiteral("dbus-broker"), QStringLiteral("systemd-logind"), QStringLiteral("systemd-journald"),
        QStringLiteral("systemd-udevd"), QStringLiteral("polkit"), QStringLiteral("display-manager"), QStringLiteral("sddm"),
        QStringLiteral("gdm"), QStringLiteral("lightdm"), QStringLiteral("greetd"), QStringLiteral("ly"), QStringLiteral("lxdm"),
        QStringLiteral("cosmic-greeter"), QStringLiteral("plasmalogin"), QStringLiteral("niri"), QStringLiteral("hyprland"),
        QStringLiteral("plasma-kwin_wayland"), QStringLiteral("seatd") };
    const QString t = titleOf(name), base = t.section(QLatin1Char('@'), 0, 0);
    static const QStringList templates = { QStringLiteral("user"), QStringLiteral("getty"), QStringLiteral("ly"),
                                           QStringLiteral("wayland-wm"), QStringLiteral("org.gnome.Shell") };
    return list.contains(t) || (t.contains(QLatin1Char('@')) && templates.contains(base));
}

void Services::select(const QString &name)
{
    if (name == m_selectedName)
        return;
    m_selectedName = name;
    m_properties.clear();
    m_cpu = -1;
    m_cpuAge.invalidate();
    ++m_question;
    updateSelected();
    emit selectedNameChanged();
    followLog();
    readSelected();
}

void Services::followLog()
{
    if (m_active && !m_selectedName.isEmpty())
        m_journal.follow(m_selectedName, m_scope->user());
    else
        m_journal.follow({}, false);
}

void Services::readSelected()
{
    if (!m_active || m_selectedName.isEmpty())
        return;
    const int question = m_question;
    m_scope->properties(m_selectedName, [this, question](const QVariantMap &p) {
        if (question != m_question)
            return;
        m_properties = p;
        // CPU use since the last time, from the time it has used altogether
        const double ns = number(p, "CPUUsageNSec");
        if (ns < 0) {
            m_cpu = -1;
            m_cpuAge.invalidate();
        } else if (!m_cpuAge.isValid() || m_cpuAge.elapsed() > 500) {
            if (m_cpuAge.isValid())
                m_cpu = std::max(0.0, (ns - double(m_cpuNs)) / (double(m_cpuAge.nsecsElapsed()) / 100));
            m_cpuNs = quint64(ns);
            m_cpuAge.start();
        }
        updateSelected();
    });
}

void Services::updateSelected()
{
    m_selected.clear();
    const auto it = m_scope->units().constFind(m_selectedName);
    if (!m_selectedName.isEmpty()) {
        Systemd::Unit u;
        if (it != m_scope->units().constEnd())
            u = *it;
        else
            u.name = m_selectedName;
        const QVariantMap &p = m_properties;
        const QString state = stateOf(u);
        const QString fileState = u.fileState;
        // What /etc holds comes from the configuration on NixOS. One's own services can be
        // switched, except those the configuration has already switched on.
        const bool fixed = nix::isSystem() && (!m_scope->user() || (startsAtBoot(u) && nix::isManaged(p.value(QStringLiteral("FragmentPath")).toString())));
        const bool up = state == QLatin1String("running") || state == QLatin1String("done") || state == QLatin1String("changing");
        const double since = number(p, up ? "ActiveEnterTimestamp" : "InactiveEnterTimestamp");
        QStringList docs = p.value(QStringLiteral("Documentation")).toStringList();
        QStringList triggers;
        for (const QString &t : p.value(QStringLiteral("TriggeredBy")).toStringList())
            triggers << t;
        m_selected = {
            { QStringLiteral("name"), u.name },
            { QStringLiteral("title"), titleOf(u.name) },
            { QStringLiteral("description"), u.description },
            { QStringLiteral("condition"), state },
            { QStringLiteral("stateText"), stateText(u) },
            { QStringLiteral("busy"), m_scope->busy(u.name) },
            { QStringLiteral("boot"), startsAtBoot(u) },
            { QStringLiteral("bootText"), bootText(fileState) },
            { QStringLiteral("fileState"), fileState },
            { QStringLiteral("canToggle"), canToggle(fileState) && !fixed },
            { QStringLiteral("fixed"), fixed && canToggle(fileState) },
            { QStringLiteral("masked"), u.load == QLatin1String("masked") || fileState.startsWith(QLatin1String("masked")) },
            { QStringLiteral("up"), up },
            { QStringLiteral("known"), !p.isEmpty() },
            { QStringLiteral("canStart"), p.value(QStringLiteral("CanStart"), true).toBool() && !p.value(QStringLiteral("RefuseManualStart")).toBool() },
            { QStringLiteral("canStop"), p.value(QStringLiteral("CanStop"), true).toBool() && !p.value(QStringLiteral("RefuseManualStop")).toBool() },
            { QStringLiteral("canReload"), p.value(QStringLiteral("CanReload")).toBool() },
            { QStringLiteral("why"), state == QLatin1String("failed") && !p.isEmpty() ? whyFailed(p) : QString() },
            { QStringLiteral("pid"), p.value(QStringLiteral("MainPID")).toInt() },
            { QStringLiteral("memory"), number(p, "MemoryCurrent") },
            { QStringLiteral("tasks"), number(p, "TasksCurrent") },
            { QStringLiteral("cpu"), up ? m_cpu : -1 },
            { QStringLiteral("cpuTime"), number(p, "CPUUsageNSec") < 0 ? -1 : number(p, "CPUUsageNSec") / 1e9 },
            { QStringLiteral("restarts"), p.value(QStringLiteral("NRestarts")).toInt() },
            { QStringLiteral("runsAs"), p.value(QStringLiteral("User")).toString() },
            { QStringLiteral("file"), p.value(QStringLiteral("FragmentPath")).toString() },
            { QStringLiteral("docs"), docs },
            { QStringLiteral("triggers"), triggers },
        };
        if (since > 0)
            m_selected.insert(QStringLiteral("since"), QDateTime::fromMSecsSinceEpoch(qint64(since / 1000)));
    }
    emit selectedChanged();
}
