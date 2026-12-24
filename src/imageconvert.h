#pragma once

#include <functional>

#include <QRectF>
#include <QSize>
#include <QString>
#include <QStringList>

// FCMD-11, VWR-18: pictures made into other kinds and sizes, turned,
// mirrored and cropped. Safe on any thread; big pictures take seconds.
namespace ImageConvert {

// Every way a picture can be turned and mirrored: mirrored left to right
// first (or not), then turned clockwise.
struct Turn {
    bool mirrored = false;
    int quarters = 0;
    bool isNone() const { return !mirrored && quarters == 0; }
    // This, then `next`.
    Turn then(const Turn &next) const;
    bool operator==(const Turn &o) const { return mirrored == o.mirrored && quarters == o.quarters; }
};

struct Options {
    // An id from formats(), or empty for the kind each picture is.
    QString format;
    // 1 to 100, for the kinds that lose something.
    int quality = 90;

    // In this order: the part kept, the turn, the size. The part is of the
    // picture upright, each side from 0 to 1, so it fits at any size.
    QRectF crop;
    Turn turn;
    enum class Size { Same, Percent, Within };
    Size size = Size::Same;
    int percent = 50;
    // The space it has to fit in, keeping its shape.
    QSize within{1920, 1080};
    bool neverEnlarge = true;

    // The date taken, the camera, the place, and so on; needs ExifTool.
    bool keepDetails = true;
    // The file's own date.
    bool keepDate = true;
    // Added to the name, before the extension.
    QString suffix;
    // The originals go to the trash once theirs is made.
    bool replace = false;
};

struct Format {
    QString id;
    QString title;
    QString extension;
    // Has a quality to choose.
    bool lossy = false;
    // Can hold the details keepDetails is about.
    bool details = false;
    // Whether this computer can write it: some kinds need ImageMagick.
    bool available = false;
};
QList<Format> formats();
Format formatOf(const QString &id);

// What the result of `source` is called.
QString nameFor(const QString &source, const Options &options);
// The size a picture of `size` gets: cropped, turned and fitted.
// The part kept of a picture of `size`, in whole pixels.
QRect cropOf(const QSize &size, const QRectF &crop);
QSize sizeFor(const QSize &size, const Options &options);
// Whether the file holds more than one picture (it moves, or has pages):
// only the first is converted.
bool hasSeveral(const QString &path);

// What the new picture won't have of what follows the one in a JPEG: a
// phone's video of the moment, or what an HDR screen makes brighter.
enum class Loss { Nothing, Video, Hdr };
Loss lossOf(const QString &source, const Options &options);

// Makes the new picture in the folder `scratch`, and returns its path;
// empty, with `error`, if it couldn't. `warning` says why a picture that was
// made lost its details.
QString make(const QString &source, const Options &options, const QString &scratch, QString *error, QString *warning,
             const std::function<bool()> &stopped = {});

// The program jpegtran, which turns JPEGs without losing anything; for
// tests, somewhere it isn't.
void setJpegTran(const QString &program);

} // namespace ImageConvert
