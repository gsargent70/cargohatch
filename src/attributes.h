#pragma once

#include <QDateTime>
#include <QList>
#include <QPair>
#include <QStringList>

#include <sys/types.h>

// FCMD-03: changing who can read, write and run items, their group, and
// their modified date, from the Properties window (FCMD-13).
namespace Attributes {

struct Change {
    // Read and write bits (S_IRUSR…) to turn on and off, for every item.
    mode_t set = 0;
    mode_t clear = 0;
    // Run bits: for folders they mean "open", and are changed on every
    // folder; for files they're changed only on the files chosen, never on
    // files found inside folders, so a folder of documents doesn't become a
    // folder of programs.
    mode_t setRun = 0;
    mode_t clearRun = 0;
    // The group to give them, or -1 to leave it.
    gid_t group = gid_t(-1);
    // The modified date to set on the items chosen, if valid.
    QDateTime modified;
    // Or, FCMD-23: how far to move each one's own date, in whole days (which
    // keep the time of day, whatever the clocks do) and seconds.
    int shiftDays = 0;
    qint64 shiftSeconds = 0;
    // Or the date a picture was taken, as it says itself.
    bool taken = false;
    // Whether what's inside the folders changes too (not the date).
    bool inside = false;
};

// Makes the change; returns one message for each item that couldn't be
// changed. Links are left alone, as their own permissions mean nothing;
// what's inside isn't entered through them either.
QStringList apply(const QStringList &paths, const Change &change);

// The groups the user is in, which they can give their own files: id and
// name, by name.
QList<QPair<gid_t, QString>> userGroups();

// Whether the user may change these items: they own every one, or are
// root, and none is inside an archive.
bool canChange(const QStringList &paths);

} // namespace Attributes
