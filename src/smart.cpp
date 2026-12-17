#include "smart.h"

#include <QDBusArgument>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFileInfo>
#include <QMap>
#include <QSet>

namespace {

const QString kService = QStringLiteral("org.freedesktop.UDisks2");
const QString kAta = QStringLiteral("org.freedesktop.UDisks2.Drive.Ata");
const QString kNvme = QStringLiteral("org.freedesktop.UDisks2.NVMe.Controller");

// For testing with a fake udisks2: MITTARI_UDISKS_BUS=session uses the session bus.
QDBusConnection pickBus()
{
    return qEnvironmentVariable("MITTARI_UDISKS_BUS") == QLatin1String("session")
        ? QDBusConnection::sessionBus() : QDBusConnection::systemBus();
}

QString nvmeWarning(const QString &w)
{
    if (w == QLatin1String("spare")) return QObject::tr("Spare blocks are running out");
    if (w == QLatin1String("temperature")) return QObject::tr("It has been too hot");
    if (w == QLatin1String("degraded")) return QObject::tr("The drive reports its reliability is degraded");
    if (w == QLatin1String("readonly")) return QObject::tr("The drive has switched itself to read-only");
    if (w == QLatin1String("volatile_mem")) return QObject::tr("Its power-loss backup has failed");
    if (w == QLatin1String("pmr_readonly")) return QObject::tr("Its persistent memory is read-only");
    return w;
}

// "1 bad sector" / "3 bad sectors"
QString count(qlonglong n, const char *one, const char *many)
{
    return QString::fromUtf8(n == 1 ? one : many).arg(n);
}

// "sv" maps come back as QDBusArgument when nested; this unwraps either form.
QVariantMap toMap(const QVariant &v)
{
    if (v.canConvert<QDBusArgument>())
        return qdbus_cast<QVariantMap>(v.value<QDBusArgument>());
    return v.toMap();
}

} // namespace

Smart::Smart(QObject *parent)
    : QObject(parent)
    , m_bus(pickBus())
{
    // udisks2 refreshes SMART about every ten minutes; asking every five is plenty.
    m_timer.setInterval(5 * 60 * 1000);
    connect(&m_timer, &QTimer::timeout, this, &Smart::refresh);
    m_timer.start();
    QTimer::singleShot(1500, this, &Smart::refresh); // after the window is up
}

void Smart::refresh()
{
    if (!m_bus.isConnected()) {
        m_reason = tr("Can't reach the system bus.");
        emit changed();
        return;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(kService, QStringLiteral("/org/freedesktop/UDisks2"),
                                                       QStringLiteral("org.freedesktop.DBus.ObjectManager"),
                                                       QStringLiteral("GetManagedObjects"));
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(call, 5000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const QDBusMessage reply = w->reply();
        if (reply.type() == QDBusMessage::ErrorMessage) {
            m_reason = reply.errorName() == QLatin1String("org.freedesktop.DBus.Error.ServiceUnknown")
                ? tr("Drive health needs udisks2, which isn't running.")
                : tr("udisks2 didn't answer: %1").arg(reply.errorMessage());
            emit changed();
            return;
        }
        gotObjects(reply);
    });
}

void Smart::gotObjects(const QDBusMessage &reply)
{
    m_reason.clear();
    if (reply.arguments().isEmpty())
        return;

    // a{oa{sa{sv}}}: object → interface → properties
    QMap<QString, QMap<QString, QVariantMap>> objects;
    const QDBusArgument arg = reply.arguments().first().value<QDBusArgument>();
    arg.beginMap();
    while (!arg.atEnd()) {
        arg.beginMapEntry();
        QDBusObjectPath path;
        arg >> path;
        QMap<QString, QVariantMap> ifaces;
        arg.beginMap();
        while (!arg.atEnd()) {
            arg.beginMapEntry();
            QString name;
            QVariantMap props;
            arg >> name >> props;
            arg.endMapEntry();
            ifaces.insert(name, props);
        }
        arg.endMap();
        arg.endMapEntry();
        objects.insert(path.path(), ifaces);
    }
    arg.endMap();

    // Whole-disk block devices tell us which drive object is which kernel name
    QHash<QString, QString> diskOfDrive; // drive object path → "nvme0n1"
    for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
        const auto &ifaces = it.value();
        if (!ifaces.contains(QStringLiteral("org.freedesktop.UDisks2.Block"))
            || ifaces.contains(QStringLiteral("org.freedesktop.UDisks2.Partition")))
            continue;
        const QVariantMap block = ifaces.value(QStringLiteral("org.freedesktop.UDisks2.Block"));
        const QString drive = block.value(QStringLiteral("Drive")).value<QDBusObjectPath>().path();
        QByteArray dev = block.value(QStringLiteral("Device")).toByteArray();
        while (dev.endsWith('\0'))
            dev.chop(1);
        if (drive.isEmpty() || drive == QLatin1String("/") || dev.isEmpty())
            continue;
        const QString name = QFileInfo(QString::fromUtf8(dev)).fileName();
        if (!diskOfDrive.contains(drive) || name.size() < diskOfDrive.value(drive).size())
            diskOfDrive.insert(drive, name);
    }

    QSet<QString> seen;
    for (auto it = diskOfDrive.cbegin(); it != diskOfDrive.cend(); ++it) {
        const auto ifaces = objects.value(it.key());
        if (ifaces.contains(kNvme)) {
            readNvme(it.value(), QDBusObjectPath(it.key()), ifaces.value(kNvme));
            seen.insert(it.value());
        } else if (ifaces.contains(kAta) && ifaces.value(kAta).value(QStringLiteral("SmartSupported")).toBool()) {
            readAta(it.value(), QDBusObjectPath(it.key()), ifaces.value(kAta));
            seen.insert(it.value());
        }
    }
    for (auto it = m_health.begin(); it != m_health.end();) {
        if (!seen.contains(it.key()))
            it = m_health.erase(it);
        else
            ++it;
    }
    emit changed();
}

void Smart::readNvme(const QString &disk, const QDBusObjectPath &drive, const QVariantMap &props)
{
    QVariantMap h;
    const QStringList warnings = props.value(QStringLiteral("SmartCriticalWarning")).toStringList();
    QStringList problems;
    for (const QString &w : warnings)
        problems << nvmeWarning(w);
    h.insert(QStringLiteral("status"), warnings.isEmpty() ? QStringLiteral("good") : QStringLiteral("failing"));
    h.insert(QStringLiteral("problems"), problems);
    const double kelvin = props.value(QStringLiteral("SmartTemperature")).toDouble();
    h.insert(QStringLiteral("temperature"), kelvin > 0 ? kelvin - 273.15 : -1.0);
    const QVariant poh = props.value(QStringLiteral("SmartPowerOnHours"));
    h.insert(QStringLiteral("powerOnHours"), poh.isValid() ? poh.toDouble() : -1.0);
    h.insert(QStringLiteral("selfTest"), props.value(QStringLiteral("SmartSelftestStatus")).toString());
    h.insert(QStringLiteral("updated"), props.value(QStringLiteral("SmartUpdated")).toDouble());

    QDBusMessage call = QDBusMessage::createMethodCall(kService, drive.path(), kNvme, QStringLiteral("SmartGetAttributes"));
    call << QVariantMap();
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(call, 5000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, disk, h]() mutable {
        w->deleteLater();
        const QDBusMessage reply = w->reply();
        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
            const QVariantMap a = toMap(reply.arguments().first());
            auto num = [&](const char *k) { return a.contains(QLatin1String(k)) ? a.value(QLatin1String(k)).toDouble() : -1.0; };
            const double used = num("percent_used"), spare = num("avail_spare"), thresh = num("spare_thresh");
            const double media = num("media_errors");
            h.insert(QStringLiteral("lifeUsed"), used);
            h.insert(QStringLiteral("spare"), spare);
            h.insert(QStringLiteral("spareThreshold"), thresh);
            h.insert(QStringLiteral("dataRead"), num("total_data_read"));
            h.insert(QStringLiteral("dataWritten"), num("total_data_written"));
            h.insert(QStringLiteral("powerCycles"), num("power_cycles"));
            h.insert(QStringLiteral("unsafeShutdowns"), num("unsafe_shutdowns"));
            h.insert(QStringLiteral("mediaErrors"), media);
            QStringList problems = h.value(QStringLiteral("problems")).toStringList();
            bool warn = false;
            if (used >= 90) { problems << tr("It has used %1 % of its rated life").arg(int(used)); warn = true; }
            if (media > 0) { problems << count(qlonglong(media), "%1 media error recorded", "%1 media errors recorded"); warn = true; }
            const bool spareCritical = problems.contains(nvmeWarning(QStringLiteral("spare")));
            if (!spareCritical && spare >= 0 && thresh >= 0 && spare < thresh + 10) { problems << tr("Spare blocks are getting low (%1 %)").arg(int(spare)); warn = true; }
            h.insert(QStringLiteral("problems"), problems);
            if (warn && h.value(QStringLiteral("status")).toString() == QLatin1String("good"))
                h.insert(QStringLiteral("status"), QStringLiteral("warning"));
        }
        finish(disk, h);
    });
}

void Smart::readAta(const QString &disk, const QDBusObjectPath &drive, const QVariantMap &props)
{
    QVariantMap h;
    const bool failing = props.value(QStringLiteral("SmartFailing")).toBool();
    QStringList problems;
    if (failing)
        problems << tr("The drive predicts it will fail soon");
    const int attrsFailing = props.value(QStringLiteral("SmartNumAttributesFailing")).toInt();
    const qlonglong bad = props.value(QStringLiteral("SmartNumBadSectors")).toLongLong();
    const double kelvin = props.value(QStringLiteral("SmartTemperature")).toDouble();
    h.insert(QStringLiteral("temperature"), kelvin > 0 ? kelvin - 273.15 : -1.0);
    const double secs = props.value(QStringLiteral("SmartPowerOnSeconds")).toDouble();
    h.insert(QStringLiteral("powerOnHours"), secs > 0 ? secs / 3600 : -1.0);
    h.insert(QStringLiteral("badSectors"), double(bad));
    h.insert(QStringLiteral("selfTest"), props.value(QStringLiteral("SmartSelftestStatus")).toString());
    h.insert(QStringLiteral("updated"), props.value(QStringLiteral("SmartUpdated")).toDouble());
    h.insert(QStringLiteral("status"), failing ? QStringLiteral("failing") : QStringLiteral("good"));
    h.insert(QStringLiteral("problems"), problems);
    if (!props.value(QStringLiteral("SmartEnabled")).toBool()) {
        h.insert(QStringLiteral("problems"), QStringList{ tr("SMART is turned off on this drive") });
        finish(disk, h);
        return;
    }

    QDBusMessage call = QDBusMessage::createMethodCall(kService, drive.path(), kAta, QStringLiteral("SmartGetAttributes"));
    call << QVariantMap();
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(call, 5000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, disk, h, attrsFailing, bad]() mutable {
        w->deleteLater();
        const QDBusMessage reply = w->reply();
        QStringList problems = h.value(QStringLiteral("problems")).toStringList();
        bool warn = attrsFailing > 0 || bad > 0;
        if (bad > 0)
            problems << count(bad, "%1 bad sector", "%1 bad sectors");
        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
            // a(ysqiiixia{sv}): id, name, flags, value, worst, threshold, pretty, unit, extra
            const QDBusArgument arg = reply.arguments().first().value<QDBusArgument>();
            double life = -1, realloc = -1, pending = -1, uncorrectable = -1, crc = -1, cycles = -1, unsafe = -1;
            double written = -1, read = -1;
            arg.beginArray();
            while (!arg.atEnd()) {
                uchar id = 0;
                QString name;
                ushort flags = 0;
                int value = 0, worst = 0, threshold = 0, unit = 0;
                qlonglong pretty = 0;
                QVariantMap extra;
                arg.beginStructure();
                arg >> id >> name >> flags >> value >> worst >> threshold >> pretty >> unit >> extra;
                arg.endStructure();
                switch (id) {
                case 5: realloc = double(pretty); break;
                case 12: cycles = double(pretty); break;
                case 169: case 177: case 202: case 231: case 233:
                    if (value > 0 && value <= 100) life = 100 - value; // normalised value = life left
                    break;
                case 174: case 192: unsafe = double(pretty); break;
                case 197: pending = double(pretty); break;
                case 198: uncorrectable = double(pretty); break;
                case 199: crc = double(pretty); break;
                case 241: written = double(pretty) * 512; break;
                case 242: read = double(pretty) * 512; break;
                }
                if (threshold > 0 && value > 0 && value <= threshold) {
                    problems << tr("“%1” is below the maker's limit").arg(name.replace(QLatin1Char('_'), QLatin1Char(' ')));
                    warn = true;
                }
            }
            arg.endArray();
            h.insert(QStringLiteral("lifeUsed"), life);
            h.insert(QStringLiteral("powerCycles"), cycles);
            h.insert(QStringLiteral("unsafeShutdowns"), unsafe);
            h.insert(QStringLiteral("dataWritten"), written);
            h.insert(QStringLiteral("dataRead"), read);
            h.insert(QStringLiteral("mediaErrors"), uncorrectable);
            if (realloc > 0) { problems << count(qlonglong(realloc), "%1 sector has been replaced", "%1 sectors have been replaced"); warn = true; }
            if (pending > 0) { problems << count(qlonglong(pending), "%1 sector is waiting to be replaced", "%1 sectors are waiting to be replaced"); warn = true; }
            if (uncorrectable > 0) { problems << count(qlonglong(uncorrectable), "%1 sector couldn't be read", "%1 sectors couldn't be read"); warn = true; }
            if (crc > 0) problems << count(qlonglong(crc), "%1 connection error; often a loose or worn cable", "%1 connection errors; often a loose or worn cable");
            if (life >= 90) { problems << tr("It has used %1 % of its rated life").arg(int(life)); warn = true; }
        }
        problems.removeDuplicates();
        h.insert(QStringLiteral("problems"), problems);
        if (warn && h.value(QStringLiteral("status")).toString() == QLatin1String("good"))
            h.insert(QStringLiteral("status"), QStringLiteral("warning"));
        finish(disk, h);
    });
}

void Smart::finish(const QString &disk, QVariantMap h)
{
    m_health.insert(disk, h);
    emit changed();
}
