#include "finder.h"

#include "archives.h"
#include "namematch.h"

#include <QCoreApplication>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QMutex>
#include <QProcess>
#include <QStandardPaths>
#include <QSettings>
#include <QTimer>
#include <QtConcurrent>

#include <sys/stat.h>

namespace {

QStringList s_locateCommand;

QString tr(const char *text) {
    return QCoreApplication::translate("Finder", text);
}

QStringList words(const QString &text) {
    return text.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
}

// `text` with plocate's glob characters taken literally.
QString globEscaped(const QString &text) {
    QString out;
    for (const QChar c : text) {
        if (c == '\\' || c == '*' || c == '?' || c == '[' || c == ']')
            out += '\\';
        out += c;
    }
    return out;
}

// A glob matching `word` in either case, with or without accents on its
// letters: "cafe" becomes "[cCçÇ…][aA…][fF][eEéÉ…]". Names spelled with separate combining accents
// aren't matched, which is rare on Linux.
QString accentGlob(const QString &word) {
    static const QHash<QChar, QString> forms = [] {
        QHash<QChar, QString> map;
        for (char32_t c = 0xC0; c < 0x250; ++c) {
            if (QChar::decompositionTag(c) != QChar::Canonical)
                continue;
            const QString parts = QChar::decomposition(c);
            if (parts.isEmpty() || parts.at(0).unicode() >= 0x80 || !parts.at(0).isLetter())
                continue;
            for (const QChar base : {parts.at(0).toLower(), parts.at(0).toUpper()})
                map[base] += QString::fromUcs4(&c, 1);
        }
        return map;
    }();
    QString out;
    for (const QChar c : word) {
        const auto it = forms.constFind(c);
        if (it != forms.constEnd())
            out += '[' + QString(c.toLower()) + QString(c.toUpper()) + *it + ']';
        else if (c.toLower() != c.toUpper())
            out += '[' + QString(c.toLower()) + QString(c.toUpper()) + ']';
        else
            out += globEscaped(QString(c));
    }
    return out;
}

QList<QRegularExpression> wildcards(const QString &text, QRegularExpression::PatternOptions options) {
    QList<QRegularExpression> list;
    for (const QString &part : text.split(';', Qt::SkipEmptyParts)) {
        const QString trimmed = part.trimmed();
        if (trimmed.isEmpty())
            continue;
        QRegularExpression re(QRegularExpression::wildcardToRegularExpression(
            trimmed, QRegularExpression::UnanchoredWildcardConversion));
        re.setPattern(QRegularExpression::anchoredPattern(re.pattern()));
        re.setPatternOptions(options);
        list << re;
    }
    return list;
}

// The query's name and text, made ready for matching many names and files.
struct Compiled {
    const FindQuery &query;
    QStringList nameWords;
    QList<QRegularExpression> namePatterns;
    QRegularExpression textPattern;
    QList<QRegularExpression> excluded;

    explicit Compiled(const FindQuery &q) : query(q) {
        const QString name = NameMatch::strip(q.name.trimmed(), q.ignoreAccents).text;
        const auto nameOptions =
            q.nameCase ? QRegularExpression::NoPatternOption : QRegularExpression::CaseInsensitiveOption;
        switch (q.nameMode) {
        case FindQuery::NameMode::AllWords:
        case FindQuery::NameMode::AnyWord:
            nameWords = words(name);
            break;
        case FindQuery::NameMode::Wildcards:
            namePatterns = wildcards(name, nameOptions);
            break;
        case FindQuery::NameMode::Regex:
            if (!name.isEmpty())
                namePatterns << QRegularExpression(name, nameOptions);
            break;
        }
        if (!q.text.isEmpty()) {
            QStringList parts;
            if (q.textRegex)
                parts << q.text;
            else if (q.textAnyWord)
                for (const QString &word : words(q.text))
                    parts << QRegularExpression::escape(word);
            else
                parts << QRegularExpression::escape(q.text);
            QString pattern = parts.size() == 1 ? parts.first() : "(?:" + parts.join('|') + ')';
            if (q.textWholeWords)
                pattern = "\\b(?:" + pattern + ")\\b";
            textPattern.setPattern(pattern);
            textPattern.setPatternOptions(
                (q.textCase ? QRegularExpression::NoPatternOption : QRegularExpression::CaseInsensitiveOption) |
                QRegularExpression::UseUnicodePropertiesOption);
        }
        excluded = wildcards(q.exclude, QRegularExpression::CaseInsensitiveOption);
    }

    bool isExcluded(const QString &name) const {
        if (!query.hidden && name.startsWith('.'))
            return true;
        for (const QRegularExpression &re : excluded)
            if (re.match(name).hasMatch())
                return true;
        return false;
    }

    bool nameMatches(const QString &original, bool isDir) const {
        if (query.kind == FindQuery::Kind::Files && isDir)
            return false;
        if (query.kind != FindQuery::Kind::Any && query.kind != FindQuery::Kind::Files && !isDir)
            return false;
        if (!query.text.isEmpty() && isDir)
            return false;
        return nameOnly(original);
    }

    // The name alone, whatever kind of item it is.
    bool nameOnly(const QString &original) const {
        const QString name = NameMatch::strip(original, query.ignoreAccents).text;
        const Qt::CaseSensitivity cs = query.nameCase ? Qt::CaseSensitive : Qt::CaseInsensitive;
        switch (query.nameMode) {
        case FindQuery::NameMode::AllWords:
            for (const QString &word : nameWords)
                if (!name.contains(word, cs))
                    return false;
            return true;
        case FindQuery::NameMode::AnyWord:
            if (nameWords.isEmpty())
                return true;
            for (const QString &word : nameWords)
                if (name.contains(word, cs))
                    return true;
            return false;
        case FindQuery::NameMode::Wildcards:
        case FindQuery::NameMode::Regex:
            if (namePatterns.isEmpty())
                return true;
            for (const QRegularExpression &re : namePatterns)
                if (re.match(name).hasMatch())
                    return true;
            return false;
        }
        return false;
    }

    // Whether the text is in `data`, read as UTF-8.
    bool textIn(const QByteArray &data) const { return textPattern.match(QString::fromUtf8(data)).hasMatch(); }

    // Reads the file a piece at a time, each piece overlapping the last so
    // that text across the join is still found.
    bool fileContains(const QString &path, const std::atomic<bool> &stop) const {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            return false;
        constexpr qint64 piece = 1 << 20;
        constexpr qint64 overlap = 4096;
        QByteArray carried;
        while (!stop) {
            const QByteArray data = file.read(piece);
            if (data.isEmpty())
                return false;
            if (textIn(carried + data))
                return true;
            carried = data.right(overlap);
        }
        return false;
    }
};

} // namespace

QString FindQuery::error() const {
    if (folders.isEmpty())
        return tr("Choose a folder to look in.");
    if (name.trimmed().isEmpty() && text.isEmpty() && kind == Kind::Any && nameMode != NameMode::Wildcards)
        return {};
    const Compiled compiled(*this);
    for (const QRegularExpression &re : compiled.namePatterns)
        if (!re.isValid())
            return tr("The name isn't a valid regular expression: %1").arg(re.errorString());
    if (!text.isEmpty() && !compiled.textPattern.isValid())
        return tr("The text isn't a valid regular expression: %1").arg(compiled.textPattern.errorString());
    return {};
}

bool FindQuery::operator==(const FindQuery &o) const {
    return name == o.name && nameMode == o.nameMode && nameCase == o.nameCase && ignoreAccents == o.ignoreAccents &&
           kind == o.kind && text == o.text && textRegex == o.textRegex && textCase == o.textCase &&
           textWholeWords == o.textWholeWords && textAnyWord == o.textAnyWord && folders == o.folders &&
           subfolders == o.subfolders && archives == o.archives && hidden == o.hidden && oneDrive == o.oneDrive &&
           useIndex == o.useIndex && exclude == o.exclude;
}

void FindQuery::save(QSettings &s) const {
    s.setValue("name", name);
    s.setValue("nameMode", int(nameMode));
    s.setValue("nameCase", nameCase);
    s.setValue("ignoreAccents", ignoreAccents);
    s.setValue("kind", int(kind));
    s.setValue("text", text);
    s.setValue("textRegex", textRegex);
    s.setValue("textCase", textCase);
    s.setValue("textWholeWords", textWholeWords);
    s.setValue("textAnyWord", textAnyWord);
    s.setValue("folders", folders);
    s.setValue("subfolders", subfolders);
    s.setValue("archives", archives);
    s.setValue("hidden", hidden);
    s.setValue("oneDrive", oneDrive);
    s.setValue("useIndex", useIndex);
    s.setValue("exclude", exclude);
}

FindQuery FindQuery::load(QSettings &s) {
    FindQuery q;
    q.name = s.value("name").toString();
    q.nameMode = NameMode(qBound(0, s.value("nameMode", 0).toInt(), 3));
    q.nameCase = s.value("nameCase", false).toBool();
    q.ignoreAccents = s.value("ignoreAccents", true).toBool();
    q.kind = Kind(qBound(0, s.value("kind", 0).toInt(), int(Kind::NoDataFolders)));
    q.text = s.value("text").toString();
    q.textRegex = s.value("textRegex", false).toBool();
    q.textCase = s.value("textCase", false).toBool();
    q.textWholeWords = s.value("textWholeWords", false).toBool();
    q.textAnyWord = s.value("textAnyWord", false).toBool();
    q.folders = s.value("folders").toStringList();
    q.subfolders = s.value("subfolders", true).toBool();
    q.archives = s.value("archives", false).toBool();
    q.hidden = s.value("hidden", false).toBool();
    q.oneDrive = s.value("oneDrive", true).toBool();
    q.useIndex = s.value("useIndex", false).toBool();
    q.exclude = s.value("exclude").toString();
    return q;
}

struct Finder::State {
    std::atomic<bool> stop{false};
    std::atomic<bool> done{false};
    std::atomic<int> folders{0};
    QMutex mutex;
    QList<FindResult> pending;
    QString searching;
};

Finder::Finder(QObject *parent) : QObject(parent), m_timer(new QTimer(this)) {
    m_timer->setInterval(100);
    connect(m_timer, &QTimer::timeout, this, &Finder::poll);
}

Finder::~Finder() {
    if (m_state)
        m_state->stop = true;
}

void Finder::start(const FindQuery &query) {
    stop();
    auto state = std::make_shared<State>();
    m_state = state;
    // The worker keeps its own share of the state, so the Finder can go
    // while it winds down.
    (void)QtConcurrent::run([state, query] {
        search(
            query,
            [&](const FindResult &result) {
                QMutexLocker lock(&state->mutex);
                state->pending << result;
            },
            state->stop, &state->folders,
            [&](const QString &folder) {
                QMutexLocker lock(&state->mutex);
                state->searching = folder;
            });
        state->done = true;
    });
    m_timer->start();
}

void Finder::stop() {
    if (!m_state)
        return;
    m_state->stop = true;
    m_state.reset();
    m_timer->stop();
    emit finished(true);
}

int Finder::foldersSearched() const {
    return m_state ? m_state->folders.load() : 0;
}

bool Finder::passesBy(const QString &folder) {
    // The kernel's own folders hold no files of anyone's, only thousands of
    // entries for each running program, so a search of the whole computer
    // passes them by (one started inside them still looks there).
    return folder == QLatin1String("/proc") || folder == QLatin1String("/sys");
}

QString Finder::searching() const {
    if (!m_state)
        return {};
    QMutexLocker lock(&m_state->mutex);
    return m_state->searching;
}

void Finder::poll() {
    if (!m_state)
        return;
    // Read before taking what's waiting, so nothing found just before the
    // end is left behind.
    const bool done = m_state->done;
    QList<FindResult> results;
    {
        QMutexLocker lock(&m_state->mutex);
        results.swap(m_state->pending);
    }
    if (!results.isEmpty())
        emit found(results);
    if (done) {
        m_state.reset();
        m_timer->stop();
        emit finished(false);
    }
}

void Finder::search(const FindQuery &query, const std::function<void(const FindResult &)> &found,
                    const std::atomic<bool> &stop, std::atomic<int> *folders,
                    const std::function<void(const QString &)> &entering) {
    if (!query.error().isEmpty())
        return;
    const Compiled compiled(query);
    const QMimeDatabase mimes;
    const bool noData = query.kind == FindQuery::Kind::NoDataFolders;
    const bool emptyOnly = noData || query.kind == FindQuery::Kind::EmptyFolders;

    // Inside an archive, from its index.
    std::function<void(const QString &, const QString &)> searchArchive = [&](const QString &archive,
                                                                              const QString &inner) {
        if (stop)
            return;
        const Archives::Listing listing = Archives::list(archive, inner);
        if (folders)
            ++*folders;
        const QString folder = inner.isEmpty() ? archive : archive + '/' + inner;
        if (entering)
            entering(folder);
        for (const FileEntry &entry : listing.entries) {
            if (stop)
                return;
            if (compiled.isExcluded(entry.name))
                continue;
            const QString innerPath = inner.isEmpty() ? entry.name : inner + '/' + entry.name;
            bool matches = compiled.nameMatches(entry.name, entry.isDir);
            if (matches && emptyOnly)
                matches = Finder::isEmptyFolder(archive + '/' + innerPath, noData);
            if (matches && !query.text.isEmpty()) {
                QString error;
                matches = compiled.textIn(Archives::read(archive, innerPath, 64 << 20, &error));
            }
            if (matches)
                found({folder, entry});
            if (entry.isDir && query.subfolders)
                searchArchive(archive, innerPath);
        }
    };

    std::function<void(const QString &, dev_t)> searchFolder = [&](const QString &folder, dev_t device) {
        if (stop)
            return;
        if (folders)
            ++*folders;
        if (entering)
            entering(folder);
        QDirIterator it(folder, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        QStringList below;
        while (it.hasNext()) {
            if (stop)
                return;
            const QFileInfo info = it.nextFileInfo();
            const QString name = info.fileName();
            if (compiled.isExcluded(name))
                continue;
            const bool isDir = info.isDir();
            bool matches = compiled.nameMatches(name, isDir);
            // Only regular files are read: a pipe or a device could wait
            // for ever.
            if (matches && emptyOnly)
                matches = !info.isSymLink() && Finder::isEmptyFolder(info.filePath(), noData);
            if (matches && !query.text.isEmpty())
                matches = info.isFile() && compiled.fileContains(info.filePath(), stop);
            if (matches)
                found({folder, FileModel::readEntry(info, mimes)});
            if (!query.subfolders)
                continue;
            if (isDir && !info.isSymLink())
                below << info.filePath();
            else if (query.archives && info.isFile() && !info.isSymLink() &&
                     Archives::isArchiveType(mimes.mimeTypeForFile(info, QMimeDatabase::MatchExtension).name()))
                searchArchive(info.filePath(), {});
        }
        for (const QString &sub : std::as_const(below)) {
            struct stat st;
            if (::lstat(QFile::encodeName(sub).constData(), &st) != 0)
                continue;
            if (query.oneDrive && st.st_dev != device)
                continue;
            if (passesBy(sub))
                continue;
            searchFolder(sub, device);
        }
    };

    // FIND-05: the paths plocate knows under the folder, checked here as
    // the folders would be.
    auto searchIndex = [&](const QString &root, dev_t device) {
        QStringList command = s_locateCommand;
        if (command.isEmpty())
            command << QStringLiteral("plocate");
        const QString program = command.takeFirst();
        QStringList args = command;
        args << "-0";
        // The folder, and when every word must be there, the words, which
        // make it far quicker. The index matches accents exactly, so while
        // they're ignored each letter that can carry one becomes a choice
        // of its forms; what comes back is checked properly below.
        QStringList patterns{globEscaped(root == QLatin1String("/") ? root : root + '/')};
        if (query.nameMode == FindQuery::NameMode::AllWords && !compiled.nameWords.isEmpty()) {
            // The accent choices hold both cases already: plocate's own
            // ignoring of case would try every combination of them, which
            // takes minutes.
            if (!query.nameCase && !query.ignoreAccents)
                args << "-i";
            for (const QString &word : compiled.nameWords)
                patterns << (query.ignoreAccents ? '*' + accentGlob(word) + '*' : globEscaped(word));
        }
        QProcess locate;
        locate.start(program, args + patterns);
        if (!locate.waitForStarted())
            return;
        if (entering)
            entering(root);
        const QString prefix = root == QLatin1String("/") ? root : root + '/';
        QByteArray buffer;
        auto handle = [&](const QString &path) {
            if (!path.startsWith(prefix) || path.size() == prefix.size())
                return;
            const QString below = path.mid(prefix.size());
            const QStringList parts = below.split('/');
            if (!query.subfolders && parts.size() > 1)
                return;
            // The name first, as most paths fail it, and only then the disk.
            if (!compiled.nameOnly(parts.last()))
                return;
            for (const QString &part : parts)
                if (compiled.isExcluded(part))
                    return;
            const QFileInfo info(path);
            if (!info.exists() && !info.isSymLink())
                return;
            const bool isDir = info.isDir();
            if (!compiled.nameMatches(info.fileName(), isDir))
                return;
            if (query.oneDrive) {
                struct stat st;
                if (::lstat(QFile::encodeName(path).constData(), &st) != 0 || st.st_dev != device)
                    return;
            }
            if (emptyOnly && (info.isSymLink() || !Finder::isEmptyFolder(path, noData)))
                return;
            if (!query.text.isEmpty() && !(info.isFile() && compiled.fileContains(path, stop)))
                return;
            found({info.path(), FileModel::readEntry(info, mimes)});
        };
        while (!stop) {
            const bool more = locate.waitForReadyRead(100) || locate.state() == QProcess::Running;
            buffer += locate.readAllStandardOutput();
            qsizetype end;
            while ((end = buffer.indexOf('\0')) >= 0) {
                handle(QString::fromUtf8(buffer.constData(), end));
                buffer.remove(0, end + 1);
                if (stop)
                    break;
            }
            if (!more && locate.bytesAvailable() == 0)
                break;
        }
        if (locate.state() != QProcess::NotRunning) {
            locate.kill();
            locate.waitForFinished(1000);
        }
    };

    for (const QString &start : query.folders) {
        QString archive, inner;
        if (Archives::split(start, &archive, &inner)) {
            if (QFileInfo(start).isFile() && inner.isEmpty())
                searchArchive(start, {});
            else
                searchArchive(archive, inner);
            continue;
        }
        struct stat st;
        if (::stat(QFile::encodeName(start).constData(), &st) != 0)
            continue;
        if (query.useIndex)
            searchIndex(QDir::cleanPath(start), st.st_dev);
        else
            searchFolder(QDir::cleanPath(start), st.st_dev);
    }
}

bool Finder::hasIndex() {
    return !s_locateCommand.isEmpty() || !QStandardPaths::findExecutable(QStringLiteral("plocate")).isEmpty();
}

void Finder::setLocateCommand(const QStringList &command) {
    s_locateCommand = command;
}

bool Finder::isEmptyFolder(const QString &path, bool noData) {
    QString archive, inner;
    if (Archives::split(path, &archive, &inner)) {
        const Archives::Listing listing = Archives::list(archive, inner);
        if (!listing.error.isEmpty())
            return false;
        for (const FileEntry &e : listing.entries) {
            if (!noData)
                return false;
            if (e.isDir ? !isEmptyFolder(path + '/' + e.name, true) : e.size > 0)
                return false;
        }
        return true;
    }
    QDirIterator it(path, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    if (!QFileInfo(path).isReadable())
        return false;
    while (it.hasNext()) {
        if (!noData)
            return false;
        const QFileInfo info = it.nextFileInfo();
        // A link holds a path, and anything that isn't a plain file or
        // folder (a pipe, a socket) is something.
        if (info.isSymLink())
            return false;
        if (info.isDir() ? !isEmptyFolder(info.filePath(), true) : (!info.isFile() || info.size() > 0))
            return false;
    }
    return true;
}

QList<FindResult> Finder::findAll(const FindQuery &query) {
    QList<FindResult> results;
    const std::atomic<bool> stop{false};
    search(query, [&](const FindResult &r) { results << r; }, stop);
    return results;
}
