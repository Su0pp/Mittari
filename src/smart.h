#pragma once

#include <QDBusConnection>
#include <QDBusObjectPath>
#include <QHash>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

// Drive health (SMART) through udisks2. Reading SMART directly needs root; udisks2 runs as
// root, refreshes it itself and shares it over D-Bus without asking for a password.
// Everything here is asynchronous, so a slow or missing udisks2 never blocks the window.
//
// For each drive (by kernel name, e.g. nvme0n1) the result is a map:
//   status        "good", "warning" or "failing"
//   problems      list of short sentences explaining a warning or failure
//   lifeUsed      % of rated life used (NVMe percent_used, SSD wear attributes), -1 if unknown
//   powerOnHours, powerCycles, unsafeShutdowns, mediaErrors, badSectors   (-1 if unknown)
//   dataRead, dataWritten (bytes), spare, spareThreshold (%), temperature (°C)
//   selfTest      udisks' self-test status ("success", "inprogress"…)
//   updated       when udisks last read it (seconds since the epoch)
class Smart : public QObject
{
    Q_OBJECT

public:
    explicit Smart(QObject *parent = nullptr);

    const QHash<QString, QVariantMap> &health() const { return m_health; }
    // "" when udisks2 answered, otherwise why there's no health information
    QString unavailableReason() const { return m_reason; }
    void refresh();
    void stop() { m_timer.stop(); }

signals:
    void changed();

private:
    void gotObjects(const QDBusMessage &reply);
    void readNvme(const QString &disk, const QDBusObjectPath &drive, const QVariantMap &props);
    void readAta(const QString &disk, const QDBusObjectPath &drive, const QVariantMap &props);
    void finish(const QString &disk, QVariantMap h);

    QDBusConnection m_bus;
    QTimer m_timer;
    QHash<QString, QVariantMap> m_health;
    QString m_reason;
};
