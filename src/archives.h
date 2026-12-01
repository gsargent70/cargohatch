#pragma once

#include "filemodel.h"

#include <QByteArray>
#include <QList>
#include <QString>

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

// Forgets what's been read, for tests.
void clearCache();

} // namespace Archives
