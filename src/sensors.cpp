#include "sensors.h"

#include "sysfs.h"

#include <QObject>

#include <QFileInfo>
#include <QDir>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QtNumeric>

#include <algorithm>

namespace {

struct Kind { QString title; int order; };

// What a hwmon driver is, in words, and where it goes in the list.
Kind describe(const QString &name)
{
    auto starts = [&](std::initializer_list<const char *> list) {
        for (const char *p : list)
            if (name.startsWith(QLatin1String(p)))
                return true;
        return false;
    };
    if (starts({ "coretemp", "k10temp", "zenpower", "cpu_thermal" })) return { QStringLiteral("Processor"), 0 };
    if (starts({ "amdgpu", "radeon" })) return { QStringLiteral("AMD graphics"), 1 };
    if (starts({ "i915", "xe" })) return { QStringLiteral("Intel graphics"), 1 };
    if (starts({ "nouveau" })) return { QStringLiteral("NVIDIA graphics"), 1 };
    if (starts({ "spd5118", "jc42", "ee1004" })) return { QStringLiteral("Memory module"), 3 };
    if (starts({ "nvme" })) return { QStringLiteral("NVMe drive"), 4 };
    if (starts({ "drivetemp" })) return { QStringLiteral("Drive"), 4 };
    if (starts({ "nct", "it87", "it86", "f71", "w83", "asus", "gigabyte", "dell_smm", "thinkpad", "hp", "msi", "nzxt", "corsair", "aquacomputer", "lm" }))
        return { QStringLiteral("Motherboard"), 5 };
    if (starts({ "pch_" })) return { QStringLiteral("Chipset"), 6 };
    if (starts({ "iwlwifi", "mt7", "ath", "rtw", "brcm" })) return { QStringLiteral("Wi-Fi card"), 7 };
    if (starts({ "r8169", "igc", "e1000", "mlx", "atlantic", "ixgbe" })) return { QStringLiteral("Network card"), 7 };
    if (starts({ "acpitz" })) return { QStringLiteral("ACPI thermal zone"), 8 };
    if (starts({ "BAT", "battery" })) return { QStringLiteral("Battery"), 9 };
    if (starts({ "AC", "ADP", "ucsi" })) return { QStringLiteral("Power supply"), 9 };
    return { name, 10 };
}

int kindOrder(const QString &k)
{
    static const QStringList order = { QStringLiteral("temp"), QStringLiteral("fan"), QStringLiteral("power"),
                                       QStringLiteral("current"), QStringLiteral("voltage") };
    const int i = order.indexOf(k);
    return i < 0 ? 99 : i;
}

} // namespace

Sensors::Sensors(bool background)
    : m_background(background)
{
    const QString base = sysfs::path(QStringLiteral("/sys/class/hwmon/"));
    static const QRegularExpression input(QStringLiteral("^(temp|fan|in|power|curr)(\\d+)_(input|average)$"));
    QHash<QString, int> same;
    for (const QString &h : QDir(base).entryList(QDir::Dirs | QDir::System | QDir::NoDotAndDotDot)) {
        const QString dir = base + h + QLatin1Char('/');
        Chip chip;
        chip.id = h;
        chip.name = sysfs::text(dir + QStringLiteral("name"));
        if (chip.name.isEmpty())
            continue;
        // Asking a drive for its temperature can keep it from spinning down
        if (background && chip.name == QLatin1String("drivetemp"))
            continue;
        chip.device = QFileInfo(dir + QStringLiteral("device")).canonicalFilePath();
        QString lasting = chip.name + QLatin1Char('@') + QFileInfo(chip.device).fileName();
        if (const int n = ++same[lasting]; n > 1) // two of a kind that can't be told apart
            lasting += QLatin1Char('#') + QString::number(n);
        const Kind k = describe(chip.name);
        chip.title = k.title;
        chip.order = k.order;
        QString model = sysfs::text(dir + QStringLiteral("device/model"));
        if (model.isEmpty())
            model = sysfs::text(dir + QStringLiteral("device/device/model")); // drivetemp: scsi device
        chip.detail = model.isEmpty() ? chip.name : model;
        if (chip.title == QLatin1String("Memory module")) {
            // Several modules share a driver: tell them apart by their bus address
            const QString dev = QFileInfo(QFileInfo(dir + QStringLiteral("device")).canonicalFilePath()).fileName();
            if (!dev.isEmpty())
                chip.detail = chip.name + QStringLiteral("  ·  ") + dev;
        }

        QSet<QString> have;
        const QStringList files = QDir(dir).entryList(QDir::Files | QDir::System);
        for (const QString &f : files) {
            const auto m = input.match(f);
            if (!m.hasMatch())
                continue;
            const QString type = m.captured(1), n = m.captured(2);
            const QString stem = type + n;
            if (have.contains(stem))
                continue; // power1_input and power1_average: keep one
            have.insert(stem);
            Reading r;
            r.key = h + QLatin1Char(':') + stem;
            r.lasting = lasting + QLatin1Char(':') + stem;
            r.input = dir + f;
            r.label = sysfs::text(dir + stem + QStringLiteral("_label"));
            if (type == QLatin1String("temp")) {
                r.kind = QStringLiteral("temp");
                r.scale = 1000;
                double crit = sysfs::number(dir + stem + QStringLiteral("_crit"));
                if (crit <= 0)
                    crit = sysfs::number(dir + stem + QStringLiteral("_max"));
                r.crit = crit > 0 && crit < 200000 ? crit / 1000 : -1;
                if (r.label.isEmpty()) r.label = QObject::tr("Temperature %1").arg(n);
            } else if (type == QLatin1String("fan")) {
                r.kind = QStringLiteral("fan");
                if (r.label.isEmpty()) r.label = QObject::tr("Fan %1").arg(n);
            } else if (type == QLatin1String("in")) {
                r.kind = QStringLiteral("voltage");
                r.scale = 1000; // mV
                if (r.label.isEmpty()) r.label = QObject::tr("Voltage %1").arg(n);
            } else if (type == QLatin1String("power")) {
                r.kind = QStringLiteral("power");
                r.scale = 1e6; // µW
                if (r.label.isEmpty()) r.label = QObject::tr("Power %1").arg(n);
            } else {
                r.kind = QStringLiteral("current");
                r.scale = 1000; // mA
                if (r.label.isEmpty()) r.label = QObject::tr("Current %1").arg(n);
            }
            chip.readings.push_back(r);
        }
        std::sort(chip.readings.begin(), chip.readings.end(), [&](const Reading &a, const Reading &b) {
            if (a.kind != b.kind)
                return kindOrder(a.kind) < kindOrder(b.kind);
            return sysfs::naturalLess(a.key, b.key);
        });
        if (!chip.readings.empty())
            m_chips.push_back(chip);
    }
    std::stable_sort(m_chips.begin(), m_chips.end(), [&](const Chip &a, const Chip &b) {
        if (a.order != b.order)
            return a.order < b.order;
        return sysfs::naturalLess(a.id, b.id);
    });
    sample();

    // Drop readings that aren't wired up: motherboard chips report unused temperature
    // inputs as -128 or 127 °C, and empty fan headers as 0 RPM.
    for (Chip &c : m_chips) {
        const bool board = c.title == QLatin1String("Motherboard") || c.title == QLatin1String("Chipset");
        c.readings.erase(std::remove_if(c.readings.begin(), c.readings.end(), [&](const Reading &r) {
            if (r.kind == QLatin1String("temp"))
                return r.value <= -40 || r.value >= 127;
            if (r.kind == QLatin1String("fan"))
                return board && r.ok && r.value <= 0;
            return false;
        }), c.readings.end());
    }
    m_chips.erase(std::remove_if(m_chips.begin(), m_chips.end(), [](const Chip &c) { return c.readings.empty(); }), m_chips.end());
}

void Sensors::sample()
{
    for (Chip &c : m_chips) {
        if (m_background && sysfs::asleep(c.device)) {
            for (Reading &r : c.readings)
                r.ok = false;
            continue;
        }
        for (Reading &r : c.readings) {
            // A driver that can't measure refuses to be read (Wi-Fi switched off)
            const double v = sysfs::number(r.input, qQNaN());
            r.value = qIsNaN(v) ? 0 : v / r.scale;
            r.ok = !qIsNaN(v);
            // Motherboard chips and ACPI zones report exactly 0 °C, or an end of their
            // scale, for an input with nothing on it
            if (r.kind == QLatin1String("temp") && (r.value == 0 || r.value <= -40 || r.value >= 127))
                r.ok = false;
        }
    }
}

QVariantMap Sensors::toMap(const Chip &c)
{
    QVariantList readings;
    for (const Reading &r : c.readings)
        readings << QVariantMap{ { QStringLiteral("key"), r.key }, { QStringLiteral("kind"), r.kind },
                                 { QStringLiteral("label"), r.label }, { QStringLiteral("value"), r.value },
                                 { QStringLiteral("crit"), r.crit }, { QStringLiteral("ok"), r.ok } };
    return { { QStringLiteral("id"), c.id }, { QStringLiteral("name"), c.name }, { QStringLiteral("title"), c.title },
             { QStringLiteral("detail"), c.detail }, { QStringLiteral("readings"), readings } };
}
