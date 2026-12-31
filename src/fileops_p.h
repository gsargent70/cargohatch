#pragma once

// What fileops.cpp and fileops_archives.cpp share: small helpers on files,
// all inline. Not for use outside FileOperation.

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileDevice>
#include <QIODevice>
#include <QString>
#include <QStringList>

#include "fileops.h"
#include "leftbehind.h"

#include <atomic>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <functional>
#include <memory>
#include <optional>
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

// Whether two paths, with what's there, are one item reached two ways:
// through a link to its folder, or a drive mounted in two places. Another
// name for the same file (a hard link) is another item.
inline bool isSameItem(const QString &a, const Stat &atA, const QString &b, const Stat &atB) {
    if (!atA.ok || !atB.ok || atA.st.st_dev != atB.st.st_dev || atA.st.st_ino != atB.st.st_ino)
        return false;
    const QFileInfo first(a), second(b);
    struct stat x {}, y {};
    return first.fileName() == second.fileName() && ::stat(QFile::encodeName(first.path()).constData(), &x) == 0 &&
           ::stat(QFile::encodeName(second.path()).constData(), &y) == 0 && x.st_dev == y.st_dev && x.st_ino == y.st_ino;
}

inline QDateTime modified(const Stat &s) {
    return QDateTime::fromSecsSinceEpoch(s.st.st_mtim.tv_sec);
}

// The permission bits new files don't get, read without changing them.
inline mode_t currentUmask() {
    QFile status(QStringLiteral("/proc/self/status"));
    if (status.open(QIODevice::ReadOnly))
        for (const QByteArray &line : status.readAll().split('\n'))
            if (line.startsWith("Umask:"))
                return mode_t(line.mid(6).trimmed().toUInt(nullptr, 8));
    return 022;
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

// IDEA-48: when what's written has to be on the drive, not only on its way
// there. Waiting after each file is safest, and slow with many small ones.
enum class Settle {
    Never,     // A drive inside the computer: the system sees to it.
    InBatches, // One that can be pulled out: now and then, and at the end.
    EachFile,  // A network drive, which may only say then that it failed.
};
Settle settleFor(const QString &folder);
// For tests: the answer for every folder, or nothing to go back; and how
// often a file, and a whole drive, has been waited for.
void setSettle(std::optional<Settle> settle);
struct Waits {
    std::atomic<int> files{0};
    std::atomic<int> drives{0};
};
Waits &waits();

// A file written beside `target` under a temporary name, or none, and put
// in its place by commit(). One that replaces another, or is to be `safe`,
// is on the drive before it does. A link at `target` is replaced itself;
// what it points to stays as it was.
class NewFile {
public:
    NewFile(const QString &target, bool safe);
    bool open();
    QFileDevice &device() { return *m_file; }
    bool commit();
    void cancelWriting();

private:
    QString m_target;
    bool m_safe;
    bool m_overLink;
    std::unique_ptr<QFileDevice> m_file;
};

// Makes something at `target`, in the place of what's there: `make` makes it
// under the path it's given, beside `target`, and it's renamed over. So
// what's there stays if it can't be made (on a drive without links, say).
// False, with errno set, if it failed.
bool putInPlace(const QString &target, const std::function<bool(const QByteArray &path)> &make);

// COPY-05: an extended attribute's value; nothing if there's none.
std::optional<QByteArray> attribute(const QByteArray &path, const char *name);

// Gives `to` the permissions and dates of `source`, as `from` found them,
// and what else `keep` says, as far as the drive and the user's rights
// allow: what can't be kept isn't an error.
void keepAttributes(const QString &source, const Stat &from, const QString &to, const FileOperation::Keep &keep);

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

inline bool isInside(const QString &path, const QString &folder) {
    return path == folder || path.startsWith(folder.endsWith('/') ? folder : folder + '/');
}

inline QString tr(const char *text) {
    return QCoreApplication::translate("FileOperation", text);
}


} // namespace FileOpsDetail
