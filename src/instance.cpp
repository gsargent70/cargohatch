#include "instance.h"

#include "folderaliases.h"
#include "foldertab.h"
#include "listermanager.h"
#include "mainwindow.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>
#include <QFileInfo>
#include <QSettings>
#include <QUrl>

namespace {

const char *const kService = "io.github.gsargent70.CargoHatch";
const char *const kPath = "/io/github/gsargent70/CargoHatch";
const char *const kInterface = "io.github.gsargent70.CargoHatch";
// The first line of a service file CargoHatch wrote, so another
// program's is never replaced or removed.
const char *const kServiceMark = "# Written by CargoHatch: Settings → Open Folders from Other Programs Here";
QString s_serviceFolder;

// Quoted as D-Bus reads Exec lines, for paths with spaces.
QString quotedArgument(const QString &argument) {
    static const QString special = QStringLiteral(" \t\n\"'\\");
    bool plain = !argument.isEmpty();
    for (const QChar c : argument)
        plain = plain && !special.contains(c);
    if (plain)
        return argument;
    QString out = argument;
    out.replace('\\', QStringLiteral("\\\\")).replace('"', QStringLiteral("\\\""));
    return '"' + out + '"';
}

// The bus reads service files when it starts, and watches only folders that
// were there then: told to read them again, it finds a new one at once.
void reloadBus() {
    if (!s_serviceFolder.isEmpty())
        return; // a test's folder, which the real bus doesn't read
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected())
        bus.call(QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.DBus"),
                                                QStringLiteral("/org/freedesktop/DBus"),
                                                QStringLiteral("org.freedesktop.DBus"), QStringLiteral("ReloadConfig")),
                 QDBus::Block, 2000);
}

bool isOurs(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) && file.readLine().trimmed() == QByteArray(kServiceMark);
}

void bringForward(MainWindow *window) {
    if (!window)
        return;
    window->show();
    window->raise();
    window->activateWindow();
}

// CargoHatch's own interface: Open(paths).
class OwnAdaptor : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.gsargent70.CargoHatch")

public:
    explicit OwnAdaptor(Instance *instance) : QObject(instance), m_instance(instance) {}

public slots:
    void Open(const QStringList &paths) { m_instance->open(paths); }
    QString ConfigFile() { return m_instance->configFile(); }

private:
    Instance *m_instance;
};

// The freedesktop.org file manager interface.
class FileManagerAdaptor : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.FileManager1")

public:
    explicit FileManagerAdaptor(Instance *instance) : QObject(instance), m_instance(instance) {}

public slots:
    void ShowFolders(const QStringList &uris, const QString &) { m_instance->showFolders(uris); }
    void ShowItems(const QStringList &uris, const QString &) { m_instance->showItems(uris); }
    void ShowItemProperties(const QStringList &uris, const QString &) { m_instance->showItemProperties(uris); }

private:
    Instance *m_instance;
};

} // namespace

Instance::Instance(ListerManager *listers, QObject *parent) : QObject(parent), m_listers(listers) {}

QString Instance::pathOf(const QString &argument, const QString &base) {
    const QUrl url(argument);
    if (url.isLocalFile())
        return QDir::cleanPath(url.toLocalFile());
    const QString expanded = FolderAliases::expand(argument, base);
    return QDir::cleanPath(QDir(base).absoluteFilePath(expanded));
}

QString Instance::defaultConfigFile() {
    return QSettings(QSettings::IniFormat, QSettings::UserScope, "cargohatch", "cargohatch").fileName();
}

bool Instance::forward(const QStringList &paths, const QString &configFile) {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.interface() || !bus.interface()->isServiceRegistered(QString::fromLatin1(kService)))
        return false;
    // One started before CFG-07 can't say, and uses the usual file.
    const QDBusMessage ask = QDBusMessage::createMethodCall(QString::fromLatin1(kService), QString::fromLatin1(kPath),
                                                            QString::fromLatin1(kInterface), QStringLiteral("ConfigFile"));
    const QDBusReply<QString> theirs = bus.call(ask, QDBus::Block, 5000);
    const QString running = theirs.isValid() && !theirs.value().isEmpty() ? theirs.value() : defaultConfigFile();
    const QString ours = configFile.isEmpty() ? defaultConfigFile() : configFile;
    if (QFileInfo(running).absoluteFilePath() != QFileInfo(ours).absoluteFilePath())
        return false;
    QDBusMessage call = QDBusMessage::createMethodCall(QString::fromLatin1(kService), QString::fromLatin1(kPath),
                                                       QString::fromLatin1(kInterface), QStringLiteral("Open"));
    call << paths;
    const QDBusMessage reply = bus.call(call, QDBus::Block, 5000);
    return reply.type() == QDBusMessage::ReplyMessage;
}

bool Instance::serve() {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return false;
    if (!bus.registerService(QString::fromLatin1(kService)))
        return false;
    bus.registerObject(QString::fromLatin1(kPath), new OwnAdaptor(this), QDBusConnection::ExportAllSlots);
    // Only if no other file manager is answering already.
    if (bus.registerService(QStringLiteral("org.freedesktop.FileManager1")))
        bus.registerObject(QStringLiteral("/org/freedesktop/FileManager1"), new FileManagerAdaptor(this),
                           QDBusConnection::ExportAllSlots);
    return true;
}

MainWindow *Instance::open(const QStringList &paths) {
    MainWindow *last = nullptr;
    // A file's folder opens with the file picked out (FolderTab::openPath).
    for (const QString &path : paths.isEmpty() ? QStringList{QString()} : paths)
        last = m_listers->openDefault(path.isEmpty() ? QString() : pathOf(path, QDir::homePath()));
    bringForward(last);
    return last;
}

MainWindow *Instance::showFolders(const QStringList &uris) {
    return open(uris);
}

MainWindow *Instance::showItems(const QStringList &uris) {
    // One window for each folder, with its items picked out.
    QStringList folders;
    QHash<QString, QStringList> names;
    for (const QString &uri : uris) {
        const QString path = pathOf(uri, QDir::homePath());
        const QString folder = QFileInfo(path).path();
        if (!folders.contains(folder))
            folders << folder;
        names[folder] << QFileInfo(path).fileName();
    }
    MainWindow *last = nullptr;
    for (const QString &folder : std::as_const(folders)) {
        last = m_listers->openDefault(folder);
        last->activeTab()->selectNew(names.value(folder));
    }
    bringForward(last);
    return last;
}

MainWindow *Instance::showItemProperties(const QStringList &uris) {
    QStringList paths;
    for (const QString &uri : uris)
        paths << pathOf(uri, QDir::homePath());
    MainWindow *window = showItems(uris);
    if (window && !paths.isEmpty())
        window->showProperties(paths);
    return window;
}

#include "instance.moc"

void Instance::setServiceFolder(const QString &folder) {
    s_serviceFolder = folder;
}

QString Instance::serviceFile() {
    const QString folder = !s_serviceFolder.isEmpty()
                               ? s_serviceFolder
                               : QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) +
                                     QStringLiteral("/dbus-1/services");
    return folder + QStringLiteral("/org.freedesktop.FileManager1.service");
}

QString Instance::program() {
    // An AppImage runs from a folder of its own that's gone once it ends;
    // the file itself is what starts it again.
    const QString appImage = qEnvironmentVariable("APPIMAGE");
    return !appImage.isEmpty() ? appImage : QCoreApplication::applicationFilePath();
}

QString Instance::serviceText(const QString &program, const QStringList &arguments) {
    QStringList exec{quotedArgument(program)};
    for (const QString &argument : arguments)
        exec << quotedArgument(argument);
    exec << QStringLiteral("--service");
    return QStringLiteral("%1\n[D-BUS Service]\nName=org.freedesktop.FileManager1\nExec=%2\n")
        .arg(QString::fromUtf8(kServiceMark), exec.join(' '));
}

bool Instance::installService(const QString &program, const QStringList &arguments, QString *error) {
    const QString path = serviceFile();
    if (QFile::exists(path) && !isOurs(path))
        return true;
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(serviceText(program, arguments).toUtf8());
        if (file.commit()) {
            reloadBus();
            return true;
        }
    }
    if (error)
        *error = QCoreApplication::translate("Instance", "%1 couldn't be written.").arg(path);
    return false;
}

void Instance::removeService() {
    if (isOurs(serviceFile()) && QFile::remove(serviceFile()))
        reloadBus();
}

void Instance::syncService(bool wanted, const QString &program, const QStringList &arguments) {
    if (!wanted) {
        removeService();
        return;
    }
    QFile file(serviceFile());
    // Rewritten only when it would say something else: the AppImage moved.
    if (file.open(QIODevice::ReadOnly) && file.readAll() == serviceText(program, arguments).toUtf8())
        return;
    file.close();
    installService(program, arguments);
}

QStringList Instance::argumentsFor(const QString &configFile) {
    if (configFile.isEmpty() ||
        QFileInfo(configFile).absoluteFilePath() == QFileInfo(defaultConfigFile()).absoluteFilePath())
        return {};
    return {QStringLiteral("--config"), QFileInfo(configFile).absoluteFilePath()};
}
