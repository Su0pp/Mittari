#pragma once

#include <QString>
#include <QVariantList>
#include <vector>

// Every hardware sensor the kernel's hwmon drivers expose: temperatures, fans,
// voltages, power and current, grouped by chip (CPU, NVMe drive, motherboard…).
class Sensors
{
public:
    struct Reading {
        QString key;   // "hwmon3:temp1", stable while the app runs
        QString lasting; // the same across restarts: "nct6798@nct6775.656:temp1"
        QString kind;  // temp, fan, voltage, power, current
        QString label;
        QString input; // file to read
        double scale = 1;
        double value = 0;
        bool ok = false; // false when there's nothing to measure, shown as N/A
        double crit = -1;
    };
    struct Chip {
        QString id;     // hwmon3
        QString name;   // the driver's name: coretemp, nvme, nct6798…
        QString title;  // "Processor", "NVMe drive"…
        QString detail; // model or driver name
        int order = 99;
        QString device; // its folder in /sys
        std::vector<Reading> readings;
    };

    // background: leave alone what reading would keep awake (sleeping cards, idle drives)
    explicit Sensors(bool background = false);
    void sample();
    const std::vector<Chip> &chips() const { return m_chips; }
    static QVariantMap toMap(const Chip &c);

private:
    std::vector<Chip> m_chips;
    bool m_background;
};
