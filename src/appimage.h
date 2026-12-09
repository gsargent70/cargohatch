#pragma once

#include <QString>

// CFG-18: running as an AppImage. The AppImage's runtime tells the program
// where it is through variables (APPIMAGE, APPDIR, ARGV0, OWD) that every
// program it starts would inherit: an Electron editor opened from CargoHatch
// would take APPIMAGE as its own and try to update CargoHatch's file. They
// are noted, then cleared, before anything else starts.
namespace AppImage {

// Notes and clears the variables; first thing in main().
void takeEnvironment();
// The AppImage file, if this is one; empty otherwise.
QString file();
// The folder it's unpacked in while it runs (APPDIR).
QString folder();
// For tests: as if it were the AppImage `file`, unpacked in `folder`.
void setForTests(const QString &file, const QString &folder = {});

// What starts this copy: the AppImage file, or the program itself.
QString program();

// An AppImage installs no desktop entry or icon, which choosing CargoHatch
// for folders (and the launcher) needs: writes cargohatch.desktop to the
// user's applications folder, starting the AppImage, with its icon in the
// user's icon theme, unless one is installed already. True if there's one
// to use; `error` says why not.
bool installDesktopEntry(QString *error = nullptr);
// The entry's path: $XDG_DATA_HOME/applications/cargohatch.desktop.
QString desktopEntryFile();

} // namespace AppImage
