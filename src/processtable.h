#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QString>
#include <unordered_map>

// All processes from /proc with what they use, and which app each belongs to. sample() reads
// everything again; rates are measured since the call before.
class ProcessTable
{
public:
    struct Proc {
        int pid = 0, ppid = 0;
        uint uid = 0;
        int session = 0;
        QByteArray rawName;
        QString user, comm, name, cmdline, exe, icon, flatpak;
        QString game;          // the game this process belongs to starts here
        bool isApp = false;    // matched an installed app
        QString app;           // what it's gathered under: app:…, game:… or name:…
        QChar state;
        int threads = 0, nice = 0;
        quint64 ticks = 0, startTicks = 0;
        double cpu = 0;
        // What processes it had started used and that sample() can't see any more: they
        // have ended, maybe without ever having been seen. A build's compilers, say.
        quint64 childTicks = 0;
        double childCpu = 0;
        // Its fair share of memory: what only it uses, plus its part of what several programs
        // use together (libraries), split between them. The kernel calls that PSS; for other
        // users' processes, which don't tell, it's only the first.
        double mem = 0;
        double resident = 0;  // everything it has in memory, shared or not
        double own = 0;       // resident, without files and shared memory
        double fairPart = 0;  // PSS - own, when it was last asked for
        qint64 fairAt = -1;   // when that was; -2: can't be read
        quint64 rd = 0, wr = 0;
        double rdRate = 0, wrRate = 0;
        bool ioOk = false;
        bool kernel = false;
        bool seen = false;
        bool fresh = true; // no previous sample to measure rates against
    };

    ProcessTable();

    void sample();
    // Forget when the last sample was: rates start again from the next one
    void restart() { m_lastMs = -1; }
    // Seconds between the last two samples, 0 after a restart
    double interval() const { return m_dt; }
    // Asks the kernel for processes' fair share of memory, those never or longest ago asked
    // first, for about `budgetMs`. It takes the kernel a while, so not for all each time.
    void updateFairShares(int budgetMs, int maxAgeMs);
    void updateFairShare(Proc &p);

    // The name in Proc::app
    static QString appName(const QString &app) { return app.section(QLatin1Char(':'), 1).section(QLatin1Char('@'), 0, -2); }

    std::unordered_map<int, Proc> procs;

    long hz = 100;
    int cpus = 1;
    qint64 bootTime = 0; // seconds since the epoch

private:
    void readNew(Proc &p);
    void findApps();
    QString userName(uint uid);

    QHash<uint, QString> m_users;
    QElapsedTimer m_clock;
    qint64 m_lastMs = -1;
    double m_dt = 0;
    bool m_regroup = true; // who belongs to which app may have changed
    long m_pageSize = 4096;
};
