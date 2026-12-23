#include "settings.h"

#include <QSettings>

#include <algorithm>

Settings *Settings::s_instance = nullptr;

namespace {
bool validSize(const QString &s)
{
    return s == QLatin1String("compact") || s == QLatin1String("normal") || s == QLatin1String("wide");
}
} // namespace

Settings::Settings(QObject *parent)
    : QObject(parent)
{
    s_instance = this;
    QSettings s;
    m_colorMode = s.value(QStringLiteral("colorMode"), QStringLiteral("wallpaper")).toString();
    m_startPage = s.value(QStringLiteral("startPage"), QStringLiteral("overview")).toString();
    m_lastPage = s.value(QStringLiteral("lastPage"), QStringLiteral("overview")).toString();
    m_tempUnit = s.value(QStringLiteral("tempUnit"), QStringLiteral("C")).toString();
    m_tempWarm = s.value(QStringLiteral("tempWarm"), 65).toInt();
    m_tempHot = s.value(QStringLiteral("tempHot"), 82).toInt();
    m_sizeUnits = s.value(QStringLiteral("sizeUnits"), QStringLiteral("binary")).toString();
    m_hiddenPages = s.value(QStringLiteral("hiddenPages")).toStringList();
    m_hiddenDisks = s.value(QStringLiteral("hiddenDisks")).toStringList();
    m_hiddenIfaces = s.value(QStringLiteral("hiddenInterfaces")).toStringList();
    m_showVirtual = s.value(QStringLiteral("showVirtualInterfaces"), true).toBool();
    m_confirmEnd = s.value(QStringLiteral("confirmEnd"), true).toBool();
    m_scrollSpeed = std::clamp(s.value(QStringLiteral("scrollSpeed"), 1.5).toDouble(), 0.5, 3.0);
    m_hiddenCards = s.value(QStringLiteral("hiddenCards")).toStringList();
    // Keep the saved order, dropping unknown cards and adding new ones at the end
    const QStringList known = defaultOrder();
    for (const QString &k : s.value(QStringLiteral("overviewOrder")).toStringList())
        if (known.contains(k) && !m_overviewOrder.contains(k))
            m_overviewOrder << k;
    for (const QString &k : known)
        if (!m_overviewOrder.contains(k))
            m_overviewOrder << k;
    m_cardSizes = defaultSizes();
    // Saved as a readable list: cardSizes=battery:compact, cpu:wide, …
    for (const QString &entry : s.value(QStringLiteral("cardSizes")).toStringList()) {
        const QString key = entry.section(QLatin1Char(':'), 0, 0), size = entry.section(QLatin1Char(':'), 1);
        if (m_cardSizes.contains(key) && validSize(size))
            m_cardSizes.insert(key, size);
    }
}

void Settings::storeSizes(const QVariantMap &sizes)
{
    if (sizes == m_cardSizes)
        return;
    m_cardSizes = sizes;
    QStringList list;
    for (auto it = sizes.cbegin(); it != sizes.cend(); ++it)
        list << it.key() + QLatin1Char(':') + it.value().toString();
    QSettings().setValue(QStringLiteral("cardSizes"), list);
    emit changed();
}

QVariantMap Settings::defaultSizes()
{
    QVariantMap m;
    for (const QString &k : defaultOrder())
        m.insert(k, QStringLiteral("normal"));
    m.insert(QStringLiteral("cpu"), QStringLiteral("wide"));
    m.insert(QStringLiteral("battery"), QStringLiteral("compact"));
    return m;
}

void Settings::setCardSize(const QString &key, const QString &size)
{
    if (!m_cardSizes.contains(key) || !validSize(size))
        return;
    QVariantMap m = m_cardSizes;
    m.insert(key, size);
    storeSizes(m);
}

QStringList Settings::defaultOrder()
{
    return { QStringLiteral("cpu"), QStringLiteral("memory"), QStringLiteral("gpu"), QStringLiteral("disks"),
             QStringLiteral("network"), QStringLiteral("battery") };
}

void Settings::setOverviewOrder(const QStringList &v) { store(m_overviewOrder, v, "overviewOrder"); }
void Settings::setHiddenCards(const QStringList &v) { store(m_hiddenCards, v, "hiddenCards"); }

void Settings::moveCard(const QString &key, int delta)
{
    QStringList l = m_overviewOrder;
    const int i = l.indexOf(key);
    const int j = i + delta;
    if (i < 0 || j < 0 || j >= l.size())
        return;
    l.move(i, j);
    setOverviewOrder(l);
}

template <typename T>
void Settings::store(T &member, const T &value, const char *key)
{
    if (member == value)
        return;
    member = value;
    QSettings().setValue(QLatin1String(key), QVariant::fromValue(value));
    emit changed();
}

void Settings::setColorMode(const QString &v) { store(m_colorMode, v, "colorMode"); }
void Settings::setStartPage(const QString &v) { store(m_startPage, v, "startPage"); }
void Settings::setLastPage(const QString &v) { store(m_lastPage, v, "lastPage"); }
void Settings::setTempUnit(const QString &v) { store(m_tempUnit, v, "tempUnit"); }
void Settings::setTempWarm(int v) { v = std::clamp(v, 30, m_tempHot - 1); store(m_tempWarm, v, "tempWarm"); }
void Settings::setTempHot(int v) { v = std::clamp(v, m_tempWarm + 1, 110); store(m_tempHot, v, "tempHot"); }
void Settings::setSizeUnits(const QString &v) { store(m_sizeUnits, v, "sizeUnits"); }
void Settings::setHiddenPages(const QStringList &v) { store(m_hiddenPages, v, "hiddenPages"); }
void Settings::setHiddenDisks(const QStringList &v) { store(m_hiddenDisks, v, "hiddenDisks"); }
void Settings::setHiddenInterfaces(const QStringList &v) { store(m_hiddenIfaces, v, "hiddenInterfaces"); }
void Settings::setShowVirtualInterfaces(bool v) { store(m_showVirtual, v, "showVirtualInterfaces"); }
void Settings::setConfirmEnd(bool v) { store(m_confirmEnd, v, "confirmEnd"); }
void Settings::setScrollSpeed(double v) { v = std::clamp(v, 0.5, 3.0); store(m_scrollSpeed, v, "scrollSpeed"); }

void Settings::setHidden(const QString &list, const QString &name, bool hidden)
{
    QStringList l = list == QLatin1String("pages") ? m_hiddenPages
                  : list == QLatin1String("disks") ? m_hiddenDisks
                  : list == QLatin1String("cards") ? m_hiddenCards : m_hiddenIfaces;
    l.removeAll(name);
    if (hidden)
        l << name;
    if (list == QLatin1String("pages")) setHiddenPages(l);
    else if (list == QLatin1String("disks")) setHiddenDisks(l);
    else if (list == QLatin1String("cards")) setHiddenCards(l);
    else setHiddenInterfaces(l);
}

void Settings::resetAll()
{
    setColorMode(QStringLiteral("wallpaper"));
    setStartPage(QStringLiteral("overview"));
    setTempUnit(QStringLiteral("C"));
    m_tempHot = 200; // let the clamps pass in either order
    setTempWarm(65);
    setTempHot(82);
    setSizeUnits(QStringLiteral("binary"));
    setHiddenPages({});
    setHiddenDisks({});
    setHiddenInterfaces({});
    setShowVirtualInterfaces(true);
    setConfirmEnd(true);
    setScrollSpeed(1.5);
    setOverviewOrder(defaultOrder());
    setHiddenCards({});
    storeSizes(defaultSizes());
}

QString Settings::version() const { return QStringLiteral(PROJECT_VERSION_STRING); }
QString Settings::qtVersion() const { return QString::fromLatin1(qVersion()); }
