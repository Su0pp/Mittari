#pragma once

#include <QHash>
#include <QString>

// Installed applications from their .desktop files, so a process can be shown with
// its app's name and icon ("Firefox" instead of "firefox-bin").
class AppIndex
{
public:
    struct App {
        QString name;
        QString icon; // theme name or absolute path
        int rank = 0; // how sure it is that this key means this app
    };

    static AppIndex &instance();

    // Looks the process up by Flatpak app id, executable and command names, in that order.
    // Returns nullptr when nothing matches.
    const App *match(const QString &flatpakId, const QString &exe, const QString &comm, const QString &arg0) const;

    // For a command line, as in Exec= or a compositor's config
    const App *forCommand(const QString &command) const;
    // The program it starts, or "" when that's only something like a shell
    static QString program(const QString &command);

private:
    AppIndex();
    void load(const QString &path);
    void add(const QString &key, const App &app, int rank);

    QHash<QString, App> m_byKey; // lower-case key → app
};
