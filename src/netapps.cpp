#include "netapps.h"

#include "appindex.h"
#include "sysfs.h"

#include <QFileInfo>
#include <QObject>

#include <algorithm>
#include <arpa/inet.h>
#include <cerrno>
#include <cstddef>
#include <cstring>
#include <dirent.h>
#include <linux/inet_diag.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <linux/sock_diag.h>
#include <linux/tcp.h>
#include <sys/socket.h>
#include <unistd.h>

namespace {

QString tcpState(int s)
{
    switch (s) {
    case 1: return QObject::tr("Connected");
    case 2: return QObject::tr("Connecting");
    case 3: return QObject::tr("Being connected to");
    case 4: case 5: case 11: return QObject::tr("Closing");
    case 8: return QObject::tr("Closed by the other side");
    case 9: return QObject::tr("Closing");
    }
    return QString::number(s);
}

QString address(int family, const __be32 *raw, unsigned short port, bool *loopback)
{
    char buf[INET6_ADDRSTRLEN] = {};
    if (family == AF_INET) {
        inet_ntop(AF_INET, raw, buf, sizeof buf);
        *loopback = (ntohl(raw[0]) >> 24) == 127;
        return QStringLiteral("%1:%2").arg(QLatin1String(buf)).arg(port);
    }
    inet_ntop(AF_INET6, raw, buf, sizeof buf);
    const unsigned char *b = reinterpret_cast<const unsigned char *>(raw);
    static const unsigned char v6loop[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 };
    const bool mapped = std::all_of(b, b + 10, [](unsigned char c) { return c == 0; }) && b[10] == 0xff && b[11] == 0xff;
    *loopback = memcmp(b, v6loop, 16) == 0 || (mapped && b[12] == 127);
    if (mapped) // ::ffff:1.2.3.4 reads better as 1.2.3.4
        return QStringLiteral("%1.%2.%3.%4:%5").arg(b[12]).arg(b[13]).arg(b[14]).arg(b[15]).arg(port);
    return QStringLiteral("[%1]:%2").arg(QLatin1String(buf)).arg(port);
}

} // namespace

std::vector<NetApps::Sock> NetApps::dump(int family, int protocol)
{
    std::vector<Sock> out;
    const int fd = socket(AF_NETLINK, SOCK_DGRAM | SOCK_CLOEXEC, NETLINK_SOCK_DIAG);
    if (fd < 0) {
        m_error = QObject::tr("Can't ask the kernel for connections: %1").arg(QString::fromLocal8Bit(strerror(errno)));
        return out;
    }
    struct {
        nlmsghdr nlh;
        inet_diag_req_v2 r;
    } req {};
    req.nlh.nlmsg_len = sizeof req;
    req.nlh.nlmsg_type = SOCK_DIAG_BY_FAMILY;
    req.nlh.nlmsg_flags = NLM_F_REQUEST | NLM_F_DUMP;
    req.r.sdiag_family = family;
    req.r.sdiag_protocol = protocol;
    // TCP: every state but listening, time-wait and closed (those carry no traffic or owner)
    req.r.idiag_states = protocol == IPPROTO_TCP ? (0xfff & ~((1u << 10) | (1u << 6) | (1u << 7))) : 0xfff;
    if (protocol == IPPROTO_TCP)
        req.r.idiag_ext = 1 << (INET_DIAG_INFO - 1);
    sockaddr_nl kernel {};
    kernel.nl_family = AF_NETLINK;
    if (sendto(fd, &req, sizeof req, 0, reinterpret_cast<sockaddr *>(&kernel), sizeof kernel) < 0) {
        close(fd);
        return out;
    }

    alignas(nlmsghdr) char buf[32768];
    bool done = false;
    while (!done) {
        const ssize_t len = recv(fd, buf, sizeof buf, 0);
        if (len <= 0)
            break;
        int left = int(len);
        for (nlmsghdr *h = reinterpret_cast<nlmsghdr *>(buf); NLMSG_OK(h, left); h = NLMSG_NEXT(h, left)) {
            if (h->nlmsg_type == NLMSG_DONE || h->nlmsg_type == NLMSG_ERROR) {
                done = true;
                break;
            }
            const auto *m = static_cast<const inet_diag_msg *>(NLMSG_DATA(h));
            if (m->idiag_inode == 0)
                continue;
            Sock s;
            s.inode = m->idiag_inode;
            s.proto = protocol == IPPROTO_TCP ? QStringLiteral("tcp") : QStringLiteral("udp");
            bool loopL = false, loopR = false;
            s.local = address(m->idiag_family, m->id.idiag_src, ntohs(m->id.idiag_sport), &loopL);
            s.remote = address(m->idiag_family, m->id.idiag_dst, ntohs(m->id.idiag_dport), &loopR);
            // Traffic inside this computer is left out (MITTARI_NET_LOOPBACK=1 keeps it, for testing)
            static const bool keepLoopback = qEnvironmentVariableIntValue("MITTARI_NET_LOOPBACK") == 1;
            if (!keepLoopback && (loopR || (loopL && ntohs(m->id.idiag_dport) == 0)))
                continue;
            if (protocol == IPPROTO_UDP && ntohs(m->id.idiag_dport) == 0)
                continue; // UDP sockets that aren't talking to one place
            s.state = protocol == IPPROTO_TCP ? tcpState(m->idiag_state) : QString();

            int attrLen = int(h->nlmsg_len - NLMSG_LENGTH(sizeof *m));
            for (auto *a = reinterpret_cast<rtattr *>(const_cast<inet_diag_msg *>(m) + 1); RTA_OK(a, attrLen); a = RTA_NEXT(a, attrLen)) {
                if (a->rta_type != INET_DIAG_INFO)
                    continue;
                // tcp_info grows with kernels; only trust the fields this kernel sent
                tcp_info ti {};
                const size_t payload = RTA_PAYLOAD(a);
                memcpy(&ti, RTA_DATA(a), std::min(payload, sizeof ti));
                if (payload >= offsetof(tcp_info, tcpi_bytes_received) + sizeof ti.tcpi_bytes_received) {
                    s.tx = double(ti.tcpi_bytes_acked);
                    s.rx = double(ti.tcpi_bytes_received);
                }
            }
            out.push_back(s);
        }
    }
    close(fd);
    return out;
}

void NetApps::mapInodes()
{
    // socket:[inode] links in each of our processes' fd folders. Other users' processes
    // can't be opened, which is why their connections stay unmatched.
    m_owner.clear();
    DIR *proc = opendir("/proc");
    if (!proc)
        return;
    while (dirent *e = readdir(proc)) {
        const int pid = atoi(e->d_name);
        if (pid <= 0)
            continue;
        const QByteArray fdDir = QByteArray("/proc/") + e->d_name + "/fd";
        DIR *fds = opendir(fdDir.constData());
        if (!fds)
            continue;
        while (dirent *f = readdir(fds)) {
            if (f->d_name[0] == '.')
                continue;
            char link[64];
            const ssize_t n = readlink((fdDir + '/' + f->d_name).constData(), link, sizeof link - 1);
            if (n > 9 && strncmp(link, "socket:[", 8) == 0) {
                link[n] = 0;
                m_owner.insert(strtoull(link + 8, nullptr, 10), pid);
            }
        }
        closedir(fds);
    }
    closedir(proc);
}

void NetApps::reset()
{
    m_prev.clear();
    m_apps.clear();
    m_tick = 0;
    m_primed = false;
}

void NetApps::sample(double dt)
{
    m_error.clear();
    std::vector<Sock> socks;
    for (int family : { AF_INET, AF_INET6 })
        for (int proto : { IPPROTO_TCP, IPPROTO_UDP }) {
            auto s = dump(family, proto);
            socks.insert(socks.end(), s.begin(), s.end());
        }

    // Match sockets to programs: a full scan every few samples, or sooner when a new
    // connection turns up that nobody owns yet.
    bool unknown = false;
    for (const Sock &s : socks)
        if (!m_owner.contains(s.inode) && !m_prev.contains(s.inode))
            unknown = true;
    if (m_tick++ % 3 == 0 || unknown)
        mapInodes();

    QHash<QString, App> byName; // programs grouped by name: a browser's helpers count as one
    QHash<unsigned long long, QPair<double, double>> now;
    for (const Sock &s : socks) {
        const int pid = m_owner.value(s.inode, 0);
        if (!m_names.contains(pid)) {
            QString name, icon;
            if (pid == 0) {
                name = QObject::tr("System and other users");
            } else {
                const QString base = QStringLiteral("/proc/%1/").arg(pid);
                const QString comm = QString::fromUtf8(sysfs::read(base + QStringLiteral("comm")).trimmed());
                const QString exe = QFileInfo(QFileInfo(base + QStringLiteral("exe")).symLinkTarget()).fileName();
                if (const AppIndex::App *app = AppIndex::instance().match(QString(), exe, comm, exe)) {
                    name = app->name;
                    icon = app->icon;
                } else {
                    name = comm.isEmpty() ? QString::number(pid) : comm;
                }
            }
            m_names.insert(pid, { name, icon });
        }
        const auto nm = m_names.value(pid);
        App &a = byName[nm.first];
        if (a.name.isEmpty()) {
            a.name = nm.first;
            a.icon = nm.second;
            a.pid = pid;
        }
        Conn c { s.proto, s.local, s.remote, s.state, 0, 0 };
        if (s.rx >= 0) {
            now.insert(s.inode, { s.rx, s.tx });
            const auto prev = m_prev.constFind(s.inode);
            if (dt > 0 && (m_primed || prev != m_prev.constEnd())) {
                // A new connection has counted from zero since the last sample
                const auto before = prev != m_prev.constEnd() ? *prev : QPair<double, double>(0, 0);
                c.down = std::max(0.0, s.rx - before.first) / dt;
                c.up = std::max(0.0, s.tx - before.second) / dt;
            }
            a.totalDown += s.rx;
            a.totalUp += s.tx;
        }
        a.down += c.down;
        a.up += c.up;
        (s.proto == QLatin1String("tcp") ? a.tcp : a.udp)++;
        a.conns.push_back(c);
    }
    m_prev = now;
    m_primed = true;
    if (m_names.size() > 2000)
        m_names.clear(); // pids are reused; don't let the cache grow forever

    m_apps.clear();
    for (App &a : byName) {
        std::sort(a.conns.begin(), a.conns.end(), [](const Conn &x, const Conn &y) {
            return x.down + x.up > y.down + y.up;
        });
        m_apps.push_back(std::move(a));
    }
    std::sort(m_apps.begin(), m_apps.end(), [](const App &x, const App &y) {
        const double rx = x.down + x.up, ry = y.down + y.up;
        if (rx != ry) return rx > ry;
        if ((x.pid == 0) != (y.pid == 0)) return x.pid != 0; // "System" last among the idle
        return x.tcp + x.udp > y.tcp + y.udp;
    });
}

QVariantMap NetApps::toMap(const App &a)
{
    QVariantList conns;
    for (size_t i = 0; i < a.conns.size() && i < 40; ++i) {
        const Conn &c = a.conns[i];
        conns << QVariantMap{ { QStringLiteral("proto"), c.proto }, { QStringLiteral("local"), c.local },
                              { QStringLiteral("remote"), c.remote }, { QStringLiteral("state"), c.state },
                              { QStringLiteral("down"), c.down }, { QStringLiteral("up"), c.up } };
    }
    return { { QStringLiteral("pid"), a.pid }, { QStringLiteral("name"), a.name }, { QStringLiteral("icon"), a.icon },
             { QStringLiteral("down"), a.down }, { QStringLiteral("up"), a.up },
             { QStringLiteral("totalDown"), a.totalDown }, { QStringLiteral("totalUp"), a.totalUp },
             { QStringLiteral("tcp"), a.tcp }, { QStringLiteral("udp"), a.udp },
             { QStringLiteral("connections"), conns }, { QStringLiteral("more"), int(a.conns.size()) - conns.size() } };
}
