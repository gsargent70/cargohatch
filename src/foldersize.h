#pragma once

#include <QStringList>

#include <atomic>
#include <functional>

// Adding up what's in folders, for Properties (FCMD-13) and the folder
// sizes in the list (FCMD-10). The count runs on a worker thread; the
// numbers can be read from any thread while it goes, and it stops soon
// after `cancel` is set.
namespace FolderSize {

struct Count {
    std::atomic<qint64> files{0};
    std::atomic<qint64> folders{0};
    std::atomic<qint64> bytes{0};
    // What the files take up on the drive, in whole blocks.
    std::atomic<qint64> onDisk{0};
    // Folders that couldn't be read, so the total is short.
    std::atomic<qint64> unreadable{0};
    std::atomic<bool> cancel{false};
    std::atomic<bool> done{false};
    // Another flag that stops the count too, if set; it must outlive it.
    const std::atomic<bool> *stop = nullptr;
    bool stopped() const { return cancel || (stop && *stop); }
};

// Adds `paths` and everything in them to `count`, then sets `done`. Links
// count as themselves, never what they point to; a file with several hard
// links counts once; folders on another drive mounted inside aren't
// entered, so a network share or phone inside home doesn't stall it. Paths
// inside archives (ARC-01) add up the archive's listing. `each`, if given,
// is told the name and size of every file counted, on the same thread.
using Each = std::function<void(const QString &name, qint64 bytes)>;
void add(const QStringList &paths, Count &count, const Each &each = {});

// Whether `folder` is on a network share or a FUSE place such as gvfs,
// sshfs or rclone, where adding up would mean a long wait on the network.
bool isNetwork(const QString &folder);

} // namespace FolderSize
