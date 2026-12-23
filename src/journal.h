#pragma once

#include <QAbstractListModel>
#include <QTimer>
#include <vector>

class QProcess;

// The newest log lines of one service, followed live through `journalctl -f`.
class Journal : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY changed)
    // Why some or all lines are missing, or ""
    Q_PROPERTY(QString note READ note NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)

public:
    enum Role { MessageRole = Qt::UserRole + 1, TimeRole, LevelRole };

    explicit Journal(QObject *parent = nullptr);
    ~Journal() override;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return int(m_lines.size()); }
    QString note() const { return m_note; }
    bool loading() const { return m_loading; }

    void follow(const QString &unit, bool user); // an empty name stops
    Q_INVOKABLE QString text() const;            // everything, for copying

signals:
    void changed();

private:
    struct Line { qint64 ms; int level; QString message; };
    void stop();
    void clear();
    void read();
    void flush();
    void askWhyEmpty(const QString &unit, bool user);

    std::vector<Line> m_lines, m_waiting;
    QProcess *m_process = nullptr;
    QByteArray m_buffer;
    QTimer m_flush;
    QString m_note;
    bool m_loading = false;
};
