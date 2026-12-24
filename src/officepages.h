#pragma once

#include <QString>

#include <functional>

// VWR-10: the first page of a document (a letter, a spreadsheet, slides),
// drawn by LibreOffice if it's installed. It runs without a window, with
// settings of its own kept in the cache, so it's apart from any LibreOffice
// the user has open; macros are off, and it's given no network where the system
// allows that, so looking
// at a file from a stranger can't tell them so.
namespace OfficePages {

// Whether files of this type are drawn.
bool isDocument(const QString &mimeName);

// Writes the first page of `path` to a PDF in `folder`, and gives its path;
// empty if it couldn't, with `slow` set if it took too long. One runs at a
// time; one no longer `wanted` stops soon after, or never starts. Not for
// the GUI thread.
QString toPdf(const QString &path, const QString &mimeName, const QString &folder,
              const std::function<bool()> &wanted, bool *slow);

// LibreOffice's program, empty when it isn't there; tests point it elsewhere.
QString program();
void setProgram(const QString &program);
// Ends the one that's running and waits for its worker, briefly: nothing
// goes on once CargoHatch has quit, which calls this.
void stop();

} // namespace OfficePages
