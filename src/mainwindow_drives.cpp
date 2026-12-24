// MainWindow: ejecting drives, and closing the tabs on drives that go away.

#include "mainwindow.h"

#include "soundplayer.h"

#include <QAbstractItemView>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QKeyEvent>
#include <QInputDialog>
#include <QFormLayout>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QMenuBar>
#include <QProcess>
#include <QMimeDatabase>
#include <QVBoxLayout>
#include <QDialogButtonBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QSplitter>
#include <QStatusBar>
#include <QTimer>
#include <QFutureWatcher>
#include <QtConcurrent>
#include <QWindow>
#include <QTreeView>

#include <algorithm>
#include <QLineEdit>

#include "archivedialog.h"
#include "checkouts.h"
#include "devices.h"
#include "zipdirectory.h"
#include "aboutdialog.h"
#include "shortcutsdialog.h"
#include "guidewindow.h"
#include "aliasdialog.h"
#include "folderaliases.h"
#include "folderpairsdialog.h"
#include "quickshow.h"
#include "imageviewer.h"
#include "archives.h"
#include "imageconverters.h"
#include "imageformats.h"
#include "createfolder.h"
#include "favoritesdialog.h"
#include "fileclipboard.h"
#include "fileops.h"
#include "filesortproxy.h"
#include "folderpicker.h"
#include "operationrunner.h"
#include "propertiesdialog.h"
#include "checksumdialog.h"
#include "openwithdialog.h"
#include "trashdialog.h"
#include "selectpattern.h"
#include "foldertab.h"
#include "foldertree.h"
#include "listermanager.h"
#include "nameformat.h"
#include "savedsets.h"
#include "tabsizedialog.h"
#include "tabcolorsdialog.h"
#include "folderhistory.h"
#include "viewerexclusions.h"
#include "mountwatcher.h"
#include "drives.h"
#include "notify.h"
#include "tabswitcher.h"
#include "terminal.h"
#include "textsize.h"
#include "theme.h"
#include "renamedialog.h"
#include "viewerpane.h"
#include "utilitypanel.h"
#include "findpanel.h"
#include "duplicatespanel.h"
#include "syncpanel.h"
#include "logpanel.h"
#include "jobsbar.h"
#include "jobs.h"
#include "thumbnails.h"
#include "collections.h"
#include "operationlog.h"

void MainWindow::ejectDrive(const QString &path) {
    // ARC-09: a phone or camera goes through gvfs.
    const Devices::Device phone = Devices::Watcher::instance()->deviceFor(path);
    if (!phone.uri.isEmpty()) {
        showBriefly(tr("Ejecting %1…").arg(phone.name));
        m_ejecting.insert(phone.path);
        Devices::Watcher::instance()->eject(path, this, [this, phone](const QString &error) {
            QTimer::singleShot(5000, this, [this, phone] { m_ejecting.remove(phone.path); });
            if (error.isEmpty()) {
                // A share isn't unplugged: it's let go of.
                const bool share = Devices::isRemoteAddress(phone.uri);
                const QString text = share ? tr("Disconnected from %1.").arg(phone.name)
                                           : tr("%1 can be unplugged now.").arg(phone.name);
                statusBar()->showMessage(text, 10000);
                Notify::send(text, {}, share ? QStringLiteral("network-server") : QStringLiteral("phone"));
                closeTabsOn({phone.path});
            }
            else
                activeTab()->showError(error);
        });
        return;
    }
    QString device;
    const QString mountPoint = Drives::ejectableMount(path, &device);
    if (mountPoint.isEmpty()) {
        showBriefly(tr("This folder isn't on a drive that can be ejected"));
        return;
    }
    ejectMount(mountPoint, device, QStorageInfo(mountPoint).displayName());
}

void MainWindow::ejectMount(const QString &mountPoint, const QString &device, const QString &name) {
    // First, whether an editor has work from it that could be lost (NAV-19).
    // That means looking through the drive, so it's done off to one side.
    showBriefly(tr("Checking %1…").arg(name));
    auto *watcher = new QFutureWatcher<QList<Drives::OpenWork>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, mountPoint, device, name] {
        watcher->deleteLater();
        // A file an editor has saved has nothing to lose.
        QList<Drives::OpenWork> work = watcher->result();
        work.removeIf([](const Drives::OpenWork &w) { return w.known && !w.unsaved; });
        if (!work.isEmpty() && !confirmEject(mountPoint, name, work)) {
            showBriefly(tr("%1 wasn't ejected").arg(name));
            return;
        }
        ejectNow(mountPoint, device, name);
    });
    const QStringList folders = m_editorSwapFolders.isEmpty() ? Drives::swapFolders() : m_editorSwapFolders;
    watcher->setFuture(QtConcurrent::run([mountPoint, folders] { return Drives::openWork(mountPoint, folders); }));
}

bool MainWindow::confirmEject(const QString &mountPoint, const QString &name, const QList<Drives::OpenWork> &work) {
    bool unsaved = false;
    QStringList lines;
    for (const Drives::OpenWork &w : work) {
        const QString file = QDir(mountPoint).relativeFilePath(w.file);
        const QString program = w.program.isEmpty() ? tr("a program") : w.program;
        if (w.known && w.unsaved) {
            unsaved = true;
            lines << tr("%1 in %2, with changes not saved").arg(file, program);
        } else {
            lines << tr("%1 in %2, which may have changes not saved").arg(file, program);
        }
    }
    QMessageBox box(QMessageBox::Warning, tr("Eject %1").arg(name),
                    unsaved ? tr("Files on %1 are open with changes not saved.").arg(name)
                            : tr("Files on %1 may still be open in other programs.").arg(name),
                    QMessageBox::NoButton, this);
    box.setInformativeText(tr("Save and close them first, or the changes may be lost:\n\n%1").arg(lines.join('\n')));
    QPushButton *eject = box.addButton(tr("Eject Anyway"), QMessageBox::DestructiveRole);
    box.setDefaultButton(box.addButton(QMessageBox::Cancel));
    box.exec();
    return box.clickedButton() == eject;
}

void MainWindow::ejectNow(const QString &mountPoint, const QString &device, const QString &name) {
    // The viewer may be playing or holding a file from it.
    const QString shown = m_viewer->path();
    if (shown == mountPoint || shown.startsWith(mountPoint + '/')) {
        m_viewer->stop();
        m_viewer->showPath({}, true);
    }
    if (m_soundPlayer && m_soundPlayer->path().startsWith(mountPoint + '/'))
        m_soundPlayer->close();
    showBriefly(tr("Ejecting %1…").arg(name));
    static UDisksEjector udisks;
    DriveEjector *ejector = m_ejector ? m_ejector : &udisks;
    m_ejecting.insert(mountPoint);
    ejector->eject(device, this, [this, mountPoint, name](const DriveEjector::Result &result) {
        // The mount table may be read a moment after the eject finishes.
        QTimer::singleShot(5000, this, [this, mountPoint] { m_ejecting.remove(mountPoint); });
        if (result.ok) {
            // Said on the desktop too: it matters once the window is out of
            // mind, and a status line is easy to miss.
            const QString text = result.removable ? tr("%1 can be removed safely").arg(name)
                                                  : tr("%1 is unmounted").arg(name);
            statusBar()->showMessage(text, 10000);
            Notify::send(text, {}, QStringLiteral("drive-removable-media"));
            return;
        }
        QString text = tr("%1 couldn't be ejected.").arg(name);
        QString detail = result.error;
        if (result.busy) {
            text = tr("%1 couldn't be ejected because something is still using it.").arg(name);
            const QStringList users = Drives::usersOf(mountPoint);
            detail = users.isEmpty() ? tr("Close any files or folders open on it, then try again.")
                                     : tr("Close any files or folders open on it in these programs, then try "
                                          "again:\n\n%1").arg(users.join('\n'));
        }
        QMessageBox box(QMessageBox::Warning, tr("Eject %1").arg(name), text, QMessageBox::Ok, this);
        box.setInformativeText(detail);
        box.exec();
    });
}

void MainWindow::sayDrivesGone(const QStringList &mountPoints, const QStringList &names) {
    // Tabs closing by themselves would be a mystery when a drive was pulled
    // out (or a share dropped) rather than ejected from here, so say why.
    if (closeTabsOn(mountPoints) == 0)
        return;
    QStringList unexpected;
    for (int i = 0; i < mountPoints.size(); ++i)
        if (!m_ejecting.contains(mountPoints[i]))
            unexpected << names.value(i);
    if (unexpected.isEmpty())
        return;
    statusBar()->showMessage(unexpected.size() == 1
                                 ? tr("%1 was removed, so the tabs showing it were closed.").arg(unexpected.first())
                                 : tr("%1 were removed, so the tabs showing them were closed.")
                                       .arg(QLocale().createSeparatedList(unexpected)),
                             15000);
}

int MainWindow::closeTabsOn(const QStringList &mountPoints) {
    // Go > Eject This Drive looks again.
    m_ejectCheckedFor.clear();
    if (!m_options.closeTabsOnEject)
        return 0;
    int closed = 0;
    auto gone = [&mountPoints](const QString &path) {
        for (const QString &point : mountPoints)
            if (path == point || path.startsWith(point.endsWith('/') ? point : point + '/'))
                return true;
        return false;
    };
    for (FileDisplay *display : m_displays) {
        // From the end, so the indexes still to look at don't move.
        for (int i = display->tabCount() - 1; i >= 0; --i) {
            FolderTab *tab = display->tab(i);
            if (!gone(tab->currentPath()))
                continue;
            ++closed;
            if (display->tabCount() > 1) {
                display->closeTab(i, true);
            } else {
                // A side keeps a tab. Its folder is gone, so a lock on it has
                // nothing left to hold.
                tab->setLock(FolderTab::Lock::None);
                tab->openPath(QDir::homePath());
            }
        }
    }
    return closed;
}
