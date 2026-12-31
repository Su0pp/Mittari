#include "history.h"

#include "nix.h"
#include "appusage.h"
#include "series.h"

#include <QCoreApplication>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>
#include <cstring>
#include <fcntl.h>
#include <limits>
#include <sys/file.h>
#include <unistd.h>

// A day's file starts with kMagic, followed by records:
//   'K'  u16 id, u8 length, name    gives a graph a number, valid in this file from here on
//   'M'  u32 minutes since 1970, u16 count, count × (u16 id, f32 value)
// Numbers are in the machine's own byte order. Records are only ever added; when Mittari is
// cut off halfway through one, reading stops there and the next writer cuts it away.

namespace {

const QByteArray kMagic = QByteArrayLiteral("MITTARI1");
constexpr int kFlushMinutes = 5; // how much can be lost, against how often the disk is woken
constexpr float kNone = std::numeric_limits<float>::quiet_NaN();
const QString kWanted = QStringLiteral("wanted");
const QString kUnit = QStringLiteral("mittari-recorder.service");

quint32 nowMinute() { return quint32(QDateTime::currentMSecsSinceEpoch() / 60000); }

template <typename T> void add(QByteArray &out, T v) { out.append(reinterpret_cast<const char *>(&v), sizeof v); }
template <typename T> T take(const char *&p)
{
    T v;
    std::memcpy(&v, p, sizeof v);
    p += sizeof v;
    return v;
}

} // namespace

History *History::s_instance = nullptr;

History::History(QObject *parent, bool background)
    : QObject(parent)
    , m_dir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/mittari/history"))
    , m_usage(std::make_unique<AppUsage>())
    , m_enabled(QSettings().value(QStringLiteral("keepHistory"), true).toBool())
{
    s_instance = this;
    if (m_enabled && QDir().mkpath(m_dir))
        m_watch.addPath(m_dir);
    connect(&m_watch, &QFileSystemWatcher::directoryChanged, this, [this] {
        const bool wanted = QFileInfo::exists(file(kWanted));
        if (!m_asking && wanted)
            answerFlush();
        else if (m_asking && !wanted)
            becomeReady();
    });
    if (background) {
        // From the start, so a window that opens knows there's someone to ask. If a window
        // has it now, the recorder takes over once that closes.
        if (m_enabled)
            lock();
        return;
    }

    m_patience.setSingleShot(true);
    m_patience.setInterval(1500);
    connect(&m_patience, &QTimer::timeout, this, &History::becomeReady);
    // In case nobody answered in time: by then it's on disk anyway
    m_reload.setSingleShot(true);
    m_reload.setInterval((kFlushMinutes + 1) * 60000);
    connect(&m_reload, &QTimer::timeout, this, [this] {
        if (m_lock >= 0 || !m_loaded)
            return; // we're the one writing
        m_loaded = false;
        load();
    });
    // After the constructor, so whoever made this can listen for ready()
    QTimer::singleShot(0, this, [this] {
        if (!recorderOutdated() || !writeUnit())
            return askForFlush();
        // Stopping makes the old recorder write out what it has
        systemctl({ QStringLiteral("daemon-reload") }, [this](const QString &) {
            systemctl({ QStringLiteral("restart"), kUnit }, [this](const QString &) { askForFlush(); });
        });
    });
}

// ---- Between Mittaris ----

// Another Mittari writes only every few minutes. Ask it for the rest.
void History::askForFlush()
{
    // Someone holds the lock, or the recorder runs and hasn't written for the first time yet
    bool other = m_enabled && recorder();
    if (m_enabled && !other) {
        const bool had = m_lock >= 0;
        other = !lock();
        if (!had)
            unlock();
    }
    QFile f(file(kWanted));
    if (!other || !f.open(QIODevice::WriteOnly)) {
        becomeReady();
        return;
    }
    m_asking = true;
    m_patience.start();
}

void History::answerFlush()
{
    if (!m_enabled || !lock())
        return; // another one writes, so it answers
    flush(true);
    QFile::remove(file(kWanted));
}

void History::becomeReady()
{
    if (m_ready)
        return;
    m_ready = true;
    const bool unanswered = m_asking && QFile::remove(file(kWanted));
    m_asking = false;
    m_patience.stop();
    if (m_loaded) { // a week view was quicker
        m_loaded = false;
        load();
    }
    if (unanswered)
        m_reload.start();
    emit ready();
}

History::~History()
{
    flush(true);
    unlock();
    if (s_instance == this)
        s_instance = nullptr;
}

void History::setEnabled(bool on)
{
    if (on == m_enabled)
        return;
    m_enabled = on;
    QSettings().setValue(QStringLiteral("keepHistory"), on);
    if (!on) {
        m_pending.clear();
        unlock();
        if (recorder())
            setRecorder(false);
    } else if (QDir().mkpath(m_dir) && m_watch.directories().isEmpty()) {
        m_watch.addPath(m_dir);
    }
    emit changed();
}

void History::track(Series *s) { m_tracked << s; }

void History::tick()
{
    const quint32 now = nowMinute();
    if (now == m_minute)
        return;
    const bool first = m_minute == 0;
    Minute m{ m_minute, {} };
    for (const QPointer<Series> &s : std::as_const(m_tracked)) {
        double average = 0;
        if (s && s->takeAverage(&average))
            m.values.emplace_back(s->key(), float(average));
    }
    m_minute = now;
    m_usage->endMinute();
    if (first || m.values.empty())
        return;
    if (m_loaded)
        put(m);
    if (!m_enabled)
        return;
    m_pending.push_back(std::move(m));
    if (++m_sinceFlush >= kFlushMinutes)
        flush();
}

// ---- Files ----

QString History::dayName(quint32 minute)
{
    return QDateTime::fromMSecsSinceEpoch(qint64(minute) * 60000).toUTC().toString(QStringLiteral("yyyy-MM-dd")) + QStringLiteral(".minutes");
}

// Goes through a file's records, calling row(name, minute, value). `size` in the result is
// how much of it is whole.
template <typename Row> History::DayFile History::scan(const QByteArray &data, Row row)
{
    DayFile f;
    if (!data.startsWith(kMagic))
        return f;
    const char *p = data.constData() + kMagic.size(), *end = data.constData() + data.size();
    QHash<quint16, QString> names;
    f.size = kMagic.size();
    while (end - p > 1) {
        const char type = *p++;
        if (type == 'K') {
            if (end - p < 3)
                break;
            const quint16 id = take<quint16>(p);
            const int length = take<quint8>(p);
            if (end - p < length)
                break;
            const QString name = QString::fromUtf8(p, length);
            p += length;
            names.insert(id, name);
            f.ids.insert(name, id);
        } else if (type == 'M') {
            if (end - p < 6)
                break;
            const quint32 minute = take<quint32>(p);
            const int count = take<quint16>(p);
            if (end - p < count * 6)
                break;
            for (int i = 0; i < count; ++i) {
                const quint16 id = take<quint16>(p);
                const float value = take<float>(p);
                const auto n = names.constFind(id);
                if (n != names.constEnd())
                    row(*n, minute, value);
            }
            f.last = std::max(f.last, minute);
        } else {
            break; // damaged
        }
        f.size = p - data.constData();
    }
    return f;
}

bool History::lock()
{
    if (m_lock >= 0)
        return true;
    if (!QDir().mkpath(m_dir))
        return false;
    // The kernel lets go of it when the process ends, however that happens
    m_lock = ::open(QFile::encodeName(file(QStringLiteral("lock"))).constData(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (m_lock >= 0 && ::flock(m_lock, LOCK_EX | LOCK_NB) != 0) {
        ::close(m_lock);
        m_lock = -1;
    }
    return m_lock >= 0;
}

void History::unlock()
{
    if (m_lock >= 0)
        ::close(m_lock);
    m_lock = -1;
}

void History::flush(bool partly)
{
    if (!partly)
        m_sinceFlush = 0;
    if (!m_enabled)
        return;
    if (partly && m_minute == nowMinute()) {
        Minute m{ m_minute, {} };
        for (const QPointer<Series> &s : std::as_const(m_tracked)) {
            double average = 0;
            if (s && s->average(&average))
                m.values.emplace_back(s->key(), float(average));
        }
        if (!m.values.empty())
            m_pending.push_back(std::move(m));
    }
    if (m_pending.empty())
        return;
    if (!lock()) {
        // Another Mittari writes. Keep a little more than it may not have written yet, in
        // case it ends and this one takes over.
        const size_t keep = 2 * kFlushMinutes;
        if (m_pending.size() > keep)
            m_pending.erase(m_pending.begin(), m_pending.end() - keep);
        return;
    }
    for (size_t i = 0; i < m_pending.size();) {
        const QString name = dayName(m_pending[i].at);
        QFile f(file(name));
        if (!f.open(QIODevice::ReadWrite))
            break;
        DayFile day = scan(f.readAll(), [](const QString &, quint32, float) {});
        QByteArray out;
        if (day.size < 0) { // new, or not one of ours
            f.resize(0);
            out = kMagic;
            day.size = 0;
        } else if (day.size < f.size()) {
            f.resize(day.size);
        }
        for (; i < m_pending.size() && dayName(m_pending[i].at) == name; ++i) {
            const Minute &m = m_pending[i];
            if (m.at < day.last)
                continue; // the one before us had it. The last may have been half a minute.
            for (const auto &v : m.values) {
                if (day.ids.contains(v.first))
                    continue;
                const QByteArray key = v.first.toUtf8().left(255);
                const quint16 id = quint16(day.ids.size());
                day.ids.insert(v.first, id);
                out += 'K';
                add(out, id);
                add(out, quint8(key.size()));
                out += key;
            }
            out += 'M';
            add(out, m.at);
            add(out, quint16(m.values.size()));
            for (const auto &v : m.values) {
                add(out, day.ids.value(v.first));
                add(out, v.second);
            }
        }
        f.seek(day.size);
        f.write(out);
    }
    m_pending.clear();
    m_usage->write(m_dir, partly);
    logBatteries();
    removeOld();
    emit changed();
}

void History::removeOld()
{
    // Names start with the day, so they compare like dates
    const QString oldest = dayName(nowMinute() - kMinutes).left(10);
    for (const QString &f : QDir(m_dir).entryList({ QStringLiteral("*.minutes"), QStringLiteral("*.apps") }, QDir::Files))
        if (f.left(10) < oldest)
            QFile::remove(file(f));
}

QVariantMap History::usedBy(const QString &kind, double ms) const
{
    const quint32 minute = quint32(ms / 60000);
    QVariantMap m = m_usage->at(m_dir, kind, minute);
    m.insert(QStringLiteral("from"), double(minute) * 60000);
    return m;
}

double History::bytes() const
{
    double sum = 0;
    for (const QFileInfo &f : QDir(m_dir).entryInfoList(QDir::Files))
        sum += double(f.size());
    return sum;
}

double History::since() const
{
    const QStringList l = QDir(m_dir).entryList({ QStringLiteral("*.minutes") }, QDir::Files, QDir::Name);
    if (l.isEmpty())
        return 0;
    QFile f(file(l.first()));
    if (!f.open(QIODevice::ReadOnly))
        return 0;
    quint32 first = 0;
    scan(f.readAll(), [&](const QString &, quint32 m, float) { first = first ? std::min(first, m) : m; });
    return double(first) * 60000;
}

void History::clear()
{
    // The recorder opens its file anew each time, so it copes with this too
    for (const QString &f : QDir(m_dir).entryList({ QStringLiteral("*.minutes"), QStringLiteral("*.apps"), QStringLiteral("battery.csv") }, QDir::Files))
        QFile::remove(file(f));
    m_pending.clear();
    m_usage->clear();
    m_week.clear();
    if (m_loaded)
        for (auto it = m_long.cbegin(); it != m_long.cend(); ++it)
            it.value()->assignMinutes(std::vector<float>(kMinutes, kNone), qint64(m_end));
    emit batteryLogged();
    emit changed();
}

// ---- The week in memory ----

void History::load()
{
    if (m_loaded)
        return;
    m_loaded = true;
    m_week.clear();
    m_end = nowMinute() - 1; // this minute isn't over
    const quint32 start = m_end - kMinutes + 1;
    auto row = [&](const QString &key, quint32 minute, float value) {
        if (minute < start || minute > m_end)
            return;
        std::vector<float> &v = m_week[key];
        if (v.empty())
            v.assign(kMinutes, kNone);
        v[minute - start] = value;
    };
    const QString oldest = dayName(start);
    for (const QString &name : QDir(m_dir).entryList({ QStringLiteral("*.minutes") }, QDir::Files, QDir::Name)) {
        QFile f(file(name));
        if (name >= oldest && f.open(QIODevice::ReadOnly))
            scan(f.readAll(), row);
    }
    for (const Minute &m : m_pending)
        for (const auto &v : m.values)
            row(v.first, m.at, v.second);
    for (auto it = m_long.cbegin(); it != m_long.cend(); ++it)
        it.value()->assignMinutes(m_week.value(it.key(), std::vector<float>(kMinutes, kNone)), qint64(m_end));
    emit minuteAdded();
}

QHash<QString, std::vector<float>> History::recent(int minutes) const
{
    QHash<QString, std::vector<float>> out;
    const quint32 end = nowMinute(), start = end - quint32(minutes) + 1;
    QStringList names{ dayName(start) };
    if (dayName(end) != names.first())
        names << dayName(end);
    for (const QString &name : std::as_const(names)) {
        QFile f(file(name));
        if (!f.open(QIODevice::ReadOnly))
            continue;
        scan(f.readAll(), [&](const QString &key, quint32 minute, float value) {
            if (minute < start || minute > end)
                return;
            std::vector<float> &v = out[key];
            if (v.empty())
                v.assign(size_t(minutes), kNone);
            v[minute - start] = value;
        });
    }
    return out;
}

// Moves the week forward to end at `end`, with nothing in the new minutes yet
void History::advance(quint32 end)
{
    if (end <= m_end)
        return;
    const size_t n = std::min<size_t>(end - m_end, kMinutes);
    for (std::vector<float> &v : m_week) {
        v.erase(v.begin(), v.begin() + qptrdiff(n));
        v.insert(v.end(), n, kNone);
    }
    m_end = end;
}

void History::put(const Minute &m)
{
    if (m.at <= m_end && m_end - m.at >= quint32(kMinutes))
        return;
    const quint32 before = m_end;
    advance(m.at);
    const size_t slot = size_t(kMinutes - 1 - (m_end - m.at));
    for (const auto &v : m.values) {
        std::vector<float> &week = m_week[v.first];
        if (week.empty())
            week.assign(kMinutes, kNone);
        week[slot] = v.second;
    }
    for (auto it = m_long.cbegin(); it != m_long.cend(); ++it) {
        const auto w = m_week.constFind(it.key());
        if (m_end == before + 1)
            it.value()->pushMinute(w == m_week.constEnd() ? kNone : w->back(), qint64(m_end));
        else // skipped some (asleep), or the clock went back
            it.value()->assignMinutes(w == m_week.constEnd() ? std::vector<float>(kMinutes, kNone) : *w, qint64(m_end));
    }
    emit minuteAdded();
}

Series *History::longTerm(const QString &key)
{
    if (key.isEmpty())
        return nullptr;
    load();
    Series *&s = m_long[key];
    if (!s) {
        s = new Series(kMinutes, this);
        s->assignMinutes(m_week.value(key, std::vector<float>(kMinutes, kNone)), qint64(m_end));
    }
    return s;
}

// ---- Batteries ----

void History::logBatteries()
{
    if (m_batteries.isEmpty())
        return;
    const QString today = QDate::currentDate().toString(Qt::ISODate);
    QFile f(file(QStringLiteral("battery.csv")));
    if (!f.open(QIODevice::ReadWrite))
        return;
    const QByteArray had = f.readAll();
    QByteArray out;
    if (had.isEmpty())
        out = "date,battery,health %,cycles,capacity Wh,design capacity Wh\n";
    else if (!had.endsWith('\n'))
        out = "\n";
    bool added = false;
    for (const Battery &b : std::as_const(m_batteries)) {
        QString name = b.name;
        name.remove(QLatin1Char(','));
        const QByteArray start = (today + QLatin1Char(',') + name + QLatin1Char(',')).toUtf8();
        if (b.health < 0 || had.contains(start))
            continue;
        auto number = [](double v) { return v < 0 ? QByteArray() : QByteArray::number(v, 'f', 2); };
        out += start + number(b.health) + ',' + (b.cycles > 0 ? QByteArray::number(qint64(b.cycles)) : QByteArray()) + ',' + number(b.full)
             + ',' + number(b.design) + '\n';
        added = true;
    }
    if (!added)
        return;
    f.write(out);
    f.close();
    emit batteryLogged();
}

std::vector<History::BatteryDay> History::readBattery(const QString &name)
{
    std::vector<BatteryDay> out;
    QFile f(file(QStringLiteral("battery.csv")));
    if (f.open(QIODevice::ReadOnly)) {
        for (const QByteArray &line : f.readAll().split('\n')) {
            const QList<QByteArray> c = line.split(',');
            const QDate d = QDate::fromString(QString::fromLatin1(c.value(0)), Qt::ISODate);
            bool ok = false;
            const double health = c.value(2).toDouble(&ok);
            if (ok && d.isValid() && QString::fromUtf8(c.value(1)) == name)
                out.push_back({ d.toJulianDay(), health, c.value(3).isEmpty() ? -1 : c.value(3).toDouble() });
        }
    }
    // Today counts from the start, also before it's written
    const qint64 today = QDate::currentDate().toJulianDay();
    for (const Battery &b : std::as_const(m_batteries))
        if (b.name == name && b.health >= 0 && (out.empty() || out.back().day < today))
            out.push_back({ today, b.health, b.cycles });
    std::stable_sort(out.begin(), out.end(), [](const BatteryDay &a, const BatteryDay &b) { return a.day < b.day; });
    return out;
}

Series *History::batteryHealth(const QString &name)
{
    Series *&s = m_health[name];
    if (!s)
        s = new Series(100000, this);
    const std::vector<BatteryDay> days = readBattery(name);
    std::vector<double> values;
    std::vector<qint64> times;
    if (!days.empty()) {
        const qint64 last = QDate::currentDate().toJulianDay(), first = std::min(days.front().day, last);
        values.assign(size_t(last - first + 1), std::numeric_limits<double>::quiet_NaN());
        for (qint64 d = first; d <= last; ++d)
            times.push_back(QDateTime(QDate::fromJulianDay(d), QTime(12, 0)).toMSecsSinceEpoch());
        for (const BatteryDay &d : days)
            if (d.day <= last)
                values[size_t(d.day - first)] = d.health;
    }
    s->assign(values, times);
    return s;
}

QVariantMap History::batteryStart(const QString &name)
{
    const std::vector<BatteryDay> days = readBattery(name);
    if (days.empty())
        return {};
    const qint64 today = QDate::currentDate().toJulianDay();
    return { { QStringLiteral("days"), int(days.size()) },
             { QStringLiteral("span"), int(std::max<qint64>(0, today - days.front().day) + 1) },
             { QStringLiteral("since"), double(QDateTime(QDate::fromJulianDay(days.front().day), QTime(12, 0)).toMSecsSinceEpoch()) },
             { QStringLiteral("health"), days.front().health },
             { QStringLiteral("cycles"), days.front().cycles } };
}

// ---- The recorder service ----

QString History::unitPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/systemd/user/") + kUnit;
}

bool History::recorder() const { return QFileInfo::exists(unitPath()); }

bool History::writeUnit()
{
    QString program = nix::ownProgram();
    program.replace(QLatin1Char('\\'), QLatin1String("\\\\")).replace(QLatin1Char('"'), QLatin1String("\\\""))
        .replace(QLatin1Char('%'), QLatin1String("%%")).replace(QLatin1Char('$'), QLatin1String("$$"));
    QDir().mkpath(QFileInfo(unitPath()).path());
    QSaveFile f(unitPath());
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(QStringLiteral("# Written by Mittari. Turn it off in Mittari's settings, under History.\n"
                           "# Version %2\n"
                           "[Unit]\n"
                           "Description=Mittari's history recorder\n"
                           "\n"
                           "[Service]\n"
                           "ExecStart=\"%1\" --record\n"
                           "Nice=10\n"
                           "Restart=on-failure\n"
                           "RestartSec=60\n"
                           "\n"
                           "[Install]\n"
                           "WantedBy=default.target\n").arg(program, QCoreApplication::applicationVersion()).toUtf8());
    return f.commit();
}

// After an update the old program may still be recording, and the service starts one
// particular file, which can be gone (when Mittari was installed after it ran from the build
// folder, say). Either way the service gets written anew, for this program.
bool History::recorderOutdated() const
{
    QFile f(unitPath());
    if (nix::isManaged(unitPath()) || !f.open(QIODevice::ReadOnly))
        return false;
    const QString text = QString::fromUtf8(f.readAll());
    QString program = text.section(QLatin1String("ExecStart=\""), 1, 1).section(QLatin1String("\" --record"), 0, 0);
    program.replace(QLatin1String("%%"), QLatin1String("%")).replace(QLatin1String("$$"), QLatin1String("$"));
    // One version's own folder, which gets deleted once it's old, though there's a lasting link now
    if (program.startsWith(QLatin1String("/nix/store/")) && !nix::ownProgram().startsWith(QLatin1String("/nix/store/")))
        return true;
    return !QFileInfo::exists(program) || !text.contains(QStringLiteral("# Version %1\n").arg(QCoreApplication::applicationVersion()));
}

void History::systemctl(const QStringList &args, std::function<void(const QString &)> done)
{
    auto *p = m_recorderProcess = new QProcess(this);
    auto end = [this, p, done](const QString &error) {
        p->deleteLater();
        m_recorderProcess = nullptr;
        done(error);
        emit changed();
    };
    connect(p, &QProcess::finished, this, [p, end](int code, QProcess::ExitStatus status) {
        const QString said = QString::fromUtf8(p->readAllStandardError()).trimmed();
        end(status == QProcess::NormalExit && code == 0 ? QString() : said.isEmpty() ? tr("systemctl failed.") : said.section(QLatin1Char('\n'), -1));
    });
    connect(p, &QProcess::errorOccurred, this, [end](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            end(tr("systemctl couldn't be started."));
    });
    p->start(nix::tool(QStringLiteral("systemctl")), QStringList{ QStringLiteral("--user") } + args);
}

void History::setRecorder(bool on)
{
    if (m_recorderProcess)
        return;
    if (!on && nix::isManaged(unitPath())) {
        emit recorderFinished(false, tr("Your Nix configuration has its service, so change it there."));
    } else if (!on) {
        systemctl({ QStringLiteral("disable"), QStringLiteral("--now"), kUnit }, [this](const QString &) {
            // Without its file it can't start again, whatever systemctl made of it
            QFile::remove(unitPath());
            systemctl({ QStringLiteral("daemon-reload") }, [this](const QString &) { emit recorderFinished(false, {}); });
        });
    } else if (nix::isManaged(unitPath())) {
        emit recorderFinished(true, tr("Your Nix configuration has its service, so change it there."));
    } else if (!writeUnit()) {
        emit recorderFinished(true, tr("%1 couldn't be written.").arg(unitPath()));
    } else {
        systemctl({ QStringLiteral("daemon-reload") }, [this](const QString &) {
            systemctl({ QStringLiteral("enable"), QStringLiteral("--now"), kUnit }, [this](const QString &error) {
                if (!error.isEmpty())
                    QFile::remove(unitPath());
                emit recorderFinished(true, error);
            });
        });
    }
    emit changed();
}
