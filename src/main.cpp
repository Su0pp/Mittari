#include <QSocketNotifier>
#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QIcon>
#include <QSettings>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>

#include "nix.h"
#include "iconprovider.h"
#include "systemmonitor.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaProperty>
#include <cstdio>

#include <csignal>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>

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
    for (const QString &share : nix::shareFolders())
        if (const QString p = share + QStringLiteral("/icons"); !paths.contains(p) && QDir(p).exists())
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

// SIGTERM and Ctrl+C end Mittari properly, so the last minutes of history get written
static int s_signalPipe[2] = { -1, -1 };
static void quitOnSignals(QCoreApplication &app)
{
    if (::pipe2(s_signalPipe, O_CLOEXEC | O_NONBLOCK) != 0)
        return;
    auto *n = new QSocketNotifier(s_signalPipe[0], QSocketNotifier::Read, &app);
    QObject::connect(n, &QSocketNotifier::activated, &app, [] { QCoreApplication::quit(); });
    for (int sig : { SIGTERM, SIGINT, SIGHUP })
        std::signal(sig, [](int) { const char c = 1; [[maybe_unused]] auto r = ::write(s_signalPipe[1], &c, 1); });
}

// `mittari --record`: only keeps the long-term history, without a window
static int record(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("mittari"));
    app.setApplicationName(QStringLiteral("mittari"));
    app.setApplicationVersion(QStringLiteral(PROJECT_VERSION_STRING));
    if (!QSettings().value(QStringLiteral("keepHistory"), true).toBool()) {
        std::fputs("Keeping a history is turned off in Mittari's settings.\n", stderr);
        return 0;
    }
    quitOnSignals(app);
    SystemMonitor monitor(nullptr, true);
    return app.exec();
}

int main(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--record") == 0)
            return record(argc, argv);

    // For testing: MITTARI_TIMING=1 prints how long starting took
    static QElapsedTimer clock;
    static const bool timing = qEnvironmentVariableIsSet("MITTARI_TIMING");
    clock.start();
    const auto lap = [](const char *what) {
        if (timing)
            std::fprintf(stderr, "%5lld ms  %s\n", static_cast<long long>(clock.elapsed()), what);
    };
    QGuiApplication app(argc, argv);
    lap("Qt ready");
    app.setOrganizationName(QStringLiteral("mittari"));
    app.setApplicationName(QStringLiteral("mittari"));
    app.setApplicationDisplayName(QStringLiteral("Mittari"));
    app.setDesktopFileName(QStringLiteral("mittari"));
    app.setApplicationVersion(QStringLiteral(PROJECT_VERSION_STRING));
    // The installed icon if the theme has it, else the built-in copy (needs qt6-svg)
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("mittari"), QIcon(QStringLiteral(":/data/mittari.svg"))));

    // `mittari --dump`: print what Mittari reads as JSON (for bug reports), no window.
    if (app.arguments().contains(QStringLiteral("--dump"))) {
        auto *mon = new SystemMonitor(&app);
        mon->setNetDetail(true); // include programs using the network
        QTimer::singleShot(2500, &app, [mon] {
            QJsonObject out;
            const QMetaObject *mo = mon->metaObject();
            for (int i = mo->propertyOffset(); i < mo->propertyCount(); ++i) {
                const QMetaProperty p = mo->property(i);
                const QVariant v = p.read(mon);
                if (v.canConvert<QObject *>() && v.value<QObject *>())
                    continue; // histories
                out.insert(QString::fromLatin1(p.name()), QJsonValue::fromVariant(v));
            }
            std::fputs(QJsonDocument(out).toJson().constData(), stdout);
            QCoreApplication::quit();
        });
        return app.exec();
    }

    pickIconTheme();
    quitOnSignals(app);

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("appicon"), new IconProvider);
    // Mittari's own QML module (with its qmldir, which makes Theme a singleton) is built
    // into the binary under qrc:/Mittari. From the build folder Qt also finds a copy on disk
    // next to the binary, which hides that qrc:/ isn't on the default import path; once
    // installed, only the built-in copy exists, so point the engine at it.
    engine.addImportPath(QStringLiteral("qrc:/"));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.load(QUrl(QStringLiteral("qrc:/Mittari/qml/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return 1;
    lap("window built");
    if (timing)
        if (auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().first()))
            QObject::connect(win, &QQuickWindow::frameSwapped, &app, [lap] { lap("first frame"); },
                             Qt::ConnectionType(Qt::QueuedConnection | Qt::SingleShotConnection));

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
