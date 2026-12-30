#include "appusage.h"

#include "gpus.h"

#include <QDateTime>
#include <QFile>
#include <QObject>

#include <algorithm>
#include <cstring>
#include <map>

// A day's file starts with kMagic, followed by records:
//   'N'  u16 id, u8 length, name, u8 length, icon    a program or kind, numbered for this file
//   'A'  u32 minutes since 1970, u16 kind, u8 count, count × (u16 id, f32 value)
// As in History's files, records are only added, and one cut off at the end is dropped. A
// minute that's there twice was written before it was over; the later one counts.

namespace {

const QByteArray kMagic = QByteArrayLiteral("MITTARIA");
constexpr int kEveryMs = 9500;     // a little under ten seconds, for a timer that's early
constexpr double kLongest = 45;    // more between two samples: paused, so it says nothing about a minute
constexpr size_t kMost = 6;        // programs kept of each kind
constexpr size_t kInMemory = 1440; // minutes

quint32 nowMinute() { return quint32(QDateTime::currentMSecsSinceEpoch() / 60000); }

// Below this a program isn't worth naming
double least(const QString &kind)
{
    if (kind == QLatin1String("memory"))
        return 1 << 20;
    if (kind.startsWith(QLatin1String("disk:")) || kind.startsWith(QLatin1String("net:")))
        return 1024;
    return 0.1; // %
}

template <typename T> void add(QByteArray &out, T v) { out.append(reinterpret_cast<const char *>(&v), sizeof v); }
template <typename T> T take(const char *&p)
{
    T v;
    std::memcpy(&v, p, sizeof v);
    p += sizeof v;
    return v;
}

} // namespace

QString AppUsage::fileName(quint32 minute)
{
    return QDateTime::fromMSecsSinceEpoch(qint64(minute) * 60000).toUTC().toString(QStringLiteral("yyyy-MM-dd")) + QStringLiteral(".apps");
}

// ---- Measuring ----

void AppUsage::count(const QString &kind, const QString &name, const QString &icon, double value)
{
    if (value <= 0)
        return;
    Sum &s = m_sums[kind][name];
    s.value += value;
    if (s.icon.isEmpty())
        s.icon = icon;
}

bool AppUsage::sample(Gpus &gpus)
{
    const quint32 now = nowMinute();
    if (m_minute == 0)
        m_minute = now;
    if (m_last.isValid() && m_last.elapsed() < kEveryMs && now == m_minute)
        return false;
    m_last.start();

    m_table.sample();
    // The kernel needs a moment for each, so a few at a time after the first round
    m_table.updateFairShares(m_table.interval() > 0 ? 5 : 80, 60000);
    const double dt = m_table.interval();
    m_net.sample(dt);
    const auto busy = gpus.takeBusy();
    if (dt <= 0 || dt > kLongest)
        return false; // only a baseline to measure the next one against

    const QString cpu = QStringLiteral("cpu"), memory = QStringLiteral("memory"), read = QStringLiteral("disk:read"),
                  write = QStringLiteral("disk:write"), down = QStringLiteral("net:down"), up = QStringLiteral("net:up");
    const QString kernel = QObject::tr("Linux kernel");
    m_seconds += dt;
    m_latest.clear();
    for (const auto &kv : m_table.procs) {
        const auto &p = kv.second;
        const QString name = p.kernel ? kernel : ProcessTable::appName(p.app);
        if (!p.kernel) {
            Latest &l = m_latest[name];
            l.cpu += p.cpu + p.childCpu;
            l.memory += p.mem;
            l.game = l.game || p.app.startsWith(QLatin1String("game:"));
            if (l.icon.isEmpty())
                l.icon = p.icon;
        }
        count(cpu, name, p.icon, (p.cpu + p.childCpu) * dt);
        count(memory, name, p.icon, p.mem * dt);
        count(read, name, p.icon, p.rdRate * dt);
        count(write, name, p.icon, p.wrRate * dt);
    }
    auto countPid = [&](const QString &kind, int pid, double value) {
        const auto it = m_table.procs.find(pid);
        if (it != m_table.procs.end())
            count(kind, ProcessTable::appName(it->second.app), it->second.icon, value);
    };
    for (const NetApps::App &a : m_net.apps()) {
        if (a.pid == 0) {
            count(down, a.name, a.icon, a.down * dt);
            count(up, a.name, a.icon, a.up * dt);
        } else {
            countPid(down, a.pid, a.down * dt);
            countPid(up, a.pid, a.up * dt);
        }
    }
    for (auto gpu = busy.cbegin(); gpu != busy.cend(); ++gpu)
        for (auto it = gpu->cbegin(); it != gpu->cend(); ++it)
            countPid(QStringLiteral("gpu:%1:usage").arg(gpu.key()), it.key(), it.value() * dt);
    return true;
}

AppUsage::Minute AppUsage::current() const
{
    Minute m;
    m.at = m_minute;
    if (m_seconds <= 0)
        return m;
    for (auto k = m_sums.cbegin(); k != m_sums.cend(); ++k) {
        std::vector<Use> uses;
        for (auto it = k->cbegin(); it != k->cend(); ++it)
            uses.push_back({ it.key(), it->icon, float(it->value / m_seconds) });
        std::sort(uses.begin(), uses.end(), [](const Use &a, const Use &b) { return a.value > b.value; });
        double rest = 0;
        while (!uses.empty() && (uses.size() > kMost || uses.back().value < least(k.key()))) {
            rest += uses.back().value;
            uses.pop_back();
        }
        if (rest >= least(k.key()))
            uses.push_back({ QString(), QString(), float(rest) });
        if (!uses.empty())
            m.kinds.push_back({ k.key(), std::move(uses) });
    }
    return m;
}

void AppUsage::endMinute()
{
    const quint32 now = nowMinute();
    if (m_minute == 0 || now == m_minute)
        return;
    Minute m = current();
    if (!m.kinds.empty()) {
        m_minutes.push_back(std::move(m));
        if (m_minutes.size() > kInMemory)
            m_minutes.pop_front();
    }
    m_sums.clear();
    m_seconds = 0;
    m_minute = now;
}

void AppUsage::clear()
{
    m_minutes.clear();
    m_sums.clear();
    m_seconds = 0;
}

// ---- Files ----

// Goes through a file's records, calling row(minute, kind, uses)
template <typename Row> AppUsage::DayFile AppUsage::scan(const QByteArray &data, Row row)
{
    DayFile f;
    if (!data.startsWith(kMagic))
        return f;
    const char *p = data.constData() + kMagic.size(), *end = data.constData() + data.size();
    std::vector<Use> names;
    auto text = [&](QString *s) {
        if (end - p < 1)
            return false;
        const int length = take<quint8>(p);
        if (end - p < length)
            return false;
        *s = QString::fromUtf8(p, length);
        p += length;
        return true;
    };
    f.size = kMagic.size();
    while (end - p > 2) {
        const char type = *p++;
        if (type == 'N') {
            const quint16 id = take<quint16>(p);
            Use u{};
            if (!text(&u.name) || !text(&u.icon) || id != names.size())
                break;
            f.ids.insert(u.name + QChar(0) + u.icon, id);
            names.push_back(u);
        } else if (type == 'A') {
            if (end - p < 7)
                break;
            const quint32 minute = take<quint32>(p);
            const quint16 kind = take<quint16>(p);
            const int count = take<quint8>(p);
            if (end - p < count * 6 || kind >= names.size())
                break;
            row(minute, names[kind].name, count, [&](int i) {
                const char *at = p + i * 6;
                const quint16 id = take<quint16>(at);
                Use u = id < names.size() ? names[id] : Use{};
                u.value = take<float>(at);
                return u;
            });
            p += count * 6;
            f.last = std::max(f.last, minute);
        } else {
            break; // damaged
        }
        f.size = p - data.constData();
    }
    return f;
}

void AppUsage::write(const QString &dir, bool partly)
{
    std::map<QString, std::vector<Minute>> days;
    quint32 newest = m_written;
    for (const Minute &m : m_minutes)
        if (m.at > m_written) {
            days[fileName(m.at)].push_back(m);
            newest = m.at;
        }
    if (partly) {
        Minute m = current();
        if (!m.kinds.empty())
            days[fileName(m.at)].push_back(std::move(m));
    }
    for (const auto &[name, minutes] : days) {
        QFile f(dir + QLatin1Char('/') + name);
        if (!f.open(QIODevice::ReadWrite))
            return; // tried again next time
        DayFile day = scan(f.readAll(), [](quint32, const QString &, int, auto) {});
        QByteArray out;
        if (day.size < 0) { // new, or not one of ours
            f.resize(0);
            out = kMagic;
            day.size = 0;
        } else if (day.size < f.size()) {
            f.resize(day.size);
        }
        auto id = [&](const QString &n, const QString &icon) {
            const QByteArray a = n.toUtf8(), b = icon.toUtf8();
            // Neither is ever this long in earnest
            const QByteArray shortName = a.size() > 255 ? a.left(200) : a, shortIcon = b.size() > 255 ? QByteArray() : b;
            const QString key = QString::fromUtf8(shortName) + QChar(0) + QString::fromUtf8(shortIcon);
            const auto it = day.ids.constFind(key);
            if (it != day.ids.constEnd())
                return *it;
            const quint16 next = quint16(std::min<qsizetype>(day.ids.size(), 0xffff));
            if (next == 0xffff)
                return next;
            day.ids.insert(key, next);
            out += 'N';
            add(out, next);
            add(out, quint8(shortName.size()));
            out += shortName;
            add(out, quint8(shortIcon.size()));
            out += shortIcon;
            return next;
        };
        for (const Minute &m : minutes) {
            if (m.at < day.last)
                continue; // the one before us had it
            for (const Kind &k : m.kinds) {
                const quint16 kind = id(k.kind, QString());
                std::vector<std::pair<quint16, float>> values;
                for (const Use &u : k.uses)
                    values.emplace_back(id(u.name, u.icon), u.value);
                out += 'A';
                add(out, m.at);
                add(out, kind);
                add(out, quint8(values.size()));
                for (const auto &v : values) {
                    add(out, v.first);
                    add(out, v.second);
                }
            }
        }
        f.seek(day.size);
        if (f.write(out) != out.size())
            return;
    }
    m_written = newest;
}

QVariantMap AppUsage::at(const QString &dir, const QString &kind, quint32 minute) const
{
    bool measured = false;
    std::vector<Use> uses;
    auto look = [&](const Minute &m) {
        measured = true;
        for (const Kind &k : m.kinds)
            if (k.kind == kind)
                uses = k.uses;
    };
    if (minute == m_minute && m_seconds > 0) {
        look(current());
    } else {
        for (const Minute &m : m_minutes)
            if (m.at == minute)
                look(m);
    }
    if (!measured) {
        QFile f(dir + QLatin1Char('/') + fileName(minute));
        if (f.open(QIODevice::ReadOnly))
            scan(f.readAll(), [&](quint32 at, const QString &k, int count, auto use) {
                if (at != minute)
                    return;
                measured = true; // there's always something in memory, so every minute has a record
                if (k != kind)
                    return;
                uses.clear();
                for (int i = 0; i < count; ++i)
                    uses.push_back(use(i));
            });
    }
    QVariantList apps;
    for (const Use &u : uses)
        apps << QVariantMap{ { QStringLiteral("name"), u.name }, { QStringLiteral("icon"), u.icon }, { QStringLiteral("value"), double(u.value) } };
    return { { QStringLiteral("measured"), measured }, { QStringLiteral("apps"), apps } };
}
