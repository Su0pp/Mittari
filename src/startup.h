#pragma once

#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>
#include <functional>

#include "autostart.h"

class QDBusMessage;

// The Startup page: how long the last boot took and what it waited for, from systemd, and
// the programs that start with the desktop. Nothing is read before the page is first shown;
// the boot only once, since it doesn't change.
class Startup : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    // {state: "", "loading", "running" (still booting) or "ready", total, began (ms since 1970),
    //  stages: [{key, seconds}]}
    Q_PROPERTY(QVariantMap boot READ boot NOTIFY bootChanged)
    // Slowest first: [{name, title, description, seconds, waited (the boot did, for this), hint}]
    Q_PROPERTY(QVariantList slowest READ slowest NOTIFY bootChanged)

    // [{id, name, icon, detail, on, own, notHere}]
    Q_PROPERTY(QVariantList programs READ programs NOTIFY programsChanged)
    // [{title, icon, command, file, line}]
    Q_PROPERTY(QVariantList commands READ commands NOTIFY programsChanged)
    Q_PROPERTY(QString compositor READ compositor NOTIFY programsChanged)
    Q_PROPERTY(QString compositorFile READ compositorFile NOTIFY programsChanged)
    // Whether something here starts `programs` at all: "yes", "no", or "" when that's unknown
    Q_PROPERTY(QString started READ started NOTIFY programsChanged)

public:
    explicit Startup(QObject *parent = nullptr);

    bool active() const { return m_active; }
    void setActive(bool a);
    QVariantMap boot() const { return m_boot; }
    QVariantList slowest() const { return m_slowest; }
    QVariantList programs() const { return m_programs; }
    QVariantList commands() const { return m_commands; }
    QString compositor() const { return m_compositor.name; }
    QString compositorFile() const { return m_compositor.file; }
    QString started() const { return m_started; }

    // Returns what went wrong, or ""
    Q_INVOKABLE QString setOn(const QString &id, bool on);

signals:
    void activeChanged();
    void bootChanged();
    void programsChanged();

private:
    struct Unit { QString name, description, path; double began = 0, ready = 0, seconds = 0; QStringList after; };

    void readPrograms();
    void readBoot();
    void readUnits();
    void askNext();
    void finish();

    bool m_active = false;
    QFileSystemWatcher m_watch;
    QTimer m_changed;

    QVariantMap m_boot;
    QVariantList m_slowest;
    double m_finish = 0; // µs since the kernel started
    QHash<QString, Unit> m_units;
    QStringList m_toAsk;
    int m_asking = 0;

    QList<autostart::Entry> m_entries;
    autostart::Compositor m_compositor;
    QVariantList m_programs, m_commands;
    QString m_started;
};
