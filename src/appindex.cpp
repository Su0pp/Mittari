#include "appindex.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTextStream>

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
QString execProgram(const QString &exec)
{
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
                    if (!words[k].startsWith(QLatin1Char('-')))
                        return words[k];
            }
        }
    }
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
    QString id = QFileInfo(path).completeBaseName(); // org.mozilla.firefox
    const QStringList keys = { id, id.section(QLatin1Char('.'), -1), execProgram(exec), wmClass };
    for (const QString &k : keys)
        if (!k.isEmpty())
            m_byKey.insert(k.toLower(), app);
}

const AppIndex::App *AppIndex::match(const QString &flatpakId, const QString &exe, const QString &comm,
                                     const QString &arg0) const
{
    for (const QString &k : { flatpakId, exe, arg0, comm }) {
        if (k.isEmpty())
            continue;
        auto it = m_byKey.constFind(k.toLower());
        if (it != m_byKey.constEnd())
            return &it.value();
    }
    return nullptr;
}
