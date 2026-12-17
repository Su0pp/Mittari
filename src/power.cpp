#include "power.h"

#include "sysfs.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QDir>
#include <QFileInfo>
#include <QObject>

#include <algorithm>
#include <cmath>

namespace {

// power_supply files are in µWh, µAh, µW, µA and µV
double micro(const QString &dir, const char *file)
{
    const double v = sysfs::number(dir + QLatin1String(file));
    return v < 0 ? -1 : v / 1e6;
}

} // namespace

Power::Power()
{
    // RAPL: the processor package's energy counter. Since 2020 most kernels only let root
    // read it; then the reading simply isn't shown.
    const QString rapl = sysfs::path(QStringLiteral("/sys/class/powercap/intel-rapl:0/"));
    if (sysfs::number(rapl + QStringLiteral("energy_uj")) >= 0) {
        m_raplPath = rapl + QStringLiteral("energy_uj");
        m_raplMax = sysfs::number(rapl + QStringLiteral("max_energy_range_uj"), 0);
    }

    // power-profiles-daemon: the newer name first, then the original one
    QDBusConnection bus = QDBusConnection::systemBus();
    if (bus.isConnected() && bus.interface()) {
        const QStringList names = bus.interface()->registeredServiceNames().value();
        const struct { const char *service, *path; } known[] = {
            { "org.freedesktop.UPower.PowerProfiles", "/org/freedesktop/UPower/PowerProfiles" },
            { "net.hadess.PowerProfiles", "/net/hadess/PowerProfiles" },
        };
        for (const auto &k : known) {
            if (names.contains(QLatin1String(k.service)) || bus.interface()->isServiceRegistered(QLatin1String(k.service)).value()) {
                m_service = QLatin1String(k.service);
                m_path = QLatin1String(k.path);
                m_iface = QLatin1String(k.service);
                break;
            }
        }
    }
    sample(0);
}

void Power::sample(double dt)
{
    // Batteries and the charger
    m_batteries.clear();
    m_hasAc = false;
    m_ac = false;
    const QString base = sysfs::path(QStringLiteral("/sys/class/power_supply/"));
    for (const QString &name : QDir(base).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::System)) {
        const QString d = base + name + QLatin1Char('/');
        const QString type = sysfs::text(d + QStringLiteral("type"));
        if (type == QLatin1String("Mains")) {
            m_hasAc = true;
            m_ac = m_ac || sysfs::number(d + QStringLiteral("online"), 0) > 0;
            continue;
        }
        if (type != QLatin1String("Battery"))
            continue;
        Battery b;
        b.name = name;
        b.device = sysfs::text(d + QStringLiteral("scope")) == QLatin1String("Device");
        b.model = sysfs::text(d + QStringLiteral("model_name"));
        b.manufacturer = sysfs::text(d + QStringLiteral("manufacturer"));
        b.technology = sysfs::text(d + QStringLiteral("technology"));
        b.status = sysfs::text(d + QStringLiteral("status"));
        b.percent = sysfs::number(d + QStringLiteral("capacity"));
        b.voltage = micro(d, "voltage_now");
        b.cycles = sysfs::number(d + QStringLiteral("cycle_count"));
        if (b.cycles == 0)
            b.cycles = -1; // many batteries report 0 when they don't count

        // Energy in Wh: energy_* directly, or charge_* (Ah) times the nominal voltage
        b.energyNow = micro(d, "energy_now");
        b.energyFull = micro(d, "energy_full");
        b.energyDesign = micro(d, "energy_full_design");
        if (b.energyNow < 0) {
            double v = micro(d, "voltage_min_design");
            if (v <= 0) v = b.voltage;
            const double cn = micro(d, "charge_now"), cf = micro(d, "charge_full"), cd = micro(d, "charge_full_design");
            if (v > 0) {
                if (cn >= 0) b.energyNow = cn * v;
                if (cf >= 0) b.energyFull = cf * v;
                if (cd >= 0) b.energyDesign = cd * v;
            }
        }
        if (b.percent < 0 && b.energyNow >= 0 && b.energyFull > 0)
            b.percent = 100 * b.energyNow / b.energyFull;

        // Power in W: power_now, or current times voltage
        b.power = micro(d, "power_now");
        if (b.power < 0) {
            const double i = micro(d, "current_now");
            if (i >= 0 && b.voltage > 0)
                b.power = i * b.voltage;
        }
        if (b.power >= 0)
            b.power = std::abs(b.power);

        if (b.power > 0.05 && b.energyNow >= 0) {
            if (b.status == QLatin1String("Discharging"))
                b.timeLeft = b.energyNow / b.power * 3600;
            else if (b.status == QLatin1String("Charging") && b.energyFull > 0)
                b.timeLeft = std::max(0.0, b.energyFull - b.energyNow) / b.power * 3600;
        }
        const double ts = sysfs::number(d + QStringLiteral("charge_control_start_threshold"));
        const double te = sysfs::number(d + QStringLiteral("charge_control_end_threshold"));
        b.thresholdStart = ts >= 0 ? int(ts) : -1;
        b.thresholdEnd = te >= 0 ? int(te) : -1;
        m_batteries.push_back(b);
    }
    std::stable_sort(m_batteries.begin(), m_batteries.end(), [](const Battery &a, const Battery &b) {
        if (a.device != b.device)
            return !a.device;
        return sysfs::naturalLess(a.name, b.name);
    });

    // Processor package power from the RAPL energy counter
    if (!m_raplPath.isEmpty()) {
        const double e = sysfs::number(m_raplPath);
        if (e >= 0 && m_raplPrev >= 0 && dt > 0) {
            double d = e - m_raplPrev;
            if (d < 0 && m_raplMax > 0)
                d += m_raplMax; // the counter wrapped
            m_cpuPower = d >= 0 ? d / 1e6 / dt : m_cpuPower;
        }
        m_raplPrev = e;
    }

    if (m_tick++ % 5 == 0)
        readProfiles();
}

void Power::readProfiles()
{
    if (m_service.isEmpty())
        return;
    QDBusConnection bus = QDBusConnection::systemBus();
    auto get = [&](const QString &prop) {
        QDBusMessage m = QDBusMessage::createMethodCall(m_service, m_path, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
        m << m_iface << prop;
        const QDBusMessage r = bus.call(m, QDBus::Block, 500);
        return r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty()
            ? r.arguments().first().value<QDBusVariant>().variant() : QVariant();
    };
    m_profile = get(QStringLiteral("ActiveProfile")).toString();
    if (m_profiles.isEmpty()) {
        // Profiles is an array of dicts, each with a "Profile" name
        const QVariant v = get(QStringLiteral("Profiles"));
        if (v.canConvert<QDBusArgument>()) {
            const QDBusArgument arg = v.value<QDBusArgument>();
            arg.beginArray();
            while (!arg.atEnd()) {
                QVariantMap entry;
                arg >> entry;
                const QString p = entry.value(QStringLiteral("Profile")).toString();
                if (!p.isEmpty())
                    m_profiles << p;
            }
            arg.endArray();
        }
        if (m_profiles.isEmpty() && !m_profile.isEmpty())
            m_profiles = { QStringLiteral("power-saver"), QStringLiteral("balanced"), QStringLiteral("performance") };
    }
}

QString Power::setProfile(const QString &name)
{
    if (m_service.isEmpty())
        return QObject::tr("power-profiles-daemon isn't running.");
    QDBusMessage m = QDBusMessage::createMethodCall(m_service, m_path, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Set"));
    m << m_iface << QStringLiteral("ActiveProfile") << QVariant::fromValue(QDBusVariant(name));
    const QDBusMessage r = QDBusConnection::systemBus().call(m, QDBus::Block, 3000);
    if (r.type() == QDBusMessage::ErrorMessage)
        return r.errorMessage();
    m_profile = name;
    return {};
}

QVariantMap Power::toMap(const Battery &b)
{
    return {
        { QStringLiteral("name"), b.name }, { QStringLiteral("model"), b.model },
        { QStringLiteral("manufacturer"), b.manufacturer }, { QStringLiteral("technology"), b.technology },
        { QStringLiteral("status"), b.status }, { QStringLiteral("device"), b.device },
        { QStringLiteral("percent"), b.percent },
        { QStringLiteral("energyNow"), b.energyNow }, { QStringLiteral("energyFull"), b.energyFull },
        { QStringLiteral("energyDesign"), b.energyDesign },
        { QStringLiteral("health"), b.energyFull > 0 && b.energyDesign > 0 ? 100 * b.energyFull / b.energyDesign : -1.0 },
        { QStringLiteral("power"), b.power }, { QStringLiteral("voltage"), b.voltage },
        { QStringLiteral("cycles"), b.cycles }, { QStringLiteral("timeLeft"), b.timeLeft },
        { QStringLiteral("thresholdStart"), b.thresholdStart }, { QStringLiteral("thresholdEnd"), b.thresholdEnd },
    };
}
