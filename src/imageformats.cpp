#include "imageformats.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QDebug>
#include <QImageReader>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTransform>

#include <libraw/libraw.h>

#include <mutex>

namespace ImageFormats {

namespace {

std::mutex settingsMutex;
QList<Converter> userConverters;
bool useMagick = true;
QString magickOverride;
bool magickSet = false;

QString tr(const char *text) {
    return QCoreApplication::translate("ImageFormats", text);
}

QImage fit(QImage image, int maxSide) {
    if (maxSide > 0 && (image.width() > maxSide || image.height() > maxSide))
        image = image.scaled(maxSide, maxSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return image;
}

// Reads encoded picture data, scaled as it's read when the format can.
QImage decode(const QByteArray &data, int maxSide, bool autoTransform, QSize *fullSize) {
    QBuffer buffer;
    buffer.setData(data);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    reader.setAutoTransform(autoTransform);
    const QSize size = reader.size();
    if (fullSize)
        *fullSize = size;
    if (size.isValid() && maxSide > 0 && (size.width() > maxSide || size.height() > maxSide))
        reader.setScaledSize(size.scaled(maxSide, maxSide, Qt::KeepAspectRatio));
    QImage image = reader.read();
    if (fullSize && !fullSize->isValid())
        *fullSize = image.size();
    return fit(image, maxSide);
}

// LibRaw's orientation: 3 is upside down, 5 a quarter turn anticlockwise,
// 6 a quarter turn clockwise.
QImage turn(const QImage &image, int flip) {
    int degrees = 0;
    if (flip == 3)
        degrees = 180;
    else if (flip == 5)
        degrees = 270;
    else if (flip == 6)
        degrees = 90;
    return degrees ? image.transformed(QTransform().rotate(degrees)) : image;
}

Result readRaw(const QString &path, int maxSide, Raw how) {
    Result r;
    LibRaw raw;
    if (raw.open_file(QFile::encodeName(path).constData()) != LIBRAW_SUCCESS)
        return r;
    const int flip = raw.imgdata.sizes.flip;
    QSize full(raw.imgdata.sizes.width, raw.imgdata.sizes.height);
    if (flip == 5 || flip == 6)
        full.transpose();
    r.fullSize = full;
    // The camera's own preview is quick to read; developing the raw data
    // takes seconds, so it's only done when there is no preview.
    if (how == Raw::Preview && raw.unpack_thumb() == LIBRAW_SUCCESS) {
        int error = 0;
        if (libraw_processed_image_t *thumb = raw.dcraw_make_mem_thumb(&error)) {
            QImage image;
            if (thumb->type == LIBRAW_IMAGE_JPEG) {
                image = decode(QByteArray(reinterpret_cast<const char *>(thumb->data), int(thumb->data_size)), 0,
                               false, nullptr);
            } else if (thumb->type == LIBRAW_IMAGE_BITMAP && thumb->colors == 3 && thumb->bits == 8) {
                image = QImage(thumb->data, thumb->width, thumb->height, thumb->width * 3, QImage::Format_RGB888)
                            .copy();
            }
            LibRaw::dcraw_clear_mem(thumb);
            if (!image.isNull()) {
                r.image = fit(turn(image, flip), maxSide);
                r.note = tr("The camera's preview");
                return r;
            }
        }
    }
    raw.imgdata.params.half_size = how == Raw::Preview;
    raw.imgdata.params.use_camera_wb = 1;
    if (raw.unpack() != LIBRAW_SUCCESS || raw.dcraw_process() != LIBRAW_SUCCESS) {
        r.error = tr("This camera's RAW files can't be read.");
        return r;
    }
    int error = 0;
    libraw_processed_image_t *developed = raw.dcraw_make_mem_image(&error);
    if (!developed) {
        r.error = tr("This camera's RAW files can't be read.");
        return r;
    }
    if (developed->colors == 3 && developed->bits == 8)
        r.image = fit(QImage(developed->data, developed->width, developed->height, developed->width * 3,
                             QImage::Format_RGB888)
                          .copy(),
                      maxSide);
    LibRaw::dcraw_clear_mem(developed);
    if (r.image.isNull())
        r.error = tr("This camera's RAW files can't be read.");
    else if (how == Raw::Preview)
        r.note = tr("Developed at half size; the file has no preview");
    return r;
}

// Runs `command` on `path` and reads the picture it writes out.
Result convert(const QString &path, const QString &command, int maxSide, bool *ran) {
    Result r;
    QStringList args = QProcess::splitCommand(command);
    *ran = false;
    if (args.isEmpty())
        return r;
    for (QString &arg : args)
        arg.replace(QLatin1String("%f"), path);
    const QString program = args.takeFirst();
    QProcess process;
    process.setProgram(program);
    process.setArguments(args);
    process.setStandardInputFile(QProcess::nullDevice());
    process.start();
    if (!process.waitForStarted(5000)) {
        r.error = tr("%1 couldn't be started.").arg(program);
        return r;
    }
    *ran = true;
    if (!process.waitForFinished(15000)) {
        process.kill();
        process.waitForFinished(1000);
        r.error = tr("%1 took too long to read the picture.").arg(QFileInfo(program).fileName());
        return r;
    }
    r.image = decode(process.readAllStandardOutput(), maxSide, true, &r.fullSize);
    if (r.image.isNull())
        r.error = tr("%1 didn't give a picture back.").arg(QFileInfo(program).fileName());
    return r;
}

} // namespace

QList<Converter> parse(const QStringList &lines, QStringList *errors) {
    QList<Converter> list;
    for (int i = 0; i < lines.size(); ++i) {
        const QString line = lines.at(i).trimmed();
        if (line.isEmpty() || line.startsWith('#'))
            continue;
        const int colon = line.indexOf(':');
        QString problem;
        Converter c;
        if (colon <= 0) {
            problem = tr("Put the extensions, then a colon, then the command.");
        } else {
            for (QString ext : line.left(colon).split(QRegularExpression("[\\s,]+"), Qt::SkipEmptyParts)) {
                while (ext.startsWith('.') || ext.startsWith('*'))
                    ext.remove(0, 1);
                if (!ext.isEmpty())
                    c.extensions << ext.toLower();
            }
            c.command = line.mid(colon + 1).trimmed();
            if (c.extensions.isEmpty())
                problem = tr("Say which extensions it's for.");
            else if (!c.command.contains(QLatin1String("%f")))
                problem = tr("Put %f in the command where the file goes.");
        }
        if (problem.isEmpty())
            list << c;
        else if (errors)
            *errors << tr("Line %1: %2").arg(i + 1).arg(problem);
    }
    return list;
}

void setConverters(const QList<Converter> &converters, bool useImageMagick) {
    std::lock_guard<std::mutex> lock(settingsMutex);
    userConverters = converters;
    useMagick = useImageMagick;
}

QString imageMagick() {
    std::lock_guard<std::mutex> lock(settingsMutex);
    if (magickSet)
        return magickOverride;
    return QStandardPaths::findExecutable("magick");
}

void setImageMagick(const QString &program) {
    std::lock_guard<std::mutex> lock(settingsMutex);
    magickOverride = program;
    magickSet = true;
}

bool hasConverter(const QString &path) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    std::lock_guard<std::mutex> lock(settingsMutex);
    for (const Converter &c : userConverters)
        if (c.extensions.contains(suffix))
            return true;
    return false;
}

bool isCameraRaw(const QString &mimeName) {
    static const QStringList raws = [] {
        QStringList names;
        // The raw types all come from image/x-dcraw, but asking the MIME
        // database on every file costs more than this list.
        for (const char *n : {"x-dcraw", "x-adobe-dng", "x-canon-crw", "x-canon-cr2", "x-canon-cr3", "x-fuji-raf",
                              "x-kodak-dcr", "x-kodak-k25", "x-kodak-kdc", "x-minolta-mrw", "x-nikon-nef",
                              "x-nikon-nrw", "x-olympus-orf", "x-panasonic-rw", "x-panasonic-raw",
                              "x-panasonic-rw2", "x-panasonic-raw2", "x-pentax-pef", "x-sigma-x3f", "x-sony-srf",
                              "x-sony-sr2", "x-sony-arw", "x-samsung-srw", "x-phaseone-iiq", "x-mamiya-mef",
                              "x-hasselblad-3fr", "x-hasselblad-fff", "x-epson-erf", "x-leaf-mos", "x-sinar-sti",
                              "x-minolta-mdc"})
            names << QStringLiteral("image/") + QLatin1String(n);
        return names;
    }();
    return raws.contains(mimeName);
}

Result read(const QString &path, const QString &mimeName, int maxSide, Raw raw) {
    QList<Converter> converters;
    bool magick;
    {
        std::lock_guard<std::mutex> lock(settingsMutex);
        converters = userConverters;
        magick = useMagick;
    }
    // The user's own converters come first, so they can replace any other way.
    const QString suffix = QFileInfo(path).suffix().toLower();
    for (const Converter &c : converters)
        if (c.extensions.contains(suffix)) {
            bool ran = false;
            return convert(path, c.command, maxSide, &ran);
        }
    if (isCameraRaw(mimeName)) {
        Result r = readRaw(path, maxSide, raw);
        if (!r.image.isNull() || !r.error.isEmpty())
            return r;
    }
    Result r;
    QImageReader reader(path);
    reader.setAutoTransform(true);
    if (reader.canRead()) {
        r.fullSize = reader.size();
        const QSize size = r.fullSize;
        if (size.isValid() && maxSide > 0 && (size.width() > maxSide || size.height() > maxSide))
            reader.setScaledSize(size.scaled(maxSide, maxSide, Qt::KeepAspectRatio));
        r.image = reader.read();
        if (r.image.isNull()) {
            // Qt knows the kind but not this file's data: the reader's own
            // words ("Unable to read image data") mean nothing to a person.
            r.error = tr("This picture couldn't be read. The file may be damaged, or not finished downloading.");
            qInfo().noquote() << path << ':' << reader.errorString();
            return r;
        }
        if (!r.fullSize.isValid())
            r.fullSize = r.image.size();
        // Turned as the file says, the sides change places.
        else if (reader.transformation() & QImageIOHandler::TransformationRotate90)
            r.fullSize.transpose();
        r.image = fit(r.image, maxSide);
        return r;
    }
    // ImageMagick reads hundreds of formats Qt doesn't.
    const QString program = magick && mimeName.startsWith(QLatin1String("image/")) ? imageMagick() : QString();
    if (!program.isEmpty()) {
        bool ran = false;
        // "--" isn't understood by magick; the path is absolute, so it can't
        // be taken for an option.
        Result m = convert(path, QStringLiteral("\"%1\" %f -auto-orient png:-").arg(program), maxSide, &ran);
        if (!m.image.isNull())
            return m;
    }
    return {};
}

} // namespace ImageFormats
