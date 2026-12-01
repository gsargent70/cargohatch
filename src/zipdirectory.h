#pragma once

#include <QHash>
#include <QString>

// What a zip says about itself at its end, which libarchive doesn't give:
// each item's packed size, CRC and method (ARC-07), and the comment on the
// whole archive (ARC-06). Read straight from the end-of-archive record and
// the central directory, Zip64 included.
namespace ZipDirectory {

struct Item {
    qint64 packedSize = 0;
    qint64 size = 0;
    quint32 crc = 0;
    // "Deflate", "Stored", "AES-256 Deflate" and so on.
    QString method;
};

struct Listing {
    bool ok = false;
    // By path inside, as libarchive names them.
    QHash<QString, Item> items;
    QString comment;
};

// Reads the zip at `path`; `ok` false if it isn't one, or is damaged.
Listing read(const QString &path);
// The method's name for a zip method number.
QString methodName(int method);
// Changes the comment on the zip at `path`, in place, as it's the last
// thing in the file; `error` says why when it can't.
bool setComment(const QString &path, const QString &comment, QString *error);

} // namespace ZipDirectory
