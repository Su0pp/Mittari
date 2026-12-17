#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("mittari"));
    app.setApplicationName(QStringLiteral("mittari"));
    app.setApplicationDisplayName(QStringLiteral("Mittari"));
    app.setDesktopFileName(QStringLiteral("mittari"));
    app.setApplicationVersion(QStringLiteral(PROJECT_VERSION_STRING));

    QQmlApplicationEngine engine;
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
