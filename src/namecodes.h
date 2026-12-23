#pragma once

#include <QHash>
#include <QMap>
#include <QString>
#include <QStringList>

// REN-07: codes such as {artist} in a new name, which stand for what the file
// says about itself. {taken:yyyy} says how a date is written, and what comes
// after a | is used when the file doesn't say: {artist|Unknown}. Words in
// braces that aren't codes are left as they are.
namespace NameCodes {

// By code: what a file says, dates as "2026-12-23 14:05:00".
using Values = QMap<QString, QString>;

struct Code {
    QString name, format, otherwise;
    bool hasOtherwise = false;
    qsizetype start = 0, length = 0;
};
// Every code there is, in the order of the Insert menu, and what it's called.
QStringList all();
QString title(const QString &name);
QList<Code> inText(const QString &text);

// What the items at `paths` say for those codes. Not for the main thread.
QHash<QString, Values> read(const QStringList &paths, const QStringList &codes);

// The words for a code, fit for a name (a / becomes a -); nothing when the
// file doesn't say.
QString filled(const Code &code, const Values &values);

} // namespace NameCodes
