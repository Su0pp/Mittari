#pragma once

#include <QString>
#include <QStringList>
#include <QVariantList>
#include <vector>

// Batteries and power: system batteries and those of wireless devices (mice, headsets…)
// from /sys/class/power_supply, the processor's own power use from RAPL (when the kernel
// lets users read it), and the power profile from power-profiles-daemon over D-Bus.
class Power
{
public:
    struct Battery {
        QString name;        // BAT0
        QString model, manufacturer, technology;
        QString status;      // Charging, Discharging, Full, Not charging…
        bool device = false; // a mouse or headset rather than the computer's own
        double percent = -1;
        double energyNow = -1, energyFull = -1, energyDesign = -1; // Wh
        double power = -1;   // W, always positive; `status` says which way
        double voltage = -1; // V
        double cycles = -1;
        double timeLeft = -1; // s, to empty or to full
        int thresholdStart = -1, thresholdEnd = -1; // charge limits, %
    };

    Power();
    void sample(double dt);

    const std::vector<Battery> &batteries() const { return m_batteries; }
    bool acOnline() const { return m_ac; }
    bool hasAc() const { return m_hasAc; }
    double cpuPower() const { return m_cpuPower; } // W, -1 if not readable

    QString profile() const { return m_profile; }
    QStringList profiles() const { return m_profiles; }
    bool hasProfiles() const { return !m_service.isEmpty(); }
    // Returns "" or an error to show.
    QString setProfile(const QString &name);

    static QVariantMap toMap(const Battery &b);

private:
    void readProfiles();

    std::vector<Battery> m_batteries;
    bool m_ac = false, m_hasAc = false;
    QString m_raplPath;
    double m_raplMax = 0, m_raplPrev = -1, m_cpuPower = -1;
    QString m_service, m_path, m_iface; // power-profiles-daemon on the system bus
    QString m_profile;
    QStringList m_profiles;
    int m_tick = 0;
};
