#include "journal.h"

#include "nix.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>

#include <algorithm>

namespace {
constexpr int kStart = 200; // lines to begin with
constexpr int kMax = 1000;  // lines to keep
}

Journal::Journal(QObject *parent)
    : QAbstractListModel(parent)
{
    // Lines come in bursts: show them together
    m_flush.setSingleShot(true);
    m_flush.setInterval(100);
    connect(&m_flush, &QTimer::timeout, this, &Journal::flush);
}

Journal::~Journal() { stop(); }

int Journal::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : count(); }

QHash<int, QByteArray> Journal::roleNames() const
{
    return { { MessageRole, "message" }, { TimeRole, "time" }, { LevelRole, "level" } };
}

QVariant Journal::data(const QModelIndex &index, int role) const
{
    if (index.row() < 0 || index.row() >= count())
        return {};
    const Line &l = m_lines[size_t(index.row())];
    switch (role) {
    case MessageRole: return l.message;
    case TimeRole: return QDateTime::fromMSecsSinceEpoch(l.ms);
    case LevelRole: return l.level;
    }
    return {};
}

void Journal::stop()
{
    m_flush.stop();
    if (!m_process)
        return;
    m_process->disconnect(this);
    // It only reads, so there's nothing to finish. Waiting reaps it.
    m_process->kill();
    m_process->waitForFinished(500);
    delete m_process;
    m_process = nullptr;
}

void Journal::clear()
{
    beginResetModel();
    m_lines.clear();
    m_waiting.clear();
    m_buffer.clear();
    endResetModel();
}

void Journal::follow(const QString &unit, bool user)
{
    stop();
    clear();
    m_note.clear();
    m_loading = !unit.isEmpty();
    emit changed();
    if (unit.isEmpty())
        return;

    m_process = new QProcess(this);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &Journal::read);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        m_note = tr("journalctl couldn't be started.");
        m_loading = false;
        emit changed();
    });
    m_process->start(nix::tool(QStringLiteral("journalctl")),
                     { user ? QStringLiteral("--user-unit") : QStringLiteral("--unit"), unit, QStringLiteral("--follow"),
                       QStringLiteral("--lines=%1").arg(kStart), QStringLiteral("--output=json"),
                       QStringLiteral("--output-fields=MESSAGE,PRIORITY") });
    m_process->closeWriteChannel();
    // A service without any lines gives no sign of life
    QTimer::singleShot(1000, m_process, [this, unit, user] {
        if (m_loading)
            askWhyEmpty(unit, user);
    });
}

void Journal::askWhyEmpty(const QString &unit, bool user)
{
    // journalctl says so when you may not read the system's log, but not while following
    auto *p = new QProcess(m_process); // goes away with it, when another service is chosen
    connect(p, &QProcess::finished, this, [this, p] {
        const QString said = QString::fromUtf8(p->readAllStandardError());
        if (said.contains(QLatin1String("not seeing messages")) || said.contains(QLatin1String("insufficient permissions")))
            m_note = tr("Your user may not read the system's log. Members of the group systemd-journal can.");
        else if (said.contains(QLatin1String("No journal files")))
            m_note = tr("There is no journal to read.");
        m_loading = false;
        emit changed();
    });
    p->setStandardOutputFile(QProcess::nullDevice());
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C")); // the hint in English
    p->setProcessEnvironment(env);
    p->start(nix::tool(QStringLiteral("journalctl")),
             { user ? QStringLiteral("--user-unit") : QStringLiteral("--unit"), unit, QStringLiteral("--lines=1"), QStringLiteral("--no-pager") });
}

void Journal::read()
{
    m_buffer += m_process->readAllStandardOutput();
    int from = 0, nl;
    while ((nl = m_buffer.indexOf('\n', from)) >= 0) {
        const QJsonObject o = QJsonDocument::fromJson(m_buffer.mid(from, nl - from)).object();
        from = nl + 1;
        if (o.isEmpty())
            continue;
        const QJsonValue v = o.value(QLatin1String("MESSAGE"));
        QString text = v.toString();
        if (v.isArray()) { // text with unprintable characters comes as a list of bytes
            const QJsonArray bytes = v.toArray();
            QByteArray b;
            b.reserve(bytes.size());
            for (const QJsonValue &c : bytes)
                b += char(c.toInt());
            text = QString::fromUtf8(b);
        }
        // Colour codes some programs write even to a log
        static const QRegularExpression ansi(QStringLiteral("\x1b\\[[0-9;?]*[A-Za-z]"));
        text.remove(ansi);
        m_waiting.push_back({ o.value(QLatin1String("__REALTIME_TIMESTAMP")).toString().toLongLong() / 1000,
                              o.value(QLatin1String("PRIORITY")).toString(QStringLiteral("6")).toInt(), text.trimmed() });
    }
    m_buffer.remove(0, from);
    if (int(m_waiting.size()) > kMax)
        m_waiting.erase(m_waiting.begin(), m_waiting.end() - kMax);
    if (!m_waiting.empty() && !m_flush.isActive())
        m_flush.start();
}

void Journal::flush()
{
    const int over = count() + int(m_waiting.size()) - kMax;
    if (over > 0 && count() > 0) {
        const int n = std::min(over, count());
        beginRemoveRows({}, 0, n - 1);
        m_lines.erase(m_lines.begin(), m_lines.begin() + n);
        endRemoveRows();
    }
    beginInsertRows({}, count(), count() + int(m_waiting.size()) - 1);
    m_lines.insert(m_lines.end(), m_waiting.begin(), m_waiting.end());
    m_waiting.clear();
    endInsertRows();
    m_loading = false;
    emit changed();
}

QString Journal::text() const
{
    QString out;
    for (const Line &l : m_lines)
        out += QDateTime::fromMSecsSinceEpoch(l.ms).toString(QStringLiteral("yyyy-MM-dd hh:mm:ss  ")) + l.message + QLatin1Char('\n');
    return out;
}
