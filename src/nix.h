#pragma once

#include <QString>
#include <QStringList>

// What's different on NixOS, and for programs installed with Nix elsewhere. Every version of
// a program has a folder of its own in /nix/store, which is deleted some time after an update,
// and programs often are a small script that starts the real one, called .name-wrapped.
namespace nix {

// NixOS, where /etc and the system's services come from the configuration and can't be changed
bool isSystem();

// A file that leads into the store, so it's read-only and somebody's configuration made it
bool isManaged(const QString &path);

// How to start this program again, also after an update: its link in a profile, if it's
// installed in one. Without Nix just the program itself.
QString ownProgram();

// A system tool's full path if it's known, else its name. Services don't always have the
// folder NixOS keeps these in on their PATH.
QString tool(const QString &name);

// The share folders of the profiles, for when XDG_DATA_DIRS doesn't have them (yet)
QStringList shareFolders();

// ".firefox-wrapped" → "firefox", also when the kernel has cut it to ".firefox-wrappe"
QString unwrapped(const QString &name);

} // namespace nix
