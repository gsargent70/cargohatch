#include "attributes.h"

#include "archives.h"
#include "filetags.h"

#include <QCoreApplication>
#include <QFile>

#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <grp.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>

namespace Attributes {

namespace {

QString failure(const QString &path, int error) {
    return QStringLiteral("%1: %2").arg(path, QString::fromLocal8Bit(strerror(error)));
}

mode_t newMode(const struct stat &st, bool chosen, const Change &c) {
    mode_t mode = st.st_mode & 07777;
    mode = (mode & ~c.clear) | c.set;
    if (S_ISDIR(st.st_mode) || chosen)
        mode = (mode & ~c.clearRun) | c.setRun;
    return mode;
}

// Changes one item, which `st` describes; `chosen` for the items picked,
// as against ones found inside them.
void changeOne(const QString &path, const struct stat &st, bool chosen, const Change &c, QStringList &errors) {
    if (S_ISLNK(st.st_mode))
        return;
    const QByteArray name = QFile::encodeName(path);
    const mode_t mode = newMode(st, chosen, c);
    if (mode != (st.st_mode & 07777) && chmod(name.constData(), mode) != 0)
        errors << failure(path, errno);
    if (c.group != gid_t(-1) && c.group != st.st_gid && lchown(name.constData(), uid_t(-1), c.group) != 0)
        errors << failure(path, errno);
    if (chosen && (c.modified.isValid() || c.shiftDays || c.shiftSeconds)) {
        qint64 ms = c.modified.toMSecsSinceEpoch();
        long nanoseconds = long(ms % 1000) * 1000000;
        if (!c.modified.isValid()) {
            // Whole seconds, so what's below one stays as it was.
            const QDateTime moved = QDateTime::fromSecsSinceEpoch(st.st_mtim.tv_sec).addDays(c.shiftDays).addSecs(c.shiftSeconds);
            ms = moved.toMSecsSinceEpoch();
            nanoseconds = st.st_mtim.tv_nsec;
        }
        struct timespec times[2];
        times[0].tv_sec = 0;
        times[0].tv_nsec = UTIME_OMIT;
        times[1].tv_sec = time_t(ms / 1000);
        if (ms % 1000 < 0) { // before 1970
            --times[1].tv_sec;
            nanoseconds += 1000000000;
        }
        times[1].tv_nsec = nanoseconds;
        if (utimensat(AT_FDCWD, name.constData(), times, AT_SYMLINK_NOFOLLOW) != 0)
            errors << failure(path, errno);
    }
}

void process(const QString &path, const struct stat &st, bool chosen, const Change &c, QStringList &errors);

void changeInside(const QString &folder, const Change &c, QStringList &errors) {
    DIR *dir = opendir(QFile::encodeName(folder).constData());
    if (!dir) {
        errors << failure(folder, errno);
        return;
    }
    QList<QPair<QString, struct stat>> items;
    while (dirent *d = readdir(dir)) {
        if (!strcmp(d->d_name, ".") || !strcmp(d->d_name, ".."))
            continue;
        struct stat st;
        if (fstatat(dirfd(dir), d->d_name, &st, AT_SYMLINK_NOFOLLOW) == 0)
            items.append({folder + '/' + QFile::decodeName(d->d_name), st});
    }
    closedir(dir);
    for (const auto &[path, st] : std::as_const(items))
        process(path, st, false, c, errors);
}

void process(const QString &path, const struct stat &st, bool chosen, const Change &c, QStringList &errors) {
    if (!c.inside || !S_ISDIR(st.st_mode)) {
        changeOne(path, st, chosen, c, errors);
        return;
    }
    // A folder being opened to the user is changed before going in; one
    // being closed to them, after, or it couldn't be gone through.
    const bool open = (newMode(st, chosen, c) & (S_IRUSR | S_IXUSR)) == (S_IRUSR | S_IXUSR);
    if (open)
        changeOne(path, st, chosen, c, errors);
    changeInside(path, c, errors);
    if (!open)
        changeOne(path, st, chosen, c, errors);
}

} // namespace

QStringList apply(const QStringList &paths, const Change &change) {
    QStringList errors;
    const QList<QDateTime> taken = change.taken ? FileTags::datesTaken(paths) : QList<QDateTime>();
    for (int i = 0; i < paths.size(); ++i) {
        const QString &path = paths.at(i);
        struct stat st;
        if (lstat(QFile::encodeName(path).constData(), &st) != 0) {
            errors << failure(path, errno);
            continue;
        }
        Change mine = change;
        if (change.taken) {
            mine.modified = taken.at(i);
            if (!mine.modified.isValid())
                errors << QCoreApplication::translate("Attributes", "%1 doesn't say when it was taken.").arg(path);
        }
        process(path, st, true, mine, errors);
    }
    return errors;
}

QList<QPair<gid_t, QString>> userGroups() {
    QList<gid_t> ids{getegid()};
    const int n = getgroups(0, nullptr);
    if (n > 0) {
        std::vector<gid_t> list(size_t(n), 0);
        const int got = getgroups(n, list.data());
        for (int i = 0; i < got; ++i)
            if (!ids.contains(list[size_t(i)]))
                ids << list[size_t(i)];
    }
    QList<QPair<gid_t, QString>> groups;
    for (gid_t id : std::as_const(ids)) {
        QString name = QString::number(id);
        group gr;
        group *found = nullptr;
        char buffer[4096];
        if (getgrgid_r(id, &gr, buffer, sizeof buffer, &found) == 0 && found)
            name = QString::fromLocal8Bit(found->gr_name);
        groups.append({id, name});
    }
    std::sort(groups.begin(), groups.end(), [](const auto &a, const auto &b) { return a.second < b.second; });
    return groups;
}

bool canChange(const QStringList &paths) {
    if (paths.isEmpty())
        return false;
    const uid_t me = geteuid();
    for (const QString &path : paths) {
        QString archive;
        if (Archives::split(path, &archive) && path != archive)
            return false;
        struct stat st;
        if (lstat(QFile::encodeName(path).constData(), &st) != 0)
            return false;
        if (me != 0 && st.st_uid != me)
            return false;
    }
    return true;
}

} // namespace Attributes
