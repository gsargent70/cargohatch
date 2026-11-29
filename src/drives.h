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
// ejected: a real disk (not a share, a loop file or the like), mounted
// somewhere of its own, not holding the system or `homeMount`.
bool isEjectable(const QString &mountPoint, const QString &device, const QString &homeMount);

// The mount point of the drive `path` is on, if it can be ejected; empty
// otherwise. `device`, if given, is set to its device.
QString ejectableMount(const QString &path, QString *device = nullptr);

// The programs with a file or folder open on the drive mounted at
// `mountPoint`, as "name (process id)", so a busy drive can say who's
// keeping it. Only the user's own programs can be seen.
QStringList usersOf(const QString &mountPoint);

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
