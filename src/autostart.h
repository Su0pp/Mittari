#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// What starts along with the desktop, apart from systemd: the .desktop files in the
// autostart folders, and the programs Hyprland's or niri's own config starts.
namespace autostart {

struct Entry {
    QString id;       // file name, which the user's own and the system's file share
    QString name, icon, comment, exec;
    QString userFile;   // in ~/.config/autostart, or ""
    QString systemFile; // in /etc/xdg/autostart or the like, or ""
    bool on = true;
    QString notHere;  // why it's of no use on this desktop, or ""
};
QList<Entry> entries();
QStringList folders();
// Error text, or "". Never touches the system's file: the user's folder gets one that wins over it.
QString setOn(const Entry &e, bool on);

struct Command {
    QString command;
    QString file;
    int line = 0;
};
// The compositor that's running, if it's one that starts programs from its config
struct Compositor {
    QString name;  // "Hyprland", "niri" or ""
    QString file;  // its main config file
    QList<Command> commands;
};
Compositor compositor();

// Desktops that start the entries themselves
bool desktopStartsEntries();

} // namespace autostart
