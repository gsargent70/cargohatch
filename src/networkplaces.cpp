#include "networkplaces.h"

#include <QDeadlineTimer>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QWaitCondition>

#include <algorithm>
#include <climits>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

namespace NetworkPlaces {

namespace {

// An answer is good for this long.
constexpr qint64 kFreshMs = 2000;

struct Asked {
    bool waiting = false; // for an answer
    QElapsedTimer since;  // asked, or answered
};

struct State {
    QMutex mutex;
    QWaitCondition answered;
    QHash<QString, Asked> drives;
    QStringList fixed;
    std::function<void(const QString &)> asker;
};

// Never taken down, as a thread may still be waiting when the program ends.
State &state() {
    static State *s = new State;
    return *s;
}

bool isNetworkType(const QByteArray &type) {
    for (const char *name : {"nfs", "cifs", "smb", "sshfs", "rclone", "davfs", "ceph", "9p", "afs", "gvfs", "glusterfs", "autofs"})
        if (type.contains(name))
            return true;
    return false;
}

struct Mount {
    QString folder;
    bool network = false;
    bool gvfs = false;
};

// The kernel's own list, so nothing is asked of the drives themselves.
QList<Mount> mounts() {
    QList<Mount> list;
    {
        State &s = state();
        QMutexLocker lock(&s.mutex);
        for (const QString &folder : std::as_const(s.fixed))
            list << Mount{folder, true, false};
    }
    if (!list.isEmpty())
        return list;
    QFile file(QStringLiteral("/proc/self/mountinfo"));
    if (!file.open(QIODevice::ReadOnly))
        return list;
    for (const QByteArray &line : file.readAll().split('\n')) {
        const QList<QByteArray> parts = line.split(' ');
        const qsizetype dash = parts.indexOf("-");
        if (parts.size() < 5 || dash < 0 || dash + 1 >= parts.size())
            continue;
        // A space and the like is written as "\040".
        QByteArray folder;
        const QByteArray &raw = parts.at(4);
        for (qsizetype i = 0; i < raw.size(); ++i) {
            bool octal = false;
            const int code = raw.at(i) == '\\' ? raw.mid(i + 1, 3).toInt(&octal, 8) : 0;
            folder += octal ? char(code) : raw.at(i);
            i += octal ? 3 : 0;
        }
        const QByteArray type = parts.at(dash + 1).toLower();
        list << Mount{QFile::decodeName(folder), isNetworkType(type), type.contains("gvfs")};
    }
    return list;
}

// The mount `path` is on: the deepest, and of two in one place the later.
const Mount *mountOf(const QList<Mount> &all, const QString &path) {
    const Mount *best = nullptr;
    for (const Mount &m : all)
        if ((path == m.folder || path.startsWith(m.folder.endsWith('/') ? m.folder : m.folder + '/')) &&
            (!best || m.folder.size() >= best->folder.size()))
            best = &m;
    return best;
}

} // namespace

QString driveOf(const QString &path) {
    if (!path.startsWith('/'))
        return {};
    const QList<Mount> all = mounts();
    if (std::none_of(all.cbegin(), all.cend(), [](const Mount &m) { return m.network; }))
        return {};
    // Along the path a step at a time, so a link is read before what it
    // leads to is touched.
    QStringList left = QDir::cleanPath(path).split('/', Qt::SkipEmptyParts);
    QString at;
    for (int links = 0; !left.isEmpty();) {
        const QString name = left.takeFirst();
        if (name == QLatin1String("..")) {
            at.truncate(qMax<qsizetype>(0, at.lastIndexOf('/')));
            continue;
        }
        const QString next = at + '/' + name;
        const Mount *mount = mountOf(all, next);
        if (mount && mount->network) {
            // gvfs has every share under one mount, each on its own server.
            if (mount->gvfs)
                return next == mount->folder ? (left.isEmpty() ? QString() : next + '/' + left.first()) : next;
            return mount->folder;
        }
        char to[PATH_MAX];
        const ssize_t length = ::readlink(QFile::encodeName(next).constData(), to, sizeof to);
        if (length > 0 && ++links <= 40) {
            const QString target = QFile::decodeName(QByteArray(to, length));
            if (target.startsWith('/'))
                at.clear();
            left = target.split('/', Qt::SkipEmptyParts) + left;
            left.removeAll(QStringLiteral("."));
            continue;
        }
        at = next;
    }
    return {};
}

bool answers(const QString &path, int ms) {
    const QString drive = driveOf(path);
    if (drive.isEmpty())
        return true;
    State &s = state();
    QMutexLocker lock(&s.mutex);
    Asked &asked = s.drives[drive];
    if (!asked.waiting) {
        if (asked.since.isValid() && asked.since.elapsed() < kFreshMs)
            return true;
        asked.waiting = true;
        asked.since.start();
        std::thread([drive, ask = s.asker] {
            if (ask) {
                ask(drive);
            } else {
                // Any answer will do, an error too: that comes at once.
                struct stat st;
                (void)::stat(QFile::encodeName(drive).constData(), &st);
            }
            State &s = state();
            QMutexLocker lock(&s.mutex);
            Asked &asked = s.drives[drive];
            asked.waiting = false;
            asked.since.start();
            s.answered.wakeAll();
        }).detach();
    }
    // Counted from when it was asked, so a silent one holds things up once.
    const QDeadlineTimer until(qMax<qint64>(0, ms - asked.since.elapsed()));
    while (s.drives.value(drive).waiting)
        if (!s.answered.wait(&s.mutex, until))
            return !s.drives.value(drive).waiting;
    return true;
}

bool isFolder(const QString &path, int ms) {
    return answers(path, ms) && QFileInfo(path).isDir();
}

void setDrives(const QStringList &mountPoints) {
    State &s = state();
    QMutexLocker lock(&s.mutex);
    s.fixed = mountPoints;
    s.drives.clear();
}

void setAsker(std::function<void(const QString &)> asker) {
    State &s = state();
    QMutexLocker lock(&s.mutex);
    s.asker = std::move(asker);
}

} // namespace NetworkPlaces
