#pragma once

#include <QObject>
#include <QStringList>

#include <functional>

// Ejecting drives from CargoHatch (NAV-15).
namespace Drives {

// The folders the system itself is spread over: a disk mounted at or under
// one of these is part of the system, not a drive of its own.
bool isSystemFolder(const QString &mountPoint);

// Whether a disk mounted at `mountPoint` from `device` is one that can be
// ejected: a real disk (not a share or the like), mounted somewhere of its
// own, not holding the system or `homeMount`; or a disk image the desktop
// mounted under /run/media or /media.
bool isEjectable(const QString &mountPoint, const QString &device, const QString &homeMount);

// Whether a drive with filesystems mounted at `mountPoints` has one among
// them that must stay: the system's, or `homeMount`. A data partition on such
// a drive is unmounted by itself, and the drive left on.
bool holdsSystem(const QStringList &mountPoints, const QString &homeMount);

// The mount point of the drive `path` is on, if it can be ejected; empty
// otherwise. `device`, if given, is set to its device.
QString ejectableMount(const QString &path, QString *device = nullptr);

// TREE-11: whether `path` is a whole drive or share rather than a folder
// on one: a mount point, or a share or phone gvfs shows as a folder of its
// own. Those can't be cut, renamed or deleted.
bool isWholeDrive(const QString &path);

// The programs with a file or folder open on the drive mounted at
// `mountPoint`, as "name (process id)", so a busy drive can say who's
// keeping it. Only the user's own programs can be seen.
QStringList usersOf(const QString &mountPoint);

// A file on a drive that a program seems to be working on (NAV-19).
// Editors read a file and close it, so the drive isn't busy, but ejecting
// can still lose their unsaved work.
struct OpenWork {
    QString file;
    QString program;
    int pid = 0;
    // Whether it has changes not saved yet, when the program says so.
    bool unsaved = false;
    bool known = false;
};

// What a Vim or Neovim swap file says: the editor's process and whether
// the file has unsaved changes.
struct VimSwap {
    bool valid = false;
    int pid = 0;
    bool dirty = false;
};
VimSwap readVimSwap(const QByteArray &header);

// Where Neovim and Vim keep swap files away from the files themselves.
QStringList swapFolders();

// The files on the drive at `mountPoint` that seem open in a program:
// Neovim and Vim swap files (in `swapFolders` or beside the file),
// LibreOffice and Emacs lock files, and programs started with a file from
// it. Only signs left by programs still running count. The drive is looked
// through for lock files for at most `budgetMs`.
QList<OpenWork> openWork(const QString &mountPoint, const QStringList &swapFolders = Drives::swapFolders(),
                         int budgetMs = 5000);

} // namespace Drives

// Does the ejecting, for MainWindow; tests give it a stand-in.
class DriveEjector {
public:
    virtual ~DriveEjector() = default;

    struct Result {
        bool ok = false;
        // Off (powered down or ejected), so it can be pulled out; just
        // unmounted otherwise, as an internal disk is.
        bool removable = false;
        // Failed because something still has it open.
        bool busy = false;
        QString error;
    };
    // Unmounts every filesystem on the drive holding `device`, then
    // powers it off or ejects it if it can be. `done` is called once,
    // later, unless `context` has gone.
    virtual void eject(const QString &device, QObject *context, std::function<void(const Result &)> done) = 0;
};

// Asks udisks2, over the system D-Bus, as the desktop's own file manager
// does; it needs no password for drives the user mounted.
class UDisksEjector : public DriveEjector {
public:
    // Only works out what it would do, and says so in Result::error,
    // without unmounting anything: for checking against a real system.
    bool dryRun = false;

    void eject(const QString &device, QObject *context, std::function<void(const Result &)> done) override;
};
