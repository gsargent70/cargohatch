#pragma once

#include <QDateTime>
#include <QString>

#include <functional>

// COPY-19: names made from a template: what a duplicate is called, and a
// dated folder. {name} is the original's name without its extension, {n} a
// number from 2 up, {date} 2026-12-17 and {time} 14.30.05. Unknown codes
// are left as they are.
namespace CopyNames {

QString usualDuplicate();   // "{name} ({n})"
QString datedDuplicate();   // "{name} {date} {time}"
QString usualDatedFolder(); // "{date} {time}"

// Whether a name is short enough for Linux's file systems: 255 bytes.
bool fits(const QString &name);

// `pattern` filled in, as one name: no slashes, and empty if it comes to
// nothing a file can be called.
QString fill(const QString &pattern, const QString &name, const QDateTime &when, int n = 0);

// What a duplicate of `original` is called: the first name `pattern` gives
// that isn't `taken`, with the extension kept at the end. Never longer than
// a name can be: the original's name gives way, then the pattern (for the
// usual), then an extension too long on its own. A pattern without
// {n} is numbered once its name is taken. An empty one is the usual.
QString duplicate(const QString &pattern, const QString &original, bool isFolder, const QDateTime &when,
                  const std::function<bool(const QString &)> &taken);

} // namespace CopyNames
