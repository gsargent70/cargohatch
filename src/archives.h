#pragma once

#include "filemodel.h"

#include <QByteArray>
#include <QList>
#include <QString>

#include <atomic>

struct stat;

// ARC-01: archives shown as folders, read through libarchive: zip, 7z, rar,
// tar (plain, or compressed with gzip, bzip2, xz, zstd and others), ISO
// images, cpio, cab, lha and xar. A path inside one is the archive's own
// path followed by the path inside it, as "/home/me/photos.zip/2024/a.jpg".
// Nothing here changes an archive. Safe on any thread.
namespace Archives {

// Whether files of this type open as folders. Only archives meant as
// archives: documents that happen to be zips (OpenDocument, Office, EPUB,
// Java) open in their applications.
bool isArchiveType(const QString &mimeName);
// Whether `path` is an archive file, going by its name and its first bytes.
bool isArchive(const QString &path);
// ARC-14: whether `path` is the first of a set of parts, "photos.7z.001",
// which 7-Zip reads as one archive.
bool isFirstPart(const QString &path);

// Whether `path` is an archive or somewhere inside one; if so, `archive`
// gets the archive file's path and `inner` the rest, without a leading /
// (empty for the archive's top level). Looks only at the disk's folders,
// never into the archive.
bool split(const QString &path, QString *archive = nullptr, QString *inner = nullptr);
inline bool isInside(const QString &path) {
    return split(path);
}

struct Listing {
    QList<FileEntry> entries;
    // Set when the archive can't be read, or `inner` isn't a folder in it.
    QString error;
};
// The items in the folder `inner` of `archive`. The archive's contents are
// read once and kept while it doesn't change, so moving around inside it is
// quick; a compressed tar has to be read through to the end the first time.
Listing list(const QString &archive, const QString &inner);
// The item at `inner`, with `found` false if there's none.
FileEntry entry(const QString &archive, const QString &inner, bool *found, QString *error = nullptr);

// Up to `maxBytes` of the file at `inner`, from the start; `error` says why
// when nothing could be read, and `whole` whether all of it was.
QByteArray read(const QString &archive, const QString &inner, qint64 maxBytes, QString *error, bool *whole = nullptr);

// Reads an archive from start to end, one item at a time, for extracting
// many items in one pass (ARC-04). Not for sharing between threads.
class Reader {
public:
    // `only`, if given, names the files that are wanted, by path inside;
    // others may be passed over. An archive 7-Zip reads (ARC-11) is
    // taken out to a private folder first, the wanted files only, which
    // `stop` can cut short.
    explicit Reader(const QString &archive, const QStringList &only = {},
                    const std::atomic<bool> *stop = nullptr);
    ~Reader();
    Reader(const Reader &) = delete;
    Reader &operator=(const Reader &) = delete;

    // Moves to the next item; false at the end, or when the archive can't
    // be read any further, which error() then says.
    bool next();
    // The item's path inside, cleaned; empty for one to leave alone.
    QString inner() const;
    bool isDir() const;
    bool isLink() const;
    // What a symbolic link points to, as written in the archive.
    QString linkTarget() const;
    // For a hard link: the earlier item, by its path inside, whose
    // contents it shares; empty otherwise.
    QString hardLinkTarget() const;
    bool isEncrypted() const;
    qint64 size() const;
    // Permission bits, 0 when the archive doesn't say.
    uint permissions() const;
    // Seconds and nanoseconds since 1970, or `known` false.
    qint64 modified(long *nanoseconds, bool *known) const;
    // The item's contents, in pieces: bytes read, 0 at its end, -1 on an
    // error, which error() then says until the next item.
    qint64 read(char *buffer, qint64 size);
    QString error() const { return m_error; }

private:
    bool stage(const QStringList &only, const std::atomic<bool> *stop);

    void *m_archive = nullptr;
    void *m_entry = nullptr;
    QString m_path;
    QString m_error;
    // Nothing more can be read.
    bool m_broken = false;
    // Through 7-Zip: the files taken out, and the one being read.
    QString m_staging;
    QStringList m_staged;
    int m_at = -1;
    QFile *m_file = nullptr;
};

// ARC-02: the kinds of archive that can be made.
enum class Format { Zip, SevenZip, Tar, TarGz, TarXz, TarZst, Count };
// ".zip", ".tar.gz" and so on.
QString extensionOf(Format format);
// "zip", "tar.gz": for settings.
QString idOf(Format format);
Format formatFromId(const QString &id);
// Whether the format can protect its contents with a password.
bool takesPassword(Format format);
// Whether the format compresses at all.
bool compresses(Format format);

// Writes a new archive, one item at a time. Not for sharing between threads.
class Writer {
public:
    Writer();
    ~Writer();
    Writer(const Writer &) = delete;
    Writer &operator=(const Writer &) = delete;

    // Starts an archive written to the open file `fd`. `level` runs from 0
    // (stored as it is) to 9 (smallest, slowest). A `password` (zip only)
    // protects the contents with AES-256; names stay readable.
    bool open(int fd, Format format, int level, const QString &password = {});
    // Adds an item at `inner`, its details taken from `st` (from lstat).
    // A file's contents follow with write(); a symbolic link's target is
    // `linkTarget`. A hard link (tar) names the earlier item whose contents
    // it shares in `hardLinkTarget`, and has none of its own.
    bool add(const QString &inner, const struct stat &st, const QString &linkTarget = {},
             const QString &hardLinkTarget = {});
    bool write(const char *data, qint64 size);
    // Writes out the end of the archive.
    bool close();
    QString error() const { return m_error; }

private:
    bool check(int result);

    void *m_archive = nullptr;
    QString m_error;
};

// ARC-03: whether the archive can be changed, and as what kind; `why` says
// why not. Zip, 7z and tar (plain or with gzip, xz or zstd) can be, as
// libarchive writes them, unless they're 7z or rar read through 7-Zip.
bool canChange(const QString &archive, QString *why = nullptr, Format *format = nullptr);
// The items of a tar that are hard links, each to the item whose contents it
// shares, by their paths inside.
QHash<QString, QString> hardLinks(const QString &archive);
// How often a file or link is in the archive under this one name: more than
// once in a tar added to with a newer version, where the last one counts.
int timesIn(const QString &archive, const QString &inner);
// Whether anything in the archive is protected by a password.
bool isProtected(const QString &archive);
// The password given for the archive, or empty.
QString passwordOf(const QString &archive);
// Forgets what was read of one archive, keeping its password.
void forget(const QString &archive);

// ARC-11: passwords. One given is kept, in memory only, while anything
// holds the archive: a tab showing its inside, or an extraction.

// Whether the archive has items protected by a password, or names, and
// no password has been given for it.
bool needsPassword(const QString &archive);
// Whether `password` opens the archive; `error` says why not.
bool checkPassword(const QString &archive, const QString &password, QString *error);
void setPassword(const QString &archive, const QString &password);
void hold(const QString &archive);
// Once nothing holds the archive, its password is forgotten, with what
// was read using it.
void release(const QString &archive);
// 7-Zip's program, which reads encrypted 7z and rar archives; empty if it
// isn't installed.
QString sevenZip();
// Whether the archive is read through 7-Zip, a program run for each read.
bool readsThroughSevenZip(const QString &archive);

// ARC-10: a new, empty folder only this user can get into, for files taken
// out of archives to be opened, dragged or pasted elsewhere. It's under the
// cache folder, as /tmp is often in memory. Empty on failure, with `error`
// saying why.
QString privateFolder(QString *error = nullptr);
// Where those folders are made.
QString privateFolderBase();
// Removes the ones more than a day old: whatever had them open has long
// finished with them.
void tidyPrivateFolders();

// Forgets what's been read, for tests.
void clearCache();

} // namespace Archives
