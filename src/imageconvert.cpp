#include "imageconvert.h"

#include <QColorSpace>
#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QMimeDatabase>
#include <QPainter>
#include <QProcess>
#include <QStandardPaths>
#include <QTransform>
#include <QtEndian>

#include <functional>
#include <mutex>

#include "filetags.h"
#include "imageformats.h"

namespace ImageConvert {

namespace {

std::mutex s_lock;
QString s_jpegTran;
bool s_jpegTranSet = false;

QString tr(const char *text) {
    return QCoreApplication::translate("ImageConvert", text);
}

QString jpegTran() {
    std::lock_guard<std::mutex> lock(s_lock);
    return s_jpegTranSet ? s_jpegTran : QStandardPaths::findExecutable(QStringLiteral("jpegtran"));
}

using Stopped = std::function<bool()>;

bool run(const QString &program, const QStringList &arguments, const Stopped &stopped) {
    QProcess process;
    process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardOutputFile(QProcess::nullDevice());
    process.start(program, arguments);
    if (!process.waitForStarted())
        return false;
    const QDeadlineTimer deadline(300000);
    while (!process.waitForFinished(200) && process.state() != QProcess::NotRunning)
        if (deadline.hasExpired() || (stopped && stopped())) {
            process.kill();
            process.waitForFinished();
            return false;
        }
    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

// What the file's bytes are, whatever its name says: an id from formats(),
// or the reader's own name for another kind.
QString kindOf(const QString &path) {
    const QByteArray format = QImageReader(path).format();
    return format == "jpg" ? QStringLiteral("jpeg") : format == "tif" ? QStringLiteral("tiff") : QString::fromLatin1(format);
}

// Whether it says anything about itself, as far as can be told without
// ExifTool: the blocks for that are near the start.
bool hasDetails(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray start = file.read(256 * 1024);
    return start.contains("Exif") || start.contains("eXIf") || start.contains("http://ns.adobe.com/xap/") ||
           start.contains("Photoshop 3.0");
}

// How the picture has to be turned to be upright.
Turn uprightTurn(const QString &path) {
    switch (int(QImageReader(path).transformation())) {
    case QImageIOHandler::TransformationMirror: return {true, 0};
    case QImageIOHandler::TransformationFlip: return {true, 2};
    case QImageIOHandler::TransformationRotate180: return {false, 2};
    case QImageIOHandler::TransformationRotate90: return {false, 1};
    case QImageIOHandler::TransformationMirrorAndRotate90: return {true, 1};
    case QImageIOHandler::TransformationFlipAndRotate90: return {true, 3};
    case QImageIOHandler::TransformationRotate270: return {false, 3};
    default: return {};
    }
}

// A JPEG only turned stays exactly what it was, if its sides allow.
bool turnJpeg(const QString &source, const QString &target, const Turn &turn, const Stopped &stopped) {
    const QString program = jpegTran();
    if (program.isEmpty())
        return false;
    const Turn upright = uprightTurn(source);
    // The file says it's to be turned: that has to come out too.
    if (!upright.isNone() && !FileTags::canRead(FileTags::Kind::Picture))
        return false;
    const Turn whole = upright.then(turn);
    static const QStringList plain[] = {{}, {"-rotate", "90"}, {"-rotate", "180"}, {"-rotate", "270"}};
    static const QStringList mirrored[] = {{"-flip", "horizontal"}, {"-transverse"}, {"-flip", "vertical"}, {"-transpose"}};
    const QStringList how = whole.mirrored ? mirrored[whole.quarters] : plain[whole.quarters];
    if (!run(program, QStringList{"-copy", "all", "-perfect"} + how + QStringList{"-outfile", target, source}, stopped))
        return false;
    if (!FileTags::canRead(FileTags::Kind::Picture))
        return true;
    QString error;
    return FileTags::tidyTurned(target, &error);
}

// Where the JPEG that starts at `from` ends, or -1 if it doesn't.
qint64 jpegEnd(const uchar *data, qint64 size, qint64 from) {
    if (from + 4 > size || data[from] != 0xff || data[from + 1] != 0xd8)
        return -1;
    qint64 at = from + 2;
    while (at + 1 < size) {
        // In the picture itself, 0xff is followed by 0 or a restart's
        // number; between the blocks there can be any number of them.
        if (data[at] != 0xff || data[at + 1] == 0xff || data[at + 1] == 0) {
            ++at;
            continue;
        }
        const uchar kind = data[at + 1];
        at += 2;
        if (kind == 0xd9)
            return at;
        if (kind == 0x01 || (kind >= 0xd0 && kind <= 0xd8))
            continue;
        if (at + 2 > size)
            return -1;
        at += qMax(2, data[at] << 8 | data[at + 1]);
    }
    return -1;
}

// What follows a JPEG's picture: other pictures (a preview, or how bright
// it gets on an HDR screen), then anything else, from `rest` on, which is a
// phone's video of the moment as a rule. -1 if there's nothing else.
struct After {
    qint64 rest = -1;
    bool hdr = false;
};

After afterJpeg(const QString &path) {
    After after;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.peek(2) != QByteArray("\xff\xd8", 2))
        return after;
    const qint64 size = file.size();
    const uchar *data = file.map(0, size);
    if (!data)
        return after;
    qint64 at = jpegEnd(data, size, 0);
    while (at >= 0 && at < size) {
        // Some leave a gap before the next picture; a video starts with
        // zeros of its own.
        qint64 next = at;
        while (next < size && data[next] == 0)
            ++next;
        if (next == size)
            break;
        const qint64 end = jpegEnd(data, size, next);
        if (end < 0) {
            after.rest = at;
            break;
        }
        const QByteArray picture = QByteArray::fromRawData(reinterpret_cast<const char *>(data + next), end - next);
        after.hdr = after.hdr || picture.contains("hdr-gain-map") || picture.contains("iso:ts:21496");
        at = end;
    }
    return after;
}

// Puts what followed the picture in `source` after the one in `target`.
// Phones find their video by counting back from the end of the file. Says
// why, if it couldn't.
QString appendRest(const QString &source, qint64 from, const QString &target) {
    QFile in(source), out(target);
    if (!in.open(QIODevice::ReadOnly) || !in.seek(from))
        return in.errorString();
    if (!out.open(QIODevice::WriteOnly | QIODevice::Append))
        return out.errorString();
    qint64 left = in.size() - from;
    while (left > 0) {
        const QByteArray part = in.read(qMin<qint64>(left, 1 << 20));
        if (part.isEmpty())
            return in.errorString();
        if (out.write(part) != part.size())
            return out.errorString();
        left -= part.size();
    }
    return out.flush() ? QString() : out.errorString();
}

// A PNG that moves says so before its first picture; readers that don't
// know about it see that one alone.
bool isMovingPng(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.read(8) != QByteArray("\x89PNG\r\n\x1a\n", 8))
        return false;
    while (true) {
        const QByteArray head = file.read(8);
        if (head.size() < 8 || head.endsWith("IDAT") || head.endsWith("IEND"))
            return false;
        if (head.endsWith("acTL"))
            return true;
        const qint64 length = qFromBigEndian<quint32>(head.constData());
        if (!file.seek(file.pos() + length + 4))
            return false;
    }
}

// How many pictures ImageMagick finds in a file Qt can't read; 0 if it
// doesn't say.
int countWithMagick(const QString &path) {
    const QString program = ImageFormats::imageMagick();
    if (program.isEmpty())
        return 0;
    QProcess process;
    process.setStandardInputFile(QProcess::nullDevice());
    process.start(program, {"identify", "-format", "x", path});
    if (!process.waitForStarted() || !process.waitForFinished(120000)) {
        process.kill();
        process.waitForFinished();
        return 0;
    }
    return int(process.readAllStandardOutput().count('x'));
}

// Writes and closes the picture, and makes sure that all of it got there: a
// full drive can show only as the last of it is written.
QString writeImage(const QImage &image, const QString &path, const QByteArray &format,
                   const std::function<void(QImageWriter &)> &setUp) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return file.errorString();
    QImageWriter writer(&file, format);
    setUp(writer);
    if (!writer.write(image))
        return file.error() == QFileDevice::NoError ? writer.errorString() : file.errorString();
    if (!file.flush() || file.error() != QFileDevice::NoError)
        return file.errorString();
    file.close();
    return file.error() == QFileDevice::NoError ? QString() : file.errorString();
}

} // namespace

Turn Turn::then(const Turn &next) const {
    return {mirrored != next.mirrored, (((next.mirrored ? -quarters : quarters) + next.quarters) % 4 + 4) % 4};
}

void setJpegTran(const QString &program) {
    std::lock_guard<std::mutex> lock(s_lock);
    s_jpegTran = program;
    s_jpegTranSet = true;
}

QList<Format> formats() {
    QList<Format> all{
        {"jpeg", tr("JPEG"), "jpg", true, true, false},     {"png", tr("PNG"), "png", false, true, false},
        {"webp", tr("WebP"), "webp", true, true, false},    {"tiff", tr("TIFF"), "tif", false, true, false},
        {"bmp", tr("BMP"), "bmp", false, false, false},     {"gif", tr("GIF"), "gif", false, false, false},
        {"avif", tr("AVIF"), "avif", true, true, false},    {"jxl", tr("JPEG XL"), "jxl", true, true, false},
    };
    static const QList<QByteArray> own = QImageWriter::supportedImageFormats();
    const bool magick = !ImageFormats::imageMagick().isEmpty();
    for (Format &format : all)
        format.available = own.contains(format.id.toLatin1()) || magick;
    return all;
}

Format formatOf(const QString &id) {
    for (const Format &format : formats())
        if (format.id == id)
            return format;
    return {};
}

QString nameFor(const QString &source, const Options &options) {
    const QFileInfo info(source);
    const QString extension = options.format.isEmpty() ? info.suffix() : formatOf(options.format).extension;
    // ".jpg" is a name without an extension, not one with nothing before it.
    QString stem = info.completeBaseName();
    const bool hidden = stem.isEmpty() && options.format.isEmpty();
    if (stem.isEmpty())
        stem = info.fileName();
    return stem + options.suffix + (extension.isEmpty() || hidden ? QString() : '.' + extension);
}

QRect cropOf(const QSize &size, const QRectF &crop) {
    const QRect whole(QPoint(0, 0), size);
    if (crop.isEmpty())
        return whole;
    const QPoint from(qRound(crop.left() * size.width()), qRound(crop.top() * size.height()));
    const QPoint to(qRound(crop.right() * size.width()), qRound(crop.bottom() * size.height()));
    return QRect(from, QSize(to.x() - from.x(), to.y() - from.y()).expandedTo(QSize(1, 1))).intersected(whole);
}

QSize sizeFor(const QSize &size, const Options &options) {
    QSize now = cropOf(size, options.crop).size();
    if (options.turn.quarters % 2)
        now.transpose();
    QSize to = now;
    if (options.size == Options::Size::Percent)
        to = QSize(qRound(now.width() * options.percent / 100.0), qRound(now.height() * options.percent / 100.0));
    else if (options.size == Options::Size::Within)
        to = now.scaled(options.within, Qt::KeepAspectRatio);
    if (options.neverEnlarge && (to.width() > now.width() || to.height() > now.height()))
        to = now;
    return to.expandedTo(QSize(1, 1));
}

bool hasSeveral(const QString &path) {
    QImageReader reader(path);
    // An icon's pictures are one, at several sizes.
    if (reader.format() == "ico" || reader.format() == "icns")
        return false;
    if (reader.imageCount() > 1 || isMovingPng(path))
        return true;
    if (!reader.canRead())
        return countWithMagick(path) > 1;
    // Some can't say how many there are without going on to the next.
    return reader.supportsAnimation() && reader.canRead() && !reader.read().isNull() && reader.canRead();
}

Loss lossOf(const QString &source, const Options &options) {
    const After after = afterJpeg(source);
    const QString format = options.format.isEmpty() ? QStringLiteral("jpeg") : options.format;
    if (after.rest >= 0 && (format != "jpeg" || !options.keepDetails))
        return Loss::Video;
    return after.hdr ? Loss::Hdr : Loss::Nothing;
}

QString make(const QString &source, const Options &options, const QString &scratch, QString *error, QString *warning,
             const std::function<bool()> &stopped) {
    const auto fail = [error](const QString &why) {
        *error = why;
        return QString();
    };
    const QString name = QFileInfo(source).fileName();
    const QString mime = QMimeDatabase().mimeTypeForFile(source).name();
    // Many cameras' own files start like a TIFF, and one developed and
    // written as that would take the place of what the camera saw.
    if (options.format.isEmpty() && ImageFormats::isCameraRaw(mime))
        return fail(tr("%1 is a camera's own file, which can't be changed. Save or convert it as another kind of picture.").arg(name));
    const QString kind = kindOf(source);
    const Format format = formatOf(options.format.isEmpty() ? kind : options.format);
    if (format.id.isEmpty())
        return fail(tr("CargoHatch can't write this kind of picture, so %1 needs another kind chosen for it.").arg(name));
    if (!format.available)
        return fail(tr("Writing %1 pictures needs ImageMagick (the imagemagick package).").arg(format.title));
    const QString target = scratch + "/picture." + format.extension;
    QFile::remove(target);

    // A video that's part of the photo stays with it, but one that's to say
    // nothing of where it was taken can't keep that.
    const auto finished = [&] {
        if (kind != "jpeg" || format.id != "jpeg" || !options.keepDetails)
            return target;
        const qint64 rest = afterJpeg(source).rest;
        const QString why = rest < 0 ? QString() : appendRest(source, rest, target);
        if (why.isEmpty())
            return target;
        QFile::remove(target);
        return fail(tr("%1 couldn't be made: %2").arg(nameFor(source, options), why));
    };

    if (kind == "jpeg" && format.id == "jpeg" && options.crop.isEmpty() && options.size == Options::Size::Same &&
        options.keepDetails && !options.turn.isNone()) {
        if (turnJpeg(source, target, options.turn, stopped))
            return finished();
        QFile::remove(target);
    }

    const ImageFormats::Result read =
        ImageFormats::read(source, mime, 0, ImageFormats::Raw::Developed);
    QImage image = read.image;
    if (image.isNull())
        return fail(read.error.isEmpty() ? tr("%1 isn't a picture CargoHatch can read.").arg(name) : name + ": " + read.error);
    // A PNG's texts, which can say where it was taken, come along with the
    // picture and are written into the new one.
    if (!options.keepDetails)
        for (const QString &key : image.textKeys())
            image.setText(key, QString());
    if (!options.crop.isEmpty()) {
        const QRect crop = cropOf(image.size(), options.crop);
        if (crop.isEmpty())
            return fail(tr("The part chosen isn't in %1.").arg(name));
        image = image.copy(crop);
    }
    Options rest = options;
    rest.crop = {};
    const QSize size = sizeFor(image.size(), rest);
    if (options.turn.mirrored)
        image = image.flipped(Qt::Horizontal);
    if (options.turn.quarters)
        image = image.transformed(QTransform().rotate(90 * options.turn.quarters));
    if (image.size() != size)
        image = image.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    // These have no see-through parts: white is what's usually behind them.
    if (image.hasAlphaChannel() && (format.id == "jpeg" || format.id == "bmp")) {
        QImage solid(image.size(), QImage::Format_RGB32);
        solid.fill(Qt::white);
        solid.setColorSpace(image.colorSpace());
        solid.setDotsPerMeterX(image.dotsPerMeterX());
        solid.setDotsPerMeterY(image.dotsPerMeterY());
        QPainter(&solid).drawImage(0, 0, image);
        image = solid;
    }

    static const QList<QByteArray> own = QImageWriter::supportedImageFormats();
    if (own.contains(format.id.toLatin1())) {
        const QString why = writeImage(image, target, format.id.toLatin1(), [&](QImageWriter &writer) {
            if (format.lossy) {
                writer.setQuality(options.quality);
                writer.setOptimizedWrite(true);
            }
            if (format.id == "tiff")
                writer.setCompression(1); // LZW: smaller, and nothing lost
        });
        if (!why.isEmpty())
            return fail(tr("%1 couldn't be made: %2").arg(nameFor(source, options), why));
    } else {
        const QString between = scratch + "/between.png";
        const QString why = writeImage(image, between, "png", [](QImageWriter &writer) { writer.setCompression(1); });
        const bool made = why.isEmpty() && run(ImageFormats::imageMagick(), {between, "-quality", QString::number(options.quality), target}, stopped);
        QFile::remove(between);
        if (!made || QFileInfo(target).size() == 0)
            return fail(tr("%1 couldn't be made: %2")
                            .arg(nameFor(source, options), why.isEmpty() ? tr("ImageMagick couldn't write it.") : why));
    }
    if (options.keepDetails && format.details && !FileTags::canRead(FileTags::Kind::Picture)) {
        if (hasDetails(source))
            *warning = tr("that needs ExifTool (the perl-image-exiftool package).");
    } else if (options.keepDetails && format.details) {
        QString why;
        // ExifTool takes "%d" and the like in this name for codes, so it
        // gets a plain one.
        const QString plain = scratch + "/source";
        QFile::remove(plain);
        const bool linked = QFile::link(QFileInfo(source).absoluteFilePath(), plain);
        const bool copied = FileTags::copyDetails(linked ? plain : source, target, &why);
        QFile::remove(plain);
        if (!copied)
            *warning = why.isEmpty() ? tr("ExifTool couldn't copy them.") : why;
    }
    return finished();
}

} // namespace ImageConvert
