#pragma once

#include <QByteArray>
#include <QImage>
#include <QList>
#include <QSize>
#include <QString>
#include <QStringList>

#include "listlook.h"

// The thumbnails CargoHatch draws itself, and how a picture is put in its
// square (VIEW-09, VIEW-11, VWR-11). Safe on any thread. These aren't kept in
// the shared cache: they'd be another program's idea of the file too.
namespace ThumbMakers {

// `image` in a transparent square `side` pixels wide, so every item's label
// lines up in the grid; `drawn` gets the size of the part it covers.
QImage inSquare(const QImage &image, int side, ListLook::Fit fit, QSize *drawn = nullptr);

// How big a thumbnail to ask for, for a picture of this kind to look right
// in the square: filling it needs more than fits.
int sideToAskFor(int side, ListLook::Fit fit);

// A page with the start of a text file on it, given the file's first bytes;
// null if they aren't text, or there's nothing to show.
QImage textPage(const QByteArray &start, int side);
constexpr int kTextBytes = 4096;
// Whether files of this type are text.
bool isText(const QString &mimeName);

// The pictures that stand for `folder`: one whose name matches `names`
// (patterns separated by ;), or else its newest pictures, up to `most`, from
// the folders directly inside it if it has none itself.
QStringList folderPictures(const QString &folder, const QString &names, int most);
// `pictures` on the front of a folder: one whole, or up to four cropped.
QImage folderFront(const QImage &folderIcon, const QList<QImage> &pictures, int side);

} // namespace ThumbMakers
