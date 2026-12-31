#include "autostart.h"

#include "nix.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>

namespace autostart {

namespace {

QString configHome() { return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation); }
QString userFolder() { return configHome() + QStringLiteral("/autostart"); }

QString readText(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.read(1 << 20)) : QString();
}

// The keys of a file's [Desktop Entry] group
QHash<QString, QString> keysOf(const QString &text)
{
    QHash<QString, QString> keys;
    bool in = false;
    for (const QString &raw : text.split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (line.startsWith(QLatin1Char('['))) {
            if (in)
                break;
            in = line == QLatin1String("[Desktop Entry]");
        } else if (const int eq = int(line.indexOf(QLatin1Char('='))); in && eq > 0 && !line.startsWith(QLatin1Char('#'))) {
            keys.insert(line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
        }
    }
    return keys;
}

// The same text with a key of [Desktop Entry] set, or gone when the value is null
QString withKey(const QString &text, const QString &key, const QString &value)
{
    QStringList out;
    bool in = false;
    for (const QString &raw : text.split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (line.startsWith(QLatin1Char('[')))
            in = line == QLatin1String("[Desktop Entry]");
        else if (in && line.section(QLatin1Char('='), 0, 0).trimmed() == key)
            continue;
        out << raw;
        if (in && line == QLatin1String("[Desktop Entry]") && !value.isNull())
            out << key + QLatin1Char('=') + value;
    }
    return out.join(QLatin1Char('\n'));
}

bool isTrue(const QString &v) { return v.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0; }

QStringList desktops() { return qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(QLatin1Char(':'), Qt::SkipEmptyParts); }

QString save(const QString &path, const QString &text)
{
    if (!QDir().mkpath(QFileInfo(path).path()))
        return QObject::tr("The folder %1 couldn't be made.").arg(QFileInfo(path).path());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(text.toUtf8()) < 0 || !f.commit())
        return QObject::tr("%1 couldn't be written: %2").arg(path, f.errorString());
    return {};
}

} // namespace

QStringList folders()
{
    QStringList dirs{ userFolder() };
    for (const QString &d : qEnvironmentVariable("XDG_CONFIG_DIRS", QStringLiteral("/etc/xdg")).split(QLatin1Char(':'), Qt::SkipEmptyParts))
        if (const QString path = QDir::cleanPath(d + QStringLiteral("/autostart")); !dirs.contains(path))
            dirs << path;
    return dirs;
}

QList<Entry> entries()
{
    QHash<QString, Entry> found;
    const QStringList dirs = folders();
    for (int i = 0; i < dirs.size(); ++i)
        for (const QFileInfo &fi : QDir(dirs[i]).entryInfoList({ QStringLiteral("*.desktop") }, QDir::Files)) {
            Entry &e = found[fi.fileName()];
            e.id = fi.fileName();
            if (i == 0)
                e.userFile = fi.absoluteFilePath();
            else if (e.systemFile.isEmpty())
                e.systemFile = fi.absoluteFilePath();
        }

    QList<Entry> out;
    const QStringList here = desktops();
    for (Entry e : std::as_const(found)) {
        // The user's file replaces the system's, but one that only says "off" has no name in it
        const auto k = keysOf(readText(e.userFile.isEmpty() ? e.systemFile : e.userFile));
        const auto system = e.systemFile.isEmpty() ? QHash<QString, QString>() : keysOf(readText(e.systemFile));
        auto value = [&](const char *key) { return k.value(QLatin1String(key), system.value(QLatin1String(key))); };
        e.name = value("Name");
        if (e.name.isEmpty())
            e.name = QFileInfo(e.id).completeBaseName();
        e.icon = value("Icon");
        e.comment = value("Comment");
        e.exec = value("Exec");
        e.on = !isTrue(k.value(QStringLiteral("Hidden"))) && k.value(QStringLiteral("X-GNOME-Autostart-enabled")).compare(QLatin1String("false"), Qt::CaseInsensitive) != 0;

        auto lists = [&](const char *key) {
            const QStringList l = value(key).split(QLatin1Char(';'), Qt::SkipEmptyParts);
            return std::any_of(l.begin(), l.end(), [&](const QString &d) { return here.contains(d.trimmed()); });
        };
        const QString only = value("OnlyShowIn"), tryExec = value("TryExec");
        if (!only.isEmpty() && !lists("OnlyShowIn"))
            e.notHere = QObject::tr("Only for %1").arg(only.split(QLatin1Char(';'), Qt::SkipEmptyParts).join(QStringLiteral(", ")));
        else if (lists("NotShowIn"))
            e.notHere = QObject::tr("Not for this desktop");
        else if (!tryExec.isEmpty() && (tryExec.startsWith(QLatin1Char('/')) ? !QFileInfo(tryExec).isExecutable()
                                                                           : QStandardPaths::findExecutable(tryExec).isEmpty()))
            e.notHere = QObject::tr("Its program isn't installed");
        else if (e.exec.isEmpty() && e.on)
            e.notHere = QObject::tr("It doesn't say what to start");
        out << e;
    }
    std::sort(out.begin(), out.end(), [](const Entry &a, const Entry &b) {
        const int d = QString::localeAwareCompare(a.name.toLower(), b.name.toLower());
        return d != 0 ? d < 0 : a.id < b.id;
    });
    return out;
}

QString setOn(const Entry &e, bool on)
{
    if (!e.userFile.isEmpty() && nix::isManaged(e.userFile))
        return QObject::tr("%1 is set up by your Nix configuration, so change it there.").arg(e.name);
    const QString mine = userFolder() + QLatin1Char('/') + e.id;
    const QString hidden = QStringLiteral("Hidden"), gnome = QStringLiteral("X-GNOME-Autostart-enabled");
    if (!on)
        return save(mine, withKey(readText(e.userFile.isEmpty() ? e.systemFile : e.userFile), hidden, QStringLiteral("true")));
    if (e.userFile.isEmpty())
        return {}; // the system's own, which is on
    QString text = readText(e.userFile);
    text = withKey(text, hidden, QString());
    if (keysOf(text).contains(gnome))
        text = withKey(text, gnome, QStringLiteral("true"));
    if (!e.systemFile.isEmpty()) {
        // Nothing but a switched-off copy: without it the system's counts again, and follows updates
        const auto now = keysOf(text), system = keysOf(readText(e.systemFile));
        if (now == system || !now.contains(QStringLiteral("Exec")))
            return QFile::remove(mine) ? QString() : QObject::tr("%1 couldn't be removed.").arg(mine);
    }
    return save(mine, text);
}

bool desktopStartsEntries()
{
    static const QStringList known{ QStringLiteral("GNOME"), QStringLiteral("KDE"), QStringLiteral("XFCE"), QStringLiteral("X-Cinnamon"),
                                    QStringLiteral("Cinnamon"), QStringLiteral("MATE"), QStringLiteral("LXQt"), QStringLiteral("LXDE"),
                                    QStringLiteral("Budgie"), QStringLiteral("COSMIC"), QStringLiteral("Unity"), QStringLiteral("Pantheon"),
                                    QStringLiteral("Deepin"), QStringLiteral("DDE") };
    const QStringList here = desktops();
    return std::any_of(here.begin(), here.end(), [](const QString &d) { return known.contains(d, Qt::CaseInsensitive); });
}

// ---- Compositors' configs ----
//
// Only read well enough to find the programs they start. Anything put together while the
// config runs is out of reach.

namespace {

// `[workspace 2 silent] steam` → `steam`; "a & b & c" are three programs
void addCommand(QList<Command> &out, QString command, const QString &file, int line)
{
    static const QRegularExpression rules(QStringLiteral("^\\s*\\[[^\\]]*\\]\\s*"));
    command.remove(rules);
    QStringList parts{ command };
    static const QRegularExpression complex(QStringLiteral("[\"'();|]|&&"));
    if (!command.contains(complex))
        parts = command.split(QRegularExpression(QStringLiteral("\\s+&(\\s+|$)")), Qt::SkipEmptyParts);
    for (const QString &p : std::as_const(parts))
        if (!p.trimmed().isEmpty())
            out << Command{ p.trimmed(), file, line };
}

struct Token { enum Type { Name, String, Sign } type; QString text; int line; };

QList<Token> lua(const QString &s)
{
    QList<Token> out;
    int line = 1;
    const int n = int(s.size());
    // [[…]] and [=[…]=]: the text's start, or -1; `level` counts the ='s
    auto longBracket = [&](int i, int *level) {
        int j = i + 1;
        while (j < n && s[j] == QLatin1Char('=')) ++j;
        *level = j - i - 1;
        return j < n && s[j] == QLatin1Char('[') ? j + 1 : -1;
    };
    auto longText = [&](int start, int level, int *after) {
        const QString close = QLatin1Char(']') + QString(level, QLatin1Char('=')) + QLatin1Char(']');
        int end = int(s.indexOf(close, start));
        if (end < 0) end = n;
        *after = std::min(n, end + int(close.size()));
        return s.mid(start, end - start);
    };
    for (int i = 0; i < n;) {
        const QChar c = s[i];
        int level = 0, after = 0;
        if (c == QLatin1Char('\n')) {
            ++line;
            ++i;
        } else if (c.isSpace()) {
            ++i;
        } else if (c == QLatin1Char('-') && i + 1 < n && s[i + 1] == QLatin1Char('-')) {
            const int start = i + 2 < n && s[i + 2] == QLatin1Char('[') ? longBracket(i + 2, &level) : -1;
            if (start >= 0) {
                line += int(longText(start, level, &after).count(QLatin1Char('\n')));
                i = after;
            } else {
                while (i < n && s[i] != QLatin1Char('\n')) ++i;
            }
        } else if (const int start = c == QLatin1Char('[') ? longBracket(i, &level) : -1; start >= 0) {
            const QString text = longText(start, level, &after);
            out << Token{ Token::String, text, line };
            line += int(text.count(QLatin1Char('\n')));
            i = after;
        } else if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
            QString text;
            for (++i; i < n && s[i] != c && s[i] != QLatin1Char('\n'); ++i) {
                if (s[i] == QLatin1Char('\\') && i + 1 < n)
                    ++i;
                text += s[i];
            }
            ++i;
            out << Token{ Token::String, text, line };
        } else if (c.isLetter() || c == QLatin1Char('_')) {
            const int start = i;
            while (i < n && (s[i].isLetterOrNumber() || s[i] == QLatin1Char('_'))) ++i;
            out << Token{ Token::Name, s.mid(start, i - start), line };
        } else if (c == QLatin1Char('.') && i + 1 < n && s[i + 1] == QLatin1Char('.')) {
            out << Token{ Token::Sign, QStringLiteral(".."), line };
            i += 2;
        } else {
            out << Token{ Token::Sign, QString(c), line };
            ++i;
        }
    }
    return out;
}

struct LuaReader {
    QHash<QString, QString> variables; // the ones that are just a text
    QSet<QString> seen;
    QList<Command> commands;
    QString root;

    static bool is(const QList<Token> &t, int i, const char *text) { return i >= 0 && i < t.size() && t[i].type != Token::String && t[i].text == QLatin1String(text); }

    // text .. name .. text, from i; `end` is what comes after it
    QString text(const QList<Token> &t, int i, int *end) const
    {
        QString s;
        for (; i < t.size() && t[i].type != Token::Sign; i += 2) {
            s += t[i].type == Token::String ? t[i].text : variables.value(t[i].text, t[i].text);
            if (!is(t, i + 1, "..")) {
                ++i;
                break;
            }
        }
        *end = i;
        return s;
    }

    // hl.exec_cmd(…) between two tokens
    void collect(const QList<Token> &t, int from, int to, const QString &file)
    {
        for (int i = from; i < to; ++i)
            if (is(t, i, "exec_cmd") && is(t, i + 1, "(")) {
                int end = 0;
                const QString command = text(t, i + 2, &end);
                if (is(t, end, ",") || is(t, end, ")"))
                    addCommand(commands, command, file, t[i].line);
            }
    }

    void read(const QString &path)
    {
        // Seen once by where it really is, but known by where it was found: a link into
        // /nix/store or a dotfiles folder has another name, and other files next to it
        const QString file = QFileInfo(path).absoluteFilePath(), real = QFileInfo(path).canonicalFilePath();
        if (real.isEmpty() || seen.contains(real) || seen.size() > 100)
            return;
        seen.insert(real);
        const QList<Token> t = lua(readText(file));
        for (int i = 0; i < t.size(); ++i) {
            // name = "text"
            if (t[i].type == Token::Name && is(t, i + 1, "=") && i + 2 < t.size() && t[i + 2].type == Token::String) {
                int end = 0;
                variables.insert(t[i].text, text(t, i + 2, &end));
            }
            // require("folder/file"), also written with dots
            if (is(t, i, "require") || is(t, i, "dofile")) {
                const int at = is(t, i + 1, "(") ? i + 2 : i + 1;
                if (at < t.size() && t[at].type == Token::String) {
                    const QString name = t[at].text;
                    QString dotted = name;
                    dotted.replace(QLatin1Char('.'), QLatin1Char('/'));
                    for (const QString &p : { name, name + QStringLiteral(".lua"), dotted + QStringLiteral(".lua"), dotted + QStringLiteral("/init.lua") }) {
                        const QString full = QDir(root).absoluteFilePath(p);
                        if (QFileInfo(full).isFile()) {
                            read(full);
                            break;
                        }
                    }
                }
            }
            // hl.on("hyprland.start", function() … end)
            if (!is(t, i, "on") || !is(t, i + 1, "(") || i + 3 >= t.size() || t[i + 2].type != Token::String
                || t[i + 2].text != QLatin1String("hyprland.start"))
                continue;
            int depth = 1, end = i + 2;
            while (end < t.size() && depth > 0) {
                depth += is(t, end, "(") ? 1 : is(t, end, ")") ? -1 : 0;
                ++end;
            }
            collect(t, i + 3, end, file);
            // …or the name of a function that's written elsewhere in the file
            if (end == i + 6 && t[i + 4].type == Token::Name)
                for (int f = 0; f + 2 < t.size(); ++f) {
                    const bool named = is(t, f, "function") && t[f + 1].text == t[i + 4].text;
                    const bool assigned = is(t, f + 2, "function") && is(t, f + 1, "=") && t[f].text == t[i + 4].text;
                    if (!named && !assigned)
                        continue;
                    int blocks = 0, last = named ? f : f + 2;
                    for (; last < t.size(); ++last) {
                        if (is(t, last, "function") || is(t, last, "if") || is(t, last, "do") || is(t, last, "repeat")) ++blocks;
                        else if ((is(t, last, "end") || is(t, last, "until")) && --blocks == 0) break;
                    }
                    collect(t, f, last, file);
                    break;
                }
        }
    }
};

QString expandHome(QString p, const QString &base)
{
    if (p.startsWith(QLatin1String("~/")))
        p.replace(0, 1, QDir::homePath());
    p.replace(QLatin1String("$HOME"), QDir::homePath());
    p.replace(QLatin1String("$XDG_CONFIG_HOME"), configHome());
    return QDir(base).absoluteFilePath(p);
}

// Hyprland's older config language: exec-once = …, source = …, $name = …
void hyprlang(const QString &path, QSet<QString> &seen, QHash<QString, QString> &variables, QList<Command> &out)
{
    // Seen once by where it really is, but known by where it was found: a link into
    // /nix/store or a dotfiles folder has another name, and other files next to it
    const QString file = QFileInfo(path).absoluteFilePath(), real = QFileInfo(path).canonicalFilePath();
    if (real.isEmpty() || seen.contains(real) || seen.size() > 100)
        return;
    seen.insert(real);
    int number = 0;
    for (QString line : readText(file).split(QLatin1Char('\n'))) {
        ++number;
        // # starts a comment, ## is a #
        line.replace(QLatin1String("##"), QString(QChar(1)));
        line = line.section(QLatin1Char('#'), 0, 0).replace(QChar(1), QLatin1Char('#')).trimmed();
        const int eq = int(line.indexOf(QLatin1Char('=')));
        if (eq < 1)
            continue;
        const QString key = line.left(eq).trimmed();
        QString value = line.mid(eq + 1).trimmed();
        QStringList names = variables.keys();
        std::sort(names.begin(), names.end(), [](const QString &a, const QString &b) { return a.size() > b.size(); });
        for (const QString &v : std::as_const(names))
            value.replace(v, variables.value(v));
        if (key.startsWith(QLatin1Char('$'))) {
            variables.insert(key, value);
        } else if (key == QLatin1String("exec-once") || key == QLatin1String("execr-once")) {
            addCommand(out, value, file, number);
        } else if (key == QLatin1String("source")) {
            const QFileInfo fi(expandHome(value, QFileInfo(file).path()));
            if (fi.fileName().contains(QLatin1Char('*'))) {
                for (const QFileInfo &f : QDir(fi.path()).entryInfoList({ fi.fileName() }, QDir::Files))
                    hyprlang(f.filePath(), seen, variables, out);
            } else {
                hyprlang(fi.filePath(), seen, variables, out);
            }
        }
    }
}

// niri: spawn-at-startup "program" "argument", spawn-sh-at-startup "command", include "file"
void kdl(const QString &path, QSet<QString> &seen, QList<Command> &out)
{
    // Seen once by where it really is, but known by where it was found: a link into
    // /nix/store or a dotfiles folder has another name, and other files next to it
    const QString file = QFileInfo(path).absoluteFilePath(), real = QFileInfo(path).canonicalFilePath();
    if (real.isEmpty() || seen.contains(real) || seen.size() > 100)
        return;
    seen.insert(real);
    static const QRegularExpression text(QStringLiteral("\"((?:[^\"\\\\]|\\\\.)*)\""));
    static const QRegularExpression escaped(QStringLiteral("\\\\(.)"));
    int number = 0;
    bool comment = false;
    for (const QString &raw : readText(file).split(QLatin1Char('\n'))) {
        ++number;
        const QString line = raw.trimmed();
        if (comment || line.startsWith(QLatin1String("/*"))) {
            comment = !line.contains(QLatin1String("*/"));
            continue;
        }
        const QString word = line.section(QRegularExpression(QStringLiteral("[\\s\"]")), 0, 0);
        const bool shell = word == QLatin1String("spawn-sh-at-startup");
        if (!shell && word != QLatin1String("spawn-at-startup") && word != QLatin1String("include"))
            continue;
        QStringList words;
        for (auto it = text.globalMatch(line); it.hasNext();)
            words << it.next().captured(1).replace(escaped, QStringLiteral("\\1"));
        if (words.isEmpty())
            continue;
        if (word == QLatin1String("include"))
            kdl(expandHome(words.first(), QFileInfo(file).path()), seen, out);
        else if (shell)
            addCommand(out, words.first(), file, number);
        else
            out << Command{ words.join(QLatin1Char(' ')), file, number };
    }
}

} // namespace

Compositor compositor()
{
    Compositor c;
    QSet<QString> seen;
    if (qEnvironmentVariableIsSet("HYPRLAND_INSTANCE_SIGNATURE")) {
        c.name = QStringLiteral("Hyprland");
        const QString dir = configHome() + QStringLiteral("/hypr");
        c.file = dir + QStringLiteral("/hyprland.lua");
        if (QFileInfo::exists(c.file)) {
            LuaReader r;
            r.root = dir;
            r.read(c.file);
            c.commands = r.commands;
        } else {
            c.file = dir + QStringLiteral("/hyprland.conf");
            QHash<QString, QString> variables;
            hyprlang(c.file, seen, variables, c.commands);
        }
    } else if (qEnvironmentVariableIsSet("NIRI_SOCKET")) {
        c.name = QStringLiteral("niri");
        c.file = qEnvironmentVariable("NIRI_CONFIG", configHome() + QStringLiteral("/niri/config.kdl"));
        kdl(c.file, seen, c.commands);
    }
    if (!QFileInfo::exists(c.file))
        c.file.clear();
    return c;
}

} // namespace autostart
