// FileOperation: making archives, taking files out of them, and changing
// what is in them.

#include "fileops.h"

#include "archives.h"
#include "copynames.h"
#include "filemodel.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMimeDatabase>
#include <QMutex>
#include <QSaveFile>
#include <QProcess>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSet>
#include <QTemporaryDir>
#include <QThread>
#include <QWaitCondition>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>

#include "fileops_p.h"
#include "zipdirectory.h"

using namespace FileOpsDetail;

struct FileOperation::Found {
    Stat stat;
};

namespace {

QMutex s_turnsLock;
QWaitCondition s_turnOver;
QSet<QString> s_beingChanged;

} // namespace

FileOperation::ArchiveTurn::ArchiveTurn(FileOperation &operation, QStringList archives) {
    // By their real names, as one may be reached in two ways.
    for (QString &archive : archives)
        if (const QString real = QFileInfo(archive).canonicalFilePath(); !real.isEmpty())
            archive = real;
    archives.removeDuplicates();
    QMutexLocker lock(&s_turnsLock);
    // All of them or none, so two operations never each wait for the other.
    while (std::any_of(archives.cbegin(), archives.cend(), [](const QString &a) { return s_beingChanged.contains(a); })) {
        if (operation.m_cancelled)
            return;
        s_turnOver.wait(&s_turnsLock, 50);
    }
    for (const QString &archive : std::as_const(archives))
        s_beingChanged.insert(archive);
    m_archives = archives;
    m_taken = true;
}

FileOperation::ArchiveTurn::~ArchiveTurn() {
    if (!m_taken)
        return;
    QMutexLocker lock(&s_turnsLock);
    for (const QString &archive : std::as_const(m_archives))
        s_beingChanged.remove(archive);
    s_turnOver.wakeAll();
}

QStringList FileOperation::archivesOf(const QStringList &paths) {
    QStringList archives;
    for (const QString &path : paths)
        if (QString archive, inner; Archives::split(path, &archive, &inner) && !inner.isEmpty() && !archives.contains(archive))
            archives << archive;
    return archives;
}

QString FileOperation::archiveNameFor(const QStringList &items) {
    if (items.size() == 1) {
        const QFileInfo info(items.first());
        const Stat s = statOf(items.first());
        // "notes.txt" makes "notes.zip", but ".config" stays ".config".
        if (!s.isDir() && !info.completeBaseName().isEmpty())
            return info.completeBaseName();
        return info.fileName();
    }
    const QString folder = items.isEmpty() ? QString() : QFileInfo(items.first()).path();
    const QString name = QFileInfo(folder).fileName();
    return name.isEmpty() ? tr("Archive") : name;
}

QString FileOperation::freeArchiveName(const QString &folder, const QString &name, const QString &extension) {
    QString candidate = name;
    for (int n = 2; statOf(folder + '/' + candidate + extension).ok; ++n)
        candidate = QStringLiteral("%1 (%2)").arg(name).arg(n);
    return candidate;
}

void FileOperation::createArchives(const QString &destination) {
    const Tally total = countAll();
    m_total = total.bytes;
    m_files = total.files;
    emit progress(0, m_total, 0, 0, {});
    if (!QFileInfo(destination).isDir()) {
        fail(tr("The folder %1 is no longer there.").arg(destination));
        return;
    }
    for (const QString &source : m_sources) {
        // An archive file itself goes in like any other file.
        if (QString inner; Archives::split(source, nullptr, &inner) && !inner.isEmpty()) {
            fail(tr("Archives can't be made from items inside archives yet: %1").arg(source));
            return;
        }
        // It would take in the archive as it was being written.
        if (const Stat s = statOf(source); s.isDir() && (isInside(destination, source) || isWithin(destination, s))) {
            fail(tr("An archive can't be made inside a folder that goes into it: %1").arg(source));
            return;
        }
    }

    QList<QStringList> groups;
    if (m_archiveOptions.eachItem)
        for (const QString &source : m_sources)
            groups << QStringList{source};
    else
        groups << m_sources;
    // Parts are named "name.7z.001" on, and the first stands for the set.
    const QString extension = Archives::extensionOf(m_archiveOptions.format) +
                               (m_archiveOptions.splitBytes > 0 ? QStringLiteral(".001") : QString());
    for (const QStringList &items : std::as_const(groups)) {
        if (m_cancelled)
            break;
        qint64 bytes = 0;
        for (const QString &item : items)
            bytes += sizeOf(item);
        QString name = m_archiveOptions.eachItem || m_archiveOptions.name.isEmpty() ? archiveNameFor(items)
                                                                                     : m_archiveOptions.name;
        QString target = destination + '/' + name + extension;
        if (statOf(target).ok) {
            if (m_sources.contains(target)) {
                // Never written over something going into it.
                target = destination + '/' + freeArchiveName(destination, name, extension) + extension;
            } else {
                Incoming in;
                in.path = items.first();
                in.isFile = true;
                in.size = bytes;
                in.modified = QDateTime::currentDateTime();
                // There's nothing to carry on from in an archive made
                // before, so a free name is the nearest thing.
                const WhenExists policy = m_policy;
                if (m_policy == WhenExists::Resume)
                    m_policy = WhenExists::RenameNew;
                bool append = false;
                const QString taken = target;
                const bool go = resolve(in, &target, &append);
                if (m_policy == WhenExists::RenameNew && policy == WhenExists::Resume)
                    m_policy = policy;
                if (go && append)
                    fail(tr("An archive can't be resumed: %1").arg(target));
                if (!go || append) {
                    advance(bytes, {});
                    continue;
                }
                // A free name keeps ".tar.gz" together: "name (2).tar.gz".
                if (target != taken && QFileInfo(target).path() == destination &&
                    target == destination + '/' + freeName(destination, name + extension))
                    target = destination + '/' + freeArchiveName(destination, name, extension) + extension;
            }
        }
        if (usesSevenZip(m_archiveOptions))
            writeWithSevenZip(items, target);
        else
            writeArchive(items, target);
    }
}

bool FileOperation::usesSevenZip(const ArchiveOptions &o) {
    if (o.splitBytes > 0)
        return true;
    return o.format == Archives::Format::SevenZip && (!o.password.isEmpty() || !Archives::sevenZip().isEmpty());
}

namespace {

// The newest modification time under `path`, of files and links; -1 if
// there are none.
void newestIn(const QString &path, struct timespec *newest) {
    const Stat s = statOf(path);
    if (!s.ok)
        return;
    if (s.isDir()) {
        for (const QString &name : entriesOf(path))
            newestIn(path + '/' + name, newest);
        return;
    }
    const struct timespec &t = s.st.st_mtim;
    if (t.tv_sec > newest->tv_sec || (t.tv_sec == newest->tv_sec && t.tv_nsec > newest->tv_nsec))
        *newest = t;
}

// The last line 7-Zip wrote that says something, for an error message.
QString lastLine(const QByteArray &output) {
    const QStringList lines = QString::fromUtf8(output).split('\n', Qt::SkipEmptyParts);
    for (auto it = lines.crbegin(); it != lines.crend(); ++it)
        if (!it->trimmed().isEmpty())
            return it->trimmed();
    return {};
}

} // namespace

void FileOperation::writeWithSevenZip(const QStringList &items, const QString &target) {
    qint64 bytes = 0;
    for (const QString &item : items)
        bytes += sizeOf(item);
    const qint64 doneBefore = m_done;
    auto finish = [&] { advance(qMax<qint64>(0, doneBefore + bytes - m_done), {}); };
    const ArchiveOptions &o = m_archiveOptions;

    const QString program = Archives::sevenZip();
    if (program.isEmpty()) {
        fail(tr("Splitting an archive into parts, and a 7z with a password, need 7-Zip (the 7zip package)."));
        finish();
        return;
    }
    const QString folder = QFileInfo(target).path();
    // "photos.7z.001" is asked for as "photos.7z", and 7-Zip numbers it.
    const bool split = o.splitBytes > 0;
    const QString name = split ? QFileInfo(target).fileName().chopped(4) : QFileInfo(target).fileName();
    // Made in a hidden folder beside the target and moved into place once
    // whole, so a failure leaves nothing, as with the other archives.
    QTemporaryDir work(folder + QStringLiteral("/.cargohatch-XXXXXX"));
    if (!work.isValid()) {
        fail(tr("Couldn't write %1: %2").arg(target, orGone(work.errorString(), target)));
        finish();
        return;
    }
    QFile list(work.path() + QStringLiteral("/.list"));
    if (!list.open(QIODevice::WriteOnly)) {
        fail(tr("Couldn't write %1: %2").arg(target, writeError(list, target)));
        finish();
        return;
    }
    // Absolute paths go in under their own names; "folder/." puts in what's
    // in a folder without the folder.
    for (const QString &item : items) {
        const bool contents = o.withoutSingleFolder && !o.fullPaths && items.size() == 1 && statOf(item).isDir();
        list.write((QDir::cleanPath(item) + (contents ? QStringLiteral("/.") : QString())).toUtf8() + '\n');
    }
    list.close();
    const QString made = work.path() + QStringLiteral("/parts");
    QDir().mkpath(made);

    QStringList arguments{QStringLiteral("a"),
                          o.format == Archives::Format::Zip ? QStringLiteral("-tzip") : QStringLiteral("-t7z"),
                          QStringLiteral("-mx=%1").arg(qBound(0, o.level, 9)),
                          // Progress on the output, errors apart, names in UTF-8.
                          QStringLiteral("-bsp1"), QStringLiteral("-bso0"), QStringLiteral("-bse2"),
                          QStringLiteral("-sccUTF-8"), QStringLiteral("-scsUTF-8"),
                          // A * or ? in a name is just that.
                          QStringLiteral("-spd"),
                          // Links stay links.
                          QStringLiteral("-snl")};
    if (o.fullPaths)
        arguments << QStringLiteral("-spf2");
    if (!o.password.isEmpty()) {
        // Asked for on its input, so it never shows among running programs.
        arguments << QStringLiteral("-p");
        if (o.format == Archives::Format::Zip)
            arguments << QStringLiteral("-mem=AES256");
        else if (o.hideNames)
            arguments << QStringLiteral("-mhe=on");
    }
    if (split)
        arguments << QStringLiteral("-v%1b").arg(o.splitBytes);
    // No "--": 7-Zip would take the list as a file's name after it. Both
    // paths start with / or @, so neither can be mistaken for a switch.
    arguments << made + '/' + name << '@' + list.fileName();

    QProcess process;
    process.setProgram(program);
    process.setArguments(arguments);
    process.start();
    if (!process.waitForStarted()) {
        fail(tr("Couldn't start 7-Zip: %1").arg(process.errorString()));
        finish();
        return;
    }
    if (!o.password.isEmpty()) {
        // It asks twice, to be sure.
        const QByteArray line = o.password.toUtf8() + '\n';
        process.write(line + line);
    }
    process.closeWriteChannel();
    startFile(target, bytes);
    bool paused = false;
    QByteArray errors;
    static const QRegularExpression percent(QStringLiteral("(\\d+)%"));
    while (!process.waitForFinished(100)) {
        if (m_cancelled) {
            if (paused)
                ::kill(pid_t(process.processId()), SIGCONT);
            process.kill();
            process.waitForFinished();
            finish();
            return;
        }
        // Pausing stops 7-Zip where it is.
        if (bool(m_paused) != paused) {
            paused = m_paused;
            ::kill(pid_t(process.processId()), paused ? SIGSTOP : SIGCONT);
        }
        errors += process.readAllStandardError();
        const QString output = QString::fromUtf8(process.readAllStandardOutput());
        QRegularExpressionMatch last;
        for (auto it = percent.globalMatch(output); it.hasNext();)
            last = it.next();
        if (last.hasMatch()) {
            const qint64 now = doneBefore + bytes * qMin(100, last.captured(1).toInt()) / 100;
            m_fileDone = now - doneBefore;
            if (now > m_done)
                advance(now - m_done, QFileInfo(target).fileName());
        }
    }
    errors += process.readAllStandardError();
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() > 1) {
        const QString why = lastLine(errors);
        fail(why.isEmpty() ? tr("Couldn't create %1.").arg(target) : tr("Couldn't create %1: %2").arg(target, why));
        finish();
        return;
    }
    // 1 is a warning, such as a file that couldn't be read; the rest went in.
    if (process.exitCode() == 1)
        fail(tr("Some items couldn't be added to %1: %2").arg(target, lastLine(errors)));

    QStringList parts = QDir(made).entryList(QDir::Files | QDir::Hidden, QDir::Name);
    struct timespec newest {-1, 0};
    if (o.dateAsNewest)
        for (const QString &item : items)
            newestIn(item, &newest);
    for (const QString &part : std::as_const(parts)) {
        const QString to = folder + '/' + part;
        if (::rename(QFile::encodeName(made + '/' + part).constData(), QFile::encodeName(to).constData()) != 0) {
            fail(tr("Couldn't write %1: %2").arg(to, orGone(systemError(), to)));
            continue;
        }
        if (newest.tv_sec >= 0) {
            const struct timespec times[2] = {{0, UTIME_NOW}, newest};
            ::utimensat(AT_FDCWD, QFile::encodeName(to).constData(), times, 0);
        }
        m_created << to;
    }
    // A set it replaced may have had more parts: they'd only confuse.
    if (split)
        for (int n = int(parts.size()) + 1;; ++n) {
            const QString extra = folder + '/' + name + QStringLiteral(".%1").arg(n, 3, 10, QLatin1Char('0'));
            if (!statOf(extra).isFile() || !QFile::remove(extra))
                break;
        }
    finish();
}

void FileOperation::writeArchive(const QStringList &items, const QString &target) {
    qint64 bytes = 0;
    for (const QString &item : items)
        bytes += sizeOf(item);
    const qint64 doneBefore = m_done;
    // Whatever wasn't counted on the way, as files can change meanwhile.
    auto finish = [&] { advance(qMax<qint64>(0, doneBefore + bytes - m_done), {}); };

    m_archiveTarget = target;
    m_newestSeconds = -1;
    // Written beside the target and renamed over it at the end, so a
    // failure never leaves half an archive, or destroys the one replaced.
    // A link there is replaced itself: the file it goes to isn't this one's
    // to write over.
    NewFile save(target, true);
    if (!save.open()) {
        fail(tr("Couldn't write %1: %2").arg(target, writeError(save.device(), target)));
        finish();
        return;
    }
    Archives::Writer writer;
    if (!writer.open(save.device().handle(), m_archiveOptions.format, m_archiveOptions.level, m_archiveOptions.password)) {
        fail(tr("Couldn't create %1: %2").arg(target, orGone(writer.error(), target)));
        save.cancelWriting();
        finish();
        return;
    }
    bool ok = true;
    QSet<QString> names;
    for (const QString &item : items) {
        QString inner;
        if (m_archiveOptions.fullPaths)
            inner = QDir::cleanPath(item).mid(1);
        else if (m_archiveOptions.withoutSingleFolder && items.size() == 1 && statOf(item).isDir())
            inner.clear();
        else
            inner = QFileInfo(item).fileName();
        // From a collection, two can have one name; inside, each has its own.
        if (!inner.isEmpty() && !m_archiveOptions.fullPaths) {
            const int dot = statOf(item).isDir() ? 0 : int(inner.lastIndexOf('.'));
            const QString stem = dot > 0 ? inner.left(dot) : inner, extension = dot > 0 ? inner.mid(dot) : QString();
            for (int n = 2; names.contains(inner); ++n)
                inner = QStringLiteral("%1 (%2)%3").arg(stem).arg(n).arg(extension);
            names.insert(inner);
        }
        if (!(ok = addToArchive(writer, item, inner)))
            break;
    }
    if (ok && !m_cancelled)
        // Compressing on several threads can leave a good deal still to do
        // once everything has gone in.
        emit progress(m_done, m_total, m_fileDone, m_fileSize,
                      tr("%1: finishing").arg(QFileInfo(target).fileName()));
    if (ok && !m_cancelled && !writer.close()) {
        fail(tr("Couldn't write %1: %2").arg(target, orGone(writer.error(), target)));
        ok = false;
    }
    if (!ok || m_cancelled) {
        save.cancelWriting();
        finish();
        return;
    }
    if (!save.commit()) {
        fail(tr("Couldn't write %1: %2").arg(target, writeError(save.device(), target)));
        finish();
        return;
    }
    if (m_archiveOptions.dateAsNewest && m_newestSeconds >= 0) {
        const struct timespec times[2] = {{0, UTIME_NOW}, {m_newestSeconds, m_newestNanoseconds}};
        ::utimensat(AT_FDCWD, QFile::encodeName(target).constData(), times, 0);
    }
    m_created << target;
    finish();
}

bool FileOperation::addToArchive(Archives::Writer &writer, const QString &path, const QString &inner, bool recurse) {
    if (!waitWhilePaused())
        return false;
    const Stat s = statOf(path);
    if (!s.ok) {
        fail(tr("%1 is no longer there.").arg(path));
        return true;
    }
    auto writeFailed = [&] {
        fail(tr("Couldn't write %1: %2").arg(m_archiveTarget, orGone(writer.error(), m_archiveTarget)));
        return false;
    };
    auto noteDate = [&] {
        const struct timespec &t = s.st.st_mtim;
        if (t.tv_sec > m_newestSeconds || (t.tv_sec == m_newestSeconds && t.tv_nsec > m_newestNanoseconds)) {
            m_newestSeconds = t.tv_sec;
            m_newestNanoseconds = t.tv_nsec;
        }
    };

    if (s.isDir()) {
        if (!inner.isEmpty() && !writer.add(inner, s.st))
            return writeFailed();
        if (!recurse)
            return true;
        QStringList problems;
        const QStringList names = entriesOf(path, &problems);
        for (const QString &problem : std::as_const(problems))
            fail(problem);
        for (const QString &name : names)
            if (!addToArchive(writer, path + '/' + name, inner.isEmpty() ? name : inner + '/' + name))
                return false;
        return true;
    }

    startFile(path, s.isFile() ? s.st.st_size : 0);
    if (s.isLink()) {
        QByteArray link(4096, '\0');
        const ssize_t length = ::readlink(QFile::encodeName(path).constData(), link.data(), link.size());
        if (length < 0) {
            fail(tr("Couldn't read the link %1: %2").arg(path, systemError()));
            m_notArchived << path;
            return true;
        }
        link.truncate(length);
        noteDate();
        if (!writer.add(inner, s.st, QFile::decodeName(link)))
            return writeFailed();
        if (m_kind == Kind::Move)
            m_archived.insert(path, std::make_shared<const Found>(Found{s}));
        return true;
    }
    if (!s.isFile()) {
        m_skipped << tr("%1 was left out, as it isn't a file, folder or link.").arg(path);
        m_notArchived << path;
        return true;
    }

    const QString name = QFileInfo(path).fileName();
    const qint64 size = s.st.st_size;
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly)) {
        fail(tr("Couldn't read %1: %2").arg(path, in.errorString()));
        m_notArchived << path;
        advance(size, name);
        return true;
    }
    if (!writer.add(inner, s.st))
        return writeFailed();
    QByteArray buffer;
    qint64 left = size;
    while (left > 0) {
        if (!waitWhilePaused())
            return false;
        // A file can't be left out once it has been started in the archive.
        m_skipCurrent = false;
        buffer = in.read(qMin(kChunk, left));
        if (buffer.isEmpty()) {
            if (in.error() != QFile::NoError)
                fail(tr("Couldn't read %1: %2").arg(path, in.errorString()));
            else
                fail(tr("%1 got shorter while it was being added, so %2 wasn't made.").arg(path, m_archiveTarget));
            return false;
        }
        if (!writer.write(buffer.constData(), buffer.size()))
            return writeFailed();
        left -= buffer.size();
        m_fileDone += buffer.size();
        advance(buffer.size(), name);
    }
    noteDate();
    if (m_kind == Kind::Move)
        m_archived.insert(path, std::make_shared<const Found>(Found{s}));
    return true;
}

// Extracting (ARC-04). Each archive is planned from its index first: the
// folders are made and every name already taken is settled, so the
// questions all come before the wait. Then the archive is read through
// once, writing the files planned. Symbolic links are made last, so that
// nothing from the archive is ever written through one of its own links.

namespace {

QString nameIn(const QString &inner) {
    return inner.mid(inner.lastIndexOf('/') + 1);
}

// The bytes and files under one item of an archive.
void measure(const QString &archive, const QString &inner, const FileEntry &entry, qint64 *bytes, int *files) {
    if (!entry.isDir) {
        *bytes += entry.isLink ? 0 : entry.size;
        ++*files;
        return;
    }
    for (const FileEntry &child : Archives::list(archive, inner).entries)
        measure(archive, inner + '/' + child.name, child, bytes, files);
}

} // namespace

struct FileOperation::Planned {
    struct File {
        QString target;
        bool append = false;
        bool topLevel = false;
        qint64 size = 0;
    };
    // By path inside the archive.
    QHash<QString, File> files;
    // Folders made, outermost first, with what the archive says of them.
    QList<QPair<QString, QDateTime>> folders;
};

QString FileOperation::folderNameFor(const QString &archive) {
    QString name = QFileInfo(archive).fileName();
    // The first of a set of parts stands for the set: "photos.7z.001".
    if (Archives::isFirstPart(archive))
        name.chop(4);
    // "photos.tar.gz" has one extension, "tar.gz".
    const QString suffix = QMimeDatabase().suffixForFileName(name);
    if (!suffix.isEmpty() && name.size() > suffix.size() + 1)
        name.chop(suffix.size() + 1);
    else if (const int dot = int(name.lastIndexOf('.')); dot > 0)
        name.truncate(dot);
    return name;
}

QStringList FileOperation::extractForHandOff(const QStringList &paths, qint64 limit, QString *error) {
    qint64 bytes = 0;
    int files = 0;
    for (const QString &path : paths) {
        QString archive;
        QString inner;
        bool found = false;
        if (Archives::split(path, &archive, &inner))
            measure(archive, inner, Archives::entry(archive, inner, &found), &bytes, &files);
    }
    if (bytes > limit) {
        *error = tr("That's more than %1 to take out of the archive at once. Copy it to a folder instead.")
                     .arg(FileModel::sizeText(limit));
        return {};
    }
    const QString folder = Archives::privateFolder(error);
    if (folder.isEmpty())
        return {};
    FileOperation operation(Kind::Extract, paths, folder);
    operation.setWhenExists(WhenExists::Skip);
    operation.run();
    if (!operation.errors().isEmpty())
        *error = operation.errors().first();
    return operation.created();
}

void FileOperation::extract(const QString &destination) {
    // By archive, in the order given; an empty path inside means all of it.
    QStringList archives;
    QHash<QString, QStringList> wanted;
    for (const QString &source : std::as_const(m_sources)) {
        QString archive;
        QString inner;
        if (!Archives::split(QDir::cleanPath(source), &archive, &inner)) {
            fail(tr("%1 isn't an archive.").arg(QFileInfo(source).fileName()));
            continue;
        }
        if (!wanted.contains(archive))
            archives << archive;
        QStringList &items = wanted[archive];
        if (inner.isEmpty())
            items = QStringList{QString()};
        else if (!items.contains(QString()) && !items.contains(inner))
            items << inner;
    }

    // Passwords first (ARC-11), as the contents of an archive whose names
    // are protected can't even be counted without one. Held until the end,
    // so a password given here is kept for the whole extraction.
    for (const QString &archive : std::as_const(archives)) {
        Archives::hold(archive);
        if (!m_cancelled && !m_unattended && m_passwordResolver && Archives::needsPassword(archive))
            m_passwordResolver(archive);
    }
    struct Release {
        const QStringList &archives;
        ~Release() {
            for (const QString &archive : archives)
                Archives::release(archive);
        }
    } release{archives};

    m_files = 0;
    for (const QString &archive : std::as_const(archives)) {
        const QStringList &items = wanted[archive];
        if (items.contains(QString())) {
            for (const FileEntry &e : Archives::list(archive, {}).entries)
                measure(archive, e.name, e, &m_total, &m_files);
            continue;
        }
        for (const QString &inner : items) {
            bool found = false;
            const FileEntry e = Archives::entry(archive, inner, &found);
            if (found)
                measure(archive, inner, e, &m_total, &m_files);
        }
    }
    emit progress(0, m_total, 0, 0, {});

    const Stat d = statOf(destination);
    if (!d.ok && !QDir().mkpath(destination)) {
        fail(tr("Couldn't create the folder %1.").arg(destination));
        return;
    }
    if (d.ok && !QFileInfo(destination).isDir()) {
        fail(tr("%1 is not a folder.").arg(destination));
        return;
    }
    for (const QString &archive : std::as_const(archives)) {
        if (m_cancelled)
            break;
        extractArchive(archive, wanted[archive], destination);
    }
}

void FileOperation::extractArchive(const QString &archive, const QStringList &wanted, const QString &destination) {
    const Archives::Listing top = Archives::list(archive, {});
    if (!top.error.isEmpty() && top.entries.isEmpty()) {
        fail(top.error);
        return;
    }
    QList<QPair<QString, FileEntry>> items;
    if (wanted.contains(QString())) {
        for (const FileEntry &e : top.entries)
            items.append({e.name, e});
    } else {
        for (const QString &inner : wanted) {
            bool found = false;
            const FileEntry e = Archives::entry(archive, inner, &found);
            if (found)
                items.append({inner, e});
            else
                fail(tr("%1 isn't in %2.").arg(inner, QFileInfo(archive).fileName()));
        }
    }
    if (items.isEmpty())
        return;

    Planned planned;
    QString folder = destination;
    bool topLevel = true;
    // A single folder is its own folder already.
    if (m_ownFolders && !(items.size() == 1 && items.first().second.isDir)) {
        Incoming in;
        in.path = archive;
        in.isDir = true;
        in.modified = QFileInfo(archive).lastModified();
        QString target = destination + '/' + folderNameFor(archive);
        bool append = false;
        if (statOf(target).ok && !resolve(in, &target, &append)) {
            for (const auto &[inner, e] : std::as_const(items)) {
                qint64 bytes = 0;
                int files = 0;
                measure(archive, inner, e, &bytes, &files);
                advance(bytes, e.name);
            }
            return;
        }
        if (!statOf(target).isDir() && ::mkdir(QFile::encodeName(target).constData(), 0777) != 0) {
            fail(tr("Couldn't create the folder %1: %2").arg(target, systemError()));
            return;
        }
        m_created << target;
        folder = target;
        topLevel = false;
    }
    for (const auto &[inner, e] : std::as_const(items)) {
        if (m_cancelled)
            return;
        plan(archive, inner, e, folder, topLevel, planned);
    }

    QHash<QString, QString> written;
    QList<QPair<QString, QString>> links;
    QHash<QString, QString> linked; // where each link in the archive goes
    if (!planned.files.isEmpty() && !m_cancelled) {
        Archives::Reader reader(archive, planned.files.keys(), &m_cancelled);
        const mode_t umask = currentUmask();
        // A tar added to can have a name more than once, and the last is the
        // one that counts. Each is written in turn, as tar does, since an
        // item between them may share the contents of an earlier one.
        QHash<QString, int> seen;
        qsizetype left = planned.files.size();
        while (left > 0 && reader.next()) {
            if (!waitWhilePaused())
                break;
            const QString inner = reader.inner();
            const auto it = planned.files.find(inner);
            if (it == planned.files.end() || reader.isDir())
                continue;
            const int times = Archives::timesIn(archive, inner);
            const int now = ++seen[inner];
            if (now > times)
                continue;
            // Only the last is counted, and only one is carried on from.
            const qint64 doneBefore = m_done;
            const auto uncount = qScopeGuard([&, this] {
                if (now < times)
                    m_done = doneBefore;
            });
            Planned::File file = *it;
            if (times > 1) {
                file.append = false;
                links.removeIf([&](const auto &link) { return link.first == file.target; });
                linked.remove(inner);
                file.topLevel = file.topLevel && now == times;
            }
            if (now == times)
                --left;
            const QString display = archive + '/' + inner;
            const QString name = nameIn(inner);
            if (reader.isLink()) {
                startFile(display, 0);
                links.append({file.target, reader.linkTarget()});
                linked.insert(inner, reader.linkTarget());
                if (file.topLevel)
                    m_created << file.target;
                advance(0, name);
                continue;
            }
            if (const QString shared = reader.hardLinkTarget(); !shared.isEmpty()) {
                // The same contents as an item already written.
                startFile(display, 0);
                if (linked.contains(shared)) {
                    // What it shares is a link, made at the end.
                    links.append({file.target, linked.value(shared)});
                    linked.insert(inner, linked.value(shared));
                    if (file.topLevel)
                        m_created << file.target;
                    continue;
                }
                const QString from = written.value(shared);
                if (from.isEmpty()) {
                    fail(tr("Couldn't extract %1, as the item it shares its contents with wasn't.").arg(display));
                    continue;
                }
                if (!putInPlace(file.target, [&](const QByteArray &to) {
                        return ::link(QFile::encodeName(from).constData(), to.constData()) == 0 ||
                               QFile::copy(from, QFile::decodeName(to));
                    })) {
                    fail(tr("Couldn't extract %1.").arg(display));
                    continue;
                }
                written.insert(inner, file.target);
                if (file.topLevel)
                    m_created << file.target;
                advance(file.size, name);
                continue;
            }
            if (reader.isEncrypted()) {
                startFile(display, file.size);
                fail(tr("Couldn't extract %1, as it's protected by a password.").arg(display));
                advance(file.size, name);
                continue;
            }
            if (!writeEntry(reader, display, file.target, file.append, file.size))
                continue;
            const uint permissions = reader.permissions() & 0777;
            if (permissions != 0)
                ::chmod(QFile::encodeName(file.target).constData(), (permissions & ~umask) | S_IRUSR);
            bool known = false;
            long nanoseconds = 0;
            const qint64 seconds = reader.modified(&nanoseconds, &known);
            if (known) {
                const struct timespec times[2] = {{0, UTIME_NOW}, {time_t(seconds), nanoseconds}};
                ::utimensat(AT_FDCWD, QFile::encodeName(file.target).constData(), times, 0);
            }
            written.insert(inner, file.target);
            if (file.topLevel)
                m_created << file.target;
        }
        for (auto it = seen.cbegin(); it != seen.cend(); ++it)
            planned.files.remove(it.key());
        if (!planned.files.isEmpty() && !m_cancelled) {
            const QString why = reader.error();
            for (auto it = planned.files.cbegin(); it != planned.files.cend(); ++it) {
                if (why.isEmpty())
                    fail(tr("%1 couldn't be found in %2.").arg(it.key(), QFileInfo(archive).fileName()));
                advance(it->size, nameIn(it.key()));
            }
            if (!why.isEmpty())
                fail(tr("%1 couldn't be read to the end: %2").arg(QFileInfo(archive).fileName(), why));
        }
    }

    for (const auto &[target, pointsTo] : std::as_const(links)) {
        if (!putInPlace(target, [&](const QByteArray &path) {
                return ::symlink(QFile::encodeName(pointsTo).constData(), path.constData()) == 0;
            }))
            fail(tr("Couldn't create the link %1: %2").arg(target, systemError()));
    }
    // Last, as writing into a folder changes its date.
    for (auto it = planned.folders.crbegin(); it != planned.folders.crend(); ++it) {
        if (!it->second.isValid())
            continue;
        const qint64 ms = it->second.toMSecsSinceEpoch();
        const struct timespec times[2] = {{0, UTIME_NOW}, {time_t(ms / 1000), long(ms % 1000) * 1000000}};
        ::utimensat(AT_FDCWD, QFile::encodeName(it->first).constData(), times, AT_SYMLINK_NOFOLLOW);
    }
}

void FileOperation::plan(const QString &archive, const QString &inner, const FileEntry &entry, const QString &folder,
                         bool topLevel, Planned &planned) {
    if (m_cancelled)
        return;
    Incoming in;
    in.path = archive + '/' + inner;
    in.isDir = entry.isDir;
    in.isFile = !entry.isDir && !entry.isLink;
    in.size = in.isFile ? entry.size : 0;
    in.modified = entry.modified;
    QString target = folder + '/' + entry.name;
    bool append = false;
    if (statOf(target).ok && !resolve(in, &target, &append)) {
        qint64 bytes = 0;
        int files = 0;
        measure(archive, inner, entry, &bytes, &files);
        advance(bytes, entry.name);
        // Left where it was: a move out must keep it in the archive.
        ++m_leftAlone;
        return;
    }
    if (entry.isDir) {
        // Still taken after asking: the answer was to merge.
        if (!statOf(target).isDir() && ::mkdir(QFile::encodeName(target).constData(), 0777) != 0) {
            fail(tr("Couldn't create the folder %1: %2").arg(target, systemError()));
            qint64 bytes = 0;
            int files = 0;
            measure(archive, inner, entry, &bytes, &files);
            advance(bytes, entry.name);
            return;
        }
        if (topLevel)
            m_created << target;
        planned.folders.append({target, entry.modified});
        for (const FileEntry &child : Archives::list(archive, inner).entries)
            plan(archive, inner + '/' + child.name, child, target, false, planned);
        return;
    }
    Planned::File file;
    file.target = target;
    file.append = append && !entry.isLink;
    file.topLevel = topLevel;
    file.size = in.size;
    planned.files.insert(inner, file);
}

bool FileOperation::writeEntry(Archives::Reader &reader, const QString &display, const QString &target, bool append,
                               qint64 size) {
    const QString name = nameIn(display);
    startFile(display, size);
    // As with copying, a new file is written beside the target and renamed
    // into place at the end.
    const bool safe = mustBeSafe(QFileInfo(target).path());
    NewFile save(target, safe);
    QFile appendFile(target);
    QIODevice *out = &save.device();
    qint64 skip = 0;
    if (append) {
        out = &appendFile;
        if (!appendFile.open(QIODevice::WriteOnly | QIODevice::Append)) {
            fail(tr("Couldn't write %1: %2").arg(target, writeError(appendFile, target)));
            advance(size, name);
            return false;
        }
        skip = appendFile.size();
    } else {
        const QByteArray path = QFile::encodeName(target);
        const Stat t = statOf(target);
        if (t.isFile() && ::access(path.constData(), W_OK) != 0)
            ::chmod(path.constData(), (t.st.st_mode & 07777) | S_IWUSR);
        if (!save.open()) {
            fail(tr("Couldn't write %1: %2").arg(target, writeError(save.device(), target)));
            advance(size, name);
            return false;
        }
    }
    auto stop = [&](qint64 copied) {
        if (!append)
            save.cancelWriting();
        advance(qMax<qint64>(0, size - copied), name);
        return false;
    };
    QByteArray buffer(kChunk, Qt::Uninitialized);
    qint64 copied = 0;
    m_fileDone = 0;
    for (;;) {
        waitWhilePaused();
        if (m_skipCurrent.exchange(false) && !m_cancelled) {
            m_skipped << tr("%1 was skipped part way through.").arg(display);
            return stop(copied);
        }
        if (m_cancelled)
            return stop(copied);
        const qint64 got = reader.read(buffer.data(), kChunk);
        if (got < 0) {
            fail(tr("Couldn't extract %1: %2").arg(display, reader.error()));
            return stop(copied);
        }
        if (got == 0)
            break;
        // Resuming: what's there already is read past.
        const qint64 from = qBound<qint64>(0, skip - copied, got);
        if (got > from && out->write(buffer.constData() + from, got - from) != got - from) {
            fail(tr("Couldn't write %1: %2").arg(target, writeError(*out, target)));
            return stop(copied);
        }
        copied += got;
        m_fileDone = copied;
        advance(got, name);
    }
    if (append) {
        if (!finishAppending(appendFile, safe)) {
            fail(tr("Couldn't write %1: %2").arg(target, writeError(appendFile, target)));
            return false;
        }
    } else if (!save.commit()) {
        fail(tr("Couldn't write %1: %2").arg(target, writeError(save.device(), target)));
        return false;
    }
    settle();
    return true;
}

// Changing archives (ARC-03). libarchive can't change an archive where it
// is, so it's read through and written again beside itself with the
// changes, then renamed over the old one once whole: a stopped or failed
// change, or a USB stick pulled out, leaves the old archive as it was.

namespace {

bool isUnder(const QString &inner, const QString &prefix) {
    return inner == prefix || inner.startsWith(prefix + '/');
}

// Where `inner` ends up after the rewrite; empty if it's removed.
QString mappedPath(const QString &inner, const QSet<QString> &remove, const QHash<QString, QString> &renames) {
    for (const QString &gone : remove)
        if (isUnder(inner, gone))
            return {};
    QString best;
    for (auto it = renames.cbegin(); it != renames.cend(); ++it)
        if (isUnder(inner, it.key()) && it.key().size() > best.size())
            best = it.key();
    return best.isEmpty() ? inner : renames.value(best) + inner.mid(best.size());
}

QString parentIn(const QString &inner) {
    const int slash = inner.lastIndexOf('/');
    return slash < 0 ? QString() : inner.left(slash);
}

QString joinIn(const QString &folder, const QString &name) {
    return folder.isEmpty() ? name : folder + '/' + name;
}

} // namespace

namespace {

// Whether `path` is taken in `archive` once the changes planned in `r`
// are made; `entry` gets what's there, when it's there already.
bool takenIn(const QString &archive, const QString &path, const FileOperation::Rewrite &r, FileEntry *entry) {
    for (const auto &add : r.adds)
        if (add.second == path) {
            if (entry) {
                const Stat s = statOf(add.first);
                entry->isDir = s.isDir();
                entry->size = s.isFile() ? s.st.st_size : 0;
                entry->modified = modified(s);
            }
            return true;
        }
    for (const QString &folder : r.newFolders)
        if (folder == path) {
            if (entry)
                entry->isDir = true;
            return true;
        }
    for (const QHash<QString, QString> *moved : {&r.renames, &r.copies})
        for (auto it = moved->cbegin(); it != moved->cend(); ++it)
            if (it.value() == path)
                return true;
    if (mappedPath(path, r.remove, {}).isEmpty() || r.renames.contains(path))
        return false;
    bool found = false;
    const FileEntry e = Archives::entry(archive, path, &found);
    if (entry)
        *entry = e;
    return found;
}

// "name (2).ext", "name (3).ext"… in `folder` of `archive`, the first free.
QString freeIn(const QString &archive, const QString &folder, const QString &name, const FileOperation::Rewrite &r) {
    const int dot = int(name.lastIndexOf('.'));
    const QString stem = dot > 0 ? name.left(dot) : name;
    const QString extension = dot > 0 ? name.mid(dot) : QString();
    for (int n = 2;; ++n) {
        const QString candidate = joinIn(folder, QStringLiteral("%1 (%2)%3").arg(stem).arg(n).arg(extension));
        if (!takenIn(archive, candidate, r, nullptr))
            return candidate;
    }
}

} // namespace

bool FileOperation::planAdd(const QString &archive, const QString &source, const QString &inner, Rewrite &r) {
    const Stat s = statOf(source);
    if (!s.ok) {
        fail(tr("%1 is no longer there.").arg(source));
        return false;
    }
    auto taken = [&](const QString &path, FileEntry *entry) { return takenIn(archive, path, r, entry); };
    auto free = [&](const QString &folder, const QString &name) { return freeIn(archive, folder, name, r); };
    auto children = [&](const QString &at) {
        const int failures = int(m_errors.size());
        const QStringList names = childrenOf(source);
        // Whatever couldn't be read isn't in the archive, so it's kept.
        bool all = int(m_errors.size()) == failures;
        for (const QString &name : names)
            all = planAdd(archive, source + '/' + name, at + '/' + name, r) && all;
        return all;
    };

    QString target = inner;
    FileEntry existing;
    if (taken(target, &existing)) {
        if (s.isDir() && existing.isDir)
            return children(target); // folders merge
        // Two of these items with one name: neither takes the other's place,
        // as the one replaced would be lost if they're being moved.
        const bool ours = std::any_of(r.adds.cbegin(), r.adds.cend(), [&](const auto &add) { return add.second == target; }) ||
                          r.newFolders.contains(target);
        Conflict c;
        c.source = source;
        c.target = archive + '/' + target;
        c.sourceIsDir = s.isDir();
        c.targetIsDir = existing.isDir;
        c.sourceSize = s.isFile() ? s.st.st_size : 0;
        c.targetSize = existing.isDir ? 0 : existing.size;
        c.sourceModified = modified(s);
        c.targetModified = existing.modified;
        WhenExists action = m_policy;
        QString newName;
        if (action == WhenExists::Ask && !m_policyForAll) {
            const Resolution answer = ask(c);
            if (answer.cancel)
                return false;
            action = answer.action;
            newName = answer.newName;
            if (answer.forAll && newName.isEmpty()) {
                m_policy = action;
                m_policyForAll = true;
            }
        }
        const QString folder = parentIn(target);
        const QString name = nameIn(target);
        if (ours && action != WhenExists::Skip && action != WhenExists::Ask && action != WhenExists::Count && newName.isEmpty())
            action = WhenExists::RenameNew;
        switch (action) {
        case WhenExists::KeepNewer:
            if (c.sourceModified <= c.targetModified)
                return false;
            [[fallthrough]];
        case WhenExists::Replace:
        case WhenExists::TrashOld: // nothing inside an archive goes to the trash
            if (c.sourceIsDir != c.targetIsDir) {
                fail(tr("Couldn't replace %1 with %2: one is a folder and the other isn't.").arg(c.target, source));
                return false;
            }
            r.remove.insert(target);
            break;
        case WhenExists::RenameNew:
            if (!newName.isEmpty()) {
                if (newName.contains('/') || newName == "." || newName == "..") {
                    fail(tr("%1 can't be used as a name.").arg(newName));
                    return false;
                }
                target = joinIn(folder, newName);
                if (taken(target, nullptr)) {
                    fail(tr("%1 already exists too.").arg(archive + '/' + target));
                    return false;
                }
            } else {
                target = free(folder, name);
            }
            break;
        case WhenExists::RenameOld:
            r.renames.insert(target, free(folder, name));
            break;
        default:
            // Skip, or nothing to resume in an archive.
            if (action == WhenExists::Resume)
                m_skipped << tr("%1 was left alone: nothing can be resumed inside an archive.").arg(c.target);
            return false;
        }
    }
    r.adds.append({source, target});
    return s.isDir() ? children(target) : true;
}

bool FileOperation::rewriteArchive(const Rewrite &r) {
    QString why;
    Archives::Format format{};
    if (!Archives::canChange(r.archive, &why, &format)) {
        fail(why);
        return false;
    }
    Archives::hold(r.archive);
    struct Release {
        QString archive;
        ~Release() { Archives::release(archive); }
    } release{r.archive};
    if (Archives::needsPassword(r.archive) && !m_cancelled && !m_unattended && m_passwordResolver)
        m_passwordResolver(r.archive);
    if (Archives::needsPassword(r.archive)) {
        fail(tr("%1 is protected by a password, which is needed to change it.").arg(QFileInfo(r.archive).fileName()));
        return false;
    }
    // A protected archive stays protected, everything in it with the same
    // password.
    const QString password = Archives::isProtected(r.archive) ? Archives::passwordOf(r.archive) : QString();

    qint64 bytes = 0;
    int files = 0;
    for (const FileEntry &top : Archives::list(r.archive, {}).entries)
        measure(r.archive, top.name, top, &bytes, &files);
    for (const auto &add : r.adds) {
        const Stat s = statOf(add.first);
        bytes += s.isFile() ? s.st.st_size : 0;
        files += s.isDir() ? 0 : 1;
    }
    for (auto it = r.copies.cbegin(); it != r.copies.cend(); ++it) {
        bool found = false;
        const FileEntry entry = Archives::entry(r.archive, it.key(), &found);
        if (found)
            measure(r.archive, it.key(), entry, &bytes, &files);
    }
    const qint64 doneBefore = m_done;
    m_total += bytes;
    m_files += files;
    emit progress(m_done, m_total, 0, 0, {});
    auto finish = [&] { advance(qMax<qint64>(0, doneBefore + bytes - m_done), {}); };

    // As it is now, through any link: another program may change it too.
    const auto archiveNow = [&] {
        Stat s;
        s.ok = ::stat(QFile::encodeName(r.archive).constData(), &s.st) == 0;
        return s;
    };
    const Stat before = archiveNow();
    const QFile::Permissions permissions = QFile::permissions(r.archive);
    // A zip's comment isn't carried by the writer: read now, put back after.
    const QString comment = r.archive.endsWith(QLatin1String(".zip"), Qt::CaseInsensitive)
                                ? ZipDirectory::read(r.archive).comment
                                : QString();
    QSaveFile save(r.archive);
    save.setDirectWriteFallback(false);
    if (!save.open(QIODevice::WriteOnly)) {
        fail(tr("Couldn't write %1: %2").arg(r.archive, writeError(save, r.archive)));
        finish();
        return false;
    }
    Archives::Writer writer;
    m_archiveTarget = r.archive;
    auto abandon = [&] {
        save.cancelWriting();
        finish();
        return false;
    };
    if (!writer.open(save.handle(), format, 5, password)) {
        fail(tr("Couldn't write %1: %2").arg(r.archive, orGone(writer.error(), r.archive)));
        return abandon();
    }

    // Copies an item the reader is on to `to`, its contents too.
    QByteArray buffer(int(kChunk), Qt::Uninitialized);
    auto copyEntry = [&](Archives::Reader &reader, const QString &inner, const QString &to, const QString &hardLink) {
        const bool isFile = !reader.isDir() && !reader.isLink() && reader.hardLinkTarget().isEmpty();
        const qint64 size = isFile ? reader.size() : 0;
        struct stat st {};
        const uint permissionBits = reader.permissions();
        st.st_mode = (reader.isDir() ? S_IFDIR : reader.isLink() ? S_IFLNK : S_IFREG) |
                     (permissionBits ? permissionBits & 07777 : reader.isDir() ? 0755 : 0644);
        st.st_size = size;
        st.st_nlink = 1;
        st.st_uid = ::getuid();
        st.st_gid = ::getgid();
        long nanoseconds = 0;
        bool known = false;
        const qint64 seconds = reader.modified(&nanoseconds, &known);
        st.st_mtim = known ? timespec{time_t(seconds), nanoseconds}
                           : timespec{time_t(QDateTime::currentSecsSinceEpoch()), 0};
        st.st_atim = st.st_mtim;
        st.st_ctim = st.st_mtim;
        startFile(r.archive + '/' + inner, size);
        if (!writer.add(to, st, reader.linkTarget(), hardLink)) {
            fail(tr("Couldn't write %1: %2").arg(r.archive, orGone(writer.error(), r.archive)));
            return false;
        }
        if (!isFile)
            return true;
        for (;;) {
            if (!waitWhilePaused())
                return false;
            m_skipCurrent = false;
            const qint64 got = reader.read(buffer.data(), buffer.size());
            if (got == 0)
                return true;
            if (got < 0) {
                fail(tr("Couldn't read %1: %2").arg(r.archive + '/' + inner, reader.error()));
                return false;
            }
            if (!writer.write(buffer.constData(), got)) {
                fail(tr("Couldn't write %1: %2").arg(r.archive, orGone(writer.error(), r.archive)));
                return false;
            }
            m_fileDone += got;
            advance(got, nameIn(inner));
        }
    };

    // In a tar, hard links to one file have its contents once, with the
    // first. If that one goes, the next that stays gets them in its place.
    const QHash<QString, QString> shared = Archives::hardLinks(r.archive);
    const auto holder = [&](QString inner) {
        for (int steps = 0; steps < 100 && shared.contains(inner); ++steps)
            inner = shared.value(inner);
        return inner;
    };
    QHash<QString, QString> heirs; // the one that goes, to the one that gets them
    QStringList links = shared.keys();
    links.sort();
    for (const QString &link : std::as_const(links)) {
        const QString from = holder(link);
        bool found = false;
        Archives::entry(r.archive, from, &found);
        if (found && !heirs.contains(from) && mappedPath(from, r.remove, r.renames).isEmpty() &&
            !mappedPath(link, r.remove, r.renames).isEmpty())
            heirs.insert(from, link);
    }

    // What's there already, changed as asked.
    {
        Archives::Reader reader(r.archive, {}, &m_cancelled);
        while (reader.next()) {
            if (!waitWhilePaused())
                return abandon();
            const QString inner = reader.inner();
            if (inner.isEmpty())
                continue;
            const QString to = mappedPath(inner, r.remove, r.renames);
            if (to.isEmpty()) {
                const bool isFile = !reader.isDir() && !reader.isLink() && reader.hardLinkTarget().isEmpty();
                // A link can be shared as a file can.
                if ((isFile || reader.isLink()) && heirs.contains(inner)) {
                    if (!copyEntry(reader, inner, mappedPath(heirs.value(inner), r.remove, r.renames), {}))
                        return abandon();
                    continue;
                }
                advance(isFile ? reader.size() : 0, {});
                continue;
            }
            QString hardLink;
            if (!reader.hardLinkTarget().isEmpty()) {
                const QString from = holder(inner);
                const QString heir = heirs.value(from);
                if (heir == inner)
                    continue; // written already, in the place of the one that went
                hardLink = mappedPath(heir.isEmpty() ? from : heir, r.remove, r.renames);
                if (hardLink.isEmpty()) {
                    fail(tr("%1 shares its contents with an item being removed, so it can't be kept.").arg(inner));
                    continue;
                }
            }
            if (!copyEntry(reader, inner, to, hardLink))
                return abandon();
        }
        if (!reader.error().isEmpty()) {
            fail(reader.error());
            return abandon();
        }
    }
    // Copies, read again, as each item's contents can be written only once
    // in a pass (ARC-16).
    if (!r.copies.isEmpty()) {
        auto copyOf = [&](const QString &inner) {
            QString best;
            for (auto it = r.copies.cbegin(); it != r.copies.cend(); ++it)
                if (isUnder(inner, it.key()) && it.key().size() > best.size())
                    best = it.key();
            return best.isEmpty() ? QString() : r.copies.value(best) + inner.mid(best.size());
        };
        Archives::Reader reader(r.archive, {}, &m_cancelled);
        while (reader.next()) {
            if (!waitWhilePaused())
                return abandon();
            const QString inner = reader.inner();
            const QString to = inner.isEmpty() ? QString() : copyOf(inner);
            if (to.isEmpty())
                continue;
            QString hardLink;
            if (!reader.hardLinkTarget().isEmpty()) {
                // Within the copy, to the copy; otherwise to the original.
                hardLink = copyOf(reader.hardLinkTarget());
                if (hardLink.isEmpty())
                    hardLink = mappedPath(reader.hardLinkTarget(), r.remove, r.renames);
            }
            if (!copyEntry(reader, inner, to, hardLink))
                return abandon();
        }
        if (!reader.error().isEmpty()) {
            fail(reader.error());
            return abandon();
        }
    }
    // New folders.
    for (const QString &folder : r.newFolders) {
        struct stat st {};
        st.st_mode = S_IFDIR | 0755;
        st.st_nlink = 1;
        st.st_uid = ::getuid();
        st.st_gid = ::getgid();
        st.st_mtim = timespec{time_t(QDateTime::currentSecsSinceEpoch()), 0};
        st.st_atim = st.st_mtim;
        st.st_ctim = st.st_mtim;
        if (!writer.add(folder, st)) {
            fail(tr("Couldn't write %1: %2").arg(r.archive, orGone(writer.error(), r.archive)));
            return abandon();
        }
    }
    // Then what's new.
    for (const auto &add : r.adds)
        if (!addToArchive(writer, add.first, add.second, false))
            return abandon();
    if (!writer.close()) {
        fail(tr("Couldn't write %1: %2").arg(r.archive, orGone(writer.error(), r.archive)));
        return abandon();
    }
    if (m_cancelled)
        return abandon();
    if (!isUnchanged(before, archiveNow())) {
        fail(tr("%1 was changed by another program, so it was left alone.").arg(r.archive));
        Archives::forget(r.archive);
        return abandon();
    }
    if (!save.commit()) {
        fail(tr("Couldn't write %1: %2").arg(r.archive, writeError(save, r.archive)));
        finish();
        return false;
    }
    QFile::setPermissions(r.archive, permissions);
    if (!comment.isEmpty()) {
        QString why;
        if (!ZipDirectory::setComment(r.archive, comment, &why))
            m_skipped << tr("The comment on %1 couldn't be kept: %2").arg(QFileInfo(r.archive).fileName(), why);
    }
    Archives::forget(r.archive);
    finish();
    return true;
}

void FileOperation::addIntoArchive(const QString &archive, const QString &inner) {
    QString why;
    if (!Archives::canChange(archive, &why)) {
        fail(why);
        return;
    }
    if (!inner.isEmpty()) {
        bool found = false;
        if (!Archives::entry(archive, inner, &found).isDir || !found) {
            fail(tr("The folder %1 is no longer there.").arg(archive + '/' + inner));
            return;
        }
    }
    Rewrite r;
    r.archive = archive;
    QList<QPair<QString, QString>> placed;
    for (int i = 0; i < m_sources.size(); ++i) {
        const QString &source = m_sources.at(i);
        // VIEW-14: each to its own sub-folder, made if need be.
        QString folder = inner;
        if (!m_targets.isEmpty())
            Archives::split(QDir::cleanPath(m_targets.value(i)), nullptr, &folder);
        if (QString in; Archives::split(source, nullptr, &in) && !in.isEmpty()) {
            fail(tr("Items can't go straight from one archive into another yet. Copy them out first: %1").arg(source));
            continue;
        }
        if (const Stat s = statOf(source); isInside(archive, source) || (s.isDir() && isWithin(QFileInfo(archive).path(), s))) {
            fail(tr("%1 can't go into an archive inside itself.").arg(source));
            continue;
        }
        bool blocked = false;
        for (qsizetype at = inner.isEmpty() ? 0 : inner.size() + 1; at < folder.size() && !blocked;) {
            const qsizetype slash = folder.indexOf('/', at);
            const QString part = slash < 0 ? folder : folder.left(slash);
            FileEntry entry;
            if (!takenIn(archive, part, r, &entry))
                r.newFolders << part;
            else if (!entry.isDir)
                blocked = true;
            if (blocked)
                fail(tr("%1 already exists.").arg(archive + '/' + part));
            at = part.size() + 1;
        }
        if (blocked)
            continue;
        const int before = int(r.adds.size());
        if (!planAdd(archive, source, joinIn(folder, QFileInfo(source).fileName()), r))
            continue;
        // A merged folder adds nothing of its own; it's there already.
        const QString at = r.adds.size() > before && r.adds.at(before).first == source
                               ? r.adds.at(before).second
                               : joinIn(folder, QFileInfo(source).fileName());
        placed.append({source, at});
    }
    if (m_cancelled || (r.adds.isEmpty() && r.remove.isEmpty() && r.renames.isEmpty()))
        return;
    m_notArchived.clear();
    m_archived.clear();
    if (!rewriteArchive(r))
        return;
    for (const auto &item : std::as_const(placed))
        m_created << archive + '/' + item.second;
    if (m_kind == Kind::Move) {
        // Only what went in whole leaves the disk.
        const qint64 done = m_done;
        for (const auto &item : std::as_const(placed)) {
            const bool whole = std::none_of(m_notArchived.cbegin(), m_notArchived.cend(), [&](const QString &path) {
                return path == item.first || isInside(path, item.first);
            });
            if (whole)
                takeAway(item.first);
        }
        m_done = done;
    }
}

bool FileOperation::takeAway(const QString &path) {
    const Stat s = statOf(path);
    if (!s.ok)
        return true;
    if (!s.isDir()) {
        const auto went = m_archived.constFind(path);
        if (went == m_archived.cend() || !isUnchanged((*went)->stat, s)) {
            m_skipped << tr("%1 was changed by another program, so it was left alone.").arg(path);
            return false;
        }
        return removeTree(path);
    }
    QStringList problems;
    const QStringList names = entriesOf(path, &problems);
    bool all = problems.isEmpty();
    for (const QString &name : names)
        all = takeAway(path + '/' + name) && all;
    if (all && ::rmdir(QFile::encodeName(path).constData()) != 0) {
        fail(tr("Couldn't remove %1 after moving it: %2").arg(path, systemError()));
        return false;
    }
    return all;
}

void FileOperation::removeFromArchives() {
    QMap<QString, Rewrite> rewrites;
    for (const QString &source : m_sources) {
        if (m_leftFull.contains(source))
            continue;
        QString archive, inner;
        if (!Archives::split(source, &archive, &inner) || inner.isEmpty()) {
            fail(tr("%1 isn't inside an archive.").arg(source));
            continue;
        }
        Rewrite &r = rewrites[archive];
        r.archive = archive;
        r.remove.insert(inner);
    }
    for (const Rewrite &r : std::as_const(rewrites))
        if (!m_cancelled)
            rewriteArchive(r);
}

void FileOperation::renameInArchive() {
    Rewrite r;
    r.archive = m_renameArchive;
    QSet<QString> leaving;
    for (const auto &rename : std::as_const(m_renames))
        leaving.insert(rename.first);
    for (const auto &rename : std::as_const(m_renames)) {
        const QString name = nameIn(rename.second);
        if (name.isEmpty() || name == "." || name == ".." || parentIn(rename.second) != parentIn(rename.first)) {
            fail(tr("%1 can't be used as a name.").arg(name));
            return;
        }
        bool found = false;
        Archives::entry(r.archive, rename.first, &found);
        if (!found) {
            fail(tr("%1 is no longer there.").arg(r.archive + '/' + rename.first));
            return;
        }
        Archives::entry(r.archive, rename.second, &found);
        if (found && !leaving.contains(rename.second)) {
            fail(tr("%1 already exists.").arg(name));
            return;
        }
        if (rename.first != rename.second)
            r.renames.insert(rename.first, rename.second);
    }
    if (!r.renames.isEmpty() && rewriteArchive(r))
        for (const QString &to : std::as_const(r.renames))
            m_created << r.archive + '/' + to;
}

void FileOperation::makeFoldersInArchive() {
    Rewrite r;
    for (const QString &source : m_sources) {
        QString archive, inner;
        if (!Archives::split(source, &archive, &inner) || inner.isEmpty()) {
            fail(tr("%1 isn't inside an archive.").arg(source));
            continue;
        }
        if (!r.archive.isEmpty() && archive != r.archive) {
            fail(tr("Folders can be made in one archive at a time."));
            return;
        }
        r.archive = archive;
        // With the folders leading to it, as on the disk.
        QStringList chain;
        for (QString at = inner; !at.isEmpty(); at = parentIn(at))
            chain.prepend(at);
        for (const QString &at : std::as_const(chain)) {
            FileEntry entry;
            if (takenIn(archive, at, r, &entry)) {
                if (at == inner && !entry.isDir)
                    fail(tr("%1 already exists.").arg(archive + '/' + at));
                continue;
            }
            r.newFolders << at;
        }
        m_created << source;
    }
    if (r.newFolders.isEmpty() || !rewriteArchive(r))
        m_created.clear();
}

void FileOperation::duplicateInArchive() {
    Rewrite r;
    for (const QString &source : m_sources) {
        QString archive, inner;
        if (!Archives::split(source, &archive, &inner) || inner.isEmpty()) {
            fail(tr("%1 isn't inside an archive.").arg(source));
            continue;
        }
        if (!r.archive.isEmpty() && archive != r.archive) {
            fail(tr("Items can be duplicated in one archive at a time."));
            return;
        }
        r.archive = archive;
        bool found = false;
        const FileEntry entry = Archives::entry(archive, inner, &found);
        if (!found) {
            fail(tr("%1 is no longer there.").arg(source));
            continue;
        }
        const QString folder = parentIn(inner);
        const QString copy =
            joinIn(folder, CopyNames::duplicate(m_duplicateNames, nameIn(inner), entry.isDir, m_started,
                                                [&](const QString &name) {
                                                    return takenIn(archive, joinIn(folder, name), r, nullptr);
                                                }));
        r.copies.insert(inner, copy);
        m_created << archive + '/' + copy;
    }
    if (r.copies.isEmpty() || !rewriteArchive(r))
        m_created.clear();
}
