#include "windows.h"

#include "appindex.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QHash>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>

#include <memory>

namespace {

QVariantMap windowMap(int pid, const QString &title, const QString &app, const QString &workspace)
{
    const AppIndex::App *known = AppIndex::instance().match(app, app, app, app);
    return { { QStringLiteral("icon"), known ? known->icon : QIcon::hasThemeIcon(app) ? app : QString() }, { QStringLiteral("pid"), pid }, { QStringLiteral("title"), title },
             { QStringLiteral("app"), app }, { QStringLiteral("workspace"), workspace } };
}

// niri answers {"Ok": {"<name>": value}} or {"Err": "message"}
QJsonValue niriValue(const QByteArray &data, const char *name, bool *ok)
{
    const QJsonValue v = QJsonDocument::fromJson(data).object().value(QLatin1String("Ok"));
    const QJsonObject o = v.toObject();
    *ok = o.contains(QLatin1String(name));
    return o.value(QLatin1String(name));
}

} // namespace

Windows::Windows(QObject *parent)
    : QObject(parent)
{
    m_recheck.setSingleShot(true);
    m_recheck.setInterval(50); // several events come at once
    connect(&m_recheck, &QTimer::timeout, this, [this] {
        findTargets([this](bool ok, const Targets &now) {
            if (!ok || !m_slurp || m_restart || now.boxes == m_targets.boxes)
                return;
            m_restart = true;
            m_slurp->terminate();
        });
    });

    const QString niri = qEnvironmentVariable("NIRI_SOCKET");
    const QString his = qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE");
    if (!his.isEmpty()) {
        const QString path = qEnvironmentVariable("XDG_RUNTIME_DIR") + QStringLiteral("/hypr/") + his + QStringLiteral("/.socket.sock");
        if (QFileInfo::exists(path)) {
            m_compositor = QStringLiteral("hyprland");
            m_socket = path;
            return;
        }
    }
    if (!niri.isEmpty() && QFileInfo::exists(niri)) {
        m_compositor = QStringLiteral("niri");
        m_socket = niri;
    }
}

void Windows::ask(const QByteArray &request, Reply done, int timeoutMs)
{
    // Hyprland closes the connection after its answer; niri keeps it open and ends the
    // answer with a newline.
    auto *s = new QLocalSocket(this);
    auto finished = std::make_shared<bool>(false);
    auto data = std::make_shared<QByteArray>();
    const bool lines = m_compositor == QLatin1String("niri");
    auto end = [s, finished, data, done](bool ok) {
        if (*finished)
            return;
        *finished = true;
        s->deleteLater();
        done(ok, *data);
    };
    connect(s, &QLocalSocket::connected, this, [s, request, lines] { s->write(lines ? request + '\n' : request); });
    connect(s, &QLocalSocket::readyRead, this, [s, data, lines, end] {
        *data += s->readAll();
        if (lines && data->contains('\n'))
            end(true);
    });
    connect(s, &QLocalSocket::disconnected, this, [s, data, finished, end] {
        if (*finished)
            return; // closed by us, after the answer
        *data += s->readAll();
        end(!data->isEmpty());
    });
    connect(s, &QLocalSocket::errorOccurred, this, [data, end](QLocalSocket::LocalSocketError e) {
        if (e != QLocalSocket::PeerClosedError)
            end(false);
    });
    if (timeoutMs > 0)
        QTimer::singleShot(timeoutMs, s, [end] { end(false); });
    s->connectToServer(m_socket);
}

void Windows::refresh()
{
    if (m_compositor == QLatin1String("hyprland")) {
        ask("j/clients", [this](bool ok, const QByteArray &data) {
            QVariantList l;
            for (const QJsonValue &v : ok ? QJsonDocument::fromJson(data).array() : QJsonArray()) {
                const QJsonObject c = v.toObject();
                const int pid = c.value(QLatin1String("pid")).toInt();
                if (pid > 0 && pid != QCoreApplication::applicationPid() && c.value(QLatin1String("mapped")).toBool(true))
                    l << windowMap(pid, c.value(QLatin1String("title")).toString(),
                                   c.value(QLatin1String("class")).toString(),
                                   c.value(QLatin1String("workspace")).toObject().value(QLatin1String("name")).toString());
            }
            m_list = l;
            emit listChanged();
        });
    } else if (m_compositor == QLatin1String("niri")) {
        ask("\"Workspaces\"", [this](bool, const QByteArray &wsData) {
            bool wsOk = false;
            QHash<qint64, QString> names;
            for (const QJsonValue &v : niriValue(wsData, "Workspaces", &wsOk).toArray()) {
                const QJsonObject w = v.toObject();
                const QString name = w.value(QLatin1String("name")).toString();
                names.insert(qint64(w.value(QLatin1String("id")).toDouble()),
                             name.isEmpty() ? QString::number(w.value(QLatin1String("idx")).toInt()) : name);
            }
            ask("\"Windows\"", [this, names](bool, const QByteArray &data) {
                bool ok = false;
                QVariantList l;
                for (const QJsonValue &v : niriValue(data, "Windows", &ok).toArray()) {
                    const QJsonObject w = v.toObject();
                    const int pid = w.value(QLatin1String("pid")).toInt();
                    if (pid > 0 && pid != QCoreApplication::applicationPid())
                        l << windowMap(pid, w.value(QLatin1String("title")).toString(), w.value(QLatin1String("app_id")).toString(),
                                       names.value(qint64(w.value(QLatin1String("workspace_id")).toDouble(-1))));
                }
                m_list = l;
                emit listChanged();
            });
        });
    }
}

void Windows::setPicking(bool p)
{
    if (p == m_picking)
        return;
    m_picking = p;
    emit pickingChanged();
}

void Windows::pick()
{
    if (m_picking)
        return;
    if (m_compositor.isEmpty()) {
        emit failed(tr("Picking a window works in Hyprland and niri."));
        return;
    }
    setPicking(true);
    if (m_compositor == QLatin1String("niri"))
        pickNiri();
    else
        pickHyprland();
}

void Windows::pickNiri()
{
    // niri answers when a window has been clicked, so there's no time limit
    ask("\"PickWindow\"", [this](bool, const QByteArray &data) {
        setPicking(false);
        bool ok = false;
        const QJsonValue v = niriValue(data, "PickedWindow", &ok);
        if (!ok) {
            emit needList(); // a niri too old to know the request
            return;
        }
        const QJsonObject w = v.toObject();
        const int pid = w.value(QLatin1String("pid")).toInt();
        if (v.isNull())
            emit cancelled();
        else if (pid <= 0)
            emit failed(tr("niri doesn't know which process that window belongs to."));
        else
            emit picked(pid, w.value(QLatin1String("title")).toString());
    }, 0);
}

void Windows::pickHyprland()
{
    if (QStandardPaths::findExecutable(QStringLiteral("slurp")).isEmpty()) {
        setPicking(false);
        emit needList();
        return;
    }
    watchHyprland(true);
    findTargets([this](bool ok, const Targets &t) {
        if (!ok) {
            watchHyprland(false);
            setPicking(false);
            emit failed(tr("Hyprland didn't say which windows are open."));
            return;
        }
        runSlurp(t);
    });
}

void Windows::findTargets(std::function<void(bool, const Targets &)> done)
{
    // Which workspaces are on screen, by name: 0.57 has no workspace ids any more
    ask("j/monitors", [this, done](bool, const QByteArray &monitors) {
        QStringList visible;
        for (const QJsonValue &v : QJsonDocument::fromJson(monitors).array()) {
            const QJsonObject m = v.toObject();
            // An open scratchpad covers the workspace, but both can be clicked
            for (const char *k : { "activeWorkspace", "specialWorkspace" }) {
                const QString n = m.value(QLatin1String(k)).toObject().value(QLatin1String("name")).toString();
                if (!n.isEmpty())
                    visible << n;
            }
        }
        ask("j/clients", [visible, done](bool ok, const QByteArray &clients) {
            const QJsonDocument doc = QJsonDocument::fromJson(clients);
            done(ok && doc.isArray(), targetsOn(doc.array(), visible));
        });
    });
}

Windows::Targets Windows::targetsOn(const QJsonArray &clients, const QStringList &visible)
{
    auto workspaceOf = [](const QJsonObject &c) {
        return c.value(QLatin1String("workspace")).toObject().value(QLatin1String("name")).toString();
    };
    // "fullscreen" is a number, a yes/no in older versions
    auto isFull = [](const QJsonObject &c) {
        const QJsonValue f = c.value(QLatin1String("fullscreen"));
        return f.toBool() || f.toInt() > 0;
    };
    QStringList full; // workspaces where one window hides the rest
    for (const QJsonValue &v : clients)
        if (isFull(v.toObject()))
            full << workspaceOf(v.toObject());

    Targets t;
    for (const QJsonValue &v : clients) {
        const QJsonObject c = v.toObject();
        const QString ws = workspaceOf(c), address = c.value(QLatin1String("address")).toString();
        const QJsonArray at = c.value(QLatin1String("at")).toArray(), size = c.value(QLatin1String("size")).toArray();
        const int pid = c.value(QLatin1String("pid")).toInt();
        if (pid <= 0 || address.isEmpty() || at.size() != 2 || size.size() != 2 || size[0].toInt() <= 0 || size[1].toInt() <= 0
            || !c.value(QLatin1String("mapped")).toBool(true) || c.value(QLatin1String("hidden")).toBool()
            || !(visible.contains(ws) || c.value(QLatin1String("pinned")).toBool())
            || (full.contains(ws) && !isFull(c)))
            continue;
        t.boxes += QStringLiteral("%1,%2 %3x%4 %5\n").arg(at[0].toInt()).arg(at[1].toInt()).arg(size[0].toInt()).arg(size[1].toInt())
                       .arg(address).toUtf8();
        t.owners.insert(address, { pid, c.value(QLatin1String("title")).toString() });
    }
    // An empty workspace: one rectangle far off screen, so slurp still runs (and Esc still
    // cancels) until you switch to a workspace with windows
    if (t.boxes.isEmpty())
        t.boxes = "-30000,-30000 1x1 none\n";
    return t;
}

void Windows::watchHyprland(bool on)
{
    if (!on) {
        m_recheck.stop();
        if (m_events) {
            m_events->disconnect(this);
            m_events->deleteLater();
            m_events = nullptr;
        }
        return;
    }
    m_events = new QLocalSocket(this);
    connect(m_events, &QLocalSocket::readyRead, this, [this] {
        // "name>>details", one per line. A changing title doesn't move anything.
        for (const QByteArray &line : m_events->readAll().split('\n'))
            if (!line.isEmpty() && !line.startsWith("windowtitle") && !m_recheck.isActive())
                m_recheck.start();
    });
    QString path = m_socket;
    m_events->connectToServer(path.replace(QLatin1String(".socket.sock"), QLatin1String(".socket2.sock")));
}

void Windows::runSlurp(const Targets &t)
{
    m_targets = t;
    m_restart = false;
    auto *p = m_slurp = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p](int code, QProcess::ExitStatus status) {
        p->deleteLater();
        m_slurp = nullptr;
        const auto hit = m_targets.owners.constFind(QString::fromUtf8(p->readAllStandardOutput()).trimmed());
        const bool chosen = status == QProcess::NormalExit && code == 0 && hit != m_targets.owners.constEnd();
        if (!chosen && m_restart) { // stopped by us
            findTargets([this](bool ok, const Targets &now) { runSlurp(ok ? now : m_targets); });
            return;
        }
        watchHyprland(false);
        setPicking(false);
        if (chosen)
            emit picked(hit->first, hit->second);
        else
            emit cancelled(); // Esc, or a click beside the windows
    });
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        p->deleteLater();
        m_slurp = nullptr;
        watchHyprland(false);
        setPicking(false);
        emit needList();
    });
    p->start(QStringLiteral("slurp"), { QStringLiteral("-r"), QStringLiteral("-f"), QStringLiteral("%l"),
                                        QStringLiteral("-w"), QStringLiteral("3"), QStringLiteral("-b"), QStringLiteral("#16161e66"),
                                        QStringLiteral("-c"), QStringLiteral("#7aa2f7ff"), QStringLiteral("-s"), QStringLiteral("#7aa2f733"),
                                        QStringLiteral("-B"), QStringLiteral("#16161e66") });
    p->write(t.boxes);
    p->closeWriteChannel();
}
