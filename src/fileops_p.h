#pragma once

// What fileops.cpp and fileops_archives.cpp share: small helpers on files,
// all inline. Not for use outside FileOperation.

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>
#include <QString>
#include <QStringList>

#include "leftbehind.h"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>

namespace FileOpsDetail {


inline constexpr qint64 kChunk = 1 << 20;

inline const char *const kIds[] = {"ask", "skip", "replace", "newer", "renamenew", "renameold", "resume", "trashold"};

struct Stat {
    bool ok = false;
    struct stat st {};
    bool isDir() const { return ok && S_ISDIR(st.st_mode); }
    bool isLink() const { return ok && S_ISLNK(st.st_mode); }
    bool isFile() const { return ok && S_ISREG(st.st_mode); }
};

// lstat: a symbolic link is looked at, never followed.
inline Stat statOf(const QString &path) {
    Stat s;
    s.ok = ::lstat(QFile::encodeName(path).constData(), &s.st) == 0;
    return s;
}

inline QDateTime modified(const Stat &s) {
    return QDateTime::fromSecsSinceEpoch(s.st.st_mtim.tv_sec);
}

inline QString systemError() {
    return QString::fromLocal8Bit(std::strerror(errno));
}

// Why writing to `device` failed, to be called straight after the failure,
// while errno still says. A full drive is said plainly; Qt's own reason
// is used when it has one, the system's when Qt only has "Unknown error".
inline QString writeError(const QIODevice &device) {
    const int error = errno;
    if (error == ENOSPC || error == EDQUOT)
        return QCoreApplication::translate("FileOperation", "the drive is full");
    const QString reason = device.errorString();
    if ((reason.isEmpty() || reason == QLatin1String("Unknown error")) && error != 0)
        return QString::fromLocal8Bit(std::strerror(error));
    return reason;
}

// A write that failed because the folder it was going into vanished (a
// stick pulled out, a share dropped) says so, rather than "No such file".
// What was being written beside the target may be left there, so it's
// noted, to be looked for when the drive is back (IDEA-37).
inline QString orGone(const QString &reason, const QString &target) {
    const QString folder = QFileInfo(target).absolutePath();
    if (!folder.isEmpty() && !QFileInfo::exists(folder)) {
        LeftBehind::instance()->note(QFileInfo(target).absoluteFilePath());
        return QCoreApplication::translate("FileOperation", "the drive or folder it was going to isn't there any more");
    }
    return reason;
}

inline QString writeError(const QIODevice &device, const QString &target) {
    return orGone(writeError(device), target);
}

inline QStringList entriesOf(const QString &folder) {
    return QDir(folder).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
                                  QDir::Name);
}

// Copies the permissions and modification time of `from` onto `to`.
inline void keepAttributes(const Stat &from, const QString &to) {
    const QByteArray path = QFile::encodeName(to);
    ::chmod(path.constData(), from.st.st_mode & 07777);
    const struct timespec times[2] = {from.st.st_atim, from.st.st_mtim};
    ::utimensat(AT_FDCWD, path.constData(), times, AT_SYMLINK_NOFOLLOW);
}

inline qint64 sizeOf(const QString &path) {
    const Stat s = statOf(path);
    if (!s.ok)
        return 0;
    if (!s.isDir())
        return s.isFile() ? s.st.st_size : 0;
    qint64 total = 0;
    for (const QString &name : entriesOf(path))
        total += sizeOf(path + '/' + name);
    return total;
}

// Everything but folders: the items "file 3 of 12" counts.
inline int filesIn(const QString &path) {
    const Stat s = statOf(path);
    if (!s.isDir())
        return s.ok ? 1 : 0;
    int total = 0;
    for (const QString &name : entriesOf(path))
        total += filesIn(path + '/' + name);
    return total;
}

inline qint64 countOf(const QString &path) {
    const Stat s = statOf(path);
    qint64 total = 1;
    if (s.isDir())
        for (const QString &name : entriesOf(path))
            total += countOf(path + '/' + name);
    return total;
}

inline bool isInside(const QString &path, const QString &folder) {
    return path == folder || path.startsWith(folder.endsWith('/') ? folder : folder + '/');
}

inline QString tr(const char *text) {
    return QCoreApplication::translate("FileOperation", text);
}


} // namespace FileOpsDetail
