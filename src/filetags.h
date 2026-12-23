#pragma once

#include <QDateTime>
#include <QList>
#include <QMap>
#include <QPair>
#include <QString>
#include <QStringList>

// FCMD-06: the tags inside a file, read and changed. Music goes through
// TagLib; pictures and PDFs through the program ExifTool, when it's
// installed. Not for the main thread: a slow drive can take a moment.
namespace FileTags {

enum class Kind { None, Music, Picture, Document };

// By field: "title", "artist"… A field can have several values, such as two
// artists. One the file doesn't have isn't there.
using Values = QMap<QString, QStringList>;

Kind kindOf(const QString &mimeName);
// The fields a kind can have, in the order they're shown.
QStringList fields(Kind kind);
QString title(const QString &field);
// Whether a field can have several values.
bool isList(const QString &field);
// An example of how a field is written, or nothing when it's plain text.
QString hint(const QString &field);
// Whether there's a program for this kind.
bool canRead(Kind kind);
// For tests: where ExifTool is, or somewhere it isn't; empty to look again,
// "-" for there being none.
void setExifTool(const QString &program);

struct Result {
    Values values;
    QString error;
};
// What the files say, in their order; all of one kind.
QList<Result> readAll(const QStringList &paths, Kind kind);
// FCMD-23: when each picture was taken, camera RAW too; not valid for one
// that doesn't say. A time with no time zone is taken as one here.
QList<QDateTime> datesTaken(const QStringList &paths);
// One file, its kind told by its name.
Values read(const QString &path, QString *error = nullptr);

// A field's value as it's kept ("4.5" isn't a rating: nothing, and why in
// `error`); an empty one takes the field out.
QStringList checked(const QString &field, const QStringList &values, QString *error);

// Gives the fields in `changes` those values; an empty list takes the field
// out. Everything else in the file stays: other tags, the cover, and the
// sound or picture; a file where that can't be is refused. The change is made to a copy beside it, checked, and put
// in its place, so a failure leaves the file as it was. `before` gets what
// the changed fields were, for Undo; nothing if the file said that already.
bool write(const QString &path, const Values &changes, QString *error, Values *before = nullptr);

// VWR-19: how a photo was taken, as names and values to read: the camera,
// the lens, the exposure and so on. Only what the file says.
QList<QPair<QString, QString>> shotFacts(const QString &path);
// FCMD-11: gives the picture `to` everything ExifTool can copy of what
// `from` says about itself, but not what only fits the old picture: how it
// was turned, its size and its thumbnail.
bool copyDetails(const QString &from, const QString &to, QString *error);
// For a picture whose own data has been turned: it's upright now, and the
// thumbnail inside it is out of date.
bool tidyTurned(const QString &path, QString *error);

} // namespace FileTags
