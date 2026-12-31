#pragma once

#include <QString>
#include <QStringList>

#include <functional>

// Asking after a folder on a network drive whose server has gone away can
// take minutes to be answered, and until then the window that asked stands
// still. So a network drive is first asked from another thread, and only
// waited for a moment. What's on this computer is never held up.
namespace NetworkPlaces {

// For lists of many places, and for going into the one chosen, where a
// server just waking up is worth a few seconds.
constexpr int kGlanceMs = 250;
constexpr int kVisitMs = 4000;

// The network drive `path` is on, or a link on the way to it leads to, found
// without touching the drive; empty if it's on none.
QString driveOf(const QString &path);
// Whether the drive `path` is on answers within `ms`. Always, on this
// computer. One that hasn't answered yet isn't waited for again.
bool answers(const QString &path, int ms = kGlanceMs);
// Whether `path` is a folder, as far as can be told without standing still.
bool isFolder(const QString &path, int ms = kGlanceMs);

// For tests: the network drives there are, and what asks one. Empty for the
// usual.
void setDrives(const QStringList &mountPoints);
void setAsker(std::function<void(const QString &drive)> asker);

} // namespace NetworkPlaces
