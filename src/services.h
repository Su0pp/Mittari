#pragma once

#include <QAbstractListModel>
#include <QElapsedTimer>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantMap>

#include "journal.h"
#include "systemd.h"

// systemd's services for the Services page: a sorted, filtered list of either the system's
// or the user's own, the selected one's details and its log. Only asks systemd while
// `active` (the page is showing), or once when search wants the list.
class Services : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool available READ available CONSTANT) // this machine runs systemd
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(QString scope READ scope WRITE setScope NOTIFY viewChanged) // "system" or "user"
    Q_PROPERTY(QString show READ show WRITE setShow NOTIFY viewChanged)    // all, running, failed, boot
    Q_PROPERTY(QString filterText READ filterText WRITE setFilterText NOTIFY viewChanged)
    Q_PROPERTY(QString sortKey READ sortKey NOTIFY viewChanged)            // name, state, boot
    Q_PROPERTY(bool sortDescending READ sortDescending NOTIFY viewChanged)
    Q_PROPERTY(int count READ count NOTIFY countsChanged)
    Q_PROPERTY(QVariantMap counts READ counts NOTIFY countsChanged) // all, running, failed, boot
    Q_PROPERTY(bool loaded READ loaded NOTIFY countsChanged)
    Q_PROPERTY(QString error READ error NOTIFY countsChanged)

    Q_PROPERTY(QString selectedName READ selectedName WRITE select NOTIFY selectedNameChanged)
    Q_PROPERTY(int selectedRow READ selectedRow NOTIFY selectedChanged)
    Q_PROPERTY(QVariantMap selected READ selected NOTIFY selectedChanged)
    Q_PROPERTY(Journal *journal READ journal CONSTANT)

public:
    enum Role { NameRole = Qt::UserRole + 1, TitleRole, DescriptionRole, StateRole, StateTextRole, BootRole, BootTextRole, BusyRole };

    explicit Services(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool available() const { return m_available; }
    bool active() const { return m_active; }
    void setActive(bool a);
    QString scope() const { return m_scope->user() ? QStringLiteral("user") : QStringLiteral("system"); }
    void setScope(const QString &s);
    QString show() const { return m_show; }
    void setShow(const QString &s);
    QString filterText() const { return m_filter; }
    void setFilterText(const QString &t);
    QString sortKey() const { return m_sortKey; }
    bool sortDescending() const { return m_desc; }
    int count() const { return int(m_rows.size()); }
    QVariantMap counts() const { return m_counts; }
    bool loaded() const { return m_scope->loaded(); }
    QString error() const { return m_scope->error(); }

    QString selectedName() const { return m_selectedName; }
    void select(const QString &name);
    int selectedRow() const { return int(m_rows.indexOf(m_selectedName)); }
    QVariantMap selected() const { return m_selected; }
    Journal *journal() { return &m_journal; }

    Q_INVOKABLE void sortBy(const QString &key);
    Q_INVOKABLE QString nameAt(int row) const { return m_rows.value(row); }
    // Asks once for both lists, for search; `listed` follows
    Q_INVOKABLE void load();
    // Every service of both: [{name, title, description, scope, stateText}]
    Q_INVOKABLE QVariantList all() const;
    // Selects a service, lifting whatever filter hides it
    Q_INVOKABLE void reveal(const QString &scope, const QString &name);
    // start, stop, restart, reload, reset. How it went comes with `finished`.
    Q_INVOKABLE void run(const QString &verb, const QString &name) { m_scope->run(verb, name); }
    Q_INVOKABLE void setEnabled(const QString &name, bool on) { m_scope->setEnabled(name, on); }
    // Stopping it can take the desktop or the machine's login with it
    Q_INVOKABLE bool vital(const QString &name) const;

signals:
    void activeChanged();
    void viewChanged();
    void countsChanged();
    void selectedNameChanged();
    void selectedChanged();
    void listed();
    void finished(const QString &verb, const QString &title, const QString &error);

private:
    void rebuild(bool keepRows);
    bool matches(const Systemd::Unit &u, const QString &show) const;
    void readSelected();
    void updateSelected();
    void followLog();

    bool m_available;
    bool m_active = false;
    Systemd m_system, m_user;
    Systemd *m_scope;
    QTimer m_timer;
    QStringList m_rows;
    QVariantMap m_counts;
    QString m_show = QStringLiteral("all"), m_filter, m_sortKey = QStringLiteral("name");
    bool m_desc = false;

    QString m_selectedName;
    QVariantMap m_selected, m_properties;
    int m_question = 0; // so an answer about the previous selection is ignored
    quint64 m_cpuNs = 0;
    QElapsedTimer m_cpuAge;
    double m_cpu = -1;
    Journal m_journal;
};
