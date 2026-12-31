#include "devices.h"

#include <QCoreApplication>
#include <QDir>
#include <QUrl>
#include <QRegularExpression>
#include <QHash>
#include <QFileInfo>
#include <QPointer>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QTimer>

#include <algorithm>
#include <memory>
#include <unistd.h>

namespace Devices {

namespace {

QString s_gio;
QString s_gvfsFolder;

QString gio() {
    return s_gio.isEmpty() ? QStandardPaths::findExecutable(QStringLiteral("gio")) : s_gio;
}

const char *const kRemoteSchemes[] = {"smb", "sftp", "ftp", "ftps", "dav", "davs", "nfs", "afp"};

QString schemeOf(const QString &uri) {
    const int colon = int(uri.indexOf(QLatin1String("://")));
    return colon > 0 ? uri.left(colon).toLower() : QString();
}

// gvfs's folder names hold the address's parts as key=value, separated
// by commas, after the kind: "smb-share:server=nas,share=photos".
QHash<QString, QString> keysOf(const QString &folder, QString *kind) {
    QHash<QString, QString> keys;
    const int colon = int(folder.indexOf(':'));
    *kind = folder.left(colon);
    for (const QString &pair : folder.mid(colon + 1).split(',')) {
        const int eq = int(pair.indexOf('='));
        if (eq > 0)
            keys.insert(pair.left(eq), QUrl::fromPercentEncoding(pair.mid(eq + 1).toUtf8()));
    }
    return keys;
}

bool isUnder(const QString &path, const QString &folder) {
    return path == folder || path.startsWith(folder + '/');
}

} // namespace

void setGioCommand(const QString &program) {
    s_gio = program;
}

void setGvfsFolder(const QString &folder) {
    s_gvfsFolder = folder;
}

bool isRemoteAddress(const QString &text) {
    const QString scheme = schemeOf(text.trimmed());
    for (const char *s : kRemoteSchemes)
        if (scheme == QLatin1String(s))
            return true;
    return false;
}

QString localPathFor(const QString &uri) {
    const QUrl url(uri.trimmed());
    const QString scheme = url.scheme().toLower();
    const QString host = url.host().toLower();
    QStringList parts = url.path().split('/', Qt::SkipEmptyParts);
    for (const QString &entry : QDir(gvfsFolder()).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QString kind;
        const QHash<QString, QString> keys = keysOf(entry, &kind);
        const QString server = keys.value(kind == QLatin1String("smb-share") ? QStringLiteral("server")
                                                                              : QStringLiteral("host"))
                                   .toLower();
        if (server != host)
            continue;
        if (!url.userName().isEmpty() && keys.contains("user") && keys.value("user") != url.userName())
            continue;
        QString base = gvfsFolder() + '/' + entry;
        QStringList rest = parts;
        if (scheme == QLatin1String("smb")) {
            if (kind != QLatin1String("smb-share") || rest.isEmpty() ||
                keys.value("share").compare(rest.first(), Qt::CaseInsensitive) != 0)
                continue;
            rest.removeFirst();
        } else {
            // davs:// and ftps:// are dav and ftp folders with ssl=true.
            const bool secure = scheme == QLatin1String("davs") || scheme == QLatin1String("ftps");
            const QString family = secure ? scheme.chopped(1) : scheme;
            if (kind != family || (family == QLatin1String("dav") && (keys.value("ssl") == QLatin1String("true")) != secure))
                continue;
        }
        // A prefix gvfs mounted at is part of the folder already.
        const QStringList prefix = keys.value("prefix").split('/', Qt::SkipEmptyParts);
        if (rest.mid(0, prefix.size()) == prefix)
            rest = rest.mid(prefix.size());
        return rest.isEmpty() ? base : base + '/' + rest.join('/');
    }
    return {};
}

QString gvfsFolder() {
    if (!s_gvfsFolder.isEmpty())
        return s_gvfsFolder;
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

QString rootOf(const QString &path) {
    const QString gvfs = QDir::cleanPath(gvfsFolder());
    const QString clean = QDir::cleanPath(path);
    if (!clean.startsWith(gvfs + '/'))
        return {};
    const QString rest = clean.mid(gvfs.size() + 1);
    const QString first = rest.section('/', 0, 0);
    return first.contains(':') ? gvfs + '/' + first : QString();
}

QString nameFromFolder(const QString &folderName) {
    const int colon = int(folderName.indexOf(':'));
    if (colon <= 0)
        return {};
    const QString kind = folderName.left(colon);
    QHash<QString, QString> keys;
    for (const QString &pair : folderName.mid(colon + 1).split(',', Qt::SkipEmptyParts)) {
        const int equals = int(pair.indexOf('='));
        if (equals > 0)
            keys.insert(pair.left(equals), QUrl::fromPercentEncoding(pair.mid(equals + 1).toUtf8()));
    }
    if (kind == QLatin1String("smb-share") && keys.contains("server") && keys.contains("share"))
        return QCoreApplication::translate("Devices", "%1 on %2", "a share on a server").arg(keys["share"], keys["server"]);
    QString host = keys.value(QStringLiteral("host"), keys.value(QStringLiteral("server")));
    if (host.isEmpty())
        return {};
    // Phones and cameras are named by their maker and model: "Google_Pixel_7".
    if (kind == QLatin1String("mtp") || kind == QLatin1String("gphoto2")) {
        host.replace('_', ' ');
        // gphoto2 adds the port: "[usb:001,004]".
        if (host.startsWith('['))
            return {};
    }
    return host;
}

QString nameOf(const QString &root) {
    for (const Device &d : Watcher::instance()->devices())
        if (d.mounted && QDir::cleanPath(d.path) == QDir::cleanPath(root) && !d.name.isEmpty())
            return d.name;
    const QString made = nameFromFolder(QFileInfo(root).fileName());
    return made.isEmpty() ? QFileInfo(root).fileName() : made;
}

QString shownPath(const QString &path) {
    const QString root = rootOf(path);
    if (root.isEmpty())
        return path;
    return nameOf(root) + QDir::cleanPath(path).mid(root.size());
}

QList<Device> parse(const QByteArray &output) {
    QList<Device> devices;
    QSet<QString> mounted;
    auto wanted = [](const QString &uri) {
        return uri.startsWith(QLatin1String("mtp://")) || uri.startsWith(QLatin1String("gphoto2://")) ||
               uri.startsWith(QLatin1String("afc://")) || isRemoteAddress(uri);
    };
    auto make = [](const QString &name, const QString &uri) {
        Device d;
        d.name = name;
        d.uri = uri;
        // NET-14: a share's folder is found among gvfs's.
        d.path = isRemoteAddress(uri) ? localPathFor(uri) : pathFor(uri);
        d.icon = isRemoteAddress(uri)                     ? QStringLiteral("folder-remote")
                 : uri.startsWith(QLatin1String("gphoto2")) ? QStringLiteral("camera-photo")
                                                            : QStringLiteral("phone");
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

void Watcher::connectTo(const QString &rawUri, QObject *context, Answerer answer,
                        std::function<void(const QString &, const QString &)> done) {
    const QString uri = rawUri.trimmed();
    // Mounted already: straight there.
    const QString known = localPathFor(uri);
    if (!known.isEmpty() && QFileInfo::exists(known)) {
        done(known, {});
        return;
    }
    if (gio().isEmpty()) {
        done({}, tr("Connecting to servers needs gio, from the glib2 package, and gvfs."));
        return;
    }
    auto *process = new QProcess(this);
    QPointer<QObject> guard = context;
    // What gio has said since the last answer, prompts and all.
    auto said = std::make_shared<QString>();
    auto cancelled = std::make_shared<bool>(false);
    connect(process, &QProcess::readyReadStandardOutput, this, [process, said, answer, cancelled] {
        *said += QString::fromUtf8(process->readAllStandardOutput());
        // A prompt waits at the end, after ": ", without a new line.
        if (!said->endsWith(QLatin1String(": ")))
            return;
        const int lineStart = int(said->lastIndexOf('\n')) + 1;
        const QString line = said->mid(lineStart).trimmed();
        Prompt prompt;
        QStringList before = said->left(lineStart).split('\n', Qt::SkipEmptyParts);
        for (const QString &l : std::as_const(before)) {
            static const QRegularExpression choice(QStringLiteral("^\\[(\\d+)\\] (.*)$"));
            const auto m = choice.match(l.trimmed());
            if (m.hasMatch())
                prompt.choices << m.captured(2);
            else
                prompt.message += (prompt.message.isEmpty() ? QString() : QStringLiteral("\n")) + l.trimmed();
        }
        QString label = line.chopped(1).trimmed();
        const int bracket = int(label.indexOf(QLatin1String(" [")));
        if (bracket > 0 && label.endsWith(']')) {
            prompt.preset = label.mid(bracket + 2).chopped(1);
            label = label.left(bracket);
        }
        prompt.label = label;
        prompt.secret = label.contains(QLatin1String("Password"), Qt::CaseInsensitive);
        said->clear();
        // The question can stay open for long, and gio give up meanwhile.
        const QPointer<QProcess> alive = process;
        const std::optional<QString> reply = answer ? answer(prompt) : std::nullopt;
        if (!alive)
            return;
        if (!reply) {
            *cancelled = true;
            alive->kill();
            return;
        }
        alive->write((*reply + '\n').toUtf8());
    });
    connect(process, &QProcess::finished, this, [this, process, guard, done, uri, cancelled] {
        process->deleteLater();
        const QString errors = QString::fromUtf8(process->readAllStandardError()).trimmed();
        refresh();
        if (!guard)
            return;
        const QString path = localPathFor(uri);
        const bool ok = process->exitStatus() == QProcess::NormalExit && process->exitCode() == 0;
        if (*cancelled) {
            done({}, tr("Not connected."));
        } else if ((ok || errors.contains(QLatin1String("already mounted"), Qt::CaseInsensitive)) && !path.isEmpty()) {
            done(path, {});
        } else if (ok) {
            done({}, tr("Connected, but its files couldn't be found among gvfs's."));
        } else {
            // "gio: smb://nas/x/: Failed to mount …": the part after the address.
            QString why = errors.section('\n', -1);
            const int at = int(why.indexOf(QLatin1String(": "), why.indexOf(QLatin1String("://"))));
            if (why.startsWith(QLatin1String("gio: ")) && at > 0)
                why = why.mid(at + 2);
            done({}, why.isEmpty() ? tr("Couldn't connect to %1.").arg(uri) : why);
        }
    });
    process->start(gio(), {QStringLiteral("mount"), uri});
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
