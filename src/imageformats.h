#pragma once

#include <QImage>
#include <QList>
#include <QSize>
#include <QString>

// Reading still pictures for the viewer pane, QuickShow and thumbnails
// (VWR-08): what Qt's image plugins read, camera RAW files by the preview
// the camera saved in them, and anything else through a command the user
// sets, or ImageMagick when it's installed. Safe on any thread.
namespace ImageFormats {

// A command that turns files with these extensions into a picture Qt can
// read, written to its output. %f is the file.
struct Converter {
    QStringList extensions; // lower case, without the dot
    QString command;
    bool operator==(const Converter &o) const { return extensions == o.extensions && command == o.command; }
};

// "heic heif: magick %f png:-" lines, one converter each; `errors`, if
// given, gets a line's number and what's wrong with it.
QList<Converter> parse(const QStringList &lines, QStringList *errors = nullptr);

// What's used from now on, by every thread.
void setConverters(const QList<Converter> &converters, bool useImageMagick);
// The ImageMagick program, or empty if it isn't installed; tests point it
// elsewhere.
QString imageMagick();
void setImageMagick(const QString &program);

struct Result {
    QImage image;
    // The picture's own size, before scaling down to fit.
    QSize fullSize;
    // Where the picture came from, when that's worth saying.
    QString note;
    QString error;
};

// Whether one of the user's converters is for `path`.
bool hasConverter(const QString &path);
// Whether `path`, of the given type, is a camera RAW file.
bool isCameraRaw(const QString &mimeName);

// Reads `path`, scaled down to fit `maxSide` if it's bigger. `mimeName`
// helps pick the way. An empty image with no error means it's not a
// picture CargoHatch can read.
// A camera RAW file gives its preview, which is quick, or is developed in
// full, for making another picture of it. A `maxSide` of 0 is any size.
enum class Raw { Preview, Developed };
Result read(const QString &path, const QString &mimeName, int maxSide, Raw raw = Raw::Preview);

} // namespace ImageFormats
