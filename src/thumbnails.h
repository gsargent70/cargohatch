#pragma once

#include <QImage>
#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

#include <functional>

class QIODevice;

// VIEW-10: thumbnails kept the freedesktop.org way, in ~/.cache/thumbnails,
// shared with other file managers and image viewers: one they made is used
// here, and one made here is used there. What Qt and VWR-08 can't read
// (videos, PDFs, documents) is made by the system's thumbnailers, the
// programs named in /usr/share/thumbnailers. Safe on any thread.
namespace Thumbnails {

// The thumbnail of the file at `path`, of type `mimeName`, fitting in
// `size` pixels: from the cache while the file hasn't changed, otherwise
// made (and kept in the cache, unless that's turned off). Null if none can
// be made.
QImage thumbnail(const QString &path, const QString &mimeName, int size);
// Whether a thumbnail could be made for this type, by Qt or a thumbnailer.
bool canMake(const QString &mimeName);

// The picture of a 3D model, or the one a slicer put in its file (VWR-24,
// VWR-25), `size` pixels a side at most. Null when `fileName` is neither.
QImage ofModel(QIODevice *device, const QString &fileName, int size);

// VWR-26: kinds of 3D model CargoHatch doesn't read itself, going by the
// extension. The system's thumbnailer for them, F3D, draws a picture for the
// viewer pane, whether or not the lists use thumbnailers. Null when there's
// none (`missing`), it failed, `wanted` said no or it was too `slow`.
bool isOtherModel(const QString &fileName);
QImage drawOtherModel(const QString &path, const QString &mimeName, int size, const std::function<bool()> &wanted,
                      bool *missing, bool *slow);

// Whether made thumbnails are saved in the cache (on at first), and
// whether the system's thumbnailers are used (on at first).
void setSaving(bool on);
void setThumbnailers(bool on);

// The cache's name for a file: the MD5 of its address, as hex, + ".png".
QString cacheName(const QString &path);
// How much the cache takes on the drive, and emptying it; it's shared,
// so other programs make theirs again as they need them.
qint64 cacheSize();
bool clearCache(QString *error = nullptr);

// The same kind of keeping for pictures only CargoHatch makes, such as a
// song's waveform (VWR-09), in a folder of its own called `kind`: never
// among the shared ones. Null when there's none for the file as it is now.
QImage ownCached(const QString &path, const QString &kind);
void keepOwn(const QString &path, const QString &kind, const QImage &image);

// `png` with each (key, value) as plain tEXt just after its header.
QByteArray withPlainText(const QByteArray &png, const QList<QPair<QByteArray, QByteArray>> &texts);

// For tests: the cache folder, and where thumbnailers are looked for.
void setCacheFolder(const QString &folder);
QString cacheFolder();
void setThumbnailerFolders(const QStringList &folders);

} // namespace Thumbnails
