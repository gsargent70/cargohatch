#include "drives.h"
#include "devices.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QStandardPaths>
#include <QtEndian>
#include <QFile>
#include <QFileInfo>
#include <QCoreApplication>
#include <QPointer>
#include <QStorageInfo>

#include <algorithm>
#include <memory>

#include <unistd.h>

namespace {

bool isUnder(const QString &path, const QString &folder) {
    return path == folder || path.startsWith(folder.endsWith('/') ? folder : folder + '/');
}

using Interfaces = QMap<QString, QVariantMap>;
using Objects = QMap<QDBusObjectPath, Interfaces>;

const QString kService = QStringLiteral("org.freedesktop.UDisks2");
const QString kBlock = QStringLiteral("org.freedesktop.UDisks2.Block");
const QString kFilesystem = QStringLiteral("org.freedesktop.UDisks2.Filesystem");
const QString kEncrypted = QStringLiteral("org.freedesktop.UDisks2.Encrypted");
const QString kDrive = QStringLiteral("org.freedesktop.UDisks2.Drive");
const QString kLoop = QStringLiteral("org.freedesktop.UDisks2.Loop");

// udisks gives paths as NUL-terminated byte arrays.
QString bytesPath(const QVariant &value) {
    QByteArray bytes = value.toByteArray();
    if (bytes.isEmpty() && value.canConvert<QDBusArgument>())
        qvariant_cast<QDBusArgument>(value) >> bytes;
    if (bytes.endsWith('\0'))
        bytes.chop(1);
    return QFile::decodeName(bytes);
}

QStringList mountPoints(const QVariant &value) {
    QStringList paths;
    if (value.canConvert<QDBusArgument>()) {
        QList<QByteArray> points;
        qvariant_cast<QDBusArgument>(value) >> points;
        for (const QByteArray &point : std::as_const(points))
            paths << bytesPath(point);
    } else {
        for (const QVariant &point : value.toList())
            paths << bytesPath(point);
    }
    return paths;
}

QString objectPath(const QVariant &value) {
    return qvariant_cast<QDBusObjectPath>(value).path();
}

// One ejection: a chain of udisks calls, each waiting for the last.
class Ejection : public std::enable_shared_from_this<Ejection> {
public:
    QString device;
    bool dryRun = false;
    QPointer<QObject> context;
    std::function<void(const DriveEjector::Result &)> done;

    void start() {
        QDBusMessage call = QDBusMessage::createMethodCall(kService, "/org/freedesktop/UDisks2",
                                                           "org.freedesktop.DBus.ObjectManager", "GetManagedObjects");
        send(call, [self = shared_from_this()](const QDBusMessage &reply) { self->plan(reply); });
    }

private:
    QStringList m_unmount; // filesystems, in order
    QStringList m_lock;    // encrypted containers to close after
    QString m_drive;
    // A disk image's loop device, let go of once it's unmounted.
    QString m_loop;
    bool m_powerOff = false, m_eject = false;

    void send(const QDBusMessage &call, std::function<void(const QDBusMessage &)> next) {
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(call, 60000));
        QObject::connect(watcher, &QDBusPendingCallWatcher::finished, watcher,
                         [self = shared_from_this(), next](QDBusPendingCallWatcher *w) {
                             w->deleteLater();
                             const QDBusMessage reply = w->reply();
                             if (reply.type() == QDBusMessage::ErrorMessage)
                                 self->fail(reply.errorName(), reply.errorMessage());
                             else
                                 next(reply);
                         });
    }

    void finish(const DriveEjector::Result &result) {
        if (context && done)
            done(result);
        done = nullptr;
    }

    void fail(const QString &name, const QString &message) {
        DriveEjector::Result result;
        result.busy = name.endsWith(".DeviceBusy") || message.contains("busy", Qt::CaseInsensitive);
        result.error = message.isEmpty() ? name : message;
        finish(result);
    }

    void plan(const QDBusMessage &reply) {
        const Objects objects = qdbus_cast<Objects>(reply.arguments().value(0));
        // The block whose device is the one mounted, and its drive. An
        // unlocked encrypted disk's filesystem sits on a block with no drive,
        // backed by one that has it.
        QString block;
        for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
            const QVariantMap props = it.value().value(kBlock);
            if (props.isEmpty())
                continue;
            QStringList names{bytesPath(props.value("Device")), bytesPath(props.value("PreferredDevice"))};
            if (names.contains(device) || QFileInfo(device).canonicalFilePath() == names.first())
                block = it.key().path();
        }
        if (block.isEmpty())
            return fail({}, QObject::tr("udisks doesn't know the drive %1.").arg(device));
        auto driveOf = [&objects](const QString &path) {
            const QVariantMap props = objects.value(QDBusObjectPath(path)).value(kBlock);
            QString drive = objectPath(props.value("Drive"));
            const QString backing = objectPath(props.value("CryptoBackingDevice"));
            if ((drive.isEmpty() || drive == "/") && !backing.isEmpty() && backing != "/")
                drive = objectPath(objects.value(QDBusObjectPath(backing)).value(kBlock).value("Drive"));
            return drive;
        };
        m_drive = driveOf(block);
        if (objects.value(QDBusObjectPath(block)).contains(kLoop))
            m_loop = block;
        if (m_drive.isEmpty() || m_drive == "/") {
            m_unmount << block;
        } else {
            QStringList mounted;
            for (auto it = objects.cbegin(); it != objects.cend(); ++it)
                if (it.value().contains(kBlock) && driveOf(it.key().path()) == m_drive)
                    mounted << mountPoints(it.value().value(kFilesystem).value("MountPoints"));
            // Beside the system, only the one asked for goes.
            const bool alone = Drives::holdsSystem(mounted, QStorageInfo(QDir::homePath()).rootPath());
            for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
                if (!it.value().contains(kBlock) || driveOf(it.key().path()) != m_drive ||
                    (alone && it.key().path() != block))
                    continue;
                const QVariantMap fs = it.value().value(kFilesystem);
                if (it.value().contains(kFilesystem) && !mountPoints(fs.value("MountPoints")).isEmpty())
                    m_unmount << it.key().path();
                const QString backing = objectPath(it.value().value(kBlock).value("CryptoBackingDevice"));
                if (!backing.isEmpty() && backing != "/" && objects.value(QDBusObjectPath(backing)).contains(kEncrypted))
                    m_lock << backing;
            }
            const QVariantMap drive = objects.value(QDBusObjectPath(m_drive)).value(kDrive);
            m_powerOff = !alone && drive.value("CanPowerOff").toBool();
            m_eject = !alone && drive.value("Ejectable").toBool() && drive.value("MediaRemovable").toBool();
        }
        if (m_unmount.isEmpty())
            m_unmount << block;
        if (dryRun) {
            DriveEjector::Result result;
            result.ok = true;
            result.error = QStringLiteral("unmount %1; lock %2; drive %3%4%5").arg(
                m_unmount.join(','), m_lock.join(','), m_drive,
                m_powerOff ? QStringLiteral(" power off") : m_eject ? QStringLiteral(" eject") : QString(),
                m_loop.isEmpty() ? QString() : QStringLiteral("; detach ") + m_loop);
            return finish(result);
        }
        next();
    }

    void next() {
        QVariantMap options;
        if (!m_unmount.isEmpty()) {
            const QString path = m_unmount.takeFirst();
            QDBusMessage call = QDBusMessage::createMethodCall(kService, path, kFilesystem, "Unmount");
            call << options;
            return send(call, [self = shared_from_this()](const QDBusMessage &) { self->next(); });
        }
        if (!m_lock.isEmpty()) {
            const QString path = m_lock.takeFirst();
            QDBusMessage call = QDBusMessage::createMethodCall(kService, path, kEncrypted, "Lock");
            call << options;
            return send(call, [self = shared_from_this()](const QDBusMessage &) { self->next(); });
        }
        if (!m_loop.isEmpty()) {
            // Images mounted by the desktop are often set to let go of
            // their loop device by themselves once unmounted; if it's gone
            // already, that's done.
            const QString path = m_loop;
            m_loop.clear();
            QDBusMessage call = QDBusMessage::createMethodCall(kService, path, kLoop, "Delete");
            call << options;
            auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(call, 60000));
            QObject::connect(watcher, &QDBusPendingCallWatcher::finished, watcher,
                             [self = shared_from_this()](QDBusPendingCallWatcher *w) {
                                 w->deleteLater();
                                 DriveEjector::Result result;
                                 result.ok = result.removable = true;
                                 self->finish(result);
                             });
            return;
        }
        if (m_powerOff || m_eject) {
            const QString method = m_powerOff ? "PowerOff" : "Eject";
            m_powerOff = m_eject = false;
            QDBusMessage call = QDBusMessage::createMethodCall(kService, m_drive, kDrive, method);
            call << options;
            return send(call, [self = shared_from_this()](const QDBusMessage &) {
                DriveEjector::Result result;
                result.ok = result.removable = true;
                self->finish(result);
            });
        }
        DriveEjector::Result result;
        result.ok = true;
        finish(result);
    }
};

} // namespace

Q_DECLARE_METATYPE(Interfaces)
Q_DECLARE_METATYPE(Objects)

bool Drives::isSystemFolder(const QString &mountPoint) {
    if (mountPoint == "/")
        return true;
    for (const char *part : {"/boot", "/efi", "/home", "/var", "/usr", "/opt", "/tmp", "/root", "/srv", "/nix", "/swap",
                             "/.snapshots", "/snap", "/etc", "/proc", "/sys", "/dev", "/run/user"})
        if (isUnder(mountPoint, QString::fromLatin1(part)))
            return true;
    return false;
}

bool Drives::isEjectable(const QString &mountPoint, const QString &device, const QString &homeMount) {
    if (!device.startsWith("/dev/") || device.startsWith("/dev/zram"))
        return false;
    // A disk image (an ISO, a .img) the desktop mounted is ejected like a
    // stick; other loop devices (snaps, images mounted by hand) are left be.
    if (device.startsWith("/dev/loop"))
        return isUnder(mountPoint, "/run/media") || isUnder(mountPoint, "/media");
    // Places drives are put for the user are fine, even under /run.
    const bool forUser = isUnder(mountPoint, "/run/media") || isUnder(mountPoint, "/media") || isUnder(mountPoint, "/mnt");
    return mountPoint != homeMount && (forUser || (!isSystemFolder(mountPoint) && !isUnder(mountPoint, "/run")));
}

bool Drives::holdsSystem(const QStringList &mountPoints, const QString &homeMount) {
    return std::any_of(mountPoints.cbegin(), mountPoints.cend(), [&](const QString &mountPoint) {
        return !isEjectable(mountPoint, QStringLiteral("/dev/"), homeMount);
    });
}

QString Drives::ejectableMount(const QString &path, QString *device) {
    const QStorageInfo storage(path);
    if (!storage.isValid())
        return {};
    const QString mountPoint = storage.rootPath();
    const QString dev = QString::fromLocal8Bit(storage.device());
    if (!isEjectable(mountPoint, dev, QStorageInfo(QDir::homePath()).rootPath()))
        return {};
    if (device)
        *device = dev;
    return mountPoint;
}

QStringList Drives::usersOf(const QString &mountPoint) {
    QStringList users;
    const QDir proc("/proc");
    for (const QString &pid : proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool number = false;
        pid.toInt(&number);
        if (!number)
            continue;
        const QString base = "/proc/" + pid;
        QStringList links{base + "/cwd", base + "/exe"};
        for (const QString &fd : QDir(base + "/fd").entryList(QDir::Files | QDir::System | QDir::NoDotAndDotDot))
            links << base + "/fd/" + fd;
        bool using_ = false;
        for (const QString &link : std::as_const(links)) {
            const QString target = QFile::symLinkTarget(link);
            if (!target.isEmpty() && isUnder(target, mountPoint)) {
                using_ = true;
                break;
            }
        }
        if (!using_)
            continue;
        QFile comm(base + "/comm");
        const QString name = comm.open(QIODevice::ReadOnly) ? QString::fromLocal8Bit(comm.readAll()).trimmed() : pid;
        users << QStringLiteral("%1 (%2)").arg(name, pid);
    }
    return users;
}

namespace {

bool running(int pid) {
    return pid > 0 && QFileInfo::exists(QStringLiteral("/proc/%1").arg(pid));
}

QString programOf(int pid) {
    QFile comm(QStringLiteral("/proc/%1/comm").arg(pid));
    return comm.open(QIODevice::ReadOnly) ? QString::fromLocal8Bit(comm.readAll()).trimmed() : QString();
}

} // namespace

Drives::VimSwap Drives::readVimSwap(const QByteArray &header) {
    // Block 0 of a swap file: "b0", the version, then four 4-byte numbers
    // (page size, time, inode, process id), and much later a byte that is
    // 0x55 while the file has unsaved changes.
    VimSwap swap;
    if (header.size() < 1008 || !header.startsWith("b0"))
        return swap;
    swap.valid = true;
    swap.pid = int(qFromLittleEndian<quint32>(header.constData() + 24));
    swap.dirty = quint8(header.at(1007)) == 0x55;
    return swap;
}

QStringList Drives::swapFolders() {
    const QString home = QDir::homePath();
    QString state = qEnvironmentVariable("XDG_STATE_HOME");
    if (state.isEmpty())
        state = home + "/.local/state";
    return {state + "/nvim/swap", state + "/vim/swap", home + "/.vim/swap", home + "/.cache/vim/swap"};
}

QList<Drives::OpenWork> Drives::openWork(const QString &mountPoint, const QStringList &swapFolders, int budgetMs) {
    QList<OpenWork> found;
    QSet<QString> seen;
    auto add = [&](const QString &file, const QString &program, int pid, bool known, bool unsaved) {
        if (seen.contains(file))
            return;
        seen.insert(file);
        found << OpenWork{file, program, pid, unsaved, known};
    };
    auto swapFile = [&](const QString &swapPath, const QString &file) {
        QFile f(swapPath);
        if (!f.open(QIODevice::ReadOnly))
            return;
        const VimSwap swap = readVimSwap(f.read(1100));
        // A swap file left by an editor that has gone is old news.
        if (swap.valid && running(swap.pid))
            add(file, programOf(swap.pid), swap.pid, true, swap.dirty);
    };

    // Swap files kept together, named after the whole path with each "/"
    // as "%".
    QString prefix = mountPoint;
    prefix.replace('/', '%');
    for (const QString &folder : swapFolders) {
        for (const QFileInfo &info : QDir(folder).entryInfoList({"*.sw?"}, QDir::Files | QDir::Hidden)) {
            const QString name = info.fileName();
            if (!name.startsWith(prefix + '%'))
                continue;
            QString file = name.left(name.size() - 4);
            file.replace('%', '/');
            swapFile(info.filePath(), file);
        }
    }

    // Swap and lock files beside the files, on the drive itself, as far as
    // time allows.
    QElapsedTimer clock;
    clock.start();
    QDirIterator it(mountPoint, {".*.sw?", ".~lock.*#", ".#*"},
                    QDir::Files | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    bool office = false, officeChecked = false;
    while (it.hasNext() && clock.elapsed() < budgetMs) {
        const QString path = it.next();
        const QFileInfo info = it.fileInfo();
        const QString name = info.fileName();
        const QString dir = info.path();
        if (name.startsWith(".~lock.") && name.endsWith('#')) {
            // LibreOffice's lock names no process; count it while
            // LibreOffice runs.
            if (!officeChecked) {
                officeChecked = true;
                for (const QString &pid : QDir("/proc").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                    const QString program = programOf(pid.toInt());
                    if (program == "soffice.bin" || program == "soffice")
                        office = true;
                }
            }
            if (office)
                add(dir + '/' + name.mid(7, name.size() - 8), QStringLiteral("LibreOffice"), 0, false, false);
        } else if (name.startsWith(".#")) {
            // Emacs: a link to "user@host.pid:boot".
            char raw[256];
            const ssize_t n = ::readlink(QFile::encodeName(path).constData(), raw, sizeof raw - 1);
            const QString lock = n > 0 ? QString::fromLocal8Bit(raw, int(n)) : QString();
            const int pid = lock.section(':', 0, 0).section('.', -1).toInt();
            if (running(pid))
                add(dir + '/' + name.mid(2), programOf(pid), pid, false, false);
        } else if (name.startsWith('.') && name.size() > 5) {
            swapFile(path, dir + '/' + name.mid(1, name.size() - 5));
        }
    }

    // Programs started with a file from the drive.
    const QString inside = mountPoint.endsWith('/') ? mountPoint : mountPoint + '/';
    const qint64 self = QCoreApplication::applicationPid();
    for (const QString &entry : QDir("/proc").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const int pid = entry.toInt();
        if (pid <= 0 || pid == self)
            continue;
        QFile cmdline(QStringLiteral("/proc/%1/cmdline").arg(pid));
        if (!cmdline.open(QIODevice::ReadOnly))
            continue;
        const QList<QByteArray> args = cmdline.readAll().split('\0');
        for (int i = 1; i < args.size(); ++i) {
            const QString arg = QFile::decodeName(args.at(i));
            if (arg.startsWith(inside) && QFileInfo(arg).isFile()) {
                bool already = false;
                for (const OpenWork &w : std::as_const(found))
                    already |= w.pid == pid || w.file == arg;
                if (!already)
                    add(arg, programOf(pid), pid, false, false);
            }
        }
    }
    return found;
}

void UDisksEjector::eject(const QString &device, QObject *context, std::function<void(const Result &)> done) {
    static const bool registered = [] {
        qDBusRegisterMetaType<Interfaces>();
        qDBusRegisterMetaType<Objects>();
        return true;
    }();
    Q_UNUSED(registered);
    auto ejection = std::make_shared<Ejection>();
    ejection->device = device;
    ejection->dryRun = dryRun;
    ejection->context = context;
    ejection->done = std::move(done);
    ejection->start();
}

bool Drives::isWholeDrive(const QString &path) {
    const QString clean = QDir::cleanPath(path);
    if (clean.isEmpty())
        return false;
    const QFileInfo info(clean);
    if (QDir::cleanPath(info.absolutePath()) == QDir::cleanPath(Devices::gvfsFolder()))
        return true;
    const QStorageInfo storage(clean);
    return storage.isValid() && QDir::cleanPath(storage.rootPath()) == clean;
}
