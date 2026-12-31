#include "appindex.h"

#include "nix.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QRegularExpression>
#include <QTextStream>

#include <algorithm>

AppIndex &AppIndex::instance()
{
    static AppIndex index;
    return index;
}

AppIndex::AppIndex()
{
    QStringList dirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    dirs << QDir::homePath() + QStringLiteral("/.local/share/flatpak/exports/share/applications")
         << QStringLiteral("/var/lib/flatpak/exports/share/applications");
    for (const QString &share : nix::shareFolders())
        dirs << share + QStringLiteral("/applications");
    dirs.removeDuplicates();
    // Later dirs must not override earlier ones (the user's own entries win),
    // so load in reverse and let earlier ones overwrite.
    for (auto it = dirs.crbegin(); it != dirs.crend(); ++it) {
        QDir d(*it);
        for (const QFileInfo &fi : d.entryInfoList({ QStringLiteral("*.desktop") }, QDir::Files))
            load(fi.absoluteFilePath());
    }
}

namespace {

// The program an Exec line starts: skips `env VAR=x`, and for `flatpak run` gives the app id.
// special: it's started to do one particular thing, like a game's shortcut
// (`steam steam://rungameid/70`, `pelihalli --play x`)
QString execProgram(const QString &exec, bool *special)
{
    // Whether anything but placeholders (%U, and Flatpak's @@) follows word i
    auto argumentsAfter = [](const QStringList &words, int i) {
        return std::any_of(words.begin() + i + 1, words.end(), [](const QString &w) {
            return !w.startsWith(QLatin1Char('%')) && !w.startsWith(QLatin1String("@@"));
        });
    };
    *special = false;
    QStringList words;
    QString cur;
    bool quoted = false;
    for (QChar c : exec) {
        if (c == QLatin1Char('"')) { quoted = !quoted; continue; }
        if (c.isSpace() && !quoted) {
            if (!cur.isEmpty()) words << cur;
            cur.clear();
        } else {
            cur += c;
        }
    }
    if (!cur.isEmpty())
        words << cur;

    int i = 0;
    if (i < words.size() && QFileInfo(words[i]).fileName() == QLatin1String("env")) {
        ++i;
        while (i < words.size() && (words[i].contains(QLatin1Char('=')) || words[i].startsWith(QLatin1Char('-'))))
            ++i;
    }
    if (i >= words.size())
        return {};
    const QString prog = QFileInfo(words[i]).fileName();
    if (prog == QLatin1String("flatpak")) {
        for (int j = i + 1; j < words.size(); ++j) {
            if (words[j] == QLatin1String("run")) {
                for (int k = j + 1; k < words.size(); ++k)
                    if (!words[k].startsWith(QLatin1Char('-'))) {
                        *special = argumentsAfter(words, k);
                        return words[k];
                    }
            }
        }
    }
    *special = argumentsAfter(words, i);
    // These run other programs: every script would get this one's name
    static const QRegularExpression runner(QStringLiteral("^(python[0-9.]*|perl|ruby|node|bun|deno|java|gjs|electron[0-9]*|bash|sh|zsh|fish|"
                                                          "wine|wine64|umu-run|gapplication|xdg-open|gtk-launch|pkexec|sudo|systemctl|uwsm)$"));
    if (*special && runner.match(prog).hasMatch())
        return {};
    return prog;
}

} // namespace

void AppIndex::load(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    QTextStream in(&f);
    bool inEntry = false;
    QString name, icon, exec, wmClass, type;
    bool hidden = false;
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.startsWith(QLatin1Char('['))) {
            if (inEntry)
                break; // only the main group, not [Desktop Action …]
            inEntry = line == QLatin1String("[Desktop Entry]");
            continue;
        }
        if (!inEntry)
            continue;
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq < 0)
            continue;
        const QString key = line.left(eq).trimmed();
        const QString val = line.mid(eq + 1).trimmed();
        if (key == QLatin1String("Name")) name = val;
        else if (key == QLatin1String("Icon")) icon = val;
        else if (key == QLatin1String("Exec")) exec = val;
        else if (key == QLatin1String("StartupWMClass")) wmClass = val;
        else if (key == QLatin1String("Type")) type = val;
        else if (key == QLatin1String("Hidden")) hidden = val == QLatin1String("true");
    }
    if (hidden || name.isEmpty() || (type != QLatin1String("Application") && !type.isEmpty()))
        return;

    const App app{ name, icon };
    const QString id = QFileInfo(path).completeBaseName(); // org.mozilla.firefox
    bool special = false;
    const QString program = execProgram(exec, &special);
    add(id, app, 5);
    add(program, app, special ? 1 : 4);
    add(wmClass, app, 3);
    add(id.section(QLatin1Char('.'), -1), app, 2);
}

// The surest one stays; among equals the one loaded last, which is the user's own
void AppIndex::add(const QString &key, const App &app, int rank)
{
    if (key.isEmpty())
        return;
    App &a = m_byKey[key.toLower()];
    if (rank < a.rank)
        return;
    // Several shortcuts that start the same program for different things, and none for the
    // program itself: then none of them is its name
    if (rank == 1 && a.rank == 1 && a.name != app.name) {
        a.name.clear();
        return;
    }
    a = app;
    a.rank = rank;
}

const AppIndex::App *AppIndex::match(const QString &flatpakId, const QString &exe, const QString &comm,
                                     const QString &arg0) const
{
    for (const QString &k : { flatpakId, exe, arg0, comm }) {
        if (k.isEmpty())
            continue;
        auto it = m_byKey.constFind(k.toLower());
        if (it != m_byKey.constEnd() && !it->name.isEmpty())
            return &it.value();
    }
    return nullptr;
}

QString AppIndex::program(const QString &command)
{
    bool special = false;
    return execProgram(command, &special);
}

const AppIndex::App *AppIndex::forCommand(const QString &command) const
{
    const QString p = program(command);
    return p.isEmpty() ? nullptr : match({}, p, p, p);
}
