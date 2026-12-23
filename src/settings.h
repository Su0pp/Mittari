#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QVariantMap>

// Preferences for the interface, kept in ~/.config/mittari/mittari.conf.
// (Refresh interval, history range and the chosen GPU live on SystemMonitor.)
class Settings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // "wallpaper" or "tokyonight"
    Q_PROPERTY(QString colorMode READ colorMode WRITE setColorMode NOTIFY changed)
    // Page to open on: "last" or a page key (overview, processes, cpu…)
    Q_PROPERTY(QString startPage READ startPage WRITE setStartPage NOTIFY changed)
    Q_PROPERTY(QString lastPage READ lastPage WRITE setLastPage NOTIFY changed)
    // Temperatures: "C" or "F"; colours turn warm and hot at these (°C)
    Q_PROPERTY(QString tempUnit READ tempUnit WRITE setTempUnit NOTIFY changed)
    Q_PROPERTY(int tempWarm READ tempWarm WRITE setTempWarm NOTIFY changed)
    Q_PROPERTY(int tempHot READ tempHot WRITE setTempHot NOTIFY changed)
    // Sizes: "binary" (1024, KB), "decimal" (1000, kB), "iec" (1024, KiB)
    Q_PROPERTY(QString sizeUnits READ sizeUnits WRITE setSizeUnits NOTIFY changed)
    // Pages, drives and interfaces left out
    Q_PROPERTY(QStringList hiddenPages READ hiddenPages WRITE setHiddenPages NOTIFY changed)
    Q_PROPERTY(QStringList hiddenDisks READ hiddenDisks WRITE setHiddenDisks NOTIFY changed)
    Q_PROPERTY(QStringList hiddenInterfaces READ hiddenInterfaces WRITE setHiddenInterfaces NOTIFY changed)
    Q_PROPERTY(bool showVirtualInterfaces READ showVirtualInterfaces WRITE setShowVirtualInterfaces NOTIFY changed)
    Q_PROPERTY(bool confirmEnd READ confirmEnd WRITE setConfirmEnd NOTIFY changed)
    // Mouse-wheel scrolling speed, 0.5×–3× (1× ≈ 72 px per notch)
    Q_PROPERTY(double scrollSpeed READ scrollSpeed WRITE setScrollSpeed NOTIFY changed)
    // Overview cards in display order (every known card, shown or not) and the hidden ones
    Q_PROPERTY(QStringList overviewOrder READ overviewOrder WRITE setOverviewOrder NOTIFY changed)
    Q_PROPERTY(QStringList hiddenCards READ hiddenCards WRITE setHiddenCards NOTIFY changed)
    // Overview card sizes: key → "compact", "normal" or "wide"
    Q_PROPERTY(QVariantMap cardSizes READ cardSizes NOTIFY changed)
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString qtVersion READ qtVersion CONSTANT)

public:
    explicit Settings(QObject *parent = nullptr);

    QString colorMode() const { return m_colorMode; }
    void setColorMode(const QString &v);
    QString startPage() const { return m_startPage; }
    void setStartPage(const QString &v);
    QString lastPage() const { return m_lastPage; }
    void setLastPage(const QString &v);
    QString tempUnit() const { return m_tempUnit; }
    void setTempUnit(const QString &v);
    int tempWarm() const { return m_tempWarm; }
    void setTempWarm(int v);
    int tempHot() const { return m_tempHot; }
    void setTempHot(int v);
    QString sizeUnits() const { return m_sizeUnits; }
    void setSizeUnits(const QString &v);
    QStringList hiddenPages() const { return m_hiddenPages; }
    void setHiddenPages(const QStringList &v);
    QStringList hiddenDisks() const { return m_hiddenDisks; }
    void setHiddenDisks(const QStringList &v);
    QStringList hiddenInterfaces() const { return m_hiddenIfaces; }
    void setHiddenInterfaces(const QStringList &v);
    bool showVirtualInterfaces() const { return m_showVirtual; }
    void setShowVirtualInterfaces(bool v);
    bool confirmEnd() const { return m_confirmEnd; }
    void setConfirmEnd(bool v);
    double scrollSpeed() const { return m_scrollSpeed; }
    void setScrollSpeed(double v);
    QStringList overviewOrder() const { return m_overviewOrder; }
    void setOverviewOrder(const QStringList &v);
    QStringList hiddenCards() const { return m_hiddenCards; }
    void setHiddenCards(const QStringList &v);
    QVariantMap cardSizes() const { return m_cardSizes; }
    Q_INVOKABLE void setCardSize(const QString &key, const QString &size);
    // Moves an overview card up (-1) or down (+1).
    Q_INVOKABLE void moveCard(const QString &key, int delta);
    QString version() const;
    QString qtVersion() const;

    // Adds or removes a name from one of the hidden lists ("pages", "disks", "interfaces").
    Q_INVOKABLE void setHidden(const QString &list, const QString &name, bool hidden);
    Q_INVOKABLE void resetAll();

    // For C++ code that formats sizes (SystemMonitor).
    static Settings *instance() { return s_instance; }

signals:
    void changed();

private:
    template <typename T> void store(T &member, const T &value, const char *key);

    QString m_colorMode, m_startPage, m_lastPage, m_tempUnit, m_sizeUnits;
    int m_tempWarm = 65, m_tempHot = 82;
    QStringList m_hiddenPages, m_hiddenDisks, m_hiddenIfaces, m_overviewOrder, m_hiddenCards;
    static QStringList defaultOrder();
    QVariantMap m_cardSizes;
    static QVariantMap defaultSizes();
    void storeSizes(const QVariantMap &sizes);
    bool m_showVirtual = true, m_confirmEnd = true;
    double m_scrollSpeed = 1.5;
    static Settings *s_instance;
};
