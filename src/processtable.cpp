#include "processtable.h"

#include "nix.h"
#include "appindex.h"

#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <functional>
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace {

QByteArray readFile(const char *path, int limit = 1 << 16)
{
    const int fd = ::open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return {};
    QByteArray out;
    char buf[4096];
    ssize_t n;
    while ((n = ::read(fd, buf, sizeof buf)) > 0) {
        out.append(buf, int(n));
        if (out.size() >= limit)
            break;
    }
    ::close(fd);
    return out;
}

// A small file in /proc that comes in one read: how many bytes, with a 0 after them.
// This runs several times for every process each second, so it makes no strings.
int readSmall(int proc, int pid, const char *file, char *buf, int size)
{
    char path[48];
    std::snprintf(path, sizeof path, "%d/%s", pid, file);
    const int fd = ::openat(proc, path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return 0;
    const ssize_t n = ::read(fd, buf, size_t(size - 1));
    ::close(fd);
    buf[n > 0 ? n : 0] = 0;
    return n > 0 ? int(n) : 0;
}

// The number after a "name:" in /proc/PID/io
quint64 numberAfter(const char *text, const char *name)
{
    const char *at = std::strstr(text, name);
    return at ? std::strtoull(at + std::strlen(name), nullptr, 10) : 0;
}

QByteArray procPath(int pid, const char *file)
{
    return QByteArray("/proc/") + QByteArray::number(pid) + '/' + file;
}

bool isNumeric(const char *s)
{
    if (!*s)
        return false;
    for (; *s; ++s)
        if (*s < '0' || *s > '9')
            return false;
    return true;
}

} // namespace

ProcessTable::ProcessTable()
{
    hz = std::max(1L, sysconf(_SC_CLK_TCK));
    m_pageSize = sysconf(_SC_PAGESIZE);
    cpus = std::max(1, int(sysconf(_SC_NPROCESSORS_ONLN)));
    for (const QByteArray &line : readFile("/proc/stat").split('\n')) {
        if (line.startsWith("btime ")) {
            bootTime = line.mid(6).trimmed().toLongLong();
            break;
        }
    }
    m_clock.start();
}

QString ProcessTable::userName(uint uid)
{
    auto it = m_users.constFind(uid);
    if (it != m_users.constEnd())
        return it.value();
    QString name = QString::number(uid);
    passwd pw{};
    passwd *res = nullptr;
    char buf[1024];
    if (getpwuid_r(uid, &pw, buf, sizeof buf, &res) == 0 && res)
        name = QString::fromLocal8Bit(res->pw_name);
    m_users.insert(uid, name);
    return name;
}

// The folder of a game in a Steam library, from the command line of what starts it
static QString steamGame(const QString &cmdline)
{
    QString found;
    static const QRegularExpression folder(QStringLiteral("/steamapps/common/([^/]+)/"));
    for (auto it = folder.globalMatch(cmdline); it.hasNext();) {
        const QString name = it.next().captured(1);
        if (!name.startsWith(QLatin1String("Proton")) && !name.startsWith(QLatin1String("SteamLinuxRuntime")))
            found = name;
    }
    return found;
}

// Called for a new process, and again when its name changes: between being started and
// loading its own program, a process looks like the one that started it.
void ProcessTable::readNew(Proc &p)
{
    p.name.clear();
    p.icon.clear();
    p.flatpak.clear();
    p.game.clear();
    p.exe.clear();
    p.isApp = false;

    // Command line: NUL-separated arguments
    QByteArray cmd = readFile(procPath(p.pid, "cmdline").constData(), 8192);
    while (cmd.endsWith('\0'))
        cmd.chop(1);
    const int firstNul = cmd.indexOf('\0');
    const QString arg0 = nix::unwrapped(QFileInfo(QString::fromLocal8Bit(firstNul < 0 ? cmd : cmd.left(firstNul))).fileName());
    cmd.replace('\0', ' ');
    p.cmdline = QString::fromLocal8Bit(cmd);

    char link[4096];
    const ssize_t n = readlink(procPath(p.pid, "exe").constData(), link, sizeof link - 1);
    if (n > 0) {
        link[n] = 0;
        p.exe = QString::fromLocal8Bit(link);
        p.exe.remove(QStringLiteral(" (deleted)"));
    }
    const QString exeName = nix::unwrapped(QFileInfo(p.exe).fileName());

    struct stat st {};
    if (::stat(procPath(p.pid, "").constData(), &st) == 0)
        p.uid = st.st_uid;
    p.user = userName(p.uid);

    // Kernel threads have no command line and descend from kthreadd (pid 2).
    p.kernel = p.pid == 2 || p.ppid == 2 || (cmd.isEmpty() && p.ppid == 0 && p.pid != 1);

    // Flatpak apps run in a systemd scope named after the app: app-flatpak-<id>-<n>.scope
    const QByteArray cg = readFile(procPath(p.pid, "cgroup").constData(), 4096);
    const int at = cg.indexOf("app-flatpak-");
    if (at >= 0) {
        const int start = at + 12;
        int end = cg.indexOf(".scope", start);
        if (end > start) {
            QByteArray id = cg.mid(start, end - start);
            const int dash = id.lastIndexOf('-');
            if (dash > 0)
                id.truncate(dash);
            p.flatpak = QString::fromUtf8(id);
        }
    }

    // The kernel cuts names to 15 characters; the program name is the full one.
    const QString comm = nix::unwrapped(p.comm);
    QString base = comm;
    if (p.comm.size() >= 15 && arg0.startsWith(comm))
        base = arg0;
    else if (p.comm.size() >= 15 && exeName.startsWith(comm))
        base = exeName;

    if (const AppIndex::App *app = p.kernel ? nullptr : AppIndex::instance().match(p.flatpak, exeName, comm, arg0)) {
        p.name = app->name;
        p.icon = app->icon;
        p.isApp = true;
    } else {
        p.name = base;
    }

    // Games get a row of their own instead of adding to their launcher's
    static const QStringList wineParts = {
        QStringLiteral("services.exe"), QStringLiteral("explorer.exe"), QStringLiteral("winedevice.exe"), QStringLiteral("plugplay.exe"),
        QStringLiteral("svchost.exe"), QStringLiteral("rpcss.exe"), QStringLiteral("tabtip.exe"), QStringLiteral("conhost.exe"),
        QStringLiteral("start.exe"), QStringLiteral("steam.exe"), QStringLiteral("wineboot.exe"), QStringLiteral("cmd.exe") };
    if (p.cmdline.contains(QLatin1String("SteamLaunch AppId=")))
        p.game = steamGame(p.cmdline);
    else if (base.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive) && !wineParts.contains(base.toLower()))
        p.game = base.chopped(4);
}

// ---- Apps ----

// Which app each process belongs to. Its own, when it matches an installed one. Helpers with
// names of their own (steamwebhelper, crash handlers) belong to the app that started them,
// unless they were started to stand alone: launchers and terminals give a program its own
// session. What's left goes by name.
void ProcessTable::findApps()
{
    for (auto &kv : procs)
        kv.second.app.clear();
    std::function<const QString &(Proc &, int)> find = [&](Proc &p, int level) -> const QString & {
        if (!p.app.isEmpty())
            return p.app;
        const QString who = QLatin1Char('@') + p.user;
        QString above;
        auto parent = procs.find(p.ppid);
        const bool sameSession = parent != procs.end() && parent->second.session == p.session;
        if (parent != procs.end() && p.ppid != p.pid && p.ppid > 1 && level < 64 && parent->second.uid == p.uid)
            above = find(parent->second, level + 1);
        if (above.startsWith(QLatin1String("game:")))
            p.app = above; // everything under a game is part of it
        else if (!p.game.isEmpty())
            p.app = QStringLiteral("game:") + p.game + who;
        else if (p.isApp)
            p.app = QStringLiteral("app:") + p.name + who;
        else if (above.startsWith(QLatin1String("app:")) && sameSession)
            p.app = above;
        else
            p.app = QStringLiteral("name:") + p.name + who;
        return p.app;
    };
    for (auto &kv : procs)
        find(kv.second, 0);
}

void ProcessTable::sample()
{
    const qint64 now = m_clock.elapsed();
    const double dt = m_lastMs < 0 ? 0 : (now - m_lastMs) / 1000.0;
    m_lastMs = now;
    m_dt = dt;
    // Started since the last sample: everything it has done so far counts
    const double uptime = readFile("/proc/uptime", 64).split(' ').value(0).toDouble();

    for (auto &kv : procs)
        kv.second.seen = false;

    DIR *d = opendir("/proc");
    if (!d)
        return;
    const int proc = dirfd(d);
    char buf[2048];
    while (dirent *e = readdir(d)) {
        if (!isNumeric(e->d_name))
            continue;
        const int pid = atoi(e->d_name);
        const int length = readSmall(proc, pid, "stat", buf, sizeof buf);
        // pid (name) state ppid …; the name can hold anything, brackets too
        const char *lp = std::strchr(buf, '('), *rp = std::strrchr(buf, ')');
        if (length == 0 || !lp || !rp || rp < lp || rp + 2 >= buf + length)
            continue;
        const char state = rp[2];
        // The numbers after the state, so f[1] is the parent as counted in `man proc_pid_stat`
        quint64 f[20] = {};
        int fields = 1;
        for (char *at = const_cast<char *>(rp) + 3, *end = nullptr; fields < 20; at = end, ++fields) {
            f[fields] = quint64(std::strtoll(at, &end, 10));
            if (end == at)
                break;
        }
        if (fields < 20)
            continue;
        const quint64 startTicks = f[19];

        auto it = procs.find(pid);
        if (it != procs.end() && it->second.startTicks != startTicks) {
            procs.erase(it); // the pid was reused by a new process
            it = procs.end();
        }
        const bool isNew = it == procs.end();
        Proc &p = isNew ? procs[pid] : it->second;
        const QByteArrayView rawName(lp + 1, rp - lp - 1);
        p.seen = true;
        p.state = QChar::fromLatin1(state);
        if (p.ppid != int(f[1]) || p.session != int(f[3]) || isNew)
            m_regroup = true;
        p.ppid = int(f[1]);
        p.nice = int(f[16]);
        p.threads = int(f[17]);
        const quint64 ticks = f[11] + f[12];
        if (isNew) {
            p.pid = pid;
            p.startTicks = startTicks;
        }
        p.session = int(f[3]);
        if (rawName != p.rawName) {
            p.rawName = rawName.toByteArray();
            p.comm = QString::fromLocal8Bit(p.rawName);
            readNew(p);
            m_regroup = true;
        }
        if (p.fresh && dt > 0 && uptime - double(startTicks) / hz < dt)
            p.fresh = false; // its counters started from zero, as ours do
        if (!p.fresh && dt > 0)
            p.cpu = std::clamp(100.0 * double(ticks - p.ticks) / hz / dt / cpus, 0.0, 100.0);
        else if (p.fresh)
            p.cpu = 0;
        p.ticks = ticks;
        // Minus what's taken off below for children that were seen before
        const quint64 childTicks = f[13] + f[14];
        const bool counts = dt > 0 && (!isNew || !p.fresh);
        p.childCpu = counts ? 100.0 * double(childTicks - std::min(childTicks, p.childTicks)) / hz / dt / cpus : 0;
        p.childTicks = childTicks;

        if (!p.kernel) { // the kernel's own have no memory of their own
            char *at = buf;
            const bool known = readSmall(proc, pid, "statm", buf, sizeof buf) > 0;
            std::strtoull(at, &at, 10);
            const double resident = known ? double(std::strtoull(at, &at, 10)) : 0;
            const double shared = known ? double(std::strtoull(at, &at, 10)) : 0;
            p.resident = resident * m_pageSize;
            p.own = std::max(0.0, resident - shared) * m_pageSize;
            p.mem = std::clamp(p.own + p.fairPart, 0.0, p.resident);
        }

        // Disk I/O is only readable for our own processes (or as root); don't keep trying.
        if (isNew || p.ioOk) {
            p.ioOk = readSmall(proc, pid, "io", buf, sizeof buf) > 0;
            const quint64 rd = p.ioOk ? numberAfter(buf, "\nread_bytes:") : 0, wr = p.ioOk ? numberAfter(buf, "\nwrite_bytes:") : 0;
            if (!p.fresh && dt > 0) {
                p.rdRate = rd >= p.rd ? (rd - p.rd) / dt : 0;
                p.wrRate = wr >= p.wr ? (wr - p.wr) / dt : 0;
            }
            p.rd = rd;
            p.wr = wr;
        }
        p.fresh = false; // counters above are the baseline for the next sample
    }
    closedir(d);

    // When a process ends, all it ever used is added to what its parent's children used.
    // The part that was seen while it ran has been counted already.
    for (const auto &kv : procs) {
        const Proc &gone = kv.second;
        if (gone.seen || dt <= 0)
            continue;
        auto parent = procs.find(gone.ppid);
        for (int level = 0; level < 64 && parent != procs.end() && !parent->second.seen; ++level)
            parent = procs.find(parent->second.ppid);
        if (parent != procs.end() && parent->second.seen)
            parent->second.childCpu -= 100.0 * double(gone.ticks + gone.childTicks) / hz / dt / cpus;
    }
    for (auto &kv : procs)
        kv.second.childCpu = std::clamp(kv.second.childCpu, 0.0, 100.0);

    for (auto it = procs.begin(); it != procs.end();) {
        if (!it->second.seen) {
            it = procs.erase(it);
            m_regroup = true;
        } else
            ++it;
    }
    if (std::exchange(m_regroup, false))
        findApps();
}

// ---- Fair shares ----

void ProcessTable::updateFairShare(Proc &p)
{
    const QByteArray text = readFile(procPath(p.pid, "smaps_rollup").constData(), 4096);
    const int at = text.indexOf("\nPss:");
    if (at < 0) {
        p.fairAt = -2;
        return;
    }
    p.fairAt = m_clock.elapsed();
    p.fairPart = text.mid(at + 5, 24).trimmed().split(' ').value(0).toDouble() * 1024 - p.own;
    p.mem = std::clamp(p.own + p.fairPart, 0.0, p.resident);
}

void ProcessTable::updateFairShares(int budgetMs, int maxAgeMs)
{
    const qint64 now = m_clock.elapsed();
    std::vector<Proc *> due;
    for (auto &kv : procs) {
        Proc &p = kv.second;
        if (!p.kernel && p.fairAt != -2 && (p.fairAt < 0 || now - p.fairAt > maxAgeMs))
            due.push_back(&p);
    }
    std::sort(due.begin(), due.end(), [](const Proc *a, const Proc *b) {
        return a->fairAt != b->fairAt ? a->fairAt < b->fairAt : a->resident > b->resident;
    });
    QElapsedTimer t;
    t.start();
    for (Proc *p : due) {
        if (t.elapsed() >= budgetMs)
            break;
        updateFairShare(*p);
    }
}
