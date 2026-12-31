#include "nix.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

#include <pwd.h>
#include <unistd.h>

namespace nix {

namespace {

const QString kStore = QStringLiteral("/nix/store/");

// The latest first: a user's own profile wins over the system's
QStringList profiles()
{
    const passwd *me = getpwuid(getuid());
    QStringList l{ QDir::homePath() + QStringLiteral("/.nix-profile"), QDir::homePath() + QStringLiteral("/.local/state/nix/profile") };
    if (me)
        l << QStringLiteral("/etc/profiles/per-user/") + QString::fromLocal8Bit(me->pw_name);
    l << QStringLiteral("/run/current-system/sw") << QStringLiteral("/nix/var/nix/profiles/default");
    return l;
}

} // namespace

bool isSystem()
{
    static const bool is = QFileInfo::exists(QStringLiteral("/etc/NIXOS"));
    return is;
}

bool isManaged(const QString &path) { return QFileInfo(path).canonicalFilePath().startsWith(kStore); }

QString ownProgram()
{
    const QString self = QCoreApplication::applicationFilePath();
    if (!self.startsWith(kStore))
        return self;
    const QString package = self.section(QLatin1Char('/'), 0, 3); // /nix/store/hash-mittari-1.0
    for (const QString &p : profiles()) {
        const QString link = p + QStringLiteral("/bin/mittari");
        if (QFileInfo(link).canonicalFilePath().startsWith(package + QLatin1Char('/')))
            return link;
    }
    // Not installed, as with `nix run`: the script around it, which will do for now
    const QString script = package + QStringLiteral("/bin/mittari");
    return QFileInfo::exists(script) ? script : self;
}

QString tool(const QString &name)
{
    const QString found = QStandardPaths::findExecutable(name);
    if (!found.isEmpty())
        return found;
    const QString there = QStandardPaths::findExecutable(name, { QStringLiteral("/run/wrappers/bin"), QStringLiteral("/run/current-system/sw/bin") });
    return there.isEmpty() ? name : there;
}

QStringList shareFolders()
{
    QStringList l;
    for (const QString &p : profiles())
        if (QFileInfo::exists(p + QStringLiteral("/share")))
            l << p + QStringLiteral("/share");
    return l;
}

QString unwrapped(const QString &name)
{
    static const QString suffix = QStringLiteral("-wrapped");
    QString n = name;
    while (n.startsWith(QLatin1Char('.')) && n.endsWith(suffix) && n.size() > suffix.size() + 1)
        n = n.mid(1).chopped(suffix.size()); // wrapped twice: ..name-wrapped-wrapped
    // Cut to the 15 characters the kernel keeps, so only part of the ending may be there
    if (n.startsWith(QLatin1Char('.')) && n.size() == 15) {
        n = n.mid(1);
        for (int part = int(suffix.size()) - 1; part >= 1; --part)
            if (n.endsWith(suffix.left(part)) && n.size() > part) {
                n.chop(part);
                break;
            }
    }
    return n;
}

} // namespace nix
