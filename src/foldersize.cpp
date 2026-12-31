#include "foldersize.h"

#include "archives.h"
#include "networkplaces.h"

#include <QFile>
#include <QSet>
#include <QStorageInfo>

#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace FolderSize {

namespace {

struct Walk {
    Count &count;
    const Each &each;
    QSet<QPair<dev_t, ino_t>> seenLinks;
};

void addArchive(const QString &archive, const QString &inner, bool isDir, Count &count, const Each &each) {
    if (!isDir)
        return;
    const Archives::Listing listing = Archives::list(archive, inner);
    if (!listing.error.isEmpty()) {
        ++count.unreadable;
        return;
    }
    for (const FileEntry &e : listing.entries) {
        if (count.stopped())
            return;
        if (e.isDir) {
            ++count.folders;
            addArchive(archive, inner.isEmpty() ? e.name : inner + '/' + e.name, true, count, each);
        } else {
            ++count.files;
            count.bytes += e.size;
            if (each)
                each(e.name, e.size);
        }
    }
}

void addFile(const char *name, const struct stat &st, Walk &walk) {
    if (st.st_nlink > 1 && !S_ISDIR(st.st_mode)) {
        const QPair<dev_t, ino_t> key(st.st_dev, st.st_ino);
        if (walk.seenLinks.contains(key))
            return;
        walk.seenLinks.insert(key);
    }
    ++walk.count.files;
    walk.count.bytes += st.st_size;
    walk.count.onDisk += qint64(st.st_blocks) * 512;
    if (walk.each)
        walk.each(QFile::decodeName(name), st.st_size);
}

// Reads the folder open as `fd` (and closes it), going down through openat
// so deep trees don't build long paths.
void addFolder(int fd, dev_t device, Walk &walk) {
    DIR *dir = fdopendir(fd);
    if (!dir) {
        ::close(fd);
        ++walk.count.unreadable;
        return;
    }
    while (dirent *d = readdir(dir)) {
        if (walk.count.stopped())
            break;
        if (!strcmp(d->d_name, ".") || !strcmp(d->d_name, ".."))
            continue;
        struct stat st;
        if (fstatat(dirfd(dir), d->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0)
            continue;
        if (!S_ISDIR(st.st_mode)) {
            addFile(d->d_name, st, walk);
            continue;
        }
        ++walk.count.folders;
        walk.count.onDisk += qint64(st.st_blocks) * 512;
        if (st.st_dev != device)
            continue;
        const int child = openat(dirfd(dir), d->d_name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (child < 0) {
            ++walk.count.unreadable;
            continue;
        }
        addFolder(child, device, walk);
    }
    closedir(dir);
}

} // namespace

void add(const QStringList &paths, Count &count, const Each &each) {
    Walk walk{count, each, {}};
    for (const QString &path : paths) {
        if (count.stopped())
            break;
        QString archive, inner;
        if (Archives::split(path, &archive, &inner) && !inner.isEmpty()) {
            bool found = false;
            const FileEntry e = Archives::entry(archive, inner, &found);
            if (!found)
                continue;
            if (e.isDir) {
                ++count.folders;
                addArchive(archive, inner, true, count, each);
            } else {
                ++count.files;
                count.bytes += e.size;
                if (each)
                    each(e.leaf(), e.size);
            }
            continue;
        }
        const QByteArray name = QFile::encodeName(path);
        struct stat st;
        if (lstat(name.constData(), &st) != 0)
            continue;
        if (!S_ISDIR(st.st_mode)) {
            addFile(name.constData() + name.lastIndexOf('/') + 1, st, walk);
            continue;
        }
        ++count.folders;
        count.onDisk += qint64(st.st_blocks) * 512;
        const int fd = open(name.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (fd < 0) {
            ++count.unreadable;
            continue;
        }
        addFolder(fd, st.st_dev, walk);
    }
    count.done = true;
}

bool isNetwork(const QString &folder) {
    // One that doesn't answer is on a network, and isn't asked what kind.
    if (!NetworkPlaces::answers(folder))
        return true;
    const QByteArray type = QStorageInfo(folder).fileSystemType().toLower();
    for (const char *name : {"nfs", "cifs", "smb", "sshfs", "rclone", "davfs", "ceph", "9p", "afs", "gvfs", "glusterfs"})
        if (type.contains(name))
            return true;
    return false;
}

} // namespace FolderSize
