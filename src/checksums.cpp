#include "checksums.h"

#include <QCryptographicHash>
#include <QFile>
#include <QRegularExpression>

#include <array>
#include <optional>

namespace Checksums {

namespace {

// The CRC-32 zip and PNG use (polynomial 0xEDB88320, reflected).
const std::array<quint32, 256> &crcTable() {
    static const std::array<quint32, 256> table = [] {
        std::array<quint32, 256> t{};
        for (quint32 i = 0; i < 256; ++i) {
            quint32 c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    return table;
}

class Hasher {
public:
    explicit Hasher(Algorithm a) {
        if (a != Algorithm::Crc32)
            m_hash.emplace(method(a));
    }
    void add(const char *data, qint64 size) {
        if (m_hash) {
            m_hash->addData(QByteArrayView(data, size));
            return;
        }
        const auto &table = crcTable();
        for (qint64 i = 0; i < size; ++i)
            m_crc = table[(m_crc ^ quint8(data[i])) & 0xff] ^ (m_crc >> 8);
    }
    QString result() const {
        if (m_hash)
            return QString::fromLatin1(m_hash->result().toHex());
        return QStringLiteral("%1").arg(m_crc ^ 0xFFFFFFFFu, 8, 16, QLatin1Char('0'));
    }

private:
    static QCryptographicHash::Algorithm method(Algorithm a) {
        switch (a) {
        case Algorithm::Md5: return QCryptographicHash::Md5;
        case Algorithm::Sha1: return QCryptographicHash::Sha1;
        case Algorithm::Sha512: return QCryptographicHash::Sha512;
        case Algorithm::Sha3_256: return QCryptographicHash::Sha3_256;
        case Algorithm::Blake2b512: return QCryptographicHash::Blake2b_512;
        default: return QCryptographicHash::Sha256;
        }
    }
    std::optional<QCryptographicHash> m_hash;
    quint32 m_crc = 0xFFFFFFFFu;
};

} // namespace

QString name(Algorithm a) {
    switch (a) {
    case Algorithm::Crc32: return QStringLiteral("CRC32");
    case Algorithm::Md5: return QStringLiteral("MD5");
    case Algorithm::Sha1: return QStringLiteral("SHA-1");
    case Algorithm::Sha256: return QStringLiteral("SHA-256");
    case Algorithm::Sha512: return QStringLiteral("SHA-512");
    case Algorithm::Sha3_256: return QStringLiteral("SHA3-256");
    case Algorithm::Blake2b512: return QStringLiteral("BLAKE2b-512");
    case Algorithm::Count: break;
    }
    return {};
}

QString id(Algorithm a) {
    return name(a).toLower().remove('-');
}

Algorithm fromId(const QString &text) {
    for (int i = 0; i < int(Algorithm::Count); ++i)
        if (id(Algorithm(i)) == text)
            return Algorithm(i);
    return Algorithm::Sha256;
}

Algorithm guess(const QString &hex) {
    switch (hex.size()) {
    case 8: return Algorithm::Crc32;
    case 32: return Algorithm::Md5;
    case 40: return Algorithm::Sha1;
    case 64: return Algorithm::Sha256;
    case 128: return Algorithm::Sha512;
    default: return Algorithm::Count;
    }
}

QString ofFile(const QString &path, Algorithm algorithm, QString *error, const std::atomic<bool> *cancel,
               const std::function<void(qint64)> &progress) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = file.errorString();
        return {};
    }
    Hasher hasher(algorithm);
    QByteArray buffer(1 << 20, Qt::Uninitialized);
    qint64 total = 0;
    for (;;) {
        if (cancel && *cancel)
            return {};
        const qint64 got = file.read(buffer.data(), buffer.size());
        if (got < 0) {
            if (error)
                *error = file.errorString();
            return {};
        }
        if (got == 0)
            break;
        hasher.add(buffer.constData(), got);
        total += got;
        if (progress)
            progress(total);
    }
    return hasher.result();
}

QString ofData(const QByteArray &data, Algorithm algorithm) {
    Hasher hasher(algorithm);
    hasher.add(data.constData(), data.size());
    return hasher.result();
}

QString pasted(const QString &text) {
    static const QRegularExpression hex(QStringLiteral("\\b[0-9a-fA-F]{8,128}\\b"));
    const QRegularExpressionMatch m = hex.match(text);
    return m.hasMatch() ? m.captured().toLower() : QString();
}

} // namespace Checksums
