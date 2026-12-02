#include "fileops.h"

#include "archives.h"
#include "filemodel.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMimeDatabase>
#include <QSaveFile>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryDir>
#include <QThread>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

constexpr qint64 kChunk = 1 << 20;

const char *const kIds[] = {"ask", "skip", "replace", "newer", "renamenew", "renameold", "resume", "trashold"};

struct Stat {
    bool ok = false;
    struct stat st {};
    bool isDir() const { return ok && S_ISDIR(st.st_mode); }
    bool isLink() const { return ok && S_ISLNK(st.st_mode); }
    bool isFile() const { return ok && S_ISREG(st.st_mode); }
};

// lstat: a symbolic link is looked at, never followed.
Stat statOf(const QString &path) {
    Stat s;
    s.ok = ::lstat(QFile::encodeName(path).constData(), &s.st) == 0;
    return s;
}

QDateTime modified(const Stat &s) {
    return QDateTime::fromSecsSinceEpoch(s.st.st_mtim.tv_sec);
}

QString systemError() {
    return QString::fromLocal8Bit(std::strerror(errno));
}

QStringList entriesOf(const QString &folder) {
    return QDir(folder).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
                                  QDir::Name);
}

// Copies the permissions and modification time of `from` onto `to`.
void keepAttributes(const Stat &from, const QString &to) {
    const QByteArray path = QFile::encodeName(to);
    ::chmod(path.constData(), from.st.st_mode & 07777);
    const struct timespec times[2] = {from.st.st_atim, from.st.st_mtim};
    ::utimensat(AT_FDCWD, path.constData(), times, AT_SYMLINK_NOFOLLOW);
}

qint64 sizeOf(const QString &path) {
    const Stat s = statOf(path);
    if (!s.ok)
        return 0;
    if (!s.isDir())
        return s.isFile() ? s.st.st_size : 0;
    qint64 total = 0;
    for (const QString &name : entriesOf(path))
        total += sizeOf(path + '/' + name);
    return total;
}

// Everything but folders: the items "file 3 of 12" counts.
int filesIn(const QString &path) {
    const Stat s = statOf(path);
    if (!s.isDir())
        return s.ok ? 1 : 0;
    int total = 0;
    for (const QString &name : entriesOf(path))
        total += filesIn(path + '/' + name);
    return total;
}

qint64 countOf(const QString &path) {
    const Stat s = statOf(path);
    qint64 total = 1;
    if (s.isDir())
        for (const QString &name : entriesOf(path))
            total += countOf(path + '/' + name);
    return total;
}

bool isInside(const QString &path, const QString &folder) {
    return path == folder || path.startsWith(folder.endsWith('/') ? folder : folder + '/');
}

QString tr(const char *text) {
    return QCoreApplication::translate("FileOperation", text);
}

} // namespace

QString WhenExistsNames::id(WhenExists policy) {
    return kIds[int(policy)];
}

WhenExists WhenExistsNames::fromId(const QString &id) {
    for (int i = 0; i < int(WhenExists::Count); ++i)
        if (id == kIds[i])
            return WhenExists(i);
    return WhenExists::Ask;
}

QString WhenExistsNames::title(WhenExists policy) {
    switch (policy) {
    case WhenExists::Ask: return tr("Ask");
    case WhenExists::Skip: return tr("Skip");
    case WhenExists::Replace: return tr("Replace");
    case WhenExists::KeepNewer: return tr("Replace if Newer");
    case WhenExists::RenameNew: return tr("Rename the Copy");
    case WhenExists::RenameOld: return tr("Rename the Existing Item");
    case WhenExists::Resume: return tr("Resume");
    case WhenExists::TrashOld: return tr("Move the Existing Item to Trash");
    case WhenExists::Count: break;
    }
    return {};
}

FileOperation::FileOperation(Kind kind, const QStringList &sources, const QString &destination, QObject *parent)
    : QObject(parent), m_kind(kind), m_sources(sources), m_destination(destination) {
}

QString FileOperation::freeName(const QString &folder, const QString &name) {
    // "archive.tar.gz" becomes "archive.tar (2).gz"; ".bashrc" has no
    // extension and becomes ".bashrc (2)".
    const int dot = name.lastIndexOf('.');
    const bool hasExtension = dot > 0;
    const QString stem = hasExtension ? name.left(dot) : name;
    const QString extension = hasExtension ? name.mid(dot) : QString();
    for (int n = 2;; ++n) {
        const QString candidate = QStringLiteral("%1 (%2)%3").arg(stem).arg(n).arg(extension);
        if (!statOf(folder + '/' + candidate).ok)
            return candidate;
    }
}

void FileOperation::fail(const QString &message) {
    m_errors << message;
}

bool FileOperation::askRetry(const QString &message) {
    if (m_skipAllErrors || m_unattended || !m_errorResolver || m_cancelled)
        return false;
    switch (m_errorResolver(message)) {
    case ErrorAnswer::Retry:
        return true;
    case ErrorAnswer::Skip:
        return false;
    case ErrorAnswer::SkipAll:
        m_skipAllErrors = true;
        return false;
    case ErrorAnswer::Stop:
        cancel();
        return false;
    }
    return false;
}

template <typename Step>
bool FileOperation::attempt(Step step) {
    for (;;) {
        const qsizetype failures = m_errors.size();
        const qint64 done = m_done;
        if (step())
            return true;
        // Nothing went wrong (it was skipped or stopped), or it did and
        // isn't to be tried again: the error stays.
        if (m_cancelled || m_errors.size() == failures || !askRetry(m_errors.last()))
            return false;
        // Trying again: forget this failure and the progress it counted.
        m_errors.resize(failures);
        m_done = done;
    }
}

void FileOperation::advance(qint64 amount, const QString &name) {
    m_done += amount;
    // A progress signal for every small file would flood the GUI.
    if (!m_clock.isValid() || m_clock.elapsed() > 50 || m_done >= m_total) {
        m_clock.start();
        emit progress(m_done, m_total, m_fileDone, m_fileSize, name);
    }
}

void FileOperation::startFile(const QString &path, qint64 size) {
    ++m_fileNumber;
    m_fileDone = 0;
    m_fileSize = size;
    if (!m_fileClock.isValid() || m_fileClock.elapsed() > 50 || m_fileNumber == 1 || m_fileNumber >= m_files) {
        m_fileClock.start();
        emit fileStarted(m_fileNumber, m_files, path);
    }
}

bool FileOperation::waitWhilePaused() {
    while (m_paused && !m_cancelled)
        QThread::msleep(50);
    return !m_cancelled;
}

bool FileOperation::confirmDelete(const QString &path, DeleteQuestion::Reason reason) {
    if (m_deleteAll[int(reason)])
        return true;
    if (m_unattended || !m_deleteResolver) {
        m_skipped << tr("%1 wasn't deleted, because it needed confirming.").arg(path);
        return false;
    }
    switch (m_deleteResolver({path, reason})) {
    case DeleteAnswer::DeleteAll:
        m_deleteAll[int(reason)] = true;
        return true;
    case DeleteAnswer::Delete:
        return true;
    case DeleteAnswer::Skip:
        return false;
    case DeleteAnswer::Cancel:
        cancel();
        return false;
    }
    return false;
}

void FileOperation::run() {
    m_errors.clear();
    m_created.clear();
    m_skipped.clear();
    m_steps.clear();
    m_newFolders.clear();
    m_done = 0;
    m_total = 0;
    m_fileNumber = 0;
    m_files = 0;
    m_leftAlone = 0;

    if (m_kind == Kind::NewFolderInArchive || m_kind == Kind::DuplicateInArchive) {
        if (m_kind == Kind::NewFolderInArchive)
            makeFoldersInArchive();
        else
            duplicateInArchive();
        emit progress(m_done, m_total, m_fileDone, m_fileSize, {});
        return;
    }
    if (m_kind == Kind::RenameInArchive) {
        renameInArchive();
        emit progress(m_done, m_total, m_fileDone, m_fileSize, {});
        return;
    }
    // ARC-03: into an archive, or out of one.
    if (m_kind == Kind::Trash || m_kind == Kind::Delete) {
        bool inside = false;
        for (const QString &source : m_sources)
            if (QString inner; Archives::split(source, nullptr, &inner) && !inner.isEmpty())
                inside = true;
        if (inside) {
            removeFromArchives();
            emit progress(m_done, m_total, m_fileDone, m_fileSize, {});
            return;
        }
    }
    // ARC-17: moving out of an archive is extracting, then taking the items
    // out of it, but only once every one of them has come out whole.
    if (m_kind == Kind::Move && !m_sources.isEmpty() &&
        std::all_of(m_sources.cbegin(), m_sources.cend(), [](const QString &source) {
            QString inner;
            return Archives::split(source, nullptr, &inner) && !inner.isEmpty();
        })) {
        if (Archives::isInside(m_destination)) {
            fail(tr("Items can't go straight from one archive into another yet. Copy them out first."));
            return;
        }
        extract(QDir::cleanPath(m_destination));
        if (m_cancelled)
            return;
        if (!m_errors.isEmpty() || !m_skipped.isEmpty() || m_leftAlone > 0) {
            m_skipped << tr("Not everything came out of the archive, so nothing was taken out of it.");
            return;
        }
        removeFromArchives();
        emit progress(m_done, m_total, m_fileDone, m_fileSize, {});
        return;
    }
    if (m_kind == Kind::Copy || m_kind == Kind::Move) {
        QString archive, inner;
        if (Archives::split(QDir::cleanPath(m_destination), &archive, &inner)) {
            m_files = 0;
            addIntoArchive(archive, inner);
            emit progress(m_done, m_total, m_fileDone, m_fileSize, {});
            return;
        }
    }

    if (m_kind == Kind::Trash || m_kind == Kind::Delete) {
        for (const QString &source : m_sources)
            m_total += m_kind == Kind::Trash ? 1 : countOf(source);
        m_files = m_kind == Kind::Trash ? int(m_sources.size()) : int(m_total);
        emit progress(0, m_total, 0, 0, {});
        for (const QString &source : m_sources) {
            if (!waitWhilePaused())
                break;
            const QString name = QFileInfo(source).fileName();
            const Stat s = statOf(source);
            if (!s.ok) {
                fail(tr("%1 is no longer there.").arg(name));
                continue;
            }
            if (m_kind == Kind::Delete) {
                const bool folder = s.isDir();
                if ((folder ? m_deleteConfirm.eachFolder : m_deleteConfirm.eachFile) &&
                    !confirmDelete(source, folder ? DeleteQuestion::Reason::Folder : DeleteQuestion::Reason::File)) {
                    advance(countOf(source), name);
                    continue;
                }
            }
            if (m_kind == Kind::Trash) {
                startFile(source, 0);
                // A failed trash is reported, never quietly turned into a
                // permanent delete.
                attempt([&] {
                    QString inTrash;
                    if (QFile::moveToTrash(source, &inTrash)) {
                        m_steps << LoggedStep::trashed(source, inTrash);
                        return true;
                    }
                    fail(tr("Couldn't move %1 to the trash. The trash may not be available on this drive.")
                             .arg(name));
                    return false;
                });
                advance(1, name);
            } else {
                removeTree(source);
                if (!statOf(source).ok)
                    m_steps << LoggedStep::deleted(source);
            }
        }
        emit progress(m_done, m_total, 0, 0, {});
        return;
    }

    if (m_kind == Kind::Archive) {
        createArchives(QDir::cleanPath(m_destination));
        emit progress(m_done, m_total, m_fileDone, m_fileSize, {});
        return;
    }

    if (m_kind == Kind::Extract) {
        extract(QDir::cleanPath(m_destination));
        emit progress(m_done, m_total, m_fileDone, m_fileSize, {});
        return;
    }

    m_files = 0;
    for (const QString &source : m_sources) {
        if (m_kind == Kind::Link) {
            ++m_total;
            ++m_files;
            continue;
        }
        m_total += sizeOf(source);
        m_files += filesIn(source);
    }
    emit progress(0, m_total, 0, 0, {});

    // Each source's own folder (FIND-09), or the one destination.
    const bool targeted = !m_targets.isEmpty() && m_kind == Kind::Copy;
    QStringList folders = targeted ? m_targets : QStringList{QDir::cleanPath(m_destination)};
    if (!m_duplicate) {
        folders.removeDuplicates();
        for (QString &folder : folders) {
            folder = QDir::cleanPath(folder);
            const Stat d = statOf(folder);
            if (!d.ok && !QDir().mkpath(folder)) {
                fail(tr("Couldn't create the folder %1.").arg(folder));
                if (!targeted)
                    return;
            }
            if (d.ok && !QFileInfo(folder).isDir()) {
                fail(tr("%1 is not a folder.").arg(folder));
                if (!targeted)
                    return;
            }
        }
    }
    const QString destination = QDir::cleanPath(m_destination);
    for (int i = 0; i < m_sources.size(); ++i) {
        if (m_cancelled)
            break;
        const QString clean = QDir::cleanPath(m_sources.at(i));
        if (m_kind == Kind::Link) {
            if (waitWhilePaused())
                makeLink(clean, destination);
            continue;
        }
        if (targeted) {
            const QString folder = QDir::cleanPath(m_targets.value(i));
            if (QFileInfo(folder).isDir())
                transfer(clean, folder, true);
            continue;
        }
        transfer(clean, m_duplicate ? QFileInfo(clean).path() : destination, true);
    }
    emit progress(m_done, m_total, m_fileDone, m_fileSize, {});
}

FileOperation::Resolution FileOperation::ask(const Conflict &conflict) {
    Resolution r;
    if (m_unattended || !m_resolver || m_cancelled) {
        // Nobody to ask: leave it, and say so at the end.
        r.action = WhenExists::Skip;
        if (!m_cancelled)
            m_skipped << tr("%1 was left alone because the name is taken.").arg(conflict.target);
        return r;
    }
    r = m_resolver(conflict);
    if (r.cancel)
        cancel();
    return r;
}

bool FileOperation::resolve(const QString &source, QString *target, bool *append) {
    const Stat s = statOf(source);
    Incoming in;
    in.path = source;
    in.isDir = s.isDir();
    in.isFile = s.isFile();
    in.size = s.isFile() ? s.st.st_size : 0;
    in.modified = modified(s);
    return resolve(in, target, append);
}

bool FileOperation::resolve(const Incoming &in, QString *target, bool *append) {
    const Stat t = statOf(*target);
    Conflict c;
    c.source = in.path;
    c.target = *target;
    c.sourceIsDir = in.isDir;
    c.targetIsDir = t.isDir();
    c.sourceSize = in.isDir ? 0 : in.size;
    c.targetSize = t.isDir() ? 0 : t.st.st_size;
    c.sourceModified = in.modified;
    c.targetModified = modified(t);
    c.targetReadOnly = t.isFile() && ::access(QFile::encodeName(*target).constData(), W_OK) != 0;
    const bool folders = c.sourceIsDir && c.targetIsDir;
    // COPY-10: the same file is there already, as far as size and date
    // can tell; nothing to do, and nothing to ask.
    if (m_skipIdentical && !c.sourceIsDir && !c.targetIsDir && t.isFile() && c.sourceSize == c.targetSize &&
        c.sourceModified.isValid() && qAbs(c.sourceModified.msecsTo(c.targetModified)) <= 2000)
        return false;

    WhenExists action = m_policy;
    QString newName;
    bool asked = false;
    // Two folders merge unless the user wants to be asked first.
    if (folders)
        action = m_askMerge && !m_mergeForAll ? WhenExists::Ask : m_mergeAction;
    if (action == WhenExists::Ask && (folders || !m_policyForAll)) {
        const Resolution r = ask(c);
        if (r.cancel)
            return false;
        asked = true;
        action = r.action;
        newName = r.newName;
        if (r.forAll && newName.isEmpty()) {
            if (folders) {
                m_mergeAction = action;
                m_mergeForAll = true;
            } else {
                m_policy = action;
                m_policyForAll = true;
            }
        }
    }

    const QString folder = QFileInfo(*target).path();
    const QString name = QFileInfo(*target).fileName();
    switch (action) {
    case WhenExists::Ask:
    case WhenExists::Skip:
    case WhenExists::Count:
        return false;
    case WhenExists::KeepNewer:
        if (!folders && in.modified <= modified(t))
            return false;
        [[fallthrough]];
    case WhenExists::Replace:
        if (folders) {
            *append = true; // tells transfer() to merge
            return true;
        }
        if (t.isDir()) {
            fail(tr("Couldn't replace the folder %1 with a file.").arg(*target));
            return false;
        }
        if (in.isDir) {
            fail(tr("Couldn't replace the file %1 with a folder.").arg(*target));
            return false;
        }
        // A read-only file gets a second look, unless the user has just
        // looked at it.
        if (c.targetReadOnly && m_askReadOnly && !asked && !m_readOnlyForAll) {
            const Resolution r = ask(c);
            if (r.cancel || r.action != WhenExists::Replace)
                return false;
            m_readOnlyForAll = r.forAll;
        }
        return true;
    case WhenExists::RenameNew:
        if (!newName.isEmpty()) {
            if (newName.contains('/') || newName == "." || newName == "..") {
                fail(tr("%1 can't be used as a name.").arg(newName));
                return false;
            }
            if (statOf(folder + '/' + newName).ok) {
                fail(tr("%1 already exists too.").arg(folder + '/' + newName));
                return false;
            }
            *target = folder + '/' + newName;
            return true;
        }
        *target = folder + '/' + freeName(folder, name);
        return true;
    case WhenExists::RenameOld: {
        const QString moved = folder + '/' + freeName(folder, name);
        if (::rename(QFile::encodeName(*target).constData(), QFile::encodeName(moved).constData()) != 0) {
            fail(tr("Couldn't rename %1 out of the way: %2").arg(*target, systemError()));
            return false;
        }
        m_steps << LoggedStep::moved(*target, moved);
        return true;
    }
    case WhenExists::TrashOld: {
        QString inTrash;
        if (!QFile::moveToTrash(*target, &inTrash)) {
            fail(tr("Couldn't move %1 to the trash.").arg(*target));
            return false;
        }
        m_steps << LoggedStep::trashed(*target, inTrash);
        return true;
    }
    case WhenExists::Resume:
        if (folders) {
            *append = true;
            return true;
        }
        if (!in.isFile || !t.isFile()) {
            fail(tr("Only files can be resumed: %1").arg(*target));
            return false;
        }
        if (t.st.st_size >= in.size) {
            // Nothing left to copy, or the other file isn't an earlier part
            // of this one; either way there is nothing to resume.
            if (t.st.st_size > in.size)
                fail(tr("%1 is larger than the file being copied, so it can't be resumed.").arg(*target));
            return false;
        }
        *append = true;
        return true;
    }
    return false;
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
    m_files = 0;
    for (const QString &source : m_sources) {
        m_total += sizeOf(source);
        m_files += filesIn(source);
    }
    emit progress(0, m_total, 0, 0, {});
    if (!statOf(destination).isDir()) {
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
        if (statOf(source).isDir() && isInside(destination, source)) {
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
        fail(tr("Couldn't write %1: %2").arg(target, work.errorString()));
        finish();
        return;
    }
    QFile list(work.path() + QStringLiteral("/.list"));
    if (!list.open(QIODevice::WriteOnly)) {
        fail(tr("Couldn't write %1: %2").arg(target, list.errorString()));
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
            fail(tr("Couldn't write %1: %2").arg(to, systemError()));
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
    QSaveFile save(target);
    save.setDirectWriteFallback(false);
    if (!save.open(QIODevice::WriteOnly)) {
        fail(tr("Couldn't write %1: %2").arg(target, save.errorString()));
        finish();
        return;
    }
    Archives::Writer writer;
    if (!writer.open(save.handle(), m_archiveOptions.format, m_archiveOptions.level, m_archiveOptions.password)) {
        fail(tr("Couldn't create %1: %2").arg(target, writer.error()));
        save.cancelWriting();
        finish();
        return;
    }
    bool ok = true;
    for (const QString &item : items) {
        QString inner;
        if (m_archiveOptions.fullPaths)
            inner = QDir::cleanPath(item).mid(1);
        else if (m_archiveOptions.withoutSingleFolder && items.size() == 1 && statOf(item).isDir())
            inner.clear();
        else
            inner = QFileInfo(item).fileName();
        if (!(ok = addToArchive(writer, item, inner)))
            break;
    }
    if (ok && !m_cancelled)
        // Compressing on several threads can leave a good deal still to do
        // once everything has gone in.
        emit progress(m_done, m_total, m_fileDone, m_fileSize,
                      tr("%1: finishing").arg(QFileInfo(target).fileName()));
    if (ok && !m_cancelled && !writer.close()) {
        fail(tr("Couldn't write %1: %2").arg(target, writer.error()));
        ok = false;
    }
    if (!ok || m_cancelled) {
        save.cancelWriting();
        finish();
        return;
    }
    if (!save.commit()) {
        fail(tr("Couldn't write %1: %2").arg(target, save.errorString()));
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
        fail(tr("Couldn't write %1: %2").arg(m_archiveTarget, writer.error()));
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
        for (const QString &name : entriesOf(path))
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
            return true;
        }
        link.truncate(length);
        noteDate();
        return writer.add(inner, s.st, QFile::decodeName(link)) || writeFailed();
    }
    if (!s.isFile()) {
        m_skipped << tr("%1 was left out, as it isn't a file, folder or link.").arg(path);
        return true;
    }

    const QString name = QFileInfo(path).fileName();
    const qint64 size = s.st.st_size;
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly)) {
        fail(tr("Couldn't read %1: %2").arg(path, in.errorString()));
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
    return true;
}

void FileOperation::transfer(const QString &source, const QString &folder, bool topLevel) {
    if (!waitWhilePaused())
        return;
    const Stat s = statOf(source);
    const QString name = QFileInfo(source).fileName();
    if (!s.ok) {
        fail(tr("%1 is no longer there.").arg(source));
        return;
    }
    const qint64 size = s.isFile() ? s.st.st_size : 0;
    QString target = folder + '/' + name;
    if (m_duplicate && topLevel)
        target = folder + '/' + freeName(folder, name);

    if (target == source && m_kind == Kind::Copy && m_copyOntoItself)
        target = folder + '/' + freeName(folder, name);
    if (target == source) {
        // Moving something to where it already is does nothing.
        if (m_kind == Kind::Copy)
            fail(tr("%1 is already in %2.").arg(name, folder));
        advance(sizeOf(source), name);
        return;
    }
    if (s.isDir() && isInside(target, source)) {
        fail(tr("Couldn't put the folder %1 inside itself.").arg(name));
        advance(sizeOf(source), name);
        return;
    }

    const Stat t = statOf(target);
    bool append = false;
    if (t.ok && s.isDir() && t.isDir()) {
        if (!resolve(source, &target, &append)) {
            advance(sizeOf(source), name);
            return;
        }
        // Still taken: the answer was to merge (rather than a new name or
        // moving the old folder away).
        if (append && statOf(target).isDir()) {
            // Folders merge, and their contents follow the policy.
            const int failuresBefore = int(m_errors.size());
            for (const QString &child : entriesOf(source))
                transfer(source + '/' + child, target, false);
            if (m_kind == Kind::Move && int(m_errors.size()) == failuresBefore && !m_cancelled)
                ::rmdir(QFile::encodeName(source).constData()); // left alone if something was skipped
            if (topLevel)
                m_created << target;
            return;
        }
        append = false;
    } else if (t.ok) {
        if (!resolve(source, &target, &append)) {
            advance(sizeOf(source), name);
            return;
        }
    }

    // What was there is written over (logged, as it can't come back); and
    // inside a folder this made, nothing needs logging (FCMD-16).
    const bool existed = statOf(target).ok;
    const bool logged = !m_newFolders.contains(folder);
    if (!s.isDir())
        startFile(source, size);
    // Within one filesystem a move is just a rename.
    if (m_kind == Kind::Move && !append) {
        bool renamed = false, otherDrive = false;
        attempt([&] {
            if (::rename(QFile::encodeName(source).constData(), QFile::encodeName(target).constData()) == 0)
                return renamed = true;
            if (errno == EXDEV)
                return otherDrive = true;
            fail(tr("Couldn't move %1: %2").arg(source, systemError()));
            return false;
        });
        if (renamed) {
            if (logged) {
                if (existed)
                    m_steps << LoggedStep::replaced(target);
                m_steps << LoggedStep::moved(source, target);
            }
            // A whole folder moves at once; count its files as done.
            if (s.isDir())
                m_fileNumber += filesIn(target);
            advance(sizeOf(target), name);
            if (topLevel)
                m_created << target;
            return;
        }
        if (!otherDrive) {
            advance(sizeOf(source), name);
            return;
        }
    }

    bool ok = false;
    if (s.isLink()) {
        ok = copyLink(source, target);
        advance(0, name);
    } else if (s.isDir()) {
        bool fresh = false;
        const bool made = attempt([&] {
            if (::mkdir(QFile::encodeName(target).constData(), 0700) == 0)
                return fresh = true;
            if (errno == EEXIST)
                return true;
            fail(tr("Couldn't create the folder %1: %2").arg(target, systemError()));
            return false;
        });
        if (!made) {
            advance(sizeOf(source), name);
            return;
        }
        if (fresh) {
            m_newFolders.insert(target);
            if (logged && m_kind == Kind::Copy)
                m_steps << LoggedStep::created(target);
        }
        const int failuresBefore = int(m_errors.size());
        for (const QString &child : entriesOf(source))
            transfer(source + '/' + child, target, false);
        keepAttributes(s, target);
        ok = int(m_errors.size()) == failuresBefore && !m_cancelled;
        if (ok && m_kind == Kind::Move && ::rmdir(QFile::encodeName(source).constData()) != 0) {
            fail(tr("Couldn't remove %1 after moving it: %2").arg(source, systemError()));
            ok = false;
        }
        // Moved whole to another drive: one step for the folder.
        if (ok && m_kind == Kind::Move && fresh && logged)
            m_steps << LoggedStep::moved(source, target);
        if (topLevel && statOf(target).ok)
            m_created << target;
        return;
    } else if (s.isFile()) {
        ok = attempt([&] { return copyFile(source, target, append); });
    } else {
        fail(tr("%1 is not a regular file, so it wasn't copied.").arg(source));
        advance(size, name);
        return;
    }

    if (ok && logged && (existed || append))
        m_steps << LoggedStep::replaced(target);
    if (ok && logged && m_kind == Kind::Copy && !existed && !append)
        m_steps << LoggedStep::created(target);
    if (ok && m_kind == Kind::Move)
        attempt([&] {
            if (::unlink(QFile::encodeName(source).constData()) == 0) {
                if (logged)
                    m_steps << LoggedStep::moved(source, target);
                return true;
            }
            fail(tr("Couldn't remove %1 after moving it: %2").arg(source, systemError()));
            return false;
        });
    if (ok && topLevel)
        m_created << target;
}

bool FileOperation::copyFile(const QString &source, const QString &target, bool append) {
    const Stat s = statOf(source);
    const QString name = QFileInfo(source).fileName();
    QFile in(source);
    if (!in.open(QIODevice::ReadOnly)) {
        fail(tr("Couldn't read %1: %2").arg(source, in.errorString()));
        advance(s.st.st_size, name);
        return false;
    }

    // A new or replaced file is written beside the target and renamed into
    // place at the end, so a failed copy never leaves half a file behind
    // or destroys the one it was replacing.
    QSaveFile save(target);
    QFile appendFile(target);
    QIODevice *out = &save;
    qint64 skipped = 0;
    if (append) {
        out = &appendFile;
        if (!appendFile.open(QIODevice::WriteOnly | QIODevice::Append)) {
            fail(tr("Couldn't write %1: %2").arg(target, appendFile.errorString()));
            advance(s.st.st_size, name);
            return false;
        }
        skipped = appendFile.size();
        in.seek(skipped);
        advance(skipped, name);
    } else {
        // Replacing a read-only file has been agreed to by now; the new
        // file is renamed over it, but QSaveFile wants it writable first.
        const QByteArray path = QFile::encodeName(target);
        const Stat t = statOf(target);
        if (t.isFile() && ::access(path.constData(), W_OK) != 0)
            ::chmod(path.constData(), (t.st.st_mode & 07777) | S_IWUSR);
    }
    if (!append && !save.open(QIODevice::WriteOnly)) {
        fail(tr("Couldn't write %1: %2").arg(target, save.errorString()));
        advance(s.st.st_size, name);
        return false;
    }

    QByteArray buffer;
    qint64 copied = skipped;
    m_fileDone = skipped;
    while (!in.atEnd()) {
        waitWhilePaused();
        if (m_skipCurrent.exchange(false) && !m_cancelled) {
            if (!append)
                save.cancelWriting();
            m_skipped << tr("%1 was skipped part way through.").arg(source);
            advance(s.st.st_size - copied, name);
            return false;
        }
        if (m_cancelled) {
            if (!append)
                save.cancelWriting();
            advance(s.st.st_size - copied, name);
            return false;
        }
        buffer = in.read(kChunk);
        if (buffer.isEmpty() && in.error() != QFile::NoError) {
            fail(tr("Couldn't read %1: %2").arg(source, in.errorString()));
            if (!append)
                save.cancelWriting();
            advance(s.st.st_size - copied, name);
            return false;
        }
        if (out->write(buffer) != buffer.size()) {
            fail(tr("Couldn't write %1: %2").arg(target, out->errorString()));
            if (!append)
                save.cancelWriting();
            advance(s.st.st_size - copied, name);
            return false;
        }
        copied += buffer.size();
        m_fileDone = copied;
        advance(buffer.size(), name);
    }
    if (append) {
        appendFile.close();
    } else if (!save.commit()) {
        fail(tr("Couldn't write %1: %2").arg(target, save.errorString()));
        return false;
    }
    keepAttributes(s, target);
    return true;
}

bool FileOperation::copyLink(const QString &source, const QString &target) {
    // The link is copied as it is, relative or absolute, not what it
    // points to.
    QByteArray link(4096, '\0');
    const ssize_t length = ::readlink(QFile::encodeName(source).constData(), link.data(), link.size());
    if (length < 0) {
        fail(tr("Couldn't read the link %1: %2").arg(source, systemError()));
        return false;
    }
    link.truncate(length);
    const QByteArray path = QFile::encodeName(target);
    if (statOf(target).ok && ::unlink(path.constData()) != 0) {
        fail(tr("Couldn't replace %1: %2").arg(target, systemError()));
        return false;
    }
    if (::symlink(link.constData(), path.constData()) != 0) {
        fail(tr("Couldn't create the link %1: %2").arg(target, systemError()));
        return false;
    }
    return true;
}

void FileOperation::makeLink(const QString &source, const QString &folder) {
    const QString name = QFileInfo(source).fileName();
    startFile(source, 0);
    const Stat s = statOf(source);
    if (!s.ok) {
        fail(tr("%1 is no longer there.").arg(source));
        advance(1, name);
        return;
    }
    const QString from = QFileInfo(QFileInfo(source).path()).canonicalFilePath();
    const QString to = QFileInfo(folder).canonicalFilePath();
    const QString item = from == "/" ? from + name : from + '/' + name;
    QString linkName = from == to ? tr("Link to %1").arg(name) : name;
    if (statOf(to + '/' + linkName).ok)
        linkName = freeName(to, linkName);
    const QByteArray target = QFile::encodeName(to + '/' + linkName);
    int result = -1;
    switch (m_linkType) {
    case LinkType::Symbolic:
        result = ::symlink(QFile::encodeName(item).constData(), target.constData());
        break;
    case LinkType::Relative:
        result = ::symlink(QFile::encodeName(QDir(to).relativeFilePath(item)).constData(), target.constData());
        break;
    case LinkType::Hard:
        if (s.isDir()) {
            fail(tr("%1 is a folder, which can't have hard links.").arg(name));
            advance(1, name);
            return;
        }
        result = ::link(QFile::encodeName(item).constData(), target.constData());
        break;
    }
    const int error = errno;
    if (result == 0) {
        m_steps << LoggedStep::created(to + '/' + linkName);
        m_created << to + '/' + linkName;
    } else if (m_linkType == LinkType::Hard && error == EXDEV)
        fail(tr("%1 is on another drive, so it can't have a hard link here.").arg(name));
    else
        fail(tr("Couldn't create a link to %1: %2").arg(name, QString::fromLocal8Bit(std::strerror(error))));
    advance(1, name);
}

bool FileOperation::removeTree(const QString &path) {
    const Stat s = statOf(path);
    const QString name = QFileInfo(path).fileName();
    if (!s.isDir())
        startFile(path, 0);
    bool ok = true;
    if (s.isDir()) {
        for (const QString &child : entriesOf(path)) {
            if (!waitWhilePaused())
                return false;
            ok = removeTree(path + '/' + child) && ok;
        }
        if (ok && ::rmdir(QFile::encodeName(path).constData()) != 0) {
            fail(tr("Couldn't delete %1: %2").arg(path, systemError()));
            ok = false;
        }
    } else if (s.isFile() && !m_deleteConfirm.readOnlyWithoutAsking &&
               ::access(QFile::encodeName(path).constData(), W_OK) != 0 &&
               !confirmDelete(path, DeleteQuestion::Reason::ReadOnly)) {
        ok = false; // kept, so the folders above it stay too
    } else {
        ok = attempt([&] {
            if (::unlink(QFile::encodeName(path).constData()) == 0)
                return true;
            fail(tr("Couldn't delete %1: %2").arg(path, systemError()));
            return false;
        });
    }
    advance(1, name);
    return ok;
}

// Extracting (ARC-04). Each archive is planned from its index first: the
// folders are made and every name already taken is settled, so the
// questions all come before the wait. Then the archive is read through
// once, writing the files planned. Symbolic links are made last, so that
// nothing from the archive is ever written through one of its own links.

namespace {

// The permission bits new files don't get, read without changing them.
mode_t currentUmask() {
    QFile status(QStringLiteral("/proc/self/status"));
    if (status.open(QIODevice::ReadOnly))
        for (const QByteArray &line : status.readAll().split('\n'))
            if (line.startsWith("Umask:"))
                return mode_t(line.mid(6).trimmed().toUInt(nullptr, 8));
    return 022;
}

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
    if (d.ok && !d.isDir()) {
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
    if (!planned.files.isEmpty() && !m_cancelled) {
        Archives::Reader reader(archive, planned.files.keys(), &m_cancelled);
        const mode_t umask = currentUmask();
        while (!planned.files.isEmpty() && reader.next()) {
            if (!waitWhilePaused())
                break;
            const QString inner = reader.inner();
            const auto it = planned.files.constFind(inner);
            if (it == planned.files.cend() || reader.isDir())
                continue;
            const Planned::File file = *it;
            planned.files.erase(it);
            const QString display = archive + '/' + inner;
            const QString name = nameIn(inner);
            if (reader.isLink()) {
                startFile(display, 0);
                links.append({file.target, reader.linkTarget()});
                if (file.topLevel)
                    m_created << file.target;
                advance(0, name);
                continue;
            }
            if (const QString shared = reader.hardLinkTarget(); !shared.isEmpty()) {
                // The same contents as an item already written.
                startFile(display, 0);
                const QString from = written.value(shared);
                if (from.isEmpty()) {
                    fail(tr("Couldn't extract %1, as the item it shares its contents with wasn't.").arg(display));
                    continue;
                }
                const QByteArray to = QFile::encodeName(file.target);
                if (statOf(file.target).ok)
                    ::unlink(to.constData());
                if (::link(QFile::encodeName(from).constData(), to.constData()) != 0 &&
                    !QFile::copy(from, file.target)) {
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
        const QByteArray path = QFile::encodeName(target);
        if (statOf(target).ok)
            ::unlink(path.constData());
        if (::symlink(QFile::encodeName(pointsTo).constData(), path.constData()) != 0)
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
    QSaveFile save(target);
    QFile appendFile(target);
    QIODevice *out = &save;
    qint64 skip = 0;
    if (append) {
        out = &appendFile;
        if (!appendFile.open(QIODevice::WriteOnly | QIODevice::Append)) {
            fail(tr("Couldn't write %1: %2").arg(target, appendFile.errorString()));
            advance(size, name);
            return false;
        }
        skip = appendFile.size();
    } else {
        const QByteArray path = QFile::encodeName(target);
        const Stat t = statOf(target);
        if (t.isFile() && ::access(path.constData(), W_OK) != 0)
            ::chmod(path.constData(), (t.st.st_mode & 07777) | S_IWUSR);
        if (!save.open(QIODevice::WriteOnly)) {
            fail(tr("Couldn't write %1: %2").arg(target, save.errorString()));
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
            fail(tr("Couldn't write %1: %2").arg(target, out->errorString()));
            return stop(copied);
        }
        copied += got;
        m_fileDone = copied;
        advance(got, name);
    }
    if (append) {
        appendFile.close();
    } else if (!save.commit()) {
        fail(tr("Couldn't write %1: %2").arg(target, save.errorString()));
        return false;
    }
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
        if (add.second == path)
            return true;
    for (const QString &folder : r.newFolders)
        if (folder == path)
            return true;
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
        bool all = true;
        for (const QString &name : entriesOf(source))
            all = planAdd(archive, source + '/' + name, at + '/' + name, r) && all;
        return all;
    };

    QString target = inner;
    FileEntry existing;
    if (taken(target, &existing)) {
        if (s.isDir() && existing.isDir)
            return children(target); // folders merge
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

    const QFile::Permissions permissions = QFile::permissions(r.archive);
    QSaveFile save(r.archive);
    save.setDirectWriteFallback(false);
    if (!save.open(QIODevice::WriteOnly)) {
        fail(tr("Couldn't write %1: %2").arg(r.archive, save.errorString()));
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
        fail(tr("Couldn't write %1: %2").arg(r.archive, writer.error()));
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
            fail(tr("Couldn't write %1: %2").arg(r.archive, writer.error()));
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
                fail(tr("Couldn't write %1: %2").arg(r.archive, writer.error()));
                return false;
            }
            m_fileDone += got;
            advance(got, nameIn(inner));
        }
    };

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
                advance(isFile ? reader.size() : 0, {});
                continue;
            }
            QString hardLink;
            if (!reader.hardLinkTarget().isEmpty()) {
                hardLink = mappedPath(reader.hardLinkTarget(), r.remove, r.renames);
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
            fail(tr("Couldn't write %1: %2").arg(r.archive, writer.error()));
            return abandon();
        }
    }
    // Then what's new.
    for (const auto &add : r.adds)
        if (!addToArchive(writer, add.first, add.second, false))
            return abandon();
    if (!writer.close()) {
        fail(tr("Couldn't write %1: %2").arg(r.archive, writer.error()));
        return abandon();
    }
    if (m_cancelled)
        return abandon();
    if (!save.commit()) {
        fail(tr("Couldn't write %1: %2").arg(r.archive, save.errorString()));
        finish();
        return false;
    }
    QFile::setPermissions(r.archive, permissions);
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
    for (const QString &source : m_sources) {
        if (QString in; Archives::split(source, nullptr, &in) && !in.isEmpty()) {
            fail(tr("Items can't go straight from one archive into another yet. Copy them out first: %1").arg(source));
            continue;
        }
        if (isInside(archive, source)) {
            fail(tr("%1 can't go into an archive inside itself.").arg(source));
            continue;
        }
        const int before = int(r.adds.size());
        if (!planAdd(archive, source, joinIn(inner, QFileInfo(source).fileName()), r))
            continue;
        // A merged folder adds nothing of its own; it's there already.
        const QString at = r.adds.size() > before && r.adds.at(before).first == source
                               ? r.adds.at(before).second
                               : joinIn(inner, QFileInfo(source).fileName());
        placed.append({source, at});
    }
    if (m_cancelled || (r.adds.isEmpty() && r.remove.isEmpty() && r.renames.isEmpty()))
        return;
    if (!rewriteArchive(r))
        return;
    for (const auto &item : std::as_const(placed))
        m_created << archive + '/' + item.second;
    if (m_kind == Kind::Move) {
        // Only what went in whole leaves the disk.
        const qint64 done = m_done;
        for (const auto &item : std::as_const(placed))
            removeTree(item.first);
        m_done = done;
    }
}

void FileOperation::removeFromArchives() {
    QMap<QString, Rewrite> rewrites;
    for (const QString &source : m_sources) {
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
        Archives::entry(archive, inner, &found);
        if (!found) {
            fail(tr("%1 is no longer there.").arg(source));
            continue;
        }
        const QString copy = freeIn(archive, parentIn(inner), nameIn(inner), r);
        r.copies.insert(inner, copy);
        m_created << archive + '/' + copy;
    }
    if (r.copies.isEmpty() || !rewriteArchive(r))
        m_created.clear();
}
