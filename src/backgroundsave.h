#pragma once

#include <QByteArray>
#include <QString>

#include <optional>

// CargoHatch's own small files (settings, folder history, the operation log,
// own orders, notes of unfinished copies) are written on a thread of their
// own. Writing one safely waits until it's on the disk, which takes seconds
// while other programs are writing a lot; on the window's thread that
// froze it, and the desktop said CargoHatch wasn't responding.
namespace BackgroundSave {

// Writes `bytes` to `path` whole, then puts it in place, so a crash leaves
// the old file or the new one. A later write to the same path replaces one
// not written yet. The folder is made if needed.
void write(const QString &path, const QByteArray &bytes);
// Removes `path`, after any write to it still waiting.
void remove(const QString &path);
// What `path` will hold once everything waiting is written: the latest
// write not finished yet, or else the file itself. nullopt if there will be
// no file. For reading a file just saved, to change it and save it again.
std::optional<QByteArray> read(const QString &path);
// Waits until everything is written: at the end of the program, and in tests.
void flush();
// For the tests: each write first waits this long, as on a busy disk.
void setDelayForTests(int ms);

} // namespace BackgroundSave
