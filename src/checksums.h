#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <atomic>
#include <functional>

// FCMD-09: checksums of files, for checking a download against the one its
// website gives, or two copies against each other.
namespace Checksums {

enum class Algorithm { Crc32, Md5, Sha1, Sha256, Sha512, Sha3_256, Blake2b512, Count };

// "SHA-256" and so on.
QString name(Algorithm algorithm);
// "sha256", for settings.
QString id(Algorithm algorithm);
Algorithm fromId(const QString &id);
// The algorithm whose checksums are this many hex digits long, guessing
// from a pasted checksum: 8 CRC32, 32 MD5, 40 SHA-1, 64 SHA-256, 128
// SHA-512. Count if none.
Algorithm guess(const QString &hex);

// The checksum of the file at `path` in lowercase hex, or an empty string
// with `error` set. `progress`, if given, hears the bytes read so far;
// it stops early, returning nothing, once `cancel` is set.
QString ofFile(const QString &path, Algorithm algorithm, QString *error,
               const std::atomic<bool> *cancel = nullptr, const std::function<void(qint64)> &progress = {});
// The checksum of some bytes, for tests.
QString ofData(const QByteArray &data, Algorithm algorithm);

// The hex checksum in what was pasted: the first run of hex digits, so a
// line from a SHA256SUMS file or a website works as well as the bare
// checksum. Lowercase; empty if there's none.
QString pasted(const QString &text);

} // namespace Checksums
