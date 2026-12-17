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
    };

    static AppIndex &instance();

    // Looks the process up by Flatpak app id, executable and command names, in that order.
    // Returns nullptr when nothing matches.
    const App *match(const QString &flatpakId, const QString &exe, const QString &comm, const QString &arg0) const;

private:
    AppIndex();
    void load(const QString &path);

    QHash<QString, App> m_byKey; // lower-case key → app
};
