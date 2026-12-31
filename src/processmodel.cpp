#include "processmodel.h"

#include "nix.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QSettings>
#include <QTimer>

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <sys/resource.h>
#include <unistd.h>

namespace {

QString stateText(QChar s)
{
    switch (s.toLatin1()) {
    case 'R': return ProcessModel::tr("Running");
    case 'S': return ProcessModel::tr("Sleeping");
    case 'D': return ProcessModel::tr("Waiting for disk");
    case 'Z': return ProcessModel::tr("Zombie");
    case 'T': return ProcessModel::tr("Paused");
    case 't': return ProcessModel::tr("Being debugged");
    case 'I': return ProcessModel::tr("Idle");
    case 'X': return ProcessModel::tr("Ended");
    default: return QString(s);
    }
}

int signalNumber(const QString &which)
{
    if (which == QLatin1String("term")) return SIGTERM;
    if (which == QLatin1String("kill")) return SIGKILL;
    if (which == QLatin1String("stop")) return SIGSTOP;
    if (which == QLatin1String("cont")) return SIGCONT;
    return 0;
}

} // namespace

ProcessModel::ProcessModel(QObject *parent)
    : QAbstractListModel(parent)
    , m_selCpu(new Series(120, this))
    , m_selMem(new Series(120, this))
{
    m_myUid = getuid();
    // The list's view choices are remembered
    QSettings s;
    m_sortKey = s.value(QStringLiteral("processes/sort"), m_sortKey).toString();
    m_desc = s.value(QStringLiteral("processes/descending"), m_desc).toBool();
    m_allUsers = s.value(QStringLiteral("processes/allUsers"), m_allUsers).toBool();
    // Until 0.10 there was only a switch for the tree
    m_view = s.value(QStringLiteral("processes/view"),
                     s.value(QStringLiteral("processes/tree"), false).toBool() ? QStringLiteral("tree") : m_view).toString();
    connect(this, &ProcessModel::sortChanged, this, [this] {
        QSettings().setValue(QStringLiteral("processes/sort"), m_sortKey);
        QSettings().setValue(QStringLiteral("processes/descending"), m_desc);
    });
    connect(this, &ProcessModel::filterChanged, this, [this] {
        QSettings().setValue(QStringLiteral("processes/allUsers"), m_allUsers);
        QSettings().setValue(QStringLiteral("processes/view"), m_view);
    });
}

// ---- Model ----

int ProcessModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QHash<int, QByteArray> ProcessModel::roleNames() const
{
    return {
        { PidRole, "pid" }, { NameRole, "name" }, { CommandNameRole, "commandName" },
        { UserRole, "user" }, { MineRole, "mine" }, { IconRole, "icon" },
        { CpuRole, "cpu" }, { MemoryRole, "memory" }, { DiskRole, "disk" },
        { StateRole, "state" }, { ThreadsRole, "threads" }, { NiceRole, "nice" },
        { DepthRole, "depth" }, { HasChildrenRole, "hasChildren" }, { ExpandedRole, "expanded" },
        { MembersRole, "members" },
    };
}

QVariant ProcessModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= int(m_rows.size()))
        return {};
    const int pid = m_rows[index.row()];
    const Proc *found = procOf(pid);
    if (!found)
        return {};
    const Proc &p = *found;
    const bool inApp = pid > 0 && m_depth.value(pid) > 0 && m_view == QLatin1String("apps");
    switch (role) {
    case PidRole: return p.pid;
    // Under an app its name would be the same on each row
    case NameRole: return inApp ? p.comm : p.name;
    case CommandNameRole: return p.comm;
    case UserRole: return p.user;
    case MineRole: return p.uid == m_myUid;
    case IconRole: return p.icon;
    case CpuRole: return p.cpu;
    case MemoryRole: return p.mem;
    case DiskRole: return p.ioOk ? p.rdRate + p.wrRate : -1.0;
    case StateRole: return QString(p.state);
    case ThreadsRole: return p.threads;
    case NiceRole: return p.nice;
    case DepthRole: return m_depth.value(pid);
    case HasChildrenRole: return m_hasChildren.contains(pid);
    case ExpandedRole: return pid < -1 ? m_open.contains(pid) : !m_collapsed.contains(pid);
    case MembersRole: return pid < -1 ? int(appOf(pid)->pids.size()) : 0;
    }
    return {};
}

// ---- Properties ----

void ProcessModel::setActive(bool a)
{
    if (a == m_active)
        return;
    m_active = a;
    if (a) {
        m_table.restart(); // rates restart from now
        refresh();
    }
    emit activeChanged();
}

void ProcessModel::setSortKey(const QString &k)
{
    if (k == m_sortKey)
        return;
    m_sortKey = k;
    rebuild();
    emit sortChanged();
}

void ProcessModel::setSortDescending(bool d)
{
    if (d == m_desc)
        return;
    m_desc = d;
    rebuild();
    emit sortChanged();
}

void ProcessModel::sortBy(const QString &key)
{
    if (key == m_sortKey) {
        setSortDescending(!m_desc);
        return;
    }
    // Numbers read best biggest first, names A to Z.
    m_desc = key != QLatin1String("name") && key != QLatin1String("user");
    m_sortKey = key;
    rebuild();
    emit sortChanged();
}

void ProcessModel::setFilterText(const QString &t)
{
    if (t == m_filter)
        return;
    m_filter = t;
    rebuild();
    emit filterChanged();
}

void ProcessModel::setAllUsers(bool a)
{
    if (a == m_allUsers)
        return;
    m_allUsers = a;
    rebuild();
    emit filterChanged();
}

void ProcessModel::setView(const QString &v)
{
    if (v == m_view)
        return;
    m_view = v;
    if (m_selectedPid < -1 && v != QLatin1String("apps"))
        setSelectedPid(-1);
    rebuild();
    emit filterChanged();
}

void ProcessModel::setSelectedPid(int pid)
{
    if (pid == m_selectedPid)
        return;
    m_selectedPid = pid;
    m_selCpu->clear();
    m_selMem->clear();
    updateSelected();
    emit selectedPidChanged();
    emit selectedRowChanged();
}

int ProcessModel::selectedRow() const
{
    auto it = std::find(m_rows.begin(), m_rows.end(), m_selectedPid);
    return it == m_rows.end() ? -1 : int(it - m_rows.begin());
}

int ProcessModel::pidAt(int row) const
{
    return row >= 0 && row < int(m_rows.size()) ? m_rows[row] : -1;
}

QVariantList ProcessModel::all() const
{
    QVariantList out;
    for (const auto &kv : m_procs) {
        const Proc &p = kv.second;
        if (p.kernel)
            continue;
        out << QVariantMap{ { QStringLiteral("pid"), p.pid }, { QStringLiteral("name"), p.name }, { QStringLiteral("icon"), p.icon },
                            { QStringLiteral("user"), p.user }, { QStringLiteral("memory"), p.mem },
                            { QStringLiteral("command"), p.cmdline.left(300) } };
    }
    return out;
}

bool ProcessModel::revealApp(const QString &name)
{
    const Proc *oldest = nullptr;
    for (const auto &kv : m_procs) {
        const Proc &p = kv.second;
        if (!p.kernel && ProcessTable::appName(p.app) == name && (!oldest || p.startTicks < oldest->startTicks))
            oldest = &p;
    }
    if (!oldest)
        return false;
    const int pid = oldest->pid, id = m_appIds.value(oldest->app);
    if (m_view != QLatin1String("apps"))
        return reveal(pid);
    if (oldest->uid != m_myUid)
        setAllUsers(true);
    if (!appOf(id))
        return reveal(pid);
    setSelectedPid(id);
    return true;
}

bool ProcessModel::reveal(int pid)
{
    auto it = m_procs.find(pid);
    if (it == m_procs.end() || it->second.kernel)
        return false;
    if (it->second.uid != m_myUid)
        setAllUsers(true);
    bool unfolded = false;
    int parent = it->second.ppid;
    for (int guard = 0; guard < 64; ++guard) {
        auto p = m_procs.find(parent);
        if (p == m_procs.end())
            break;
        unfolded = m_collapsed.remove(parent) || unfolded;
        parent = p->second.ppid;
    }
    if (m_view == QLatin1String("apps")) {
        const int id = m_appIds.value(it->second.app);
        if (appOf(id) && !m_open.contains(id)) {
            m_open.insert(id);
            unfolded = true;
        }
    }
    if (unfolded)
        rebuild();
    setSelectedPid(pid);
    return true;
}

void ProcessModel::toggleExpanded(int pid)
{
    QSet<int> &set = pid < -1 ? m_open : m_collapsed;
    if (!set.remove(pid))
        set.insert(pid);
    rebuild();
}

void ProcessModel::respace(int interval)
{
    m_selCpu->respace(interval);
    m_selMem->respace(interval);
}

// ---- Reading /proc ----

void ProcessModel::refresh()
{
    m_table.sample();
    // The first time all at once, so the numbers don't creep up afterwards
    m_table.updateFairShares(m_total == 0 ? 80 : 5, 10000);
    m_total = total();
    rebuild();
    updateSelected();
}

const ProcessModel::App *ProcessModel::appOf(int id) const
{
    const auto it = m_apps.find(id);
    return it == m_apps.end() ? nullptr : &it->second;
}

const ProcessModel::Proc *ProcessModel::procOf(int id) const
{
    if (id < -1) {
        const App *a = appOf(id);
        return a ? &a->sum : nullptr;
    }
    const auto it = m_procs.find(id);
    return it == m_procs.end() ? nullptr : &it->second;
}

// The processes of an app that weren't started by another one of it
std::vector<int> ProcessModel::rootsOf(const App &a) const
{
    const QSet<int> members(a.pids.begin(), a.pids.end());
    std::vector<int> out;
    for (int pid : a.pids) {
        const auto it = m_procs.find(pid);
        if (it != m_procs.end() && !members.contains(it->second.ppid))
            out.push_back(pid);
    }
    return out;
}

// ---- Sorting, filtering, tree ----

bool ProcessModel::visible(const Proc &p) const
{
    if (p.kernel)
        return false;
    if (!m_allUsers && p.uid != m_myUid)
        return false;
    if (m_filter.isEmpty())
        return true;
    const QString &f = m_filter;
    return p.name.contains(f, Qt::CaseInsensitive) || p.comm.contains(f, Qt::CaseInsensitive)
        || p.cmdline.contains(f, Qt::CaseInsensitive) || p.user.contains(f, Qt::CaseInsensitive)
        || QString::number(p.pid).startsWith(f);
}

bool ProcessModel::lessThan(const Proc &a, const Proc &b) const
{
    int c = 0;
    auto cmp = [](double x, double y) { return x < y ? -1 : x > y ? 1 : 0; };
    if (m_sortKey == QLatin1String("cpu")) c = cmp(a.cpu, b.cpu);
    else if (m_sortKey == QLatin1String("memory")) c = cmp(a.mem, b.mem);
    else if (m_sortKey == QLatin1String("disk")) c = cmp(a.rdRate + a.wrRate, b.rdRate + b.wrRate);
    else if (m_sortKey == QLatin1String("pid")) c = cmp(a.pid, b.pid);
    else if (m_sortKey == QLatin1String("user")) c = a.user.localeAwareCompare(b.user);
    if (c == 0 && m_sortKey != QLatin1String("pid"))
        c = a.name.compare(b.name, Qt::CaseInsensitive);
    if (c == 0)
        return a.pid < b.pid;
    return m_desc ? c > 0 : c < 0;
}

void ProcessModel::rebuild()
{
    std::vector<const Proc *> shown;
    shown.reserve(m_procs.size());
    for (const auto &kv : m_procs)
        if (visible(kv.second))
            shown.push_back(&kv.second);
    auto order = [this](const Proc *a, const Proc *b) { return lessThan(*a, *b); };

    std::vector<int> rows;
    QHash<int, int> depth;
    m_hasChildren.clear();
    m_apps.clear();
    rows.reserve(shown.size());
    m_shown = int(shown.size());

    if (m_view == QLatin1String("apps")) {
        QHash<QString, std::vector<const Proc *>> members;
        for (const Proc *p : shown)
            members[p->app].push_back(p);
        if (!m_filter.isEmpty()) {
            // An app found by its name or one of its processes shows as a whole
            for (const auto &kv : m_procs) {
                const Proc &p = kv.second;
                auto m = members.find(p.app);
                if (m != members.end() && !p.kernel && !visible(p) && (m_allUsers || p.uid == m_myUid)) {
                    m->push_back(&p);
                    ++m_shown;
                }
            }
        }
        std::vector<const Proc *> top;
        for (auto it = members.cbegin(); it != members.cend(); ++it) {
            if (it->size() == 1) {
                top.push_back(it->front());
                continue;
            }
            int &id = m_appIds[it.key()];
            if (id == 0)
                id = -1 - int(m_appIds.size()); // from -2 down
            App &a = m_apps[id];
            Proc &sum = a.sum;
            sum.pid = id;
            const Proc *first = nullptr;
            bool allPaused = true;
            for (const Proc *p : *it) {
                a.pids.push_back(p->pid);
                sum.cpu += p->cpu;
                sum.mem += p->mem;
                sum.threads += p->threads;
                sum.rdRate += p->rdRate;
                sum.wrRate += p->wrRate;
                sum.rd += p->rd;
                sum.wr += p->wr;
                sum.ioOk = sum.ioOk || p->ioOk;
                allPaused = allPaused && p->state == QLatin1Char('T');
                // It's called after the oldest one that matched an app
                const bool better = !first || p->isApp > first->isApp || (p->isApp == first->isApp && p->startTicks < first->startTicks);
                if (better)
                    first = p;
                sum.startTicks = sum.startTicks == 0 ? p->startTicks : std::min(sum.startTicks, p->startTicks);
            }
            sum.cpu = std::min(sum.cpu, 100.0);
            sum.uid = first->uid;
            sum.user = first->user;
            sum.icon = first->icon;
            sum.flatpak = first->flatpak;
            sum.app = it.key();
            sum.name = it.key().startsWith(QLatin1String("game:")) ? it.key().mid(5).section(QLatin1Char('@'), 0, -2) : first->name;
            sum.state = allPaused ? QLatin1Char('T') : QLatin1Char('S');
            top.push_back(&sum);
        }
        std::sort(top.begin(), top.end(), order);
        for (const Proc *p : top) {
            rows.push_back(p->pid);
            if (p->pid > 0)
                continue;
            m_hasChildren.insert(p->pid);
            if (!m_open.contains(p->pid))
                continue;
            auto &inside = members[p->app];
            std::sort(inside.begin(), inside.end(), order);
            for (const Proc *q : inside) {
                rows.push_back(q->pid);
                depth.insert(q->pid, 1);
            }
        }
    } else if (m_view == QLatin1String("tree") && m_filter.isEmpty()) {
        QSet<int> shownPids;
        for (const Proc *p : shown)
            shownPids.insert(p->pid);
        QHash<int, std::vector<const Proc *>> children;
        std::vector<const Proc *> roots;
        for (const Proc *p : shown) {
            if (shownPids.contains(p->ppid) && p->ppid != p->pid) {
                children[p->ppid].push_back(p);
                m_hasChildren.insert(p->ppid);
            } else {
                roots.push_back(p);
            }
        }
        std::sort(roots.begin(), roots.end(), order);
        // Depth-first, iteratively so a deep tree can't overflow the stack
        std::vector<std::pair<const Proc *, int>> stack;
        for (auto it = roots.rbegin(); it != roots.rend(); ++it)
            stack.emplace_back(*it, 0);
        while (!stack.empty()) {
            auto [p, dep] = stack.back();
            stack.pop_back();
            rows.push_back(p->pid);
            depth.insert(p->pid, dep);
            if (m_collapsed.contains(p->pid))
                continue;
            auto c = children.find(p->pid);
            if (c == children.end())
                continue;
            std::sort(c->begin(), c->end(), order);
            for (auto it = c->rbegin(); it != c->rend(); ++it)
                stack.emplace_back(*it, dep + 1);
        }
    } else {
        std::sort(shown.begin(), shown.end(), order);
        for (const Proc *p : shown)
            rows.push_back(p->pid);
    }
    applyRows(rows, depth);
}

void ProcessModel::applyRows(const std::vector<int> &rows, const QHash<int, int> &depth)
{
    const int oldCount = int(m_rows.size());
    QSet<int> keep(rows.begin(), rows.end());

    // 1. Remove rows that went away, in contiguous runs from the bottom
    for (int i = int(m_rows.size()) - 1; i >= 0; --i) {
        if (keep.contains(m_rows[i]))
            continue;
        int j = i;
        while (j > 0 && !keep.contains(m_rows[j - 1]))
            --j;
        beginRemoveRows({}, j, i);
        m_rows.erase(m_rows.begin() + j, m_rows.begin() + i + 1);
        endRemoveRows();
        i = j;
    }

    // 2. Append new ones at the end
    QSet<int> have(m_rows.begin(), m_rows.end());
    std::vector<int> added;
    for (int pid : rows)
        if (!have.contains(pid))
            added.push_back(pid);
    if (!added.empty()) {
        const int n = int(m_rows.size());
        beginInsertRows({}, n, n + int(added.size()) - 1);
        m_rows.insert(m_rows.end(), added.begin(), added.end());
        endInsertRows();
    }

    // 3. Move rows into the new order (same set now)
    for (int i = 0; i < int(rows.size()); ++i) {
        if (m_rows[i] == rows[i])
            continue;
        const int j = int(std::find(m_rows.begin() + i + 1, m_rows.end(), rows[i]) - m_rows.begin());
        if (j >= int(m_rows.size()))
            continue;
        beginMoveRows({}, j, j, {}, i);
        const int pid = m_rows[j];
        m_rows.erase(m_rows.begin() + j);
        m_rows.insert(m_rows.begin() + i, pid);
        endMoveRows();
    }

    m_depth = depth;
    if (!m_rows.empty())
        emit dataChanged(index(0), index(int(m_rows.size()) - 1));
    if (int(m_rows.size()) != oldCount)
        emit countChanged();
    emit countChanged(); // total may change without the row count
    emit selectedRowChanged();
}

void ProcessModel::updateSelected()
{
    if (m_selectedPid == -1) {
        if (!m_selected.isEmpty()) {
            m_selected.clear();
            emit selectedChanged();
        }
        return;
    }
    const Proc *found = procOf(m_selectedPid);
    if (!found) {
        if (!m_selected.value(QStringLiteral("ended")).toBool()) {
            m_selected.insert(QStringLiteral("ended"), true);
            m_selected.insert(QStringLiteral("state"), stateText(QLatin1Char('X')));
            emit selectedChanged();
        }
        return;
    }
    const Proc &p = *found;
    const App *app = appOf(m_selectedPid);
    auto parent = m_procs.find(p.ppid);
    const qint64 started = m_table.bootTime + qint64(p.startTicks / quint64(m_table.hz));
    QVariantMap m{
        { QStringLiteral("pid"), p.pid },
        { QStringLiteral("ppid"), p.ppid },
        { QStringLiteral("parentName"), parent != m_procs.end() ? parent->second.name : QString() },
        { QStringLiteral("name"), p.name },
        { QStringLiteral("commandName"), p.comm },
        { QStringLiteral("icon"), p.icon },
        { QStringLiteral("user"), p.user },
        { QStringLiteral("mine"), p.uid == m_myUid },
        { QStringLiteral("cmdline"), p.cmdline },
        { QStringLiteral("exe"), p.exe },
        { QStringLiteral("flatpak"), p.flatpak },
        { QStringLiteral("stateCode"), QString(p.state) },
        { QStringLiteral("state"), stateText(p.state) },
        { QStringLiteral("threads"), p.threads },
        { QStringLiteral("nice"), p.nice },
        { QStringLiteral("cpu"), p.cpu },
        { QStringLiteral("memory"), p.mem },
        { QStringLiteral("shared"), app ? 0.0 : p.resident - p.mem },
        { QStringLiteral("members"), app ? int(app->pids.size()) : 0 },
        { QStringLiteral("ioOk"), p.ioOk },
        { QStringLiteral("readRate"), p.rdRate },
        { QStringLiteral("writeRate"), p.wrRate },
        { QStringLiteral("readTotal"), double(p.rd) },
        { QStringLiteral("writeTotal"), double(p.wr) },
        { QStringLiteral("started"), QDateTime::fromSecsSinceEpoch(started) },
        { QStringLiteral("ended"), false },
    };
    m_selected = m;
    m_selCpu->push(p.cpu);
    m_selMem->push(p.mem);
    emit selectedChanged();
}

// ---- Actions ----

QString ProcessModel::sendSignal(int pid, const QString &which)
{
    const int sig = signalNumber(which);
    std::vector<int> targets{ pid };
    if (const App *a = appOf(pid))
        targets = sig == SIGTERM ? rootsOf(*a) : a->pids;
    else if (pid < -1)
        return tr("The process has already ended.");
    if (sig == 0 || targets.empty() || *std::min_element(targets.begin(), targets.end()) <= 1)
        return tr("That can't be done to this process.");
    int done = 0, error = 0;
    QStringList refused;
    for (int target : targets) {
        if (::kill(target, sig) == 0)
            ++done;
        else if (errno == EPERM)
            refused << QString::number(target);
        else
            error = errno;
    }
    if (done > 0)
        QTimer::singleShot(250, this, [this] { if (m_active) refresh(); });
    if (done > 0 && refused.isEmpty())
        return {};
    if (refused.isEmpty() && error == ESRCH)
        return tr("The process has already ended.");
    if (!refused.isEmpty()) {
        // Someone else's process: ask polkit for permission
        const QString name = which == QLatin1String("term") ? QStringLiteral("TERM")
                           : which == QLatin1String("kill") ? QStringLiteral("KILL")
                           : which == QLatin1String("stop") ? QStringLiteral("STOP") : QStringLiteral("CONT");
        if (QProcess::startDetached(nix::tool(QStringLiteral("pkexec")), QStringList{ QStringLiteral("kill"), QStringLiteral("-") + name } + refused))
            return QStringLiteral("pkexec");
        return tr("This process belongs to another user, and pkexec isn't available to ask for permission.");
    }
    return QString::fromLocal8Bit(strerror(error));
}

QString ProcessModel::setNice(int pid, int nice)
{
    nice = std::clamp(nice, -20, 19);
    // Priority is per thread on Linux, so set it on every thread of the process.
    QStringList tids;
    for (const QString &t : QDir(QStringLiteral("/proc/%1/task").arg(pid)).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        tids << t;
    if (tids.isEmpty())
        return tr("The process has already ended.");
    bool denied = false;
    for (const QString &t : tids) {
        if (setpriority(PRIO_PROCESS, id_t(t.toInt()), nice) != 0 && (errno == EACCES || errno == EPERM))
            denied = true;
    }
    if (!denied) {
        QTimer::singleShot(150, this, [this] { if (m_active) refresh(); });
        return {};
    }
    // Raising priority (a lower nice value) or changing another user's process needs root.
    QStringList args = { QStringLiteral("renice"), QStringLiteral("-n"), QString::number(nice), QStringLiteral("-p") };
    args += tids;
    if (QProcess::startDetached(nix::tool(QStringLiteral("pkexec")), args))
        return QStringLiteral("pkexec");
    return tr("Raising priority needs administrator rights, and pkexec isn't available to ask for them.");
}
