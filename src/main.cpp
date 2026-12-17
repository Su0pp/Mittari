#include <QDir>
#include <QGuiApplication>
#include <QIcon>
#include <QSettings>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>

#include "iconprovider.h"

namespace {

// Qt only knows the icon theme when a platform theme plugin tells it; on a plain
// Hyprland session it falls back to hicolor, which has few app icons. Use the theme
// GTK or KDE is set to instead.
void pickIconTheme()
{
    QStringList paths = QIcon::themeSearchPaths();
    for (const QString &p : { QDir::homePath() + QStringLiteral("/.local/share/icons"),
                              QDir::homePath() + QStringLiteral("/.icons"),
                              QDir::homePath() + QStringLiteral("/.local/share/flatpak/exports/share/icons"),
                              QStringLiteral("/var/lib/flatpak/exports/share/icons") })
        if (!paths.contains(p) && QDir(p).exists())
            paths << p;
    QIcon::setThemeSearchPaths(paths);
    QIcon::setFallbackThemeName(QStringLiteral("hicolor"));

    const QString current = QIcon::themeName();
    if (!current.isEmpty() && current != QLatin1String("hicolor"))
        return;
    const QString config = QDir::homePath() + QStringLiteral("/.config/");
    for (const QString &file : { QStringLiteral("gtk-4.0/settings.ini"), QStringLiteral("gtk-3.0/settings.ini") }) {
        const QString theme = QSettings(config + file, QSettings::IniFormat).value(QStringLiteral("Settings/gtk-icon-theme-name")).toString();
        if (!theme.isEmpty()) {
            QIcon::setThemeName(theme);
            return;
        }
    }
    const QString kde = QSettings(config + QStringLiteral("kdeglobals"), QSettings::IniFormat).value(QStringLiteral("Icons/Theme")).toString();
    if (!kde.isEmpty())
        QIcon::setThemeName(kde);
}

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("mittari"));
    app.setApplicationName(QStringLiteral("mittari"));
    app.setApplicationDisplayName(QStringLiteral("Mittari"));
    app.setDesktopFileName(QStringLiteral("mittari"));
    app.setApplicationVersion(QStringLiteral(PROJECT_VERSION_STRING));

    pickIconTheme();

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("appicon"), new IconProvider);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.load(QUrl(QStringLiteral("qrc:/Mittari/qml/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return 1;

    // For testing: MITTARI_SNAPSHOT=/path.png [MITTARI_SNAPSHOT_DELAY=ms] saves the window and quits.
    const QString snap = qEnvironmentVariable("MITTARI_SNAPSHOT");
    if (!snap.isEmpty()) {
        auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        const int delay = qEnvironmentVariableIntValue("MITTARI_SNAPSHOT_DELAY");
        QTimer::singleShot(delay > 0 ? delay : 3000, &app, [win, snap] {
            if (win)
                win->grabWindow().save(snap);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
