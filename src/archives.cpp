#include "archives.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMimeDatabase>
#include <QMutex>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <archive.h>
#include <archive_entry.h>

#include <memory>

namespace Archives {

namespace {

QString tr(const char *text) {
    return QCoreApplication::translate("Archives", text);
}

// Everything in one archive, by folder.
struct Index {
    QDateTime modified;
    qint64 size = -1;
    // Each folder's items; "" is the top level.
    QHash<QString, QList<FileEntry>> folders;
    // Every item, by its path inside.
    QHash<QString, FileEntry> items;
    QSet<QString> encrypted;
    QString error;
};

QMutex cacheLock;
// The last few archives looked at, most recent last.
QList<QString> recent;
QHash<QString, std::shared_ptr<const Index>> cache;
constexpr int kKept = 4;

// A name inside an archive as a clean relative path, or empty for one to
// leave out: the top folder itself, and anything climbing out with "..".
QString clean(const QString &raw) {
    QStringList parts;
    for (const QString &part : raw.split('/', Qt::SkipEmptyParts)) {
        if (part == QLatin1String("."))
            continue;
        if (part == QLatin1String(".."))
            return {};
        parts << part;
    }
    return parts.join('/');
}

QString entryName(archive_entry *e) {
    if (const char *utf8 = archive_entry_pathname_utf8(e))
        return QString::fromUtf8(utf8);
    const char *name = archive_entry_pathname(e);
    return name ? QFile::decodeName(name) : QString();
}

QFile::Permissions permissionsOf(mode_t mode) {
    QFile::Permissions p;
    if (mode & 0400)
        p |= QFile::ReadOwner | QFile::ReadUser;
    if (mode & 0200)
        p |= QFile::WriteOwner | QFile::WriteUser;
    if (mode & 0100)
        p |= QFile::ExeOwner | QFile::ExeUser;
    if (mode & 0040)
        p |= QFile::ReadGroup;
    if (mode & 0020)
        p |= QFile::WriteGroup;
    if (mode & 0010)
        p |= QFile::ExeGroup;
    if (mode & 0004)
        p |= QFile::ReadOther;
    if (mode & 0002)
        p |= QFile::WriteOther;
    if (mode & 0001)
        p |= QFile::ExeOther;
    return p;
}

QString parentOf(const QString &path) {
    const int slash = int(path.lastIndexOf('/'));
    return slash < 0 ? QString() : path.left(slash);
}

QString nameOf(const QString &path) {
    return path.mid(path.lastIndexOf('/') + 1);
}

// Opens `path` for reading with every format and filter libarchive has;
// `opened` says whether that worked. Trying the formats can leave a
// message behind even when one of them fits, so only the result counts.
archive *openArchive(const QString &path, bool *opened) {
    archive *a = archive_read_new();
    archive_read_support_filter_all(a);
    archive_read_support_format_all(a);
    *opened = archive_read_open_filename(a, QFile::encodeName(path).constData(), 64 * 1024) == ARCHIVE_OK;
    return a;
}

QString describe(archive *a, const QString &archivePath) {
    const QString name = QFileInfo(archivePath).fileName();
    const char *why = archive_error_string(a);
    const QString reason = why ? QString::fromUtf8(why) : QString();
    if (reason.contains(QLatin1String("encrypted"), Qt::CaseInsensitive))
        return tr("%1 is protected by a password, and CargoHatch can't open those yet.").arg(name);
    if (reason.isEmpty())
        return tr("%1 can't be read as an archive.").arg(name);
    return tr("%1 can't be read as an archive: %2").arg(name, reason);
}

std::shared_ptr<const Index> build(const QString &path, const QFileInfo &info) {
    auto index = std::make_shared<Index>();
    index->modified = info.lastModified();
    index->size = info.size();
    QMimeDatabase mimes;
    bool opened = false;
    archive *a = openArchive(path, &opened);
    bool failed = !opened;
    archive_entry *e = nullptr;
    while (!failed) {
        const int status = archive_read_next_header(a, &e);
        if (status == ARCHIVE_EOF)
            break;
        if (status < ARCHIVE_WARN) {
            failed = true;
            break;
        }
        const QString inner = clean(entryName(e));
        if (!inner.isEmpty()) {
            FileEntry f;
            f.name = nameOf(inner);
            const mode_t type = archive_entry_filetype(e);
            f.isDir = type == AE_IFDIR;
            f.isLink = type == AE_IFLNK;
            f.isHidden = f.name.startsWith('.');
            f.size = f.isDir || !archive_entry_size_is_set(e) ? 0 : archive_entry_size(e);
            if (archive_entry_mtime_is_set(e))
                f.modified = QDateTime::fromMSecsSinceEpoch(qint64(archive_entry_mtime(e)) * 1000 +
                                                            archive_entry_mtime_nsec(e) / 1000000);
            if (archive_entry_birthtime_is_set(e))
                f.created = QDateTime::fromSecsSinceEpoch(archive_entry_birthtime(e));
            if (archive_entry_atime_is_set(e))
                f.accessed = QDateTime::fromSecsSinceEpoch(archive_entry_atime(e));
            f.permissions = permissionsOf(archive_entry_perm(e));
            f.ownerId = uint(archive_entry_uid(e));
            f.groupId = uint(archive_entry_gid(e));
            if (f.isLink) {
                const char *target = archive_entry_symlink_utf8(e);
                f.linkTarget = target ? QString::fromUtf8(target) : QString();
            }
            f.mimeName = f.isDir ? QStringLiteral("inode/directory")
                                 : mimes.mimeTypeForFile(f.name, QMimeDatabase::MatchExtension).name();
            if (archive_entry_is_encrypted(e))
                index->encrypted.insert(inner);
            index->items.insert(inner, f);
        }
        archive_read_data_skip(a);
    }
    if (failed)
        index->error = describe(a, path);
    archive_read_free(a);

    // Many archives name only their files: the folders above them are there
    // all the same.
    const QStringList paths = index->items.keys();
    for (const QString &inner : paths) {
        for (QString parent = parentOf(inner); !parent.isEmpty(); parent = parentOf(parent)) {
            if (index->items.contains(parent))
                break;
            FileEntry f;
            f.name = nameOf(parent);
            f.isDir = true;
            f.isHidden = f.name.startsWith('.');
            f.mimeName = QStringLiteral("inode/directory");
            f.permissions = QFile::ReadOwner | QFile::ExeOwner | QFile::ReadUser | QFile::ExeUser;
            index->items.insert(parent, f);
        }
    }
    index->folders.insert(QString(), {});
    for (auto it = index->items.cbegin(); it != index->items.cend(); ++it) {
        if (it.value().isDir)
            index->folders[it.key()]; // a folder, even an empty one
        index->folders[parentOf(it.key())].append(it.value());
    }
    return index;
}

std::shared_ptr<const Index> indexOf(const QString &path) {
    const QFileInfo info(path);
    {
        QMutexLocker locker(&cacheLock);
        auto found = cache.constFind(path);
        if (found != cache.cend() && (*found)->size == info.size() && (*found)->modified == info.lastModified()) {
            recent.removeAll(path);
            recent.append(path);
            return *found;
        }
    }
    // Read outside the lock: a big archive mustn't hold up another one.
    std::shared_ptr<const Index> index = build(path, info);
    QMutexLocker locker(&cacheLock);
    cache.insert(path, index);
    recent.removeAll(path);
    recent.append(path);
    while (recent.size() > kKept)
        cache.remove(recent.takeFirst());
    return index;
}

} // namespace

bool isArchiveType(const QString &mimeName) {
    static const QSet<QString> types{
        "application/zip",
        "application/x-7z-compressed",
        "application/vnd.rar",
        "application/x-rar",
        "application/x-rar-compressed",
        "application/x-tar",
        "application/x-ustar",
        "application/x-compressed-tar",
        "application/x-bzip-compressed-tar",
        "application/x-bzip1-compressed-tar",
        "application/x-bzip2-compressed-tar",
        "application/x-xz-compressed-tar",
        "application/x-zstd-compressed-tar",
        "application/x-lzma-compressed-tar",
        "application/x-lz4-compressed-tar",
        "application/x-lzip-compressed-tar",
        "application/x-tarz",
        "application/vnd.efi.iso",
        "application/x-cd-image",
        "application/x-iso9660-image",
        "application/x-cpio",
        "application/x-cpio-compressed",
        "application/vnd.ms-cab-compressed",
        "application/x-lha",
        "application/x-lzh-compressed",
        "application/x-xar",
    };
    return types.contains(mimeName);
}

bool isArchive(const QString &path) {
    return isArchiveType(QMimeDatabase().mimeTypeForFile(path).name());
}

bool split(const QString &path, QString *archivePath, QString *inner) {
    if (!path.startsWith('/'))
        return false;
    const QString full = QDir::cleanPath(path);
    // The deepest part of the path that's on the disk decides.
    for (QString at = full; at.size() > 1; at = parentOf(at)) {
        const QFileInfo info(at);
        if (!info.exists())
            continue;
        if (!info.isFile() || !isArchive(at))
            return false;
        if (archivePath)
            *archivePath = at;
        if (inner)
            *inner = full.mid(at.size() + 1);
        return true;
    }
    return false;
}

Listing list(const QString &archivePath, const QString &inner) {
    Listing listing;
    const std::shared_ptr<const Index> index = indexOf(archivePath);
    const QString at = clean(inner);
    const auto folder = index->folders.constFind(at);
    if (folder != index->folders.cend()) {
        listing.entries = *folder;
        listing.error = index->error;
        return listing;
    }
    const QString name = QFileInfo(archivePath).fileName();
    if (!index->error.isEmpty())
        listing.error = index->error;
    else if (index->items.contains(at))
        listing.error = tr("%1 is a file in %2, not a folder.").arg(at, name);
    else
        listing.error = tr("%1 isn't in %2.").arg(at, name);
    return listing;
}

FileEntry entry(const QString &archivePath, const QString &inner, bool *found, QString *error) {
    const std::shared_ptr<const Index> index = indexOf(archivePath);
    const auto item = index->items.constFind(clean(inner));
    if (found)
        *found = item != index->items.cend();
    if (error)
        *error = index->error;
    return item != index->items.cend() ? *item : FileEntry();
}

QByteArray read(const QString &archivePath, const QString &inner, qint64 maxBytes, QString *error, bool *whole) {
    QByteArray data;
    if (whole)
        *whole = false;
    const QString wanted = clean(inner);
    const QString name = nameOf(wanted);
    {
        const std::shared_ptr<const Index> index = indexOf(archivePath);
        if (index->encrypted.contains(wanted)) {
            if (error)
                *error = tr("%1 is protected by a password, and CargoHatch can't open those yet.").arg(name);
            return data;
        }
    }
    bool opened = false;
    archive *a = openArchive(archivePath, &opened);
    archive_entry *e = nullptr;
    bool found = false;
    bool failed = !opened;
    while (!failed) {
        const int status = archive_read_next_header(a, &e);
        if (status == ARCHIVE_EOF)
            break;
        if (status < ARCHIVE_WARN) {
            failed = true;
            break;
        }
        if (clean(entryName(e)) == wanted && archive_entry_filetype(e) != AE_IFDIR) {
            found = true;
            break;
        }
        archive_read_data_skip(a);
    }
    if (!found) {
        if (error)
            *error = failed ? describe(a, archivePath)
                            : tr("%1 isn't in %2.").arg(wanted, QFileInfo(archivePath).fileName());
        archive_read_free(a);
        return data;
    }
    char buffer[64 * 1024];
    for (;;) {
        const qint64 want = qMin<qint64>(sizeof buffer, maxBytes - data.size());
        if (want <= 0)
            break;
        const la_ssize_t got = archive_read_data(a, buffer, size_t(want));
        if (got < 0) {
            if (error)
                *error = describe(a, archivePath);
            data.clear();
            break;
        }
        if (got == 0) {
            if (whole)
                *whole = true;
            break;
        }
        data.append(buffer, got);
    }
    // Exactly as long as was asked for: whether there's more is unknown
    // until one more read says so.
    if (whole && !*whole && data.size() == maxBytes) {
        char one;
        *whole = archive_read_data(a, &one, 1) == 0;
    }
    archive_read_free(a);
    return data;
}

Reader::Reader(const QString &archivePath) : m_path(archivePath) {
    bool opened = false;
    archive *a = openArchive(archivePath, &opened);
    m_archive = a;
    if (!opened) {
        m_error = describe(a, archivePath);
        m_broken = true;
    }
}

Reader::~Reader() {
    archive_read_free(static_cast<archive *>(m_archive));
}

bool Reader::next() {
    if (m_broken)
        return false;
    m_error.clear();
    auto *a = static_cast<archive *>(m_archive);
    archive_entry *e = nullptr;
    const int status = archive_read_next_header(a, &e);
    if (status == ARCHIVE_EOF) {
        m_entry = nullptr;
        return false;
    }
    if (status < ARCHIVE_WARN) {
        m_entry = nullptr;
        m_error = describe(a, m_path);
        m_broken = true;
        return false;
    }
    m_entry = e;
    return true;
}

QString Reader::inner() const {
    return m_entry ? clean(entryName(static_cast<archive_entry *>(m_entry))) : QString();
}

bool Reader::isDir() const {
    return m_entry && archive_entry_filetype(static_cast<archive_entry *>(m_entry)) == AE_IFDIR;
}

bool Reader::isLink() const {
    return m_entry && archive_entry_filetype(static_cast<archive_entry *>(m_entry)) == AE_IFLNK;
}

QString Reader::linkTarget() const {
    if (!m_entry)
        return {};
    auto *e = static_cast<archive_entry *>(m_entry);
    if (const char *utf8 = archive_entry_symlink_utf8(e))
        return QString::fromUtf8(utf8);
    const char *target = archive_entry_symlink(e);
    return target ? QFile::decodeName(target) : QString();
}

QString Reader::hardLinkTarget() const {
    if (!m_entry)
        return {};
    auto *e = static_cast<archive_entry *>(m_entry);
    if (const char *utf8 = archive_entry_hardlink_utf8(e))
        return clean(QString::fromUtf8(utf8));
    const char *target = archive_entry_hardlink(e);
    return target ? clean(QFile::decodeName(target)) : QString();
}

bool Reader::isEncrypted() const {
    return m_entry && archive_entry_is_encrypted(static_cast<archive_entry *>(m_entry));
}

qint64 Reader::size() const {
    auto *e = static_cast<archive_entry *>(m_entry);
    return e && archive_entry_size_is_set(e) ? archive_entry_size(e) : 0;
}

uint Reader::permissions() const {
    return m_entry ? uint(archive_entry_perm(static_cast<archive_entry *>(m_entry))) : 0;
}

qint64 Reader::modified(long *nanoseconds, bool *known) const {
    auto *e = static_cast<archive_entry *>(m_entry);
    *known = e && archive_entry_mtime_is_set(e);
    *nanoseconds = *known ? archive_entry_mtime_nsec(e) : 0;
    return *known ? qint64(archive_entry_mtime(e)) : 0;
}

qint64 Reader::read(char *buffer, qint64 size) {
    auto *a = static_cast<archive *>(m_archive);
    const la_ssize_t got = archive_read_data(a, buffer, size_t(size));
    if (got < 0) {
        const char *why = archive_error_string(a);
        m_error = why ? QString::fromUtf8(why) : tr("The archive is damaged.");
        return -1;
    }
    return got;
}

QString privateFolderBase() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) +
           QStringLiteral("/cargohatch/from-archives");
}

QString privateFolder(QString *error) {
    const QString base = privateFolderBase();
    if (!QDir().mkpath(base)) {
        if (error)
            *error = tr("Couldn't create the folder %1.").arg(base);
        return {};
    }
    QFile::setPermissions(base, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    // Made readable by its owner only.
    QTemporaryDir folder(base + QStringLiteral("/XXXXXX"));
    if (!folder.isValid()) {
        if (error)
            *error = tr("Couldn't create a folder in %1: %2").arg(base, folder.errorString());
        return {};
    }
    folder.setAutoRemove(false);
    return folder.path();
}

void tidyPrivateFolders() {
    const QDateTime before = QDateTime::currentDateTime().addDays(-1);
    QDir base(privateFolderBase());
    for (const QFileInfo &folder : base.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden))
        if (!folder.isSymLink() && folder.lastModified() < before)
            QDir(folder.filePath()).removeRecursively();
}

void clearCache() {
    QMutexLocker locker(&cacheLock);
    cache.clear();
    recent.clear();
}

} // namespace Archives
