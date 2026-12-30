#pragma once

#include <QAbstractListModel>
#include <QElapsedTimer>
#include <QHash>
#include <QQmlEngine>
#include <QSet>
#include <QVariantMap>
#include <unordered_map>
#include <vector>

#include "series.h"

// Every process from /proc, gathered by app, as a flat list or as a tree, sorted and
// filtered for the process page.
//
// Gathered by app, an app with several processes gets a row of its own with their sum. Such
// rows have a made-up negative "pid" (below -1), which works wherever a pid does here. It only reads /proc while `active` (the page is showing), so the
// overview stays cheap. Rows are kept stable between samples: processes that come and
// go are inserted and removed, re-sorting is done with moves, so the list keeps its
// scroll position and delegates.
class ProcessModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    // "name", "user", "cpu", "memory", "disk", "pid"
    Q_PROPERTY(QString sortKey READ sortKey WRITE setSortKey NOTIFY sortChanged)
    Q_PROPERTY(bool sortDescending READ sortDescending WRITE setSortDescending NOTIFY sortChanged)
    Q_PROPERTY(QString filterText READ filterText WRITE setFilterText NOTIFY filterChanged)
    Q_PROPERTY(bool allUsers READ allUsers WRITE setAllUsers NOTIFY filterChanged)
    Q_PROPERTY(QString view READ view WRITE setView NOTIFY filterChanged) // "apps", "list" or "tree"
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int total READ total NOTIFY countChanged)
    Q_PROPERTY(int shown READ shown NOTIFY countChanged) // processes behind the rows, folded ones too

    Q_PROPERTY(int selectedPid READ selectedPid WRITE setSelectedPid NOTIFY selectedPidChanged)
    Q_PROPERTY(int selectedRow READ selectedRow NOTIFY selectedRowChanged)
    Q_PROPERTY(QVariantMap selected READ selected NOTIFY selectedChanged)
    Q_PROPERTY(Series *selectedCpu READ selectedCpu CONSTANT)
    Q_PROPERTY(Series *selectedMemory READ selectedMemory CONSTANT)

public:
    enum Role {
        PidRole = Qt::UserRole + 1,
        NameRole,
        CommandNameRole,
        UserRole,
        MineRole,
        IconRole,
        CpuRole,
        MemoryRole,
        DiskRole,
        StateRole,
        ThreadsRole,
        NiceRole,
        DepthRole,
        HasChildrenRole,
        ExpandedRole,
        MembersRole, // processes in an app's row, 0 for others
    };

    explicit ProcessModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool active() const { return m_active; }
    void setActive(bool a);
    QString sortKey() const { return m_sortKey; }
    void setSortKey(const QString &k);
    bool sortDescending() const { return m_desc; }
    void setSortDescending(bool d);
    QString filterText() const { return m_filter; }
    void setFilterText(const QString &t);
    bool allUsers() const { return m_allUsers; }
    void setAllUsers(bool a);
    QString view() const { return m_view; }
    void setView(const QString &v);
    int count() const { return int(m_rows.size()); }
    int total() const { return int(m_procs.size()); }
    int shown() const { return m_shown; }

    int selectedPid() const { return m_selectedPid; }
    void setSelectedPid(int pid);
    int selectedRow() const;
    QVariantMap selected() const { return m_selected; }
    Series *selectedCpu() const { return m_selCpu; }
    Series *selectedMemory() const { return m_selMem; }

    // Reads /proc again (called once per sample while active).
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void toggleExpanded(int pid);
    // The sampling interval changed: the selected process's graphs follow
    Q_INVOKABLE void respace(int interval);
    Q_INVOKABLE void sortBy(const QString &key);
    Q_INVOKABLE int pidAt(int row) const;
    // Every program (no kernel threads), whatever the filters: [{pid, name, icon, user, memory, command}]
    Q_INVOKABLE QVariantList all() const;
    // Selects a process, lifting whatever hides it: the search, "only mine", a folded branch.
    // False when it no longer exists.
    Q_INVOKABLE bool reveal(int pid);
    // Sends "term", "kill", "stop" or "cont", for an app to all its processes ("term": only
    // to those that started the others, which then end them in good order). Returns "" when done, "pkexec" when it had to
    // ask for permission, otherwise an error to show.
    Q_INVOKABLE QString sendSignal(int pid, const QString &which);
    // nice value −20…19. Same return values as sendSignal.
    Q_INVOKABLE QString setNice(int pid, int nice);

signals:
    void activeChanged();
    void sortChanged();
    void filterChanged();
    void countChanged();
    void selectedPidChanged();
    void selectedRowChanged();
    void selectedChanged();

private:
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
        double mem = 0;    // its own, without what it shares with others
        double shared = 0; // libraries, files and shared memory, counted in each process using them
        quint64 rd = 0, wr = 0;
        double rdRate = 0, wrRate = 0;
        bool ioOk = false;
        bool kernel = false;
        bool seen = false;
        bool fresh = true; // no previous sample to measure rates against
    };

    // An app's row: the sum of its processes
    struct App {
        Proc sum;
        std::vector<int> pids;
    };

    void sample();
    void readNew(Proc &p);
    void findApps();
    const App *appOf(int id) const;
    const Proc *procOf(int id) const; // of a process or an app
    std::vector<int> rootsOf(const App &a) const;
    void rebuild();
    void applyRows(const std::vector<int> &rows, const QHash<int, int> &depth);
    void updateSelected();
    bool lessThan(const Proc &a, const Proc &b) const;
    bool visible(const Proc &p) const;
    QString userName(uint uid);

    std::unordered_map<int, Proc> m_procs;
    std::vector<int> m_rows;        // pids in display order
    QHash<int, int> m_depth;        // pid → tree depth
    QSet<int> m_hasChildren;
    QSet<int> m_collapsed;
    std::unordered_map<int, App> m_apps; // row id → app, only those shown as one
    QHash<QString, int> m_appIds;        // Proc::app → row id, for as long as Mittari runs
    QSet<int> m_open;                    // unfolded apps
    int m_shown = 0;
    QHash<uint, QString> m_users;

    bool m_active = false;
    QString m_sortKey = QStringLiteral("cpu");
    bool m_desc = true;
    QString m_filter;
    bool m_allUsers = false;
    QString m_view = QStringLiteral("apps");

    int m_selectedPid = -1;
    QVariantMap m_selected;
    Series *m_selCpu, *m_selMem;

    QElapsedTimer m_clock;
    qint64 m_lastMs = -1;
    long m_hz = 100;
    long m_pageSize = 4096;
    int m_cpus = 1;
    uint m_myUid = 0;
    qint64 m_bootTime = 0; // seconds since the epoch
};
