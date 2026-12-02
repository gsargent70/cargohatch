#include "instance.h"

#include "folderaliases.h"
#include "foldertab.h"
#include "listermanager.h"
#include "mainwindow.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QUrl>

namespace {

const char *const kService = "io.github.gsargent70.CargoHatch";
const char *const kPath = "/io/github/gsargent70/CargoHatch";
const char *const kInterface = "io.github.gsargent70.CargoHatch";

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
