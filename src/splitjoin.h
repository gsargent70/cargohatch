#pragma once

#include <QStringList>

// FCMD-07, FCMD-08: files cut into numbered parts, "film.mkv.001", ".002"
// and so on, as other programs name them, and put together again. The work
// is FileOperation's; the names are worked out here.
namespace SplitJoin {

// More than this is a mistake in the size.
constexpr int kMostParts = 9999;

// The name of part `number`, from 1, of `name`.
QString partName(const QString &name, int number);
// How many parts of `partBytes` a file of `size` needs.
qint64 partsFor(qint64 size, qint64 partBytes);
// The size of each part, for `parts` of them as even as can be.
qint64 bytesFor(qint64 size, int parts);

// Whether `path` is named as a part.
bool isPart(const QString &path);
// Every part `path` is one of, in order, from the first to the last one in
// the folder. Empty, with `error`, if one between them is missing.
// The first part missing among `files`, in order; empty if none is, or they
// aren't all parts of one file.
QString missingFrom(const QStringList &files);
QStringList partsOf(const QString &path, QString *error);
// What parts make once together: "film.mkv" for "film.mkv.001", and a name
// after the first for files that aren't parts.
QString joinedName(const QStringList &files);
// `names` in the order they go together: by number, then by name.
QStringList inOrder(QStringList files);

} // namespace SplitJoin
