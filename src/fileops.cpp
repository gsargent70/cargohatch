#include "fileops.h"
#include "splitjoin.h"

#include "archives.h"
#include "copynames.h"
#include "drives.h"
#include "filemodel.h"
#include "foldersize.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMimeDatabase>
#include <QSaveFile>
#include <QScopeGuard>
#include <QProcess>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QThread>
#include <QtEndian>

#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <linux/fs.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>

#include "fileops_p.h"

using namespace FileOpsDetail;

namespace {

constexpr char kAccessList[] = "system.posix_acl_access";
constexpr char kDefaultList[] = "system.posix_acl_default";

// What the group itself may do, by the access list `list`. With one, the
// group's place in the permissions holds the most anyone on the list may
// do, so without the list the group could be let in by mistake.
std::optional<mode_t> groupBits(const QByteArray &list) {
    // A version, then entries of a kind, what it may do, and who.
    struct Entry {
        quint16 tag, perm;
        quint32 id;
    };
    constexpr quint16 kGroup = 0x04, kMask = 0x10;
    std::optional<mode_t> group;
    mode_t mask = 7;
    for (qsizetype at = 4; at + qsizetype(sizeof(Entry)) <= list.size(); at += sizeof(Entry)) {
        const quint16 tag = qFromLittleEndian<quint16>(list.constData() + at);
        const quint16 perm = qFromLittleEndian<quint16>(list.constData() + at + 2);
        if (tag == kGroup)
            group = perm & 7;
        else if (tag == kMask)
            mask = perm & 7;
    }
    return group ? std::optional<mode_t>((*group & mask) << 3) : std::nullopt;
}

void keepNotes(const QByteArray &from, const QByteArray &to) {
    const ssize_t size = ::llistxattr(from.constData(), nullptr, 0);
    if (size <= 0)
        return;
    QByteArray names(size, '\0');
    const ssize_t length = ::llistxattr(from.constData(), names.data(), names.size());
    if (length <= 0)
        return;
    names.truncate(length);
    for (const QByteArray &name : names.split('\0')) {
        // The system's own are its business.
        if (!name.startsWith("user."))
            continue;
        if (const auto value = attribute(from, name.constData()))
            ::lsetxattr(to.constData(), name.constData(), value->constData(), value->size(), 0);
    }
}

std::atomic<int> s_settle{-1};

} // namespace

FileOpsDetail::Settle FileOpsDetail::settleFor(const QString &folder) {
    if (const int given = s_settle; given >= 0)
        return Settle(given);
    // A program between CargoHatch and the drive (NTFS, often) only passes
    // on being asked to wait for a file, not for the whole drive.
    const QByteArray type = QStorageInfo(folder).fileSystemType().toLower();
    if (FolderSize::isNetwork(folder) || type.startsWith("fuse") || type == "virtiofs" || type == "vboxsf")
        return Settle::EachFile;
    return Drives::ejectableMount(folder).isEmpty() ? Settle::Never : Settle::InBatches;
}

void FileOpsDetail::setSettle(std::optional<Settle> settle) {
    s_settle = settle ? int(*settle) : -1;
}

FileOpsDetail::Waits &FileOpsDetail::waits() {
    static Waits waits;
    return waits;
}

FileOpsDetail::NewFile::NewFile(const QString &target, bool safe)
    : m_target(target), m_safe(safe || statOf(target).ok), m_overLink(statOf(target).isLink()) {
    // QSaveFile always waits for the drive. A temporary file doesn't, but
    // can't take another's place, only a free one. QSaveFile writes through
    // a link, to the file it points to, so it isn't for those.
    if (m_safe && !m_overLink)
        m_file = std::make_unique<QSaveFile>(target);
    else
        m_file = std::make_unique<QTemporaryFile>(target + QStringLiteral(".XXXXXX"));
}

bool FileOpsDetail::NewFile::open() {
    if (m_safe && !m_overLink)
        return m_file->open(QIODevice::WriteOnly);
    if (!static_cast<QTemporaryFile *>(m_file.get())->open())
        return false;
    // Made for the user alone; a new file is for whoever usually may.
    static const mode_t masked = currentUmask();
    ::fchmod(m_file->handle(), 0666 & ~masked);
    return true;
}

bool FileOpsDetail::NewFile::commit() {
    if (m_safe)
        ++waits().files;
    if (m_safe && !m_overLink)
        return static_cast<QSaveFile *>(m_file.get())->commit();
    auto *file = static_cast<QTemporaryFile *>(m_file.get());
    if (m_overLink) {
        if (!file->flush() || ::fsync(file->handle()) != 0)
            return false;
        // Asking for its name gives it one, where it was made without.
        const QByteArray path = QFile::encodeName(file->fileName());
        if (path.isEmpty() || ::rename(path.constData(), QFile::encodeName(m_target).constData()) != 0)
            return false;
        file->setAutoRemove(false);
        file->close();
        return file->error() == QFileDevice::NoError;
    }
    if (!file->flush() || !file->rename(m_target))
        return false;
    file->setAutoRemove(false);
    file->close();
    return file->error() == QFileDevice::NoError;
}

bool FileOpsDetail::finishAppending(QFile &file, bool safe) {
    // The last of it is only written now, and the drive may be full.
    if (!file.flush() || (safe && ::fsync(file.handle()) != 0))
        return false;
    file.close();
    return file.error() == QFileDevice::NoError;
}

void FileOpsDetail::NewFile::cancelWriting() {
    if (m_safe && !m_overLink)
        static_cast<QSaveFile *>(m_file.get())->cancelWriting();
    // A temporary file goes by itself.
}

bool FileOpsDetail::putInPlace(const QString &target, const std::function<bool(const QByteArray &)> &make) {
    const QByteArray path = QFile::encodeName(target);
    if (!statOf(target).ok)
        return make(path);
    const QString folder = QFileInfo(target).path();
    for (int tries = 0; tries < 100; ++tries) {
        const QByteArray beside = QFile::encodeName(
            folder + QStringLiteral("/.cargohatch-%1").arg(QRandomGenerator::global()->generate(), 8, 16, QLatin1Char('0')));
        if (!make(beside)) {
            if (errno == EEXIST)
                continue;
            return false;
        }
        const bool placed = ::rename(beside.constData(), path.constData()) == 0;
        const int error = errno;
        // Still there if it failed, or if both were names of one file
        // already, when renaming does nothing.
        ::unlink(beside.constData());
        errno = error;
        return placed;
    }
    return false;
}

std::optional<QByteArray> FileOpsDetail::attribute(const QByteArray &path, const char *name) {
    // It can grow between asking and reading.
    for (int tries = 0; tries < 3; ++tries) {
        const ssize_t size = ::lgetxattr(path.constData(), name, nullptr, 0);
        if (size < 0)
            return std::nullopt;
        QByteArray value(size, '\0');
        const ssize_t length = size > 0 ? ::lgetxattr(path.constData(), name, value.data(), value.size()) : 0;
        if (length >= 0) {
            value.truncate(length);
            return value;
        }
        if (errno != ERANGE)
            return std::nullopt;
    }
    return std::nullopt;
}

void FileOpsDetail::keepAttributes(const QString &source, const Stat &from, const QString &to,
                                   const FileOperation::Keep &keep) {
    const QByteArray origin = QFile::encodeName(source);
    const QByteArray path = QFile::encodeName(to);
    const struct timespec times[2] = {from.st.st_atim, from.st.st_mtim};
    if (keep.owner) {
        // Only root can give files away; a group can be one of the user's.
        if (::lchown(path.constData(), from.st.st_uid, from.st.st_gid) != 0)
            (void)!::lchown(path.constData(), uid_t(-1), from.st.st_gid);
    }
    if (from.isLink()) {
        ::utimensat(AT_FDCWD, path.constData(), times, AT_SYMLINK_NOFOLLOW);
        return;
    }
    // While the file can still be written to.
    if (keep.notes)
        keepNotes(origin, path);
    mode_t mode = from.st.st_mode & 07777;
    const auto list = attribute(origin, kAccessList);
    bool listKept = false;
    if (keep.owner) {
        // What the new folder hands down gives way to what the item had.
        if (list)
            listKept = ::lsetxattr(path.constData(), kAccessList, list->constData(), list->size(), 0) == 0;
        else
            ::lremovexattr(path.constData(), kAccessList);
        if (from.isDir()) {
            if (const auto handed = attribute(origin, kDefaultList))
                ::lsetxattr(path.constData(), kDefaultList, handed->constData(), handed->size(), 0);
            else
                ::lremovexattr(path.constData(), kDefaultList);
        }
    }
    if (list && !listKept)
        if (const auto group = groupBits(*list))
            mode = (mode & ~mode_t(S_IRWXG)) | *group;
    // A program that runs as its owner or group mustn't run as another.
    const Stat made = statOf(to);
    if (!from.isDir() && made.ok) {
        if (made.st.st_uid != from.st.st_uid)
            mode &= ~mode_t(S_ISUID);
        if (made.st.st_gid != from.st.st_gid)
            mode &= ~mode_t(S_ISGID);
    }
    ::chmod(path.constData(), mode);
    ::utimensat(AT_FDCWD, path.constData(), times, AT_SYMLINK_NOFOLLOW);
}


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

namespace {

// Whether an update copies `s`, an item on its way to where `t` is or isn't.
// Folders that meet are gone into; a file that meets a folder is an error,
// for resolve() to say so.
bool updates(const UpdateRule &rule, const Stat &s, const Stat &t) {
    if (!t.ok)
        return rule.missing;
    if (s.isDir() || t.isDir())
        return true;
    return rule.replaces({s.isFile(), s.st.st_size, modified(s)}, {t.isFile(), t.st.st_size, modified(t)});
}

} // namespace

void FileOperation::tally(const QString &source, const QString &target, Tally *total) {
    if (!waitWhilePaused())
        return;
    const Stat s = statOf(source);
    if (!s.ok || (m_update && !updates(*m_update, s, statOf(target))))
        return;
    ++total->items;
    if (!s.isDir()) {
        ++total->files;
        total->bytes += s.isFile() ? s.st.st_size : 0;
    }
    if (m_counting && m_countClock.elapsed() > 100) {
        m_countClock.start();
        emit counting(m_kind == Kind::Delete ? total->items : total->files, total->bytes);
    }
    if (s.isDir())
        for (const QString &name : entriesOf(source))
            tally(source + '/' + name, target + '/' + name, total);
}

FileOperation::Tally FileOperation::countAll() {
    Tally total;
    m_counting = true;
    m_countClock.start();
    emit counting(0, 0);
    m_sourceBytes.fill(0, m_sources.size());
    for (int i = 0; i < m_sources.size(); ++i)
        if (!m_leftFull.contains(m_sources.at(i))) {
            const qint64 before = total.bytes;
            tally(QDir::cleanPath(m_sources.at(i)), targetOf(i), &total);
            m_sourceBytes[i] = total.bytes - before;
        }
    m_counting = false;
    return total;
}

namespace {
std::function<qint64(const QString &)> &freeSpaceProbe() {
    static std::function<qint64(const QString &)> probe;
    return probe;
}
} // namespace

void FileOperation::setFreeSpaceProbe(std::function<qint64(const QString &)> probe) {
    freeSpaceProbe() = std::move(probe);
}

bool FileOperation::roomToSpare() {
    if (!m_checkRoom || !m_roomResolver || m_unattended || !m_countFirst ||
        (m_kind != Kind::Copy && m_kind != Kind::Move))
        return true;
    struct Drive {
        QString folder;
        qint64 needed = 0;
    };
    QHash<dev_t, Drive> drives;
    QList<dev_t> order;
    for (int i = 0; i < m_sources.size() && i < m_sourceBytes.size(); ++i) {
        if (m_sourceBytes.at(i) <= 0)
            continue;
        // The nearest folder there is: Copy To can make new ones.
        QString folder = QFileInfo(targetOf(i)).path();
        while (!QFileInfo(folder).isDir() && folder.size() > 1)
            folder = QFileInfo(folder).path();
        struct stat to {}, from {};
        if (::stat(QFile::encodeName(folder).constData(), &to) != 0)
            continue;
        const bool sameDrive = ::lstat(QFile::encodeName(m_sources.at(i)).constData(), &from) == 0 &&
                               from.st_dev == to.st_dev;
        // A move on one drive only renames; a copy on a drive that clones
        // files (btrfs, XFS) shares what's in them (IDEA-48).
        if (sameDrive && m_kind == Kind::Move)
            continue;
        if (sameDrive) {
            const QByteArray type = QStorageInfo(folder).fileSystemType();
            if (type == "btrfs" || type == "xfs")
                continue;
        }
        if (!drives.contains(to.st_dev))
            order << to.st_dev;
        Drive &drive = drives[to.st_dev];
        if (drive.folder.isEmpty())
            drive.folder = folder;
        drive.needed += m_sourceBytes.at(i);
    }
    for (const dev_t device : std::as_const(order)) {
        const Drive &drive = drives.value(device);
        const QStorageInfo storage(drive.folder);
        const qint64 free = freeSpaceProbe() ? freeSpaceProbe()(drive.folder) : storage.bytesAvailable();
        if (free < 0 || drive.needed <= free)
            continue;
        RoomQuestion question;
        question.folder = drive.folder;
        question.drive = storage.displayName().isEmpty() ? storage.rootPath() : storage.displayName();
        question.needed = drive.needed;
        question.free = free;
        if (m_cancelled || !m_roomResolver(question))
            return false;
    }
    return true;
}

void FileOperation::passBy(const QString &source, const QString &target) {
    // With no total there's nothing to keep in step with.
    if (!m_countFirst)
        return;
    Tally left;
    tally(source, target, &left);
    advance(left.bytes, QFileInfo(source).fileName());
}

void FileOperation::leaveOut(qint64 bytes, const QString &name) {
    if (m_countFirst)
        advance(bytes, name);
}

QString FileOperation::targetOf(int i) const {
    const QString name = m_targetNames.value(i);
    return QDir::cleanPath(m_targets.isEmpty() ? m_destination : m_targets.value(i)) + '/' +
           (name.isEmpty() ? QFileInfo(QDir::cleanPath(m_sources.at(i))).fileName() : name);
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
    if (!m_clock.isValid() || m_clock.elapsed() > 50 || (m_total > 0 && m_done >= m_total)) {
        m_clock.start();
        emit progress(m_done, m_total, m_fileDone, m_fileSize, name);
    }
}

void FileOperation::startFile(const QString &path, qint64 size) {
    ++m_fileNumber;
    m_fileDone = 0;
    m_fileSize = size;
    if (!m_fileClock.isValid() || m_fileClock.elapsed() > 50 || m_fileNumber == 1 ||
        (m_files > 0 && m_fileNumber >= m_files)) {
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

FileOperation::FullFolders FileOperation::fullFoldersFromId(const QString &id) {
    return id == QLatin1String("leave")  ? FullFolders::Leave
           : id == QLatin1String("stop") ? FullFolders::Stop
                                         : FullFolders::Delete;
}

bool FileOperation::isFullFolder(const QString &path, QString *error) const {
    if (m_cancelled)
        return false;
    QString archive, inner;
    if (Archives::split(path, &archive, &inner) && !inner.isEmpty()) {
        bool found = false;
        const FileEntry entry = Archives::entry(archive, inner, &found);
        if (!found || !entry.isDir || entry.isLink)
            return false;
        const Archives::Listing listing = Archives::list(archive, inner);
        if (!listing.error.isEmpty())
            *error = listing.error;
        return std::any_of(listing.entries.cbegin(), listing.entries.cend(), [&](const FileEntry &e) {
            return !e.isDir || e.isLink || isFullFolder(path + '/' + e.name, error);
        });
    }
    if (!statOf(path).isDir())
        return false;
    // One at a time, as the first file settles it.
    DIR *folder = ::opendir(QFile::encodeName(path).constData());
    if (!folder) {
        *error = systemError();
        return false;
    }
    QStringList folders;
    bool full = false;
    while (const dirent *entry = ::readdir(folder)) {
        const QByteArray name = entry->d_name;
        if (name == "." || name == "..")
            continue;
        const QString child = path + '/' + QFile::decodeName(name);
        full = !statOf(child).isDir();
        if (full)
            break;
        folders << child;
    }
    ::closedir(folder);
    return full || std::any_of(folders.cbegin(), folders.cend(),
                               [&](const QString &child) { return isFullFolder(child, error); });
}

bool FileOperation::sortOutFullFolders() {
    if (m_fullFolders == FullFolders::Delete)
        return true;
    for (const QString &source : m_sources) {
        QString error;
        const bool full = isFullFolder(QDir::cleanPath(source), &error);
        if (m_cancelled)
            return false;
        if (!full && error.isEmpty())
            continue;
        const QString name = QFileInfo(source).fileName();
        if (!full) // it may have something in it, so it stays
            fail(tr("Couldn't read %1: %2").arg(source, error));
        else if (m_fullFolders == FullFolders::Stop)
            fail(tr("%1 isn't empty, so nothing was deleted.").arg(name));
        else
            m_skipped << tr("%1 isn't empty, so it was left.").arg(name);
        m_leftFull.insert(source);
        if (m_fullFolders == FullFolders::Stop)
            break;
    }
    m_leftEverything = !m_leftFull.isEmpty() &&
                       (m_fullFolders == FullFolders::Stop || m_leftFull.size() == m_sources.size());
    return !m_leftEverything;
}

void FileOperation::run() {
    m_settling.clear();
    m_unsettled.clear();
    m_settleClock.start();
    work();
    // Stopped or not: what was done is kept.
    settle(true);
}

bool FileOperation::mustBeSafe(const QString &folder) {
    // A moved file's original goes next, so it has to have arrived.
    if (m_kind == Kind::Move)
        return true;
    const quint64 drive = statOf(folder).st.st_dev;
    auto known = m_settling.constFind(drive);
    if (known == m_settling.cend())
        known = m_settling.insert(drive, int(settleFor(folder)));
    if (*known == int(Settle::InBatches))
        m_unsettled.insert(drive, folder);
    return *known == int(Settle::EachFile);
}

void FileOperation::settle(bool last) {
    // Often enough that the progress stays true, and little is lost when
    // the drive is pulled out.
    if (m_unsettled.isEmpty() || (!last && m_settleClock.elapsed() < 1000))
        return;
    const auto unsettled = std::exchange(m_unsettled, {});
    for (const QString &folder : unsettled) {
        const int fd = ::open(QFile::encodeName(folder).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        const bool ok = fd >= 0 && ::syncfs(fd) == 0;
        const QString reason = systemError();
        if (fd >= 0)
            ::close(fd);
        ++waits().drives;
        if (!ok)
            fail(tr("The last files copied to %1 may not be whole: %2").arg(folder, orGone(reason, folder + '/')));
    }
    m_settleClock.restart();
}

QString FileOperation::duplicateName(const QString &folder, const QString &name, bool isFolder) const {
    return CopyNames::duplicate(m_duplicateNames, name, isFolder, m_started,
                                [&](const QString &candidate) { return statOf(folder + '/' + candidate).ok; });
}

QStringList FileOperation::childrenOf(const QString &folder) {
    QStringList problems;
    const QStringList names = entriesOf(folder, &problems);
    for (const QString &problem : std::as_const(problems))
        fail(problem);
    return names;
}

void FileOperation::work() {
    m_started = QDateTime::currentDateTime();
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
    m_updated = 0;
    m_upToDate = 0;
    m_leftFull.clear();
    m_leftEverything = false;

    if (m_kind == Kind::Convert) {
        convertPictures();
        emit progress(m_done, m_total, 0, 0, {});
        return;
    }
    if (m_kind == Kind::Split || m_kind == Kind::Join) {
        if (m_kind == Kind::Split)
            splitFile();
        else
            joinFiles();
        emit progress(m_done, m_total, 0, 0, {});
        return;
    }
    if (m_kind == Kind::NewFolderInArchive || m_kind == Kind::DuplicateInArchive) {
        const ArchiveTurn turn(*this, archivesOf(m_sources));
        if (!turn.taken())
            return;
        if (m_kind == Kind::NewFolderInArchive)
            makeFoldersInArchive();
        else
            duplicateInArchive();
        emit progress(m_done, m_total, m_fileDone, m_fileSize, {});
        return;
    }
    if (m_kind == Kind::RenameInArchive) {
        const ArchiveTurn turn(*this, {m_renameArchive});
        if (!turn.taken())
            return;
        renameInArchive();
        emit progress(m_done, m_total, m_fileDone, m_fileSize, {});
        return;
    }
    // ARC-03: into an archive, or out of one.
    if (m_kind == Kind::Trash || m_kind == Kind::Delete) {
        if (!sortOutFullFolders())
            return;
        bool inside = false;
        for (const QString &source : m_sources)
            if (QString inner; Archives::split(source, nullptr, &inner) && !inner.isEmpty())
                inside = true;
        if (inside) {
            const ArchiveTurn turn(*this, archivesOf(m_sources));
            if (!turn.taken())
                return;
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
        // Held from before they're read, so what's taken out of the archive
        // is what came out of it.
        const ArchiveTurn turn(*this, archivesOf(m_sources));
        if (!turn.taken())
            return;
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
            const ArchiveTurn turn(*this, {archive});
            if (!turn.taken())
                return;
            addIntoArchive(archive, inner);
            emit progress(m_done, m_total, m_fileDone, m_fileSize, {});
            return;
        }
    }

    if (m_kind == Kind::Trash || m_kind == Kind::Delete) {
        // Going to the trash, each is one thing to do, whatever is in it.
        if (m_kind == Kind::Trash)
            m_files = int(m_sources.size() - m_leftFull.size());
        else if (m_countFirst)
            m_files = countAll().items;
        m_total = m_files;
        emit progress(0, m_total, 0, 0, {});
        for (const QString &source : m_sources) {
            if (!waitWhilePaused())
                break;
            if (m_leftFull.contains(source))
                continue;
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
                    if (m_countFirst) {
                        Tally kept;
                        tally(source, {}, &kept);
                        advance(kept.items, name);
                    }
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

    if (m_kind == Kind::Link) {
        m_total = m_files = int(m_sources.size());
    } else if (m_countFirst) {
        const Tally total = countAll();
        m_total = total.bytes;
        m_files = total.files;
    }
    emit progress(0, m_total, 0, 0, {});
    // Stopped while counting, or for want of room: nothing has been touched.
    if (!m_cancelled && !roomToSpare())
        m_cancelled = true;
    if (m_cancelled)
        return;

    // Each source's own folder (FIND-09), or the one destination.
    const bool targeted = !m_targets.isEmpty() && (m_kind == Kind::Copy || m_kind == Kind::Move);
    QStringList folders = targeted ? m_targets : QStringList{QDir::cleanPath(m_destination)};
    if (!m_duplicate) {
        folders.removeDuplicates();
        for (QString &folder : folders) {
            folder = QDir::cleanPath(folder);
            const Stat d = statOf(folder);
            // Nothing new is made when only what's there is updated.
            if (!d.ok && m_update && !m_update->missing)
                continue;
            // The topmost folder that's new stands for all of it when a
            // copy is undone, as for a folder copied whole. (A move puts
            // its files back, and leaves the empty folders.)
            QStringList fresh;
            if (m_intoNewFolder || (targeted && m_kind == Kind::Copy))
                for (QString at = folder; !statOf(at).ok && at.size() > 1; at = QFileInfo(at).path())
                    fresh << at;
            if (!d.ok && QDir().mkpath(folder)) {
                if (m_intoNewFolder) {
                    // Each on its own, outermost first, as what's moved in
                    // is noted too and goes back before they go.
                    for (auto it = fresh.crbegin(); it != fresh.crend(); ++it) {
                        m_steps << LoggedStep::created(*it);
                        m_steps.last().onlyIfEmpty = true;
                    }
                    fresh.clear();
                }
                if (!fresh.isEmpty() && !m_newFolders.contains(QFileInfo(fresh.last()).path()))
                    m_steps << LoggedStep::created(fresh.last());
                for (const QString &made : std::as_const(fresh))
                    m_newFolders.insert(made);
            } else if (!d.ok) {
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
                transfer(clean, folder, true, m_targetNames.value(i));
            continue;
        }
        transfer(clean, m_duplicate ? QFileInfo(clean).path() : destination, true);
    }
    // Nothing went into the folder made for it.
    while (!m_steps.isEmpty() && m_steps.last().onlyIfEmpty &&
           ::rmdir(QFile::encodeName(m_steps.last().to).constData()) == 0)
        m_steps.removeLast();
    emit progress(m_done, m_total, m_fileDone, m_fileSize, {});
}

bool FileOperation::pour(QFile &in, const QString &from, QFileDevice &out, const QString &to, qint64 most) {
    const QString name = QFileInfo(to).fileName();
    for (qint64 left = most; left > 0;) {
        if (!waitWhilePaused())
            return false;
        const QByteArray bytes = in.read(qMin(kChunk, left));
        if (bytes.isEmpty()) {
            if (in.error() == QFileDevice::NoError)
                fail(tr("%1 was changed by another program while it was being read.").arg(from));
            else
                fail(tr("Couldn't read %1: %2").arg(from, in.errorString()));
            return false;
        }
        if (out.write(bytes) != bytes.size()) {
            fail(tr("Couldn't write %1: %2").arg(to, writeError(out, to)));
            return false;
        }
        left -= bytes.size();
        m_fileDone += bytes.size();
        advance(bytes.size(), name);
    }
    return true;
}

void FileOperation::splitFile() {
    const QString source = QDir::cleanPath(m_sources.value(0));
    const Stat s = statOf(source);
    QFile in(source);
    if (!s.isFile() && !s.isLink()) {
        fail(tr("%1 isn't a file.").arg(source));
        return;
    }
    if (!in.open(QIODevice::ReadOnly)) {
        fail(tr("Couldn't read %1: %2").arg(source, in.errorString()));
        return;
    }
    struct ::stat before {};
    ::fstat(in.handle(), &before);
    const qint64 size = in.size(), parts = SplitJoin::partsFor(size, m_partBytes);
    const QString folder = QDir::cleanPath(m_destination.isEmpty() ? QFileInfo(source).path() : m_destination);
    if (parts < 2 || parts > SplitJoin::kMostParts) {
        fail(parts < 2 ? tr("%1 is no bigger than one part.").arg(source)
                       : tr("%1 would make more than %2 parts.").arg(source).arg(SplitJoin::kMostParts));
        return;
    }
    // All of them under one name, that no part of has been used.
    const QString name = QFileInfo(source).fileName();
    const QStringList there = QDir(folder).entryList(QDir::AllEntries | QDir::Hidden | QDir::System);
    QString stem = name;
    const auto taken = [&there](const QString &called) {
        for (const QString &other : there)
            if (SplitJoin::isPart(other) && other.startsWith(called + '.', Qt::CaseInsensitive) &&
                !other.mid(called.size() + 1).contains('.'))
                return true;
        return false;
    };
    for (int n = 2; taken(stem); ++n) {
        const int dot = name.lastIndexOf('.');
        stem = dot > 0 ? QStringLiteral("%1 (%2)%3").arg(name.left(dot)).arg(n).arg(name.mid(dot))
                       : QStringLiteral("%1 (%2)").arg(name).arg(n);
    }
    m_total = size;
    m_files = int(parts);
    emit progress(0, m_total, 0, 0, {});
    QStringList made;
    bool whole = true;
    for (int number = 1; number <= parts && whole; ++number) {
        const QString part = folder + '/' + SplitJoin::partName(stem, number);
        const qint64 bytes = qMin(m_partBytes, size - in.pos());
        startFile(part, bytes);
        NewFile save(part, mustBeSafe(folder));
        if (!save.open()) {
            fail(tr("Couldn't write %1: %2").arg(part, writeError(save.device(), part)));
            whole = false;
        } else if (!pour(in, source, save.device(), part, bytes)) {
            save.cancelWriting();
            whole = false;
        } else if (!save.commit()) {
            fail(tr("Couldn't write %1: %2").arg(part, writeError(save.device(), part)));
            whole = false;
        } else {
            made << part;
        }
    }
    // Parts of two different versions wouldn't make either.
    struct ::stat after {};
    if (whole && (::fstat(in.handle(), &after) != 0 || after.st_size != before.st_size ||
                  after.st_mtim.tv_sec != before.st_mtim.tv_sec || after.st_mtim.tv_nsec != before.st_mtim.tv_nsec)) {
        fail(tr("%1 was changed by another program while it was being read.").arg(source));
        whole = false;
    }
    if (!whole) {
        // Some of the parts are no use on their own.
        for (const QString &part : std::as_const(made))
            QFile::remove(part);
        return;
    }
    for (const QString &part : std::as_const(made)) {
        m_steps << LoggedStep::created(part);
        m_created << part;
    }
    settle();
}

void FileOperation::joinFiles() {
    qint64 total = 0;
    for (const QString &source : std::as_const(m_sources)) {
        const QFileInfo info(source);
        if (!info.isFile()) {
            fail(info.exists() ? tr("%1 isn't a file.").arg(source) : tr("%1 is no longer there.").arg(source));
            return;
        }
        total += info.size();
    }
    const QString folder = QDir::cleanPath(m_destination);
    QString target = folder + '/' + m_joinedName;
    if (statOf(target).ok)
        target = folder + '/' + freeName(folder, m_joinedName);
    m_total = total;
    m_files = int(m_sources.size());
    emit progress(0, m_total, 0, 0, {});
    NewFile save(target, true);
    if (!save.open()) {
        fail(tr("Couldn't write %1: %2").arg(target, writeError(save.device(), target)));
        return;
    }
    for (const QString &source : std::as_const(m_sources)) {
        QFile in(source);
        const bool opened = in.open(QIODevice::ReadOnly);
        startFile(source, opened ? in.size() : 0);
        if (!opened)
            fail(tr("Couldn't read %1: %2").arg(source, in.errorString()));
        if (!opened || !pour(in, source, save.device(), target, in.size())) {
            save.cancelWriting();
            return;
        }
    }
    // Made by something else meanwhile: it isn't to be written over.
    if (statOf(target).ok || !save.commit()) {
        fail(tr("Couldn't write %1: %2").arg(target, statOf(target).ok ? tr("the name was taken meanwhile") : writeError(save.device(), target)));
        save.cancelWriting();
        return;
    }
    m_steps << LoggedStep::created(target);
    m_created << target;
    settle();
}

void FileOperation::convertPictures() {
    m_total = m_files = int(m_sources.size());
    emit progress(0, m_total, 0, 0, {});
    QTemporaryDir scratch;
    if (!scratch.isValid()) {
        fail(scratch.errorString());
        return;
    }
    if (const QString to = QDir::cleanPath(m_destination); !m_destination.isEmpty() && !statOf(to).ok) {
        if (!QDir().mkpath(to)) {
            fail(tr("Couldn't create the folder %1.").arg(to));
            return;
        }
        m_steps << LoggedStep::created(to);
        m_steps.last().onlyIfEmpty = true;
    }
    for (int i = 0; i < m_sources.size(); ++i) {
        if (!waitWhilePaused())
            break;
        const QString clean = QDir::cleanPath(m_sources.at(i));
        const QString folder = m_destination.isEmpty() ? QFileInfo(clean).path() : QDir::cleanPath(m_destination);
        startFile(clean, 0);
        attempt([&] { return convertPicture(clean, folder, m_targetNames.value(i), scratch.path()); });
        advance(1, QFileInfo(clean).fileName());
    }
}

bool FileOperation::convertPicture(const QString &source, const QString &folder, const QString &as, const QString &scratch) {
    // False only for what trying again could put right, such as a full
    // drive: for the rest, one message at the end is enough.
    const Stat s = statOf(source);
    const QString name = QFileInfo(source).fileName();
    const bool replace = m_conversion.replace;
    if (!s.ok) {
        fail(tr("%1 is no longer there.").arg(source));
        return true;
    }
    if (replace && s.isLink()) {
        fail(tr("%1 is a link, so it wasn't replaced.").arg(name));
        return true;
    }
    if (replace && ImageConvert::hasSeveral(source)) {
        fail(tr("%1 holds more than one picture, and only the first would be kept, so it wasn't replaced.").arg(name));
        return true;
    }

    const ImageConvert::Loss loss = replace ? ImageConvert::lossOf(source, m_conversion) : ImageConvert::Loss::Nothing;
    if (loss == ImageConvert::Loss::Video) {
        fail(tr("%1 holds a video or something else besides its picture, which would be lost, so it wasn't replaced.").arg(name));
        return true;
    }

    // Made before anything that's there is touched.
    QString made;
    const auto tidy = qScopeGuard([&made] {
        if (!made.isEmpty())
            QFile::remove(made);
    });
    QString warning;
    const auto make = [&] {
        if (!made.isEmpty())
            return true;
        QString error;
        made = ImageConvert::make(source, m_conversion, scratch, &error, &warning, [this] { return bool(m_cancelled); });
        if (m_cancelled)
            return false;
        if (made.isEmpty()) {
            fail(error);
            return false;
        }
        // What it says about itself mustn't go with the original.
        if (!warning.isEmpty() && replace) {
            fail(tr("%1 was left as it was, because its details couldn't be kept: %2").arg(name, warning));
            return false;
        }
        return true;
    };

    QString target = folder + '/' + (as.isEmpty() ? ImageConvert::nameFor(source, m_conversion) : as);
    const Stat t = statOf(target);
    // The same file, even where "A.JPG" and "A.jpg" are one.
    const bool itself = t.ok && t.st.st_dev == s.st.st_dev && t.st.st_ino == s.st.st_ino &&
                        target.compare(source, Qt::CaseInsensitive) == 0;
    const auto useFreeName = [&] { target = folder + '/' + freeName(folder, QFileInfo(target).fileName()); };
    if (itself && !replace) {
        useFreeName();
    } else if (t.ok && !itself && !as.isEmpty()) {
        if (t.isDir()) {
            fail(tr("Couldn't replace the folder %1 with a file.").arg(target));
            return true;
        }
    } else if (t.ok && !itself) {
        bool append = false;
        // Of a link, what it goes to: that may be one of these pictures.
        struct stat there = t.st;
        if (t.isLink())
            ::stat(QFile::encodeName(target).constData(), &there);
        const auto isThere = [&](const QString &path) {
            // A folder of thousands isn't looked at again for each.
            if (!t.isLink() && QFileInfo(path).fileName().compare(QFileInfo(target).fileName(), Qt::CaseInsensitive) != 0)
                return false;
            struct stat other {};
            return ::stat(QFile::encodeName(path).constData(), &other) == 0 && other.st_dev == there.st_dev &&
                   other.st_ino == there.st_ino;
        };
        // "a.png" and "a.bmp" both become "a.jpg": one never takes the
        // place of the other. Nor does it take that of one still to be
        // converted, which would be lost, and not even in the trash.
        if (std::any_of(m_sources.cbegin(), m_sources.cend(), isThere) || std::any_of(m_created.cbegin(), m_created.cend(), isThere))
            useFreeName();
        else if (m_policy != WhenExists::Skip && !make())
            return !m_cancelled;
        else if (!resolve(source, &target, &append))
            return true;
    }
    if (!make())
        return !m_cancelled;

    // In its own place, the original goes first; otherwise once the new one
    // is there.
    QString original = source;
    const auto trash = [&](const QString &path) {
        QString inTrash;
        if (!QFile::moveToTrash(path, &inTrash)) {
            fail(tr("Couldn't move %1 to the trash. The trash may not be available on this drive.")
                     .arg(QFileInfo(path).fileName()));
            return false;
        }
        m_steps << LoggedStep::trashed(path, inTrash);
        if (path == source)
            original = inTrash;
        return true;
    };
    // A link in the way goes itself: written through it, the picture would
    // land on whatever it points to.
    const Stat old = statOf(target);
    const bool overLink = old.isLink() && as.isEmpty();
    if (old.isLink() && !as.isEmpty() && !trash(target))
        return false;
    if (overLink && !QFile::remove(target)) {
        fail(tr("Couldn't write %1: %2").arg(target, systemError()));
        return false;
    }
    // Replacing a read-only file has been agreed to by now (see copyFile).
    if (!itself && as.isEmpty() && old.isFile() && ::access(QFile::encodeName(target).constData(), W_OK) != 0)
        ::chmod(QFile::encodeName(target).constData(), (old.st.st_mode & 07777) | S_IWUSR);

    QFile in(made);
    NewFile save(target, replace || mustBeSafe(folder));
    if (!in.open(QIODevice::ReadOnly) || !save.open()) {
        fail(tr("Couldn't write %1: %2").arg(target, writeError(save.device(), target)));
        return false;
    }
    while (!in.atEnd()) {
        const QByteArray part = in.read(kChunk);
        if (part.isEmpty() || save.device().write(part) != part.size()) {
            fail(tr("Couldn't write %1: %2").arg(target, writeError(save.device(), target)));
            save.cancelWriting();
            return false;
        }
    }

    // Not over a change made meanwhile by another program.
    const Stat now = statOf(source);
    if (replace && (!now.ok || now.st.st_ino != s.st.st_ino || now.st.st_size != s.st.st_size ||
                    now.st.st_mtim.tv_sec != s.st.st_mtim.tv_sec || now.st.st_mtim.tv_nsec != s.st.st_mtim.tv_nsec)) {
        fail(tr("%1 was changed by another program, so it was left alone.").arg(name));
        save.cancelWriting();
        return true;
    }
    const bool clears = (itself && replace) || (!itself && !as.isEmpty() && statOf(target).ok);
    if (clears && !trash(itself ? source : target)) {
        save.cancelWriting();
        return false;
    }
    const bool existed = overLink || statOf(target).ok;
    if (!save.commit()) {
        fail(tr("Couldn't write %1: %2").arg(target, writeError(save.device(), target)));
        if (clears) {
            QList<LoggedStep> back;
            OperationLog::invert({m_steps.takeLast()}, &back, &m_errors);
        }
        return false;
    }
    keepAttributes(original, s, target, replace ? Keep{true, true} : m_keep);
    if (!m_conversion.keepDate)
        ::utimensat(AT_FDCWD, QFile::encodeName(target).constData(), nullptr, 0);
    m_steps << (existed ? LoggedStep::replaced(target) : LoggedStep::created(target));
    m_created << target;
    settle();
    if (!warning.isEmpty())
        m_skipped << tr("%1 lost its details, such as the date taken: %2").arg(name, warning);
    if (loss == ImageConvert::Loss::Hdr)
        m_skipped << tr("%1 lost what makes it brighter on an HDR screen. The original is in the trash.").arg(name);
    // A failure here isn't one to try the whole picture again for.
    if (replace && !itself)
        trash(source);
    return true;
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
    if (!m_update && m_skipIdentical && m_kind != Kind::Convert && !c.sourceIsDir && !c.targetIsDir && t.isFile() && c.sourceSize == c.targetSize &&
        c.sourceModified.isValid() && qAbs(c.sourceModified.msecsTo(c.targetModified)) <= 2000)
        return false;

    WhenExists action = m_policy;
    QString newName;
    bool asked = false;
    // Two folders merge unless the user wants to be asked first.
    if (folders)
        action = m_askMerge && !m_mergeForAll ? WhenExists::Ask : m_mergeAction;
    // An update has chosen its files already, so there's nothing to ask.
    if (m_update)
        action = WhenExists::Replace;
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
        // A new picture isn't the rest of an old one.
        if (m_kind == Kind::Convert) {
            *target = folder + '/' + freeName(folder, name);
            return true;
        }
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

void FileOperation::transfer(const QString &source, const QString &folder, bool topLevel, const QString &as) {
    if (!waitWhilePaused())
        return;
    const Stat s = statOf(source);
    const QString name = QFileInfo(source).fileName();
    if (!s.ok) {
        fail(tr("%1 is no longer there.").arg(source));
        return;
    }
    const qint64 size = s.isFile() ? s.st.st_size : 0;
    QString target = folder + '/' + (as.isEmpty() ? name : as);
    if (m_duplicate && topLevel)
        target = folder + '/' + duplicateName(folder, name, s.isDir());

    // The same item, perhaps by another way there. Between two mounts of one
    // drive a move would copy it onto itself, and then remove the only one.
    const auto isItself = [&] { return target == source || isSameItem(source, s, target, statOf(target)); };
    if (m_kind == Kind::Copy && m_copyOntoItself && isItself())
        target = folder + '/' + duplicateName(folder, name, s.isDir());
    if (isItself()) {
        // Moving something to where it already is does nothing.
        if (m_kind == Kind::Copy)
            fail(tr("%1 is already in %2.").arg(name, folder));
        passBy(source, target);
        return;
    }
    // Text alone doesn't say: the way there may be through a link.
    if (topLevel)
        m_madeHere.clear();
    if (s.isDir() && (isInside(target, source) || (topLevel && isWithin(QFileInfo(target).path(), s)) ||
                      m_madeHere.contains({s.st.st_dev, s.st.st_ino}))) {
        fail(tr("Couldn't put the folder %1 inside itself.").arg(name));
        passBy(source, target);
        return;
    }

    const Stat t = statOf(target);
    if (m_update && !updates(*m_update, s, t)) {
        if (t.ok)
            ++m_upToDate;
        return;
    }
    bool append = false;
    if (t.ok && s.isDir() && t.isDir()) {
        if (!resolve(source, &target, &append)) {
            passBy(source, target);
            return;
        }
        // Still taken: the answer was to merge (rather than a new name or
        // moving the old folder away).
        if (append && statOf(target).isDir()) {
            // Folders merge, and their contents follow the policy.
            const int failuresBefore = int(m_errors.size());
            for (const QString &child : childrenOf(source))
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
            passBy(source, target);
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
        // Two names of one file (hard links): renaming one to the other
        // does nothing, by design, so the old name is taken away after.
        // Not a name in other capitals, which may be the only one.
        const Stat there = statOf(target);
        const bool otherName =
            there.ok && !s.isDir() && s.st.st_nlink > 1 && there.st.st_dev == s.st.st_dev && there.st.st_ino == s.st.st_ino &&
            target.compare(source, Qt::CaseInsensitive) != 0;
        attempt([&] {
            if (::rename(QFile::encodeName(source).constData(), QFile::encodeName(target).constData()) == 0) {
                if (otherName && statOf(source).ok && ::unlink(QFile::encodeName(source).constData()) != 0) {
                    fail(tr("Couldn't remove %1 after moving it: %2").arg(source, systemError()));
                    return false;
                }
                return renamed = true;
            }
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
            if (s.isDir() && m_countFirst) {
                Tally moved;
                tally(target, {}, &moved);
                m_fileNumber += moved.files;
                advance(moved.bytes, name);
            } else {
                m_fileNumber += s.isDir() ? 1 : 0;
                advance(size, name);
            }
            if (topLevel)
                m_created << target;
            return;
        }
        if (!otherDrive) {
            passBy(source, target);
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
            passBy(source, target);
            return;
        }
        if (fresh) {
            m_newFolders.insert(target);
            // Met again among what's being copied (by a drive mounted
            // inside itself, say), it would go round for ever.
            if (const Stat made = statOf(target); made.ok)
                m_madeHere.insert({made.st.st_dev, made.st.st_ino});
            if (logged && m_kind == Kind::Copy)
                m_steps << LoggedStep::created(target);
        }
        const int failuresBefore = int(m_errors.size());
        for (const QString &child : childrenOf(source))
            transfer(source + '/' + child, target, false);
        // A folder that turned up meanwhile is someone else's: its owner
        // and access lists stay as they are.
        Keep keep = m_kind == Kind::Move ? Keep{true, true} : m_keep;
        if (!fresh)
            keep.owner = false;
        keepAttributes(source, s, target, keep);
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
        leaveOut(size, name);
        return;
    }

    if (ok && m_update)
        ++m_updated;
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
        leaveOut(s.st.st_size, name);
        return false;
    }

    // A new or replaced file is written beside the target and renamed into
    // place at the end, so a failed copy never leaves half a file behind
    // or destroys the one it was replacing.
    const bool safe = mustBeSafe(QFileInfo(target).path());
    NewFile save(target, safe);
    QFile appendFile(target);
    QIODevice *out = &save.device();
    qint64 skipped = 0;
    if (append) {
        out = &appendFile;
        if (!appendFile.open(QIODevice::WriteOnly | QIODevice::Append)) {
            fail(tr("Couldn't write %1: %2").arg(target, writeError(appendFile, target)));
            leaveOut(s.st.st_size, name);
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
    if (!append && !save.open()) {
        fail(tr("Couldn't write %1: %2").arg(target, writeError(save.device(), target)));
        leaveOut(s.st.st_size, name);
        return false;
    }

    // COPY-05: the empty stretches of a sparse file (a disk image, say)
    // take no room on the drive, and don't in the copy either. They're
    // looked for on a handle of their own, so as not to move `in`.
    const qint64 size = s.st.st_size;
    QFile map(source);
    bool sparse = !append && qint64(s.st.st_blocks) * 512 < size && map.open(QIODevice::ReadOnly | QIODevice::Unbuffered);
    qint64 dataEnd = 0;

    QByteArray buffer;
    qint64 copied = skipped;
    m_fileDone = skipped;
    // IDEA-48: on drives that can (btrfs, XFS), the copy shares what's in
    // the file until one of them changes, and is there at once.
    if (!append && size > 0 && ::ioctl(save.device().handle(), FICLONE, in.handle()) == 0) {
        copied = size;
        m_fileDone = size;
        in.seek(in.size());
        advance(size, name);
    }
    while (!in.atEnd()) {
        waitWhilePaused();
        if (m_skipCurrent.exchange(false) && !m_cancelled) {
            if (!append)
                save.cancelWriting();
            m_skipped << tr("%1 was skipped part way through.").arg(source);
            leaveOut(s.st.st_size - copied, name);
            return false;
        }
        if (m_cancelled) {
            if (!append)
                save.cancelWriting();
            leaveOut(s.st.st_size - copied, name);
            return false;
        }
        // Past the size it had when the copy began (it's growing): what's
        // left is copied as it is, as looking for emptiness there finds
        // none and would go round for ever.
        if (sparse && copied >= size)
            sparse = false;
        if (sparse && copied >= dataEnd) {
            qint64 data = ::lseek(map.handle(), copied, SEEK_DATA);
            if (data < 0 && errno == ENXIO)
                data = size; // nothing but emptiness to the end
            if (data < copied) {
                sparse = false; // the drive can't say
            } else {
                dataEnd = data < size ? ::lseek(map.handle(), data, SEEK_HOLE) : size;
                if (dataEnd <= data)
                    dataEnd = size;
            }
            if (sparse && data > copied) {
                if (!in.seek(data) || !(data < size ? save.device().seek(data) : save.device().resize(size))) {
                    fail(tr("Couldn't write %1: %2").arg(target, writeError(save.device(), target)));
                    save.cancelWriting();
                    leaveOut(size - copied, name);
                    return false;
                }
                advance(data - copied, name);
                copied = data;
                m_fileDone = copied;
                continue;
            }
        }
        buffer = in.read(sparse ? qMin(kChunk, dataEnd - copied) : kChunk);
        if (buffer.isEmpty() && in.error() != QFile::NoError) {
            fail(tr("Couldn't read %1: %2").arg(source, in.errorString()));
            if (!append)
                save.cancelWriting();
            leaveOut(s.st.st_size - copied, name);
            return false;
        }
        if (out->write(buffer) != buffer.size()) {
            fail(tr("Couldn't write %1: %2").arg(target, writeError(*out, target)));
            if (!append)
                save.cancelWriting();
            leaveOut(s.st.st_size - copied, name);
            return false;
        }
        copied += buffer.size();
        m_fileDone = copied;
        advance(buffer.size(), name);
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
    keepAttributes(source, s, target, m_kind == Kind::Move ? Keep{true, true} : m_keep);
    settle();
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
    if (!putInPlace(target, [&](const QByteArray &path) { return ::symlink(link.constData(), path.constData()) == 0; })) {
        fail(tr("Couldn't create the link %1: %2").arg(target, systemError()));
        return false;
    }
    keepAttributes(source, statOf(source), target, m_kind == Kind::Move ? Keep{true, true} : m_keep);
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
