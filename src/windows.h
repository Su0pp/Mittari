#pragma once

#include <QHash>
#include <QJsonArray>
#include <QObject>
#include <QPair>
#include <QQmlEngine>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <functional>

class QLocalSocket;
class QProcess;

// Open windows and the processes they belong to, from Hyprland's or niri's IPC socket.
//
// pick() lets the user click a window. niri has that built in. Hyprland doesn't, so slurp
// (a small area picker) is given the visible windows' rectangles to choose from. When
// neither works, needList() asks the interface to offer the list instead.
class Windows : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // "hyprland", "niri" or "" when neither is running
    Q_PROPERTY(QString compositor READ compositor CONSTANT)
    // [{pid, title, app, icon, workspace}] without Mittari itself, as of the last refresh()
    Q_PROPERTY(QVariantList list READ list NOTIFY listChanged)
    Q_PROPERTY(bool picking READ picking NOTIFY pickingChanged)

public:
    explicit Windows(QObject *parent = nullptr);

    QString compositor() const { return m_compositor; }
    QVariantList list() const { return m_list; }
    bool picking() const { return m_picking; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void pick();

signals:
    void listChanged();
    void pickingChanged();
    void picked(int pid, const QString &title);
    void cancelled();
    void failed(const QString &message);
    void needList(); // can't be clicked here: let the user choose from `list`

private:
    using Reply = std::function<void(bool ok, const QByteArray &data)>;
    void ask(const QByteArray &request, Reply done, int timeoutMs = 2000);
    void setPicking(bool p);
    void pickNiri();
    void pickHyprland();
    // The windows that can be clicked right now: rectangles for slurp, and whose they are
    struct Targets {
        QByteArray boxes;
        QHash<QString, QPair<int, QString>> owners; // address → pid, title
    };
    static Targets targetsOn(const QJsonArray &clients, const QStringList &visible);
    void findTargets(std::function<void(bool ok, const Targets &)> done);
    void runSlurp(const Targets &t);
    void watchHyprland(bool on);

    QString m_compositor, m_socket;
    QVariantList m_list;
    bool m_picking = false;

    // While picking in Hyprland: slurp only knows the windows it was started with, so it's
    // started again when the workspace or the windows on it change.
    QProcess *m_slurp = nullptr;
    QLocalSocket *m_events = nullptr;
    QTimer m_recheck;
    Targets m_targets;
    bool m_restart = false;
};
