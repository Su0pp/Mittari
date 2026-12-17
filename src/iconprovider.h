#pragma once

#include <QHash>
#include <QIcon>
#include <QQuickImageProvider>
#include <QUrl>

// image://appicon/<theme name or absolute path> → the icon from the user's icon theme.
// Empty image when there is none, so QML can show its own fallback.
class IconProvider : public QQuickImageProvider
{
public:
    IconProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}

    QImage requestImage(const QString &id, QSize *size, const QSize &requested) override
    {
        const QString name = QUrl::fromPercentEncoding(id.toUtf8());
        const int edge = requested.isValid() && requested.width() > 0 ? requested.width() : 64;
        const QString key = name + QLatin1Char('@') + QString::number(edge);
        auto it = m_cache.constFind(key);
        QImage img;
        if (it != m_cache.constEnd()) {
            img = it.value();
        } else {
            QIcon icon = name.startsWith(QLatin1Char('/')) ? QIcon(name) : QIcon::fromTheme(name);
            if (!icon.isNull())
                img = icon.pixmap(edge, edge).toImage();
            m_cache.insert(key, img);
        }
        if (size)
            *size = img.size();
        return img;
    }

private:
    QHash<QString, QImage> m_cache;
};
