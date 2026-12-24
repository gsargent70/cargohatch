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

    if (kind == "jpeg" && format.id == "jpeg" && options.crop.isEmpty() && options.size == Options::Size::Same &&
        options.keepDetails && !options.turn.isNone()) {
        if (turnJpeg(source, target, options.turn, stopped))
            return target;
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
    return target;
}

} // namespace ImageConvert
