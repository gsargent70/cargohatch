#include "devices.h"

#include <QCoreApplication>
#include <QDir>
#include <QPointer>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QTimer>

#include <algorithm>
#include <unistd.h>

namespace Devices {

namespace {

QString gio() {
    return QStandardPaths::findExecutable(QStringLiteral("gio"));
}

bool isUnder(const QString &path, const QString &folder) {
    return path == folder || path.startsWith(folder + '/');
}

} // namespace

QString gvfsFolder() {
    QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (runtime.isEmpty())
        runtime = QStringLiteral("/run/user/%1").arg(::getuid());
    return runtime + QStringLiteral("/gvfs");
}

QString pathFor(const QString &uri) {
    const int colon = int(uri.indexOf(QLatin1String("://")));
    if (colon <= 0)
        return {};
    const QString scheme = uri.left(colon);
    QString host = uri.mid(colon + 3);
    host = host.left(host.indexOf('/') < 0 ? host.size() : host.indexOf('/'));
    if (host.isEmpty())
        return {};
    // gvfs names its folders from the address as it's written, escapes
    // and all.
    return gvfsFolder() + '/' + scheme + QStringLiteral(":host=") + host;
}

QList<Device> parse(const QByteArray &output) {
    QList<Device> devices;
    QSet<QString> mounted;
    auto wanted = [](const QString &uri) {
        return uri.startsWith(QLatin1String("mtp://")) || uri.startsWith(QLatin1String("gphoto2://")) ||
               uri.startsWith(QLatin1String("afc://"));
    };
    auto make = [](const QString &name, const QString &uri) {
        Device d;
        d.name = name;
        d.uri = uri;
        d.path = pathFor(uri);
        d.icon = uri.startsWith(QLatin1String("gphoto2")) ? QStringLiteral("camera-photo") : QStringLiteral("phone");
        return d;
    };
    auto known = [&devices](const QString &uri) {
        return std::any_of(devices.cbegin(), devices.cend(), [&uri](const Device &d) { return d.uri == uri; });
    };
    // Drives hold volumes, which hold mounts, each a heading indented under
    // the one it's in, with its details under it. A volume is what can be
    // mounted; its activation_root says where.
    QString volumeName;
    bool inVolume = false;
    for (const QByteArray &raw : output.split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        const int colon = int(line.indexOf(QLatin1String("): ")));
        if (line.startsWith(QLatin1String("Drive(")) && colon > 0) {
            inVolume = false;
        } else if (line.startsWith(QLatin1String("Volume(")) && colon > 0) {
            inVolume = true;
            volumeName = line.mid(colon + 3);
        } else if (line.startsWith(QLatin1String("Mount(")) && colon > 0) {
            // "Mount(0): Pixel 7 -> mtp://Google_Pixel_7_1234/"
            const QString rest = line.mid(colon + 3);
            const int arrow = int(rest.lastIndexOf(QLatin1String(" -> ")));
            const QString uri = arrow > 0 ? rest.mid(arrow + 4) : QString();
            if (wanted(uri)) {
                mounted.insert(uri);
                if (!known(uri))
                    devices << make(rest.left(arrow), uri);
            }
            inVolume = false;
        } else if (inVolume && line.startsWith(QLatin1String("activation_root="))) {
            const QString uri = line.mid(16);
            if (wanted(uri) && !known(uri))
                devices << make(volumeName, uri);
        }
    }
    for (Device &d : devices)
        d.mounted = mounted.contains(d.uri);
    return devices;
}

Watcher *Watcher::instance() {
    static QPointer<Watcher> watcher;
    if (!watcher)
        watcher = new Watcher(qApp);
    return watcher;
}

Watcher::Watcher(QObject *parent) : QObject(parent), m_settle(new QTimer(this)) {
    m_settle->setSingleShot(true);
    m_settle->setInterval(300);
    connect(m_settle, &QTimer::timeout, this, &Watcher::refresh);
    if (gio().isEmpty())
        return;
    // gio tells of every device arriving, leaving, mounting and unmounting.
    m_monitor = new QProcess(this);
    connect(m_monitor, &QProcess::readyReadStandardOutput, this, [this] {
        m_monitor->readAllStandardOutput();
        m_settle->start();
    });
    m_monitor->start(gio(), {QStringLiteral("mount"), QStringLiteral("-o")});
    refresh();
}

Watcher::~Watcher() {
    if (m_monitor) {
        m_monitor->kill();
        m_monitor->waitForFinished(1000);
    }
}

void Watcher::refresh() {
    if (m_fixed || gio().isEmpty())
        return;
    auto *process = new QProcess(this);
    connect(process, &QProcess::finished, this, [this, process] {
        process->deleteLater();
        const QList<Device> found = parse(process->readAllStandardOutput());
        bool same = found.size() == m_devices.size();
        for (int i = 0; same && i < found.size(); ++i)
            same = found[i].uri == m_devices[i].uri && found[i].mounted == m_devices[i].mounted &&
                   found[i].name == m_devices[i].name;
        if (same || m_fixed)
            return;
        m_devices = found;
        emit changed();
    });
    process->start(gio(), {QStringLiteral("mount"), QStringLiteral("-li")});
}

void Watcher::setDevices(const QList<Device> &devices) {
    m_fixed = true;
    m_devices = devices;
    emit changed();
}

Device Watcher::deviceFor(const QString &path) const {
    for (const Device &d : m_devices)
        if (!d.path.isEmpty() && isUnder(path, d.path))
            return d;
    return {};
}

void Watcher::run(const QStringList &arguments, QObject *context, std::function<void(const QString &)> done) {
    if (gio().isEmpty()) {
        done(tr("Phones and cameras need gio, from the glib2 package, and gvfs-mtp or gvfs-gphoto2."));
        return;
    }
    auto *process = new QProcess(this);
    QPointer<QObject> guard = context;
    connect(process, &QProcess::finished, this, [this, process, guard, done] {
        process->deleteLater();
        const QString errors = QString::fromUtf8(process->readAllStandardError()).trimmed();
        refresh();
        if (!guard)
            return;
        if (process->exitStatus() == QProcess::NormalExit && process->exitCode() == 0)
            done({});
        else
            done(errors.isEmpty() ? tr("gio couldn't do it.") : errors.section('\n', -1));
    });
    process->start(gio(), arguments);
}

void Watcher::ensureMounted(const QString &path, QObject *context, std::function<void(const QString &)> done) {
    const Device device = deviceFor(path);
    if (device.uri.isEmpty() || QDir(device.path).exists()) {
        done({});
        return;
    }
    run({QStringLiteral("mount"), device.uri}, context, std::move(done));
}

void Watcher::eject(const QString &path, QObject *context, std::function<void(const QString &)> done) {
    const Device device = deviceFor(path);
    if (device.uri.isEmpty()) {
        done(tr("%1 isn't on a phone or camera.").arg(path));
        return;
    }
    run({QStringLiteral("mount"), QStringLiteral("-u"), device.uri}, context, std::move(done));
}

} // namespace Devices
