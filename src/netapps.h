#pragma once

#include <QHash>
#include <QString>
#include <QVariantList>
#include <vector>

// Which programs use the network. Linux has no per-process traffic counter that ordinary
// users can read, but every TCP connection carries its own byte counters, and the kernel
// hands those out to anyone through sock_diag (the same source `ss` uses). Each connection
// is matched to its program through the socket numbers in /proc/<pid>/fd, and the rates
// are added up per program.
//
// Limits: UDP has no byte counters (QUIC, used by browsers for many sites, is UDP), so UDP
// connections are listed but not measured; another user's programs (system services)
// can't be matched and are grouped as "System and other users"; local connections
// (loopback) are left out.
class NetApps
{
public:
    struct Conn {
        QString proto;   // tcp, udp
        QString local, remote; // "addr:port"
        QString state;
        double down = 0, up = 0; // bytes/s
    };
    struct App {
        int pid = 0;     // 0 = connections we couldn't match
        QString name, icon;
        double down = 0, up = 0;
        double totalDown = 0, totalUp = 0; // bytes over the connections' life
        int tcp = 0, udp = 0;
        std::vector<Conn> conns;
    };

    // Reads everything again; dt is the time since the last call.
    void sample(double dt);
    const std::vector<App> &apps() const { return m_apps; }
    // Forget the counters (when the page closes), so rates restart cleanly
    void reset();
    QString error() const { return m_error; }

    static QVariantMap toMap(const App &a);

private:
    struct Sock {
        unsigned long long inode = 0;
        QString proto, local, remote, state;
        double rx = -1, tx = -1; // bytes, TCP only
    };
    std::vector<Sock> dump(int family, int protocol);
    void mapInodes();

    QHash<unsigned long long, int> m_owner;              // socket inode → pid
    QHash<unsigned long long, QPair<double, double>> m_prev; // inode → (rx, tx)
    QHash<int, QPair<QString, QString>> m_names;         // pid → (name, icon)
    std::vector<App> m_apps;
    int m_tick = 0;
    bool m_primed = false; // sampled before, so a connection not in m_prev is new
    QString m_error;
};
