#include "zipdirectory.h"

#include <QCoreApplication>
#include <QFile>

namespace ZipDirectory {

namespace {

constexpr quint32 kEnd = 0x06054b50;
constexpr quint32 kEnd64 = 0x06064b50;
constexpr quint32 kLocator64 = 0x07064b50;
constexpr quint32 kEntry = 0x02014b50;
// The end record is 22 bytes, and its comment at most 65535.
constexpr qint64 kEndSize = 22;
constexpr qint64 kLongestTail = kEndSize + 0xffff;

QString tr(const char *text) {
    return QCoreApplication::translate("ZipDirectory", text);
}

// Little-endian numbers, a byte at a time.
quint64 number(const char *p, int bytes) {
    quint64 value = 0;
    for (int i = bytes - 1; i >= 0; --i)
        value = (value << 8) | quint8(p[i]);
    return value;
}
quint16 u16(const char *p) {
    return quint16(number(p, 2));
}
quint32 u32(const char *p) {
    return quint32(number(p, 4));
}
quint64 u64(const char *p) {
    return number(p, 8);
}

// Where the end record starts, or -1; `tail` gets the file's end.
qint64 findEnd(QFile &file, QByteArray *tail) {
    const qint64 size = file.size();
    if (size < kEndSize)
        return -1;
    const qint64 start = qMax<qint64>(0, size - kLongestTail);
    if (!file.seek(start))
        return -1;
    *tail = file.read(size - start);
    // From the end back, the first signature whose comment reaches the end
    // exactly; a comment may itself contain the signature's bytes.
    for (qint64 at = tail->size() - kEndSize; at >= 0; --at) {
        const char *p = tail->constData() + at;
        if (u32(p) == kEnd && at + kEndSize + u16(p + 20) == tail->size())
            return start + at;
    }
    return -1;
}

} // namespace

QString methodName(int method) {
    switch (method) {
    case 0: return tr("Stored");
    case 1: return QStringLiteral("Shrink");
    case 6: return QStringLiteral("Implode");
    case 8: return QStringLiteral("Deflate");
    case 9: return QStringLiteral("Deflate64");
    case 12: return QStringLiteral("BZip2");
    case 14: return QStringLiteral("LZMA");
    case 93: return QStringLiteral("Zstandard");
    case 95: return QStringLiteral("XZ");
    case 96: return QStringLiteral("JPEG");
    case 98: return QStringLiteral("PPMd");
    default: return tr("Method %1").arg(method);
    }
}

Listing read(const QString &path) {
    Listing listing;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return listing;
    QByteArray tail;
    const qint64 end = findEnd(file, &tail);
    if (end < 0)
        return listing;
    const char *record = tail.constData() + (end - (file.size() - tail.size()));
    listing.comment = QString::fromUtf8(record + kEndSize, u16(record + 20));
    quint64 entries = u16(record + 10);
    quint64 directorySize = u32(record + 12);
    quint64 directoryAt = u32(record + 16);
    // Zip64: the real numbers are in a record of their own, found through
    // a locator just before the end record.
    if (end >= 20 && (entries == 0xffff || directorySize == 0xffffffff || directoryAt == 0xffffffff)) {
        file.seek(end - 20);
        const QByteArray locator = file.read(20);
        if (locator.size() == 20 && u32(locator.constData()) == kLocator64) {
            file.seek(qint64(u64(locator.constData() + 8)));
            const QByteArray end64 = file.read(56);
            if (end64.size() == 56 && u32(end64.constData()) == kEnd64) {
                entries = u64(end64.constData() + 32);
                directorySize = u64(end64.constData() + 40);
                directoryAt = u64(end64.constData() + 48);
            }
        }
    }
    if (qint64(directoryAt + directorySize) > file.size() || directorySize > (1ull << 31))
        return listing;
    file.seek(qint64(directoryAt));
    const QByteArray directory = file.read(qint64(directorySize));
    if (quint64(directory.size()) != directorySize)
        return listing;
    qint64 at = 0;
    for (quint64 n = 0; n < entries && at + 46 <= directory.size(); ++n) {
        const char *p = directory.constData() + at;
        if (u32(p) != kEntry)
            return listing;
        const quint16 flags = u16(p + 8);
        int method = u16(p + 10);
        Item item;
        item.crc = u32(p + 16);
        item.packedSize = u32(p + 20);
        item.size = u32(p + 24);
        const int nameLength = u16(p + 28);
        const int extraLength = u16(p + 30);
        const int commentLength = u16(p + 32);
        if (at + 46 + nameLength + extraLength + commentLength > directory.size())
            return listing;
        const QByteArray rawName(p + 46, nameLength);
        // Bit 11: the name is UTF-8; older zips use the DOS code page,
        // which matches for plain ASCII names.
        QString name = (flags & 0x800) ? QString::fromUtf8(rawName) : QString::fromLatin1(rawName);
        const char *extra = p + 46 + nameLength;
        QString encryption;
        for (int e = 0; e + 4 <= extraLength;) {
            const int id = u16(extra + e);
            const int length = u16(extra + e + 2);
            const char *data = extra + e + 4;
            if (e + 4 + length > extraLength)
                break;
            if (id == 0x0001) {
                // Zip64: the sizes that didn't fit, in this order.
                int k = 0;
                if (item.size == 0xffffffff && k + 8 <= length) {
                    item.size = qint64(u64(data + k));
                    k += 8;
                }
                if (item.packedSize == 0xffffffff && k + 8 <= length)
                    item.packedSize = qint64(u64(data + k));
            } else if (id == 0x9901 && length >= 7) {
                // WinZip AES: its strength and the method underneath.
                const int strength = quint8(data[4]);
                encryption = QStringLiteral("AES-%1").arg(strength == 1 ? 128 : strength == 2 ? 192 : 256);
                method = u16(data + 5);
            }
            e += 4 + length;
        }
        if (encryption.isEmpty() && (flags & 1))
            encryption = QStringLiteral("ZipCrypto");
        item.method = encryption.isEmpty() ? methodName(method) : encryption + ' ' + methodName(method);
        while (name.endsWith('/'))
            name.chop(1);
        if (!name.isEmpty())
            listing.items.insert(name, item);
        at += 46 + nameLength + extraLength + commentLength;
    }
    listing.ok = true;
    return listing;
}

bool setComment(const QString &path, const QString &comment, QString *error) {
    const QByteArray text = comment.toUtf8();
    if (text.size() > 0xffff) {
        *error = tr("A zip's comment can be up to 65,535 bytes long.");
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadWrite)) {
        *error = tr("Couldn't change %1: %2").arg(path, file.errorString());
        return false;
    }
    QByteArray tail;
    const qint64 end = findEnd(file, &tail);
    if (end < 0) {
        *error = tr("%1 isn't a zip, or its end is damaged.").arg(path);
        return false;
    }
    // The comment first and the length last, so a write cut short leaves
    // the old length, which readers take with bytes to spare after it.
    if (!file.seek(end + kEndSize) || file.write(text) != text.size() || !file.resize(end + kEndSize + text.size())) {
        *error = tr("Couldn't change %1: %2").arg(path, file.errorString());
        return false;
    }
    const char length[2] = {char(text.size() & 0xff), char((text.size() >> 8) & 0xff)};
    if (!file.seek(end + 20) || file.write(length, 2) != 2 || !file.flush()) {
        *error = tr("Couldn't change %1: %2").arg(path, file.errorString());
        return false;
    }
    return true;
}

} // namespace ZipDirectory
