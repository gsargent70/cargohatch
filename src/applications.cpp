#include "applications.h"
#include <QSet>

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLocale>
#include <QMimeDatabase>
#include <QProcess>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>

namespace Applications {

namespace {

QStringList s_dataFolders;
QString s_configFolder;
std::function<bool(const QStringList &, const QString &)> s_launcher;
int s_generation = 0;

QStringList dataFolders() {
    if (!s_dataFolders.isEmpty())
        return s_dataFolders;
    QStringList folders{QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)};
    QString dirs = qEnvironmentVariable("XDG_DATA_DIRS");
    if (dirs.isEmpty())
        dirs = QStringLiteral("/usr/local/share:/usr/share");
    for (const QString &d : dirs.split(':', Qt::SkipEmptyParts))
        if (!folders.contains(d))
            folders << d;
    return folders;
}

QString configFolder() {
    return s_configFolder.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                                    : s_configFolder;
}

// The [Desktop Entry] group of a .desktop file, with localized keys
// resolved: Name[de_DE], then Name[de], then Name.
QHash<QString, QString> readEntry(const QString &path) {
    QHash<QString, QString> values;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return values;
    const QString locale = QLocale().name();
    const QString language = locale.section('_', 0, 0);
    bool inEntry = false;
    QHash<QString, int> rank;
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.isEmpty() || line.startsWith('#'))
            continue;
        if (line.startsWith('[')) {
            inEntry = line == QLatin1String("[Desktop Entry]");
            continue;
        }
        if (!inEntry)
            continue;
        const int eq = line.indexOf('=');
        if (eq <= 0)
            continue;
        QString key = line.left(eq).trimmed();
        const QString value = line.mid(eq + 1).trimmed();
        int r = 0;
        if (key.endsWith(']')) {
            const int open = key.indexOf('[');
            const QString lang = key.mid(open + 1, key.size() - open - 2);
            if (lang == locale)
                r = 2;
            else if (lang == language)
                r = 1;
            else
                continue;
            key = key.left(open);
        }
        if (!values.contains(key) || r >= rank.value(key)) {
            values.insert(key, value);
            rank.insert(key, r);
        }
    }
    return values;
}

// Undoes the escapes of a string value (\s, \n, \t, \\).
QString unescape(const QString &value) {
    QString out;
    for (int i = 0; i < value.size(); ++i) {
        if (value.at(i) == '\\' && i + 1 < value.size()) {
            const QChar c = value.at(++i);
            out += c == 's' ? QChar(' ') : c == 'n' ? QChar('\n') : c == 't' ? QChar('\t') : c;
        } else {
            out += value.at(i);
        }
    }
    return out;
}

struct Catalogue {
    QList<App> apps;
    QHash<QString, int> byId;
};

// Read again at most every few seconds: menus open often, and new
// applications are rare.
const Catalogue &catalogue() {
    static Catalogue cache;
    static QElapsedTimer age;
    static int readFor = -1;
    if (age.isValid() && age.elapsed() < 3000 && readFor == s_generation)
        return cache;
    const QStringList folders = dataFolders();
    cache = {};
    readFor = s_generation;
    age.start();
    // Earlier folders win: the user's own entries hide the system's.
    for (const QString &data : folders) {
        const QString root = data + QStringLiteral("/applications");
        QDirIterator it(root, {QStringLiteral("*.desktop")}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            // Files in subfolders take the folder in their id: kde/foo.desktop is kde-foo.desktop.
            const QString id = path.mid(root.size() + 1).replace('/', '-');
            if (cache.byId.contains(id))
                continue;
            const QHash<QString, QString> e = readEntry(path);
            App app;
            app.id = id;
            // Hidden entries take the id, so the system's copy stays hidden too.
            cache.byId.insert(id, -1);
            if (e.value(QStringLiteral("Type")) != QLatin1String("Application") ||
                e.value(QStringLiteral("Hidden")) == QLatin1String("true") || e.value(QStringLiteral("Exec")).isEmpty())
                continue;
            if (e.contains(QStringLiteral("TryExec")) &&
                QStandardPaths::findExecutable(unescape(e.value(QStringLiteral("TryExec")))).isEmpty() &&
                !QFileInfo(unescape(e.value(QStringLiteral("TryExec")))).isExecutable())
                continue;
            app.name = unescape(e.value(QStringLiteral("Name")));
            app.icon = unescape(e.value(QStringLiteral("Icon")));
            app.exec = e.value(QStringLiteral("Exec"));
            app.workingFolder = unescape(e.value(QStringLiteral("Path")));
            app.terminal = e.value(QStringLiteral("Terminal")) == QLatin1String("true");
            app.noDisplay = e.value(QStringLiteral("NoDisplay")) == QLatin1String("true");
            app.mimeTypes = e.value(QStringLiteral("MimeType")).split(';', Qt::SkipEmptyParts);
            // NoDisplay apps still open files (many viewers are like this),
            // so they're kept, just named by their id if they have no name.
            if (app.name.isEmpty())
                app.name = QFileInfo(id).completeBaseName();
            cache.byId.insert(id, int(cache.apps.size()));
            cache.apps << app;
        }
    }
    return cache;
}

struct Associations {
    QHash<QString, QStringList> defaults;
    QHash<QString, QStringList> added;
    QHash<QString, QStringList> removed;
};

// mimeapps.list from the user's config folder first, then the data
// folders; the first default listed wins.
Associations associations() {
    Associations result;
    QStringList files{configFolder() + QStringLiteral("/mimeapps.list")};
    for (const QString &data : dataFolders())
        files << data + QStringLiteral("/applications/mimeapps.list");
    for (const QString &path : std::as_const(files)) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        QHash<QString, QStringList> *group = nullptr;
        while (!file.atEnd()) {
            const QString line = QString::fromUtf8(file.readLine()).trimmed();
            if (line.startsWith('[')) {
                group = line == QLatin1String("[Default Applications]")   ? &result.defaults
                        : line == QLatin1String("[Added Associations]")   ? &result.added
                        : line == QLatin1String("[Removed Associations]") ? &result.removed
                                                                          : nullptr;
                continue;
            }
            const int eq = line.indexOf('=');
            if (!group || eq <= 0)
                continue;
            QStringList &ids = (*group)[line.left(eq).trimmed()];
            for (const QString &id : line.mid(eq + 1).split(';', Qt::SkipEmptyParts))
                if (!ids.contains(id.trimmed()))
                    ids << id.trimmed();
        }
    }
    return result;
}

// Splits an Exec value into words, as the spec quotes them.
QStringList splitExec(const QString &exec) {
    QStringList words;
    QString word;
    bool quoted = false, any = false;
    const QString text = exec;
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (quoted) {
            if (c == '\\' && i + 1 < text.size() && QStringLiteral("\"`$\\").contains(text.at(i + 1)))
                word += text.at(++i);
            else if (c == '"')
                quoted = false;
            else
                word += c;
        } else if (c == '"') {
            quoted = true;
            any = true;
        } else if (c.isSpace()) {
            if (any || !word.isEmpty())
                words << word;
            word.clear();
            any = false;
        } else {
            word += c;
        }
    }
    if (any || !word.isEmpty())
        words << word;
    return words;
}

} // namespace

bool App::takesMany() const {
    return exec.contains(QLatin1String("%F")) || exec.contains(QLatin1String("%U"));
}

QList<App> all() {
    QList<App> apps;
    for (const App &app : catalogue().apps)
        if (!app.noDisplay)
            apps << app;
    std::sort(apps.begin(), apps.end(), [](const App &a, const App &b) {
        return QString::localeAwareCompare(a.name, b.name) < 0;
    });
    return apps;
}

QString userFolder() {
    return dataFolders().constFirst() + QStringLiteral("/applications");
}

void reread() {
    ++s_generation;
}

App byId(const QString &id) {
    const Catalogue &c = catalogue();
    const int i = c.byId.value(id, -1);
    return i >= 0 ? c.apps.at(i) : App();
}

App defaultFor(const QString &mimeName) {
    const Associations links = associations();
    const QMimeDatabase mimes;
    QStringList types{mimeName};
    types << mimes.mimeTypeForName(mimeName).allAncestors();
    for (const QString &type : std::as_const(types))
        for (const QString &id : links.defaults.value(type)) {
            const App app = byId(id);
            if (app.isValid())
                return app;
        }
    // Nothing set: the first that says it opens the type itself.
    const QList<App> apps = forType(mimeName);
    return apps.value(0);
}

QList<App> forType(const QString &mimeName) {
    const Associations links = associations();
    const QMimeDatabase mimes;
    const QMimeType mime = mimes.mimeTypeForName(mimeName);
    QStringList types{mimeName};
    types << mime.aliases() << mime.allAncestors();
    QList<App> found;
    QStringList seen;
    auto add = [&](const App &app) {
        if (!app.isValid() || seen.contains(app.id))
            return;
        for (const QString &type : std::as_const(types))
            if (links.removed.value(type).contains(app.id))
                return;
        seen << app.id;
        found << app;
    };
    for (const QString &type : std::as_const(types))
        for (const QString &id : links.defaults.value(type))
            add(byId(id));
    const int firstOthers = int(found.size()) > 0 ? 1 : 0;
    for (const QString &type : std::as_const(types))
        for (const QString &id : links.added.value(type))
            add(byId(id));
    for (const App &app : catalogue().apps)
        for (const QString &type : std::as_const(types))
            if (app.mimeTypes.contains(type)) {
                add(app);
                break;
            }
    // The default stays first; the rest by name.
    std::sort(found.begin() + std::min<qsizetype>(firstOthers, found.size()), found.end(),
              [](const App &a, const App &b) { return QString::localeAwareCompare(a.name, b.name) < 0; });
    return found;
}

QStringList labels(const QList<App> &apps) {
    // "org.gnome.Papers.desktop" gives "Papers"; failing that, the program.
    auto word = [](const App &app, bool fromCommand) {
        if (!fromCommand) {
            QString id = app.id;
            if (id.endsWith(QLatin1String(".desktop")))
                id.chop(8);
            return id.section('.', -1);
        }
        const QString program = QProcess::splitCommand(app.exec).value(0);
        return QFileInfo(program).fileName();
    };
    QHash<QString, QList<int>> byName;
    for (int i = 0; i < apps.size(); ++i)
        byName[apps.at(i).name.toCaseFolded()] << i;
    QStringList out;
    for (const App &app : apps)
        out << app.name;
    for (const QList<int> &same : std::as_const(byName)) {
        if (same.size() < 2)
            continue;
        // The id's last word, unless that doesn't tell them apart.
        bool fromCommand = false;
        QSet<QString> seen;
        for (int i : same)
            if (!word(apps.at(i), false).isEmpty())
                seen.insert(word(apps.at(i), false).toCaseFolded());
        if (seen.size() < same.size())
            fromCommand = true;
        for (int i : same) {
            const QString extra = word(apps.at(i), fromCommand);
            if (!extra.isEmpty() && extra.compare(apps.at(i).name, Qt::CaseInsensitive) != 0)
                out[i] = QStringLiteral("%1 (%2)").arg(apps.at(i).name, extra);
        }
    }
    return out;
}

QList<App> forFiles(const QStringList &files) {
    const QMimeDatabase mimes;
    QStringList types;
    for (const QString &file : files) {
        const QString type = mimes.mimeTypeForFile(file).name();
        if (!types.contains(type))
            types << type;
    }
    if (types.isEmpty())
        return {};
    QList<App> apps = forType(types.first());
    for (int i = 1; i < types.size(); ++i) {
        const QList<App> more = forType(types.at(i));
        apps.erase(std::remove_if(apps.begin(), apps.end(), [&](const App &a) {
                       return std::none_of(more.cbegin(), more.cend(), [&](const App &b) { return b.id == a.id; });
                   }),
                   apps.end());
    }
    return apps;
}

QList<QStringList> commands(const App &app, const QStringList &files) {
    const QStringList words = splitExec(app.exec);
    auto expand = [&](const QStringList &these) {
        QStringList argv;
        for (const QString &word : words) {
            if (word == QLatin1String("%f") || word == QLatin1String("%F")) {
                argv << these;
                continue;
            }
            if (word == QLatin1String("%u") || word == QLatin1String("%U")) {
                for (const QString &f : these)
                    argv << QUrl::fromLocalFile(f).toString(QUrl::FullyEncoded);
                continue;
            }
            if (word == QLatin1String("%i")) {
                if (!app.icon.isEmpty())
                    argv << QStringLiteral("--icon") << app.icon;
                continue;
            }
            QString out;
            for (int i = 0; i < word.size(); ++i) {
                if (word.at(i) != '%' || i + 1 >= word.size()) {
                    out += word.at(i);
                    continue;
                }
                const QChar code = word.at(++i);
                if (code == '%')
                    out += '%';
                else if (code == 'c')
                    out += app.name;
                else if (code == 'f' || code == 'u')
                    out += these.value(0);
                // %k and the deprecated codes are left out.
            }
            argv << out;
        }
        return argv;
    };
    QList<QStringList> lines;
    if (app.takesMany() || files.size() <= 1)
        lines << expand(files);
    else
        for (const QString &file : files)
            lines << expand({file});
    return lines;
}

bool launch(const App &app, const QStringList &files, QString *error) {
    if (!app.isValid()) {
        if (error)
            *error = QCoreApplication::translate("Applications", "No application was chosen.");
        return false;
    }
    const QString folder = !app.workingFolder.isEmpty() ? app.workingFolder
                           : !files.isEmpty()           ? QFileInfo(files.first()).absolutePath()
                                                        : QDir::homePath();
    for (QStringList argv : commands(app, files)) {
        if (argv.isEmpty())
            continue;
        if (app.terminal)
            argv.prepend(QStringLiteral("xdg-terminal-exec"));
        bool started;
        if (s_launcher) {
            started = s_launcher(argv, folder);
        } else {
            const QString program = argv.takeFirst();
            started = QProcess::startDetached(program, argv, folder);
        }
        if (!started) {
            if (error)
                *error = QCoreApplication::translate("Applications", "%1 couldn't be started.").arg(app.name);
            return false;
        }
    }
    return true;
}

QList<QPair<App, QStringList>> byDefaultApp(const QStringList &files) {
    const QMimeDatabase mimes;
    QHash<QString, App> byType;
    QList<QPair<App, QStringList>> groups;
    for (const QString &file : files) {
        const QString type = mimes.mimeTypeForFile(file).name();
        if (!byType.contains(type))
            byType.insert(type, defaultFor(type));
        const App app = byType.value(type);
        auto it = std::find_if(groups.begin(), groups.end(), [&](const auto &g) { return g.first.id == app.id; });
        if (it == groups.end())
            groups.append({app, {file}});
        else
            it->second << file;
    }
    return groups;
}

bool setDefault(const QString &appId, const QString &mimeName, QString *error) {
    const QString path = configFolder() + QStringLiteral("/mimeapps.list");
    QStringList lines;
    {
        QFile file(path);
        if (file.open(QIODevice::ReadOnly | QIODevice::Text))
            lines = QString::fromUtf8(file.readAll()).split('\n');
        // There, but unreadable: written again, all it says would be lost.
        if (file.error() != QFileDevice::NoError && file.exists()) {
            if (error)
                *error = file.errorString();
            return false;
        }
        while (!lines.isEmpty() && lines.last().isEmpty())
            lines.removeLast();
    }
    // Replaces the type's line in [Default Applications], or adds it,
    // leaving everything else as it was.
    int group = -1, end = int(lines.size());
    for (int i = 0; i < lines.size(); ++i) {
        const QString t = lines.at(i).trimmed();
        if (t == QLatin1String("[Default Applications]"))
            group = i;
        else if (group >= 0 && t.startsWith('[') && i > group) {
            end = i;
            break;
        }
    }
    const QString entry = mimeName + '=' + appId + ';';
    if (group < 0) {
        if (!lines.isEmpty())
            lines << QString();
        lines << QStringLiteral("[Default Applications]") << entry;
    } else {
        bool replaced = false;
        for (int i = group + 1; i < end; ++i)
            if (lines.at(i).section('=', 0, 0).trimmed() == mimeName) {
                lines[i] = entry;
                replaced = true;
                break;
            }
        if (!replaced) {
            int at = end;
            while (at > group + 1 && lines.at(at - 1).trimmed().isEmpty())
                --at;
            lines.insert(at, entry);
        }
    }
    QDir().mkpath(configFolder());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text) || file.write((lines.join('\n') + '\n').toUtf8()) < 0 ||
        !file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}

void setFolders(const QStringList &data, const QString &config) {
    s_dataFolders = data;
    s_configFolder = config;
    ++s_generation;
}

void setLauncher(std::function<bool(const QStringList &, const QString &)> launcher) {
    s_launcher = std::move(launcher);
}

} // namespace Applications
