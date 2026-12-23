#pragma once

#include <QMap>
#include <QString>
#include <QStringList>

// FCMD-06: the tags inside a file, read and changed. Music goes through
// TagLib. Not for the main thread: a slow drive can take a moment.
namespace FileTags {

// By field: "title", "artist"… A field can have several values, such as two
// artists. One the file doesn't have isn't there.
using Values = QMap<QString, QStringList>;

// The fields music can have, in the order they're shown.
QStringList musicFields();
QString title(const QString &field);
bool canEdit(const QString &mimeName);

// What the file says; empty, with why in `error`, if it can't be read.
Values read(const QString &path, QString *error = nullptr);

// Gives the fields in `changes` those values; an empty list takes the field
// out. Everything else in the file stays: other tags, the cover and the
// sound. The change is made to a copy beside it, checked, and put in its
// place, so a failure leaves the file as it was. `before` gets what the
// changed fields were, for Undo.
bool write(const QString &path, const Values &changes, QString *error, Values *before = nullptr);

} // namespace FileTags
