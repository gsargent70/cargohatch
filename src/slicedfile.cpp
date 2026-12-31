#include "slicedfile.h"

#include "zipdevice.h"

#include <QBuffer>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QXmlStreamReader>
#include <QtEndian>

#include <cmath>
#include <zlib.h>

namespace {

// How much of the start and end of G-code is looked at. The pictures are at
// the start and the settings at the end, some slicers have it all at one.
constexpr qint64 kHead = 8 << 20, kTail = 1 << 20;
// The most a picture or a list of settings is unpacked to.
constexpr qint64 kMostBytes = 32 << 20;
constexpr int kMostSide = 8192;

// The numbers in "12.3, 4.5" added up, as there's one for each filament.
double total(QStringView text) {
    double sum = 0;
    bool any = false;
    for (QStringView part : text.split(',')) {
        part = part.trimmed();
        qsizetype end = 0;
        while (end < part.size() && (part.at(end).isDigit() || part.at(end) == '.'))
            ++end;
        bool ok = false;
        const double value = part.left(end).toDouble(&ok);
        if (ok && std::isfinite(value) && value < 1e9) {
            sum += value;
            any = true;
        }
    }
    return any ? sum : -1;
}

// "1d 9h 54m 3s", "2 hours 5 minutes", or seconds by themselves.
qint64 secondsIn(const QString &text) {
    static const QRegularExpression part("(\\d+(?:\\.\\d+)?)\\s*([dhms])", QRegularExpression::CaseInsensitiveOption);
    double sum = 0;
    bool any = false;
    for (auto it = part.globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        const char unit = match.captured(2).toLower().at(0).toLatin1();
        sum += match.captured(1).toDouble() * (unit == 'd' ? 86400 : unit == 'h' ? 3600 : unit == 'm' ? 60 : 1);
        any = true;
    }
    if (!any)
        sum = text.toDouble(&any);
    return any && sum > 0 && sum < 1e9 ? qRound64(sum) : -1;
}

// Unpacks zlib data that says it holds `full` bytes; empty if it doesn't.
// qUncompress() takes the size as a hint and goes on past it, so a small
// file could fill the memory.
QByteArray unpacked(const QByteArray &packed, qint64 full) {
    if (full <= 0)
        return {};
    QByteArray out(full, Qt::Uninitialized);
    uLongf size = uLongf(full);
    const int result = ::uncompress(reinterpret_cast<Bytef *>(out.data()), &size,
                                    reinterpret_cast<const Bytef *>(packed.constData()), uLong(packed.size()));
    return result == Z_OK && qint64(size) == full ? out : QByteArray();
}

template <typename T> void keep(T *to, T value) {
    if (*to < 0 && value > 0)
        *to = value;
}

// One line of what a slicer wrote, in the words of whichever it was.
void takeFact(const QString &name, const QString &value, SlicedFile *file) {
    const QString key = name.trimmed().toLower();
    if (key.isEmpty() || value.isEmpty())
        return;
    if (key == "total estimated time" || key == "estimated printing time (normal mode)" ||
        key == "estimated printing time" || key == "time" || key == "build time" || key == "print time")
        keep(&file->seconds, secondsIn(value));
    else if (key == "layer_height" || key == "layer height" || key == "layerheight")
        keep(&file->layerHeight, total(value));
    else if (key == "layer_count" || key == "total layer number" || key == "total layers count")
        keep(&file->layers, qint64(total(value)));
    else if (key == "total filament used [g]" || key == "filament used [g]" || key == "total filament weight [g]" ||
             key == "plastic weight")
        keep(&file->grams, total(value));
    else if (key == "filament used [mm]" || key == "total filament length [mm]" || key == "filament length")
        keep(&file->metres, total(value) / 1000);
    else if (key == "filament used" && value.contains('m') && !value.contains("mm"))
        keep(&file->metres, total(value));
}

// The Quite OK Image Format, qoiformat.org, which Prusa's slicer uses.
QImage readQoi(const QByteArray &bytes) {
    if (bytes.size() < 14 || !bytes.startsWith("qoif"))
        return {};
    const auto *data = reinterpret_cast<const uchar *>(bytes.constData());
    const quint32 width = qFromBigEndian<quint32>(data + 4), height = qFromBigEndian<quint32>(data + 8);
    if (!width || !height || width > kMostSide || height > kMostSide)
        return {};
    QImage image(int(width), int(height), QImage::Format_ARGB32);
    if (image.isNull())
        return {};
    QRgb seen[64] = {}, pixel = qRgba(0, 0, 0, 255);
    qsizetype at = 14;
    int run = 0;
    for (int y = 0; y < image.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            if (run > 0) {
                --run;
            } else {
                if (at >= bytes.size())
                    return {};
                const uchar tag = data[at++];
                const qsizetype more = tag == 0xff ? 4 : tag == 0xfe ? 3 : (tag >> 6) == 2 ? 1 : 0;
                if (at + more > bytes.size())
                    return {};
                int r = qRed(pixel), g = qGreen(pixel), b = qBlue(pixel), a = qAlpha(pixel);
                if (tag >= 0xfe) {
                    r = data[at], g = data[at + 1], b = data[at + 2];
                    if (tag == 0xff)
                        a = data[at + 3];
                } else if (tag >> 6 == 0) {
                    const QRgb old = seen[tag & 63];
                    r = qRed(old), g = qGreen(old), b = qBlue(old), a = qAlpha(old);
                } else if (tag >> 6 == 1) {
                    r += ((tag >> 4) & 3) - 2, g += ((tag >> 2) & 3) - 2, b += (tag & 3) - 2;
                } else if (tag >> 6 == 2) {
                    const int green = (tag & 63) - 32;
                    r += green - 8 + (data[at] >> 4), g += green, b += green - 8 + (data[at] & 15);
                } else {
                    run = tag & 63;
                }
                at += more;
                pixel = qRgba(r & 255, g & 255, b & 255, a);
                seen[(qRed(pixel) * 3 + qGreen(pixel) * 5 + qBlue(pixel) * 7 + a * 11) % 64] = pixel;
            }
            line[x] = pixel;
        }
    }
    return image;
}

QImage readPicture(const QByteArray &bytes) {
    if (bytes.startsWith("qoif"))
        return readQoi(bytes);
    QBuffer buffer;
    buffer.setData(bytes);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    const QSize size = reader.size();
    if (size.width() > kMostSide || size.height() > kMostSide)
        return {};
    return reader.read();
}

// The biggest one is shown.
void takePicture(const QImage &image, SlicedFile *file) {
    if (qint64(image.width()) * image.height() > qint64(file->picture.width()) * file->picture.height())
        file->picture = image;
}

// What's in G-code's comments: "; name = value", ";NAME:value", and pictures
// as "; thumbnail begin 220x124 5432", lines of base64, and an end.
void takeComments(const QByteArray &text, SlicedFile *file) {
    QByteArray picture;
    bool inPicture = false;
    for (qsizetype from = 0; from < text.size();) {
        qsizetype to = text.indexOf('\n', from);
        if (to < 0)
            to = text.size();
        const QByteArrayView whole = QByteArrayView(text).sliced(from, to - from);
        from = to + 1;
        if (!whole.startsWith(';') || whole.size() > 4096)
            continue;
        const QByteArrayView line = whole.sliced(1).trimmed();
        if (line.startsWith("thumbnail")) {
            // Also thumbnail_JPG and thumbnail_QOI; what it is shows inside.
            const QByteArray said = line.toByteArray();
            if (said.contains(" begin")) {
                inPicture = true;
                picture.clear();
                continue;
            }
            if (inPicture && said.contains(" end")) {
                inPicture = false;
                takePicture(readPicture(QByteArray::fromBase64(picture)), file);
                continue;
            }
        }
        if (inPicture) {
            picture += line;
            continue;
        }
        // Bambu's has two to a line: "model printing time: 5m; total ...".
        for (const QString &part : QString::fromUtf8(line).split(';')) {
            static const QRegularExpression parts("^([^=:,]+?)\\s*[=:,]\\s*(.*)$");
            if (const auto match = parts.match(part.trimmed()); match.hasMatch())
                takeFact(match.captured(1), match.captured(2), file);
        }
    }
}

void readGcode(QIODevice *device, SlicedFile *file) {
    const QByteArray head = device->read(kHead);
    takeComments(head, file);
    const qint64 rest = device->size() - head.size();
    if (rest > 0 && device->seek(device->size() - qMin(rest, kTail)))
        takeComments(device->read(kTail), file);
}

// Prusa's binary G-code, by libbgcode's published specification.
void readBinaryGcode(QIODevice *device, SlicedFile *file) {
    const QByteArray head = device->read(10);
    if (head.size() < 10)
        return;
    const int checksum = qFromLittleEndian<quint16>(head.constData() + 8) == 1 ? 4 : 0;
    for (int i = 0; i < 1000; ++i) {
        const QByteArray block = device->read(8);
        if (block.size() < 8)
            return;
        const int type = qFromLittleEndian<quint16>(block.constData());
        const int packing = qFromLittleEndian<quint16>(block.constData() + 2);
        const qint64 full = qFromLittleEndian<quint32>(block.constData() + 4);
        qint64 size = full;
        if (packing) {
            const QByteArray packed = device->read(4);
            if (packed.size() < 4)
                return;
            size = qFromLittleEndian<quint32>(packed.constData());
        }
        // The movements themselves come last.
        if (type == 1)
            return;
        device->read(type == 5 ? 6 : 2);
        const qint64 next = device->pos() + size + checksum;
        if (next > device->size())
            return;
        if (size <= kMostBytes && full <= kMostBytes && packing <= 1) {
            QByteArray data = device->read(size);
            if (packing)
                data = unpacked(data, full);
            if (type == 5)
                takePicture(readPicture(data), file);
            else
                for (const QByteArray &line : data.split('\n'))
                    if (const qsizetype equals = line.indexOf('='); equals > 0)
                        takeFact(QString::fromUtf8(line.left(equals)), QString::fromUtf8(line.mid(equals + 1)).trimmed(), file);
        }
        if (!device->seek(next))
            return;
    }
}

// Bambu's and Orca's: a 3MF with the G-code and a picture of each plate.
void read3mf(QIODevice *device, SlicedFile *file) {
    int pictured = 0;
    QByteArray shown;
    int plates = 0;
    double seconds = 0, grams = 0, metres = 0;
    bool sliced = false;
    static const QRegularExpression plate("^Metadata/plate_(\\d+)\\.png$");
    ZipDevice::each(device, [&](const QString &name, QIODevice *contents) {
        if (const auto match = plate.match(name); match.hasMatch()) {
            // The first plate's, whatever order they're in.
            const int number = match.captured(1).toInt();
            if (!pictured || number < pictured) {
                shown = contents->read(kMostBytes);
                pictured = number;
            }
        } else if (name.endsWith(QLatin1String(".gcode"))) {
            sliced = true;
        } else if (name == QLatin1String("Metadata/slice_info.config")) {
            QXmlStreamReader xml(contents);
            while (!xml.atEnd()) {
                if (xml.readNext() != QXmlStreamReader::StartElement)
                    continue;
                const auto attributes = xml.attributes();
                const auto value = attributes.value(u"value");
                if (xml.name() == u"plate")
                    ++plates;
                else if (xml.name() == u"filament")
                    metres += qMax(0.0, total(attributes.value(u"used_m")));
                else if (xml.name() == u"metadata" && attributes.value(u"key") == u"prediction")
                    seconds += qMax(0.0, total(value));
                else if (xml.name() == u"metadata" && attributes.value(u"key") == u"weight")
                    grams += qMax(0.0, total(value));
            }
        } else if (name == QLatin1String("Metadata/project_settings.config")) {
            const QJsonObject settings = QJsonDocument::fromJson(contents->read(kMostBytes)).object();
            keep(&file->layerHeight, total(settings.value("layer_height").toString()));
        }
        return true;
    });
    // One that hasn't been sliced has the pictures but nothing to say.
    if (!sliced && seconds <= 0) {
        *file = {};
        return;
    }
    takePicture(readPicture(shown), file);
    keep(&file->seconds, qRound64(seconds));
    keep(&file->grams, grams);
    keep(&file->metres, metres);
    file->plates = qMax(1, plates);
}

// ChiTuBox's .ctb, .cbddlp and .photon.
void readChitu(QIODevice *device, SlicedFile *file) {
    const QByteArray head = device->read(112);
    if (head.size() < 112)
        return;
    const auto number = [](const QByteArray &from, int at) { return qFromLittleEndian<quint32>(from.constData() + at); };
    const auto real = [](const QByteArray &from, int at) {
        const float value = qFromLittleEndian<float>(from.constData() + at);
        return std::isfinite(value) && value > 0 && value < 1e6f ? double(value) : -1.0;
    };
    const quint32 magic = number(head, 0);
    if (magic == 0x12fd0107) {
        file->encrypted = true;
        return;
    }
    if (magic != 0x12fd0019 && magic != 0x12fd0086 && magic != 0x12fd0106)
        return;
    keep(&file->layerHeight, real(head, 32));
    keep(&file->layers, qint64(number(head, 68)));
    if (number(head, 4) > 1) {
        if (number(head, 76) < 100'000'000)
            keep(&file->seconds, qint64(number(head, 76)));
        if (device->seek(number(head, 84)))
            if (const QByteArray settings = device->read(60); settings.size() == 60) {
                keep(&file->millilitres, real(settings, 20));
                keep(&file->grams, real(settings, 24));
            }
    }
    for (const int at : {60, 72}) {
        if (!device->seek(number(head, at)))
            continue;
        const QByteArray about = device->read(16);
        if (about.size() < 16)
            continue;
        const quint32 width = number(about, 0), height = number(about, 4), size = number(about, 12);
        if (!width || !height || width > kMostSide || height > kMostSide || size > kMostBytes ||
            !device->seek(number(about, 8)))
            continue;
        // Five bits to a color, the green's sixth one saying that how many
        // more of the same there are comes next.
        const QByteArray data = device->read(size);
        QImage image(int(width), int(height), QImage::Format_RGB32);
        if (image.isNull())
            continue;
        const qint64 all = qint64(width) * height;
        qint64 done = 0;
        const auto word = [&data](qsizetype i) { return qFromLittleEndian<quint16>(data.constData() + i); };
        for (qsizetype i = 0; i + 1 < data.size() && done < all; i += 2) {
            const quint16 dot = word(i);
            int count = 1;
            if (dot & 0x20 && i + 3 < data.size()) {
                i += 2;
                count += word(i) & 0xfff;
            }
            const auto wide = [](int five) { return five << 3 | five >> 2; };
            const QRgb color = qRgb(wide(dot >> 11), wide(dot >> 6 & 31), wide(dot & 31));
            for (; count > 0 && done < all; --count, ++done)
                reinterpret_cast<QRgb *>(image.scanLine(int(done / width)))[done % width] = color;
        }
        if (done == all)
            takePicture(image, file);
    }
}

// Elegoo's .goo, by its published specification.
void readGoo(QIODevice *device, SlicedFile *file) {
    constexpr int kPictureAt = 27108, kSide = 290, kFactsAt = 195310;
    const QByteArray head = device->read(195477);
    // "DLP" is part of the mark that every one starts with.
    if (head.size() < 195477 || head.mid(8, 4) != QByteArray("DLP\0", 4))
        return;
    const auto real = [&head](int at) {
        const float value = qFromBigEndian<float>(head.constData() + at);
        return std::isfinite(value) && value > 0 && value < 1e9f ? double(value) : -1.0;
    };
    keep(&file->layers, qint64(qFromBigEndian<quint32>(head.constData() + kFactsAt)));
    keep(&file->layerHeight, real(kFactsAt + 22));
    if (const quint32 seconds = qFromBigEndian<quint32>(head.constData() + 195446); seconds < 100'000'000)
        keep(&file->seconds, qint64(seconds));
    // Cubic millimetres.
    keep(&file->millilitres, real(195450) / 1000);
    keep(&file->grams, real(195454));
    QImage image(kSide, kSide, QImage::Format_RGB16);
    for (int y = 0; y < kSide; ++y)
        qFromBigEndian<quint16>(head.constData() + kPictureAt + y * kSide * 2, kSide, image.scanLine(y));
    takePicture(image, file);
}

} // namespace

bool SlicedFile::hasFacts() const {
    return seconds > 0 || layerHeight > 0 || layers > 0 || grams > 0 || metres > 0 || millilitres > 0;
}

bool SlicedFile::isSliced(const QString &fileName) {
    static const QStringList kinds{".gcode", ".gco", ".g", ".bgcode", ".bgc", ".gcode.3mf",
                                   ".ctb",   ".cbddlp", ".photon", ".goo"};
    for (const QString &kind : kinds)
        if (fileName.endsWith(kind, Qt::CaseInsensitive))
            return true;
    return false;
}

std::shared_ptr<const SlicedFile> SlicedFile::read(QIODevice *device, const QString &fileName) {
    auto file = std::make_shared<SlicedFile>();
    const QByteArray start = device->peek(4);
    // What's in it says which it is, except that G-code is only words.
    if (start == "GCDE")
        readBinaryGcode(device, file.get());
    else if (start == QByteArray("PK\x03\x04", 4))
        read3mf(device, file.get());
    else if (start.endsWith(QByteArray("\xfd\x12", 2)))
        readChitu(device, file.get());
    else if (fileName.endsWith(".goo", Qt::CaseInsensitive))
        readGoo(device, file.get());
    else
        readGcode(device, file.get());
    if (file->picture.isNull() && !file->hasFacts() && !file->encrypted)
        return {};
    return file;
}
