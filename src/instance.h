#pragma once

#include <QObject>
#include <QStringList>

class ListerManager;
class MainWindow;

// NAV-16: one CargoHatch at a time. The first one started takes a name on
// the session bus; starting it again (from a terminal, the launcher, or
// another program opening a folder) hands the paths to that one, which
// opens a window for them, and the new process ends. While running it also
// answers org.freedesktop.FileManager1, which browsers and other programs
// use to show a downloaded file in its folder.
class Instance : public QObject {
    Q_OBJECT

public:
    explicit Instance(ListerManager *listers, QObject *parent = nullptr);

    // Hands `paths` (absolute, or file:// URLs) to a CargoHatch already
    // running with the settings file `configFile`; true if one took them.
    // One using another settings file (CFG-07) is left alone.
    static bool forward(const QStringList &paths, const QString &configFile = {});
    // The settings file this one uses, which forward() compares.
    void setConfigFile(const QString &path) { m_configFile = path; }
    QString configFile() const { return m_configFile; }
    // The settings file used when none is chosen.
    static QString defaultConfigFile();
    // Takes the bus names, so later starts come here. False without a
    // session bus, or if another CargoHatch has the name.
    bool serve();

    // What the bus calls do, callable directly for tests. Each opens a
    // window and returns it.
    MainWindow *open(const QStringList &paths);
    MainWindow *showFolders(const QStringList &uris);
    MainWindow *showItems(const QStringList &uris);
    MainWindow *showItemProperties(const QStringList &uris);

    // NAV-22: D-Bus starts CargoHatch for "Show in folder" while it's
    // closed, through a service file for org.freedesktop.FileManager1 in
    // the user's dbus-1/services folder. It's there while CargoHatch opens
    // folders for other programs (the inode/directory default), and only
    // a file CargoHatch wrote is ever replaced or removed.
    static QString serviceFile();
    // The file's text, starting `program` with `arguments` and --service.
    static QString serviceText(const QString &program, const QStringList &arguments = {});
    // Writes the file; false, with `error` set, if it couldn't. One of
    // another program's is left alone, which counts as done.
    static bool installService(const QString &program, const QStringList &arguments = {}, QString *error = nullptr);
    // Takes CargoHatch's file away, if it's there.
    static void removeService();
    // Puts the file in step at start: there, starting this copy of the
    // program, while `wanted`; gone otherwise.
    static void syncService(bool wanted, const QString &program, const QStringList &arguments = {});
    // --config and `configFile`, if it isn't the one used when none is
    // chosen, so what's started has the same settings.
    static QStringList argumentsFor(const QString &configFile);
    // The program to put in the file: the AppImage, if it is one.
    static QString program();
    // For tests: the folder in place of $XDG_DATA_HOME/dbus-1/services.
    static void setServiceFolder(const QString &folder);

    // A path from a command line argument or a URL: file:// URLs become
    // paths, relative paths are taken from `base`.
    static QString pathOf(const QString &argument, const QString &base);

private:
    ListerManager *m_listers;
    QString m_configFile;
};
