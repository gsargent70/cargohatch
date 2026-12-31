#include "archives.h"

#include "zipdirectory.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMimeDatabase>
#include <QMutex>
#include <QSet>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>

#include <archive.h>
#include <archive_entry.h>

#include <algorithm>
#include <memory>
#include <sys/stat.h>
#include <unistd.h>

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
    QHash<QString, QString> hardLinks;
    // Files and links named more than once, and how often: the last counts.
    QHash<QString, int> repeats;
    QString error;
    // ARC-11: the names themselves are protected by the password.
    bool headerEncrypted = false;
    // Read through 7-Zip, as libarchive can't decrypt it: an encrypted 7z
    // or rar archive.
    bool viaSevenZip = false;
};

QMutex cacheLock;
// The last few archives looked at, most recent last.
QList<QString> recent;
QHash<QString, std::shared_ptr<const Index>> cache;
constexpr int kKept = 4;
// ARC-11: the passwords given, and how many things hold each archive open.
QHash<QString, QString> passwords;
QHash<QString, int> holds;

QString passwordFor(const QString &path) {
    QMutexLocker locker(&cacheLock);
    return passwords.value(path);
}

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
archive *openArchive(const QString &path, bool *opened, const QString &password = {}) {
    archive *a = archive_read_new();
    archive_read_support_filter_all(a);
    archive_read_support_format_all(a);
    if (!password.isEmpty())
        archive_read_add_passphrase(a, password.toUtf8().constData());
    *opened = archive_read_open_filename(a, QFile::encodeName(path).constData(), 64 * 1024) == ARCHIVE_OK;
    return a;
}

QString describe(archive *a, const QString &archivePath) {
    const QString name = QFileInfo(archivePath).fileName();
    const char *why = archive_error_string(a);
    const QString reason = why ? QString::fromUtf8(why) : QString();
    if (reason.contains(QLatin1String("encrypted"), Qt::CaseInsensitive) ||
        reason.contains(QLatin1String("passphrase"), Qt::CaseInsensitive))
        return tr("%1 is protected by a password.").arg(name);
    if (reason.isEmpty())
        return tr("%1 can't be read as an archive.").arg(name);
    return tr("%1 can't be read as an archive: %2").arg(name, reason);
}

// Runs 7-Zip with `arguments`, giving it the password the way it asks for
// one, on its input, so it never shows in the list of running programs.
// Returns its exit code, or -1 if it couldn't be run.
int runSevenZip(const QStringList &arguments, const QString &password, QByteArray *output, QString *errors) {
    QProcess process;
    process.start(sevenZip(), arguments);
    if (!process.waitForStarted()) {
        if (errors)
            *errors = process.errorString();
        return -1;
    }
    process.write(password.toUtf8() + '\n');
    process.closeWriteChannel();
    process.waitForFinished(-1);
    if (output)
        *output = process.readAllStandardOutput();
    if (errors)
        *errors = QString::fromUtf8(process.readAllStandardError()).trimmed();
    return process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1;
}

uint modeFrom(const QString &modeText) {
    // "drwxr-xr-x"
    uint mode = 0;
    static const char letters[] = "rwxrwxrwx";
    for (int i = 0; i < 9 && i + 1 < modeText.size(); ++i)
        if (modeText.at(i + 1) == QLatin1Char(letters[i]) || (i % 3 == 2 && modeText.at(i + 1).isLetter()))
            mode |= 0400u >> i;
    return mode;
}

// The archive's contents as 7-Zip lists them, with their technical
// details, for archives whose names are encrypted.
bool listWithSevenZip(const QString &path, const QString &password, Index &index, QString *error) {
    QByteArray output;
    QString errors;
    const int code = runSevenZip({"l", "-slt", "-ba", "-sccUTF-8", "--", path}, password, &output, &errors);
    if (code != 0) {
        const QString name = QFileInfo(path).fileName();
        *error = errors.contains(QLatin1String("password"), Qt::CaseInsensitive)
                     ? tr("%1 is protected by a password.").arg(name)
                     : tr("%1 can't be read as an archive: %2").arg(name, errors);
        return false;
    }
    QMimeDatabase mimes;
    auto add = [&](const QHash<QString, QString> &fields) {
        const QString inner = clean(fields.value("Path"));
        if (inner.isEmpty())
            return;
        const QString attributes = fields.value("Attributes");
        const QString modeText = attributes.section(' ', 1, 1);
        FileEntry f;
        f.name = nameOf(inner);
        f.isDir = attributes.startsWith('D') || modeText.startsWith('d') || fields.value("Folder") == "+";
        f.isLink = modeText.startsWith('l');
        f.isHidden = f.name.startsWith('.');
        f.size = f.isDir ? 0 : fields.value("Size").toLongLong();
        f.modified = QDateTime::fromString(fields.value("Modified").left(19), "yyyy-MM-dd HH:mm:ss");
        f.permissions = permissionsOf(modeText.isEmpty() ? (f.isDir ? 0755 : 0644) : modeFrom(modeText));
        f.mimeName = f.isDir ? QStringLiteral("inode/directory")
                             : mimes.mimeTypeForFile(f.name, QMimeDatabase::MatchExtension).name();
        if (fields.value("Encrypted") == "+")
            index.encrypted.insert(inner);
        // ARC-07: 7-Zip says these for every kind it reads.
        if (!f.isDir) {
            bool known = false;
            const qint64 packed = fields.value("Packed Size").toLongLong(&known);
            if (known)
                f.packedSize = packed;
            f.checksum = fields.value("CRC");
            f.method = fields.value("Method");
        }
        index.items.insert(inner, f);
    };
    QHash<QString, QString> fields;
    for (const QByteArray &raw : output.split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (line.isEmpty()) {
            if (!fields.isEmpty())
                add(fields);
            fields.clear();
            continue;
        }
        const int equals = int(line.indexOf(QLatin1String(" = ")));
        if (equals > 0)
            fields.insert(line.left(equals), line.mid(equals + 3));
        else if (line.endsWith(QLatin1String(" =")))
            fields.insert(line.chopped(2), {});
    }
    if (!fields.isEmpty())
        add(fields);
    return true;
}

// The item an entry shares its contents with, for a hard link.
QString hardLinkOf(archive_entry *e) {
    if (const char *utf8 = archive_entry_hardlink_utf8(e))
        return clean(QString::fromUtf8(utf8));
    const char *target = archive_entry_hardlink(e);
    return target ? clean(QFile::decodeName(target)) : QString();
}

std::shared_ptr<const Index> build(const QString &path, const QFileInfo &info) {
    auto index = std::make_shared<Index>();
    index->modified = info.lastModified();
    index->size = info.size();
    // ARC-14: libarchive would read only the first part of a set.
    const bool parts = isFirstPart(path);
    if (parts) {
        index->viaSevenZip = true;
        QString error;
        if (sevenZip().isEmpty()) {
            index->error = tr("%1 is the first of a set of parts, and opening the set needs 7-Zip, from the 7zip "
                              "package.")
                               .arg(QFileInfo(path).fileName());
        } else if (!listWithSevenZip(path, passwordFor(path), *index, &error)) {
            index->error = error;
            // Names hidden by a password: asked for like any other.
            index->headerEncrypted = error.contains(QLatin1String("password"));
        }
    }
    QMimeDatabase mimes;
    bool opened = false;
    archive *a = parts ? nullptr : openArchive(path, &opened);
    bool failed = !opened;
    if (parts)
        failed = true;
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
            if (const QString shares = hardLinkOf(e); !shares.isEmpty())
                index->hardLinks.insert(inner, shares);
            else
                index->hardLinks.remove(inner);
            if (const auto before = index->items.constFind(inner); !f.isDir && before != index->items.cend() && !before->isDir)
                index->repeats[inner] = index->repeats.value(inner, 1) + 1;
            index->items.insert(inner, f);
        }
        archive_read_data_skip(a);
    }
    const char *why = failed && a ? archive_error_string(a) : nullptr;
    const bool headerEncrypted = why && QString::fromUtf8(why).contains(QLatin1String("encrypted"), Qt::CaseInsensitive);
    if (failed && a)
        index->error = describe(a, path);
    if (a)
        archive_read_free(a);

    // ARC-11: libarchive decrypts zips, but not 7z or rar; 7-Zip does.
    const bool zip = QMimeDatabase().mimeTypeForFile(path).name() == QLatin1String("application/zip");
    if (!parts && !zip && (headerEncrypted || !index->encrypted.isEmpty())) {
        index->viaSevenZip = true;
        index->headerEncrypted = headerEncrypted;
        if (sevenZip().isEmpty()) {
            index->error = tr("%1 is protected by a password, and opening it needs 7-Zip, from the 7zip package.")
                               .arg(QFileInfo(path).fileName());
        } else if (headerEncrypted) {
            const QString password = passwordFor(path);
            if (!password.isEmpty()) {
                index->items.clear();
                index->encrypted.clear();
                index->repeats.clear();
                QString error;
                if (listWithSevenZip(path, password, *index, &error))
                    index->error.clear();
                else
                    index->error = error;
            }
        }
    }

    // ARC-07: a zip's own directory has what libarchive doesn't give.
    if (!parts && !index->viaSevenZip && QMimeDatabase().mimeTypeForFile(path).name() == QLatin1String("application/zip")) {
        const ZipDirectory::Listing zip = ZipDirectory::read(path);
        for (auto it = zip.items.cbegin(); it != zip.items.cend(); ++it) {
            auto item = index->items.find(clean(it.key()));
            if (item == index->items.end() || item->isDir)
                continue;
            item->packedSize = it->packedSize;
            item->checksum = QStringLiteral("%1").arg(it->crc, 8, 16, QLatin1Char('0')).toUpper();
            item->method = it->method;
        }
    }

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

bool isFirstPart(const QString &path) {
    return path.endsWith(QLatin1String(".001")) && path.size() > 4 && !path.endsWith(QLatin1String("/.001"));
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

namespace {

QString sevenZipError(const QString &errors, const QString &name) {
    if (errors.contains(QLatin1String("Wrong password"), Qt::CaseInsensitive))
        return tr("The password for %1 isn't right.").arg(name);
    return tr("7-Zip couldn't read %1: %2").arg(name, errors.section('\n', 0, 0));
}

QByteArray readWithSevenZip(const QString &archivePath, const QString &inner, const QString &password, qint64 maxBytes,
                            QString *error, bool *whole) {
    QByteArray data;
    QProcess process;
    process.start(sevenZip(), {"x", "-so", "-spd", "-sccUTF-8", "--", archivePath, inner});
    if (!process.waitForStarted()) {
        if (error)
            *error = process.errorString();
        return data;
    }
    process.write(password.toUtf8() + '\n');
    process.closeWriteChannel();
    bool more = false;
    for (;;) {
        if (process.bytesAvailable() == 0 && !process.waitForReadyRead(-1) && process.bytesAvailable() == 0)
            break;
        data += process.read(maxBytes + 1 - data.size());
        if (data.size() > maxBytes) {
            more = true;
            data.truncate(maxBytes);
            process.kill();
            break;
        }
    }
    process.waitForFinished(-1);
    if (!more && (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)) {
        if (error)
            *error = sevenZipError(QString::fromUtf8(process.readAllStandardError()).trimmed(),
                                   inner.mid(inner.lastIndexOf('/') + 1));
        data.clear();
        return data;
    }
    if (whole)
        *whole = !more;
    return data;
}

} // namespace

QByteArray read(const QString &archivePath, const QString &inner, qint64 maxBytes, QString *error, bool *whole) {
    QByteArray data;
    if (whole)
        *whole = false;
    const QString wanted = clean(inner);
    const QString name = nameOf(wanted);
    const QString password = passwordFor(archivePath);
    int earlier = 0; // of the same name, before the one that counts
    {
        const std::shared_ptr<const Index> index = indexOf(archivePath);
        earlier = index->repeats.value(wanted, 1) - 1;
        if (!index->error.isEmpty() && index->items.isEmpty()) {
            if (error)
                *error = index->error;
            return data;
        }
        if (index->encrypted.contains(wanted) && password.isEmpty()) {
            if (error)
                *error = tr("%1 is protected by a password.").arg(name);
            return data;
        }
        if (index->viaSevenZip) {
            if (sevenZip().isEmpty()) {
                if (error)
                    *error = index->error;
                return data;
            }
            return readWithSevenZip(archivePath, wanted, password, maxBytes, error, whole);
        }
    }
    bool opened = false;
    archive *a = openArchive(archivePath, &opened, password);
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
        if (clean(entryName(e)) == wanted && archive_entry_filetype(e) != AE_IFDIR && earlier-- <= 0) {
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

Reader::Reader(const QString &archivePath, const QStringList &only, const std::atomic<bool> *stop)
    : m_path(archivePath) {
    bool viaSevenZip = false;
    {
        const std::shared_ptr<const Index> index = indexOf(archivePath);
        viaSevenZip = index->viaSevenZip;
        if (viaSevenZip && sevenZip().isEmpty()) {
            m_error = index->error;
            m_broken = true;
            return;
        }
    }
    if (viaSevenZip) {
        m_broken = !stage(only, stop);
        return;
    }
    bool opened = false;
    archive *a = openArchive(archivePath, &opened, passwordFor(archivePath));
    m_archive = a;
    if (!opened) {
        m_error = describe(a, archivePath);
        m_broken = true;
    }
}

Reader::~Reader() {
    if (m_archive)
        archive_read_free(static_cast<archive *>(m_archive));
    delete m_file;
    if (!m_staging.isEmpty())
        QDir(m_staging).removeRecursively();
}

bool Reader::stage(const QStringList &only, const std::atomic<bool> *stop) {
    m_staging = privateFolder(&m_error);
    if (m_staging.isEmpty())
        return false;
    QStringList arguments{"x", "-y", "-bd", "-bso0", "-bsp0", "-spd", "-sccUTF-8", "-o" + m_staging, "--", m_path};
    // A long list goes as a whole archive rather than past the system's
    // limit on arguments.
    if (!only.isEmpty() && only.size() <= 500)
        arguments << only;
    QProcess process;
    process.start(sevenZip(), arguments);
    if (!process.waitForStarted()) {
        m_error = process.errorString();
        return false;
    }
    process.write(passwordFor(m_path).toUtf8() + '\n');
    process.closeWriteChannel();
    while (!process.waitForFinished(200)) {
        if (stop && *stop) {
            process.kill();
            process.waitForFinished(-1);
            m_error = tr("Stopped.");
            return false;
        }
    }
    const QString errors = QString::fromUtf8(process.readAllStandardError()).trimmed();
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() > 1) {
        m_error = sevenZipError(errors, QFileInfo(m_path).fileName());
        return false;
    }
    // In the index's order; only what's really under the folder, as a
    // link 7-Zip made could point anywhere.
    const QString root = QFileInfo(m_staging).canonicalFilePath() + '/';
    QStringList wanted = only;
    if (wanted.isEmpty()) {
        const std::shared_ptr<const Index> index = indexOf(m_path);
        for (auto it = index->items.cbegin(); it != index->items.cend(); ++it)
            if (!it->isDir)
                wanted << it.key();
    }
    for (const QString &inner : std::as_const(wanted)) {
        const QString path = m_staging + '/' + inner;
        const QFileInfo info(path);
        if (!info.isSymLink() && !info.exists())
            continue;
        if (!QFileInfo(info.path()).canonicalFilePath().append('/').startsWith(root))
            continue;
        m_staged << inner;
    }
    return true;
}

bool Reader::next() {
    if (m_broken)
        return false;
    m_error.clear();
    if (!m_staging.isEmpty()) {
        delete m_file;
        m_file = nullptr;
        if (++m_at >= m_staged.size())
            return false;
        if (!isLink()) {
            m_file = new QFile(m_staging + '/' + m_staged.at(m_at));
            if (!m_file->open(QIODevice::ReadOnly))
                m_error = m_file->errorString();
        }
        return true;
    }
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

namespace {

struct stat statOf(const QString &path, bool *ok) {
    struct stat st {};
    *ok = ::lstat(QFile::encodeName(path).constData(), &st) == 0;
    return st;
}

} // namespace

QString Reader::inner() const {
    if (!m_staging.isEmpty())
        return m_at >= 0 && m_at < m_staged.size() ? m_staged.at(m_at) : QString();
    return m_entry ? clean(entryName(static_cast<archive_entry *>(m_entry))) : QString();
}

bool Reader::isDir() const {
    if (!m_staging.isEmpty())
        return false;
    return m_entry && archive_entry_filetype(static_cast<archive_entry *>(m_entry)) == AE_IFDIR;
}

bool Reader::isLink() const {
    if (!m_staging.isEmpty())
        return QFileInfo(m_staging + '/' + inner()).isSymLink();
    return m_entry && archive_entry_filetype(static_cast<archive_entry *>(m_entry)) == AE_IFLNK;
}

QString Reader::linkTarget() const {
    if (!m_staging.isEmpty()) {
        QByteArray link(4096, '\0');
        const ssize_t length =
            ::readlink(QFile::encodeName(m_staging + '/' + inner()).constData(), link.data(), link.size());
        return length > 0 ? QFile::decodeName(link.left(length)) : QString();
    }
    if (!m_entry)
        return {};
    auto *e = static_cast<archive_entry *>(m_entry);
    if (const char *utf8 = archive_entry_symlink_utf8(e))
        return QString::fromUtf8(utf8);
    const char *target = archive_entry_symlink(e);
    return target ? QFile::decodeName(target) : QString();
}

QString Reader::hardLinkTarget() const {
    return m_entry ? hardLinkOf(static_cast<archive_entry *>(m_entry)) : QString();
}

bool Reader::isEncrypted() const {
    // Taken out by 7-Zip, it has been decrypted already; libarchive needs
    // the password for an encrypted zip item.
    return m_entry && archive_entry_is_encrypted(static_cast<archive_entry *>(m_entry)) &&
           passwordFor(m_path).isEmpty();
}

qint64 Reader::size() const {
    if (!m_staging.isEmpty())
        return m_file ? m_file->size() : 0;
    auto *e = static_cast<archive_entry *>(m_entry);
    return e && archive_entry_size_is_set(e) ? archive_entry_size(e) : 0;
}

uint Reader::permissions() const {
    if (!m_staging.isEmpty()) {
        bool ok = false;
        const struct stat st = statOf(m_staging + '/' + inner(), &ok);
        return ok ? uint(st.st_mode & 07777) : 0;
    }
    return m_entry ? uint(archive_entry_perm(static_cast<archive_entry *>(m_entry))) : 0;
}

qint64 Reader::modified(long *nanoseconds, bool *known) const {
    if (!m_staging.isEmpty()) {
        bool ok = false;
        const struct stat st = statOf(m_staging + '/' + inner(), &ok);
        *known = ok;
        *nanoseconds = ok ? st.st_mtim.tv_nsec : 0;
        return ok ? qint64(st.st_mtim.tv_sec) : 0;
    }
    auto *e = static_cast<archive_entry *>(m_entry);
    *known = e && archive_entry_mtime_is_set(e);
    *nanoseconds = *known ? archive_entry_mtime_nsec(e) : 0;
    return *known ? qint64(archive_entry_mtime(e)) : 0;
}

qint64 Reader::read(char *buffer, qint64 size) {
    if (!m_staging.isEmpty()) {
        if (!m_file) {
            if (m_error.isEmpty())
                m_error = tr("Nothing to read.");
            return -1;
        }
        const qint64 got = m_file->read(buffer, size);
        if (got < 0)
            m_error = m_file->errorString();
        return got;
    }
    auto *a = static_cast<archive *>(m_archive);
    const la_ssize_t got = archive_read_data(a, buffer, size_t(size));
    if (got < 0) {
        const char *why = archive_error_string(a);
        const QString reason = why ? QString::fromUtf8(why) : QString();
        if (reason.contains(QLatin1String("passphrase"), Qt::CaseInsensitive))
            m_error = tr("The password for %1 isn't right.").arg(QFileInfo(m_path).fileName());
        else
            m_error = reason.isEmpty() ? tr("The archive is damaged.") : reason;
        return -1;
    }
    return got;
}

QString sevenZip() {
    static const QString program = [] {
        for (const char *name : {"7z", "7zz"})
            if (const QString found = QStandardPaths::findExecutable(QString::fromLatin1(name)); !found.isEmpty())
                return found;
        return QString();
    }();
    return program;
}

bool readsThroughSevenZip(const QString &archivePath) {
    return indexOf(archivePath)->viaSevenZip;
}

bool canChange(const QString &archivePath, QString *why, Format *format) {
    const QString name = QFileInfo(archivePath).fileName();
    const QString lower = name.toLower();
    static const QList<QPair<QLatin1String, Format>> kinds = {
        {QLatin1String(".tar.gz"), Format::TarGz},   {QLatin1String(".tgz"), Format::TarGz},
        {QLatin1String(".tar.xz"), Format::TarXz},   {QLatin1String(".txz"), Format::TarXz},
        {QLatin1String(".tar.zst"), Format::TarZst}, {QLatin1String(".tzst"), Format::TarZst},
        {QLatin1String(".tar"), Format::Tar},        {QLatin1String(".zip"), Format::Zip},
        {QLatin1String(".7z"), Format::SevenZip},
    };
    auto refuse = [why](const QString &reason) {
        if (why)
            *why = reason;
        return false;
    };
    if (isFirstPart(archivePath))
        return refuse(tr("%1 is one of a set of parts, which can only be read.").arg(name));
    const auto kind = std::find_if(kinds.cbegin(), kinds.cend(), [&](const auto &k) { return lower.endsWith(k.first); });
    if (kind == kinds.cend())
        return refuse(tr("%1 can only be read: zip, 7z and tar archives can be changed.").arg(name));
    if (readsThroughSevenZip(archivePath))
        return refuse(tr("%1 is protected by a password in a way that can't be changed here yet.").arg(name));
    const QFileInfo info(archivePath);
    if (!info.isWritable() || !QFileInfo(info.absolutePath()).isWritable())
        return refuse(tr("You can't change %1, or the folder it's in.").arg(name));
    if (format)
        *format = kind->second;
    return true;
}

QHash<QString, QString> hardLinks(const QString &archivePath) {
    return indexOf(archivePath)->hardLinks;
}

int timesIn(const QString &archivePath, const QString &inner) {
    return indexOf(archivePath)->repeats.value(clean(inner), 1);
}

bool isProtected(const QString &archivePath) {
    const std::shared_ptr<const Index> index = indexOf(archivePath);
    return index->headerEncrypted || !index->encrypted.isEmpty();
}

QString passwordOf(const QString &archivePath) {
    return passwordFor(archivePath);
}

void forget(const QString &archivePath) {
    QMutexLocker locker(&cacheLock);
    cache.remove(archivePath);
    recent.removeAll(archivePath);
}

bool needsPassword(const QString &archivePath) {
    const std::shared_ptr<const Index> index = indexOf(archivePath);
    if (!index->headerEncrypted && index->encrypted.isEmpty())
        return false;
    return passwordFor(archivePath).isEmpty();
}

bool checkPassword(const QString &archivePath, const QString &password, QString *error) {
    const QString name = QFileInfo(archivePath).fileName();
    const std::shared_ptr<const Index> index = indexOf(archivePath);
    if (password.isEmpty()) {
        *error = tr("The password for %1 isn't right.").arg(name);
        return false;
    }
    if (index->viaSevenZip && sevenZip().isEmpty()) {
        *error = index->error;
        return false;
    }
    if (index->headerEncrypted) {
        QString errors;
        const int code = runSevenZip({"l", "-ba", "--", archivePath}, password, nullptr, &errors);
        if (code != 0)
            *error = sevenZipError(errors, name);
        return code == 0;
    }
    // The smallest encrypted file, read to the end: only its checksum
    // shows that the password is right.
    QString smallest;
    qint64 smallestSize = -1;
    for (const QString &inner : index->encrypted) {
        const FileEntry &e = index->items.value(inner);
        if (!e.isDir && (smallestSize < 0 || e.size < smallestSize)) {
            smallest = inner;
            smallestSize = e.size;
        }
    }
    if (smallest.isEmpty())
        return true;
    if (index->viaSevenZip) {
        QString errors;
        const int code = runSevenZip({"t", "-bd", "-bso0", "-bsp0", "-spd", "-sccUTF-8", "--", archivePath, smallest},
                                     password, nullptr, &errors);
        if (code != 0)
            *error = sevenZipError(errors, name);
        return code == 0;
    }
    bool opened = false;
    archive *a = openArchive(archivePath, &opened, password);
    bool ok = false;
    archive_entry *e = nullptr;
    while (opened && archive_read_next_header(a, &e) >= ARCHIVE_WARN) {
        if (clean(entryName(e)) != smallest)
            continue;
        char buffer[64 * 1024];
        la_ssize_t got = 0;
        while ((got = archive_read_data(a, buffer, sizeof buffer)) > 0) {
        }
        ok = got == 0;
        break;
    }
    archive_read_free(a);
    if (!ok)
        *error = tr("The password for %1 isn't right.").arg(name);
    return ok;
}

void setPassword(const QString &archivePath, const QString &password) {
    QMutexLocker locker(&cacheLock);
    passwords.insert(archivePath, password);
    // Names that only the password shows are read again.
    cache.remove(archivePath);
    recent.removeAll(archivePath);
}

void hold(const QString &archivePath) {
    QMutexLocker locker(&cacheLock);
    ++holds[archivePath];
}

void release(const QString &archivePath) {
    QMutexLocker locker(&cacheLock);
    auto it = holds.find(archivePath);
    if (it == holds.end() || --*it > 0)
        return;
    holds.erase(it);
    if (passwords.remove(archivePath) > 0) {
        cache.remove(archivePath);
        recent.removeAll(archivePath);
    }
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

namespace {

struct FormatInfo {
    const char *id;
    const char *extension;
};

const FormatInfo kFormats[] = {
    {"zip", ".zip"},       {"7z", ".7z"},         {"tar", ".tar"},
    {"tar.gz", ".tar.gz"}, {"tar.xz", ".tar.xz"}, {"tar.zst", ".tar.zst"},
};
static_assert(sizeof(kFormats) / sizeof(kFormats[0]) == int(Format::Count));

} // namespace

QString extensionOf(Format format) {
    return QString::fromLatin1(kFormats[int(format)].extension);
}

QString idOf(Format format) {
    return QString::fromLatin1(kFormats[int(format)].id);
}

Format formatFromId(const QString &id) {
    for (int i = 0; i < int(Format::Count); ++i)
        if (id == QLatin1String(kFormats[i].id))
            return Format(i);
    return Format::Zip;
}

bool takesPassword(Format format) {
    return format == Format::Zip;
}

bool compresses(Format format) {
    return format != Format::Tar;
}

Writer::Writer() = default;

Writer::~Writer() {
    if (m_archive)
        archive_write_free(static_cast<archive *>(m_archive));
}

bool Writer::check(int result) {
    if (result >= ARCHIVE_WARN)
        return true;
    const char *why = archive_error_string(static_cast<archive *>(m_archive));
    m_error = why ? QString::fromUtf8(why) : tr("The archive couldn't be written.");
    return false;
}

bool Writer::open(int fd, Format format, int level, const QString &password) {
    auto *a = archive_write_new();
    m_archive = a;
    level = qBound(0, level, 9);
    QByteArray options;
    switch (format) {
    case Format::Zip:
        archive_write_set_format_zip(a);
        options = level == 0 ? "zip:compression=store" : "zip:compression=deflate,zip:compression-level=" +
                                                                QByteArray::number(level);
        // Names are kept in UTF-8 and marked so, which every unzip reads.
        options += ",zip:hdrcharset=UTF-8";
        if (!password.isEmpty())
            options += ",zip:encryption=aes256";
        break;
    case Format::SevenZip:
        archive_write_set_format_7zip(a);
        options = level == 0 ? "7zip:compression=store" : "7zip:compression=lzma2,7zip:compression-level=" +
                                                                QByteArray::number(level);
        break;
    default:
        // pax: no limits on name lengths or sizes, and names in UTF-8.
        archive_write_set_format_pax_restricted(a);
        break;
    }
    switch (format) {
    case Format::TarGz:
        archive_write_add_filter_gzip(a);
        options = "gzip:compression-level=" + QByteArray::number(qMax(1, level));
        break;
    case Format::TarXz:
        archive_write_add_filter_xz(a);
        // One thread for each core: many times quicker, for a file a
        // fraction of a percent larger.
        options = "xz:threads=0,xz:compression-level=" + QByteArray::number(level);
        break;
    case Format::TarZst: {
        // zstd runs from 1 to 19 (and beyond, with a lot of memory).
        static const int zstd[] = {1, 1, 3, 5, 7, 9, 12, 15, 17, 19};
        archive_write_add_filter_zstd(a);
        options = "zstd:threads=0,zstd:compression-level=" + QByteArray::number(zstd[level]);
        break;
    }
    default:
        break;
    }
    if (!options.isEmpty() && !check(archive_write_set_options(a, options.constData())))
        return false;
    if (!password.isEmpty() && takesPassword(format) &&
        !check(archive_write_set_passphrase(a, password.toUtf8().constData())))
        return false;
    // Whole blocks of padding only matter to tapes.
    archive_write_set_bytes_in_last_block(a, 1);
    return check(archive_write_open_fd(a, fd));
}

bool Writer::add(const QString &inner, const struct stat &st, const QString &linkTarget,
                 const QString &hardLinkTarget) {
    auto *a = static_cast<archive *>(m_archive);
    archive_entry *e = archive_entry_new();
    archive_entry_copy_stat(e, &st);
    archive_entry_update_pathname_utf8(e, inner.toUtf8().constData());
    if (S_ISLNK(st.st_mode))
        archive_entry_update_symlink_utf8(e, linkTarget.toUtf8().constData());
    if (!hardLinkTarget.isEmpty())
        archive_entry_update_hardlink_utf8(e, hardLinkTarget.toUtf8().constData());
    if (!S_ISREG(st.st_mode) || !hardLinkTarget.isEmpty())
        archive_entry_set_size(e, 0);
    // Each file is stored whole, even one with other names.
    archive_entry_set_nlink(e, 1);
    const bool ok = check(archive_write_header(a, e));
    archive_entry_free(e);
    return ok;
}

bool Writer::write(const char *data, qint64 size) {
    auto *a = static_cast<archive *>(m_archive);
    while (size > 0) {
        const la_ssize_t written = archive_write_data(a, data, size_t(size));
        if (written < 0)
            return check(int(written));
        if (written == 0) {
            m_error = tr("The archive couldn't be written.");
            return false;
        }
        data += written;
        size -= written;
    }
    return true;
}

bool Writer::close() {
    return check(archive_write_close(static_cast<archive *>(m_archive)));
}

} // namespace Archives
