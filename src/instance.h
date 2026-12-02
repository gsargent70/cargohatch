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

    // A path from a command line argument or a URL: file:// URLs become
    // paths, relative paths are taken from `base`.
    static QString pathOf(const QString &argument, const QString &base);

private:
    ListerManager *m_listers;
    QString m_configFile;
};
