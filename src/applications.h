#pragma once

#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

#include <functional>

// The desktop's applications, from their .desktop files, and which open
// what, from mimeapps.list: for Open With (FCMD-19), and for opening
// several files of one type in one window of their application (FCMD-22).
namespace Applications {

struct App {
    // "org.gnome.Loupe.desktop".
    QString id;
    QString name;
    QString icon;
    QString exec;
    // The folder the .desktop file asks to start in, if any.
    QString workingFolder;
    bool terminal = false;
    // Kept out of menus of every application, but still opens its types.
    bool noDisplay = false;
    QStringList mimeTypes;

    bool isValid() const { return !id.isEmpty(); }
    // Whether its command takes several files at once (%F or %U).
    bool takesMany() const;
};

// Every application meant to be shown, by name.
QList<App> all();
// What to call each of `apps` in a list of them: its name, with a word
// from its id or command added where two share a name ("Document Viewer
// (Evince)" and "Document Viewer (Papers)").
QStringList labels(const QList<App> &apps);
// The application with that id, or an invalid one.
App byId(const QString &id);
// The applications for a type of file: the default first, then the others
// that say they open it or a type it belongs to (text/x-csv is also
// text/plain), by name.
QList<App> forType(const QString &mimeName);
// The default application for a type, or an invalid one.
App defaultFor(const QString &mimeName);
// The applications that open every one of `files`; their types are read
// from their names and first bytes.
QList<App> forFiles(const QStringList &files);

// The command lines that open `files` in `app`: one for all of them if it
// takes several, otherwise one each. Field codes are filled in as the
// desktop entry spec says.
QList<QStringList> commands(const App &app, const QStringList &files);
// Starts `app` with `files`; false, with `error` set, if it couldn't.
bool launch(const App &app, const QStringList &files, QString *error = nullptr);
// FCMD-22: the files grouped by the default application of each, in the
// order first met; files with no default application are in a group with
// an invalid app.
QList<QPair<App, QStringList>> byDefaultApp(const QStringList &files);

// Makes `appId` the default for `mimeName` in the user's mimeapps.list,
// as `xdg-mime default` does. False, with `error` set, if it couldn't.
bool setDefault(const QString &appId, const QString &mimeName, QString *error = nullptr);

// The user's own applications folder ($XDG_DATA_HOME/applications), where
// an entry written there is found first.
QString userFolder();
// Reads the entries again at the next look, after one has been written.
void reread();

// For tests: where .desktop files and mimeapps.list are looked for, in
// place of XDG_DATA_HOME and XDG_DATA_DIRS (each with "applications"
// inside) and XDG_CONFIG_HOME; and a launcher that gets each command line
// instead of it being started. Empty lists and an empty function put the
// real ones back.
void setFolders(const QStringList &dataFolders, const QString &configFolder);
void setLauncher(std::function<bool(const QStringList &command, const QString &workingFolder)> launcher);

} // namespace Applications
