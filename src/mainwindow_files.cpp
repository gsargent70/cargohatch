// MainWindow: copying, moving, deleting, pasting, dropping, archives and new items.

#include "mainwindow.h"
#include "fileicons.h"
#include "fileiconsdialog.h"
#include "lookdialogs.h"

#include <sys/stat.h>

#include <QAbstractItemView>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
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
#include <QSet>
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
#include "convertdialog.h"
#include "checkouts.h"
#include "devices.h"
#include "zipdirectory.h"
#include "aboutdialog.h"
#include "shortcutsdialog.h"
#include "guidewindow.h"
#include "aliasdialog.h"
#include "folderaliases.h"
#include "folderpairsdialog.h"
#include "preview.h"
#include "quickshow.h"
#include "splitdialog.h"
#include "splitjoin.h"
#include "imageviewer.h"
#include "archives.h"
#include "imageconverters.h"
#include "imageformats.h"
#include "copynames.h"
#include "createfolder.h"
#include "favoritesdialog.h"
#include "fileclipboard.h"
#include "fileops.h"
#include "filesortproxy.h"
#include "filterdialogs.h"
#include "updatecopydialog.h"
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

OperationRunner *MainWindow::startOperation(FileOperation *operation, FolderTab *source) {
    operation->setWhenExists(WhenExistsNames::fromId(m_options.whenExists));
    if (operation->duplicateNames().isEmpty())
        operation->setDuplicateNames(m_options.duplicateNames);
    operation->setAskBeforeMerging(m_options.askBeforeMerging);
    operation->setSkipIdentical(m_options.skipIdentical);
    operation->setCountFirst(m_options.countFirst);
    operation->setCheckRoom(m_options.checkRoom);
    operation->setKeep({m_options.keepNotes, m_options.keepOwner});
    operation->setAskBeforeReplacingReadOnly(m_options.askBeforeReplacingReadOnly);
    FileOperation::DeleteConfirmation confirm;
    confirm.eachFile = m_options.confirmEachFile;
    confirm.eachFolder = m_options.confirmEachFolder;
    confirm.readOnlyWithoutAsking = m_options.deleteReadOnlyWithoutAsking;
    operation->setDeleteConfirmation(confirm);
    source->rememberSelection();
    OperationRunner *runner = OperationRunner::start(operation, this);
    // A copy leaves its items behind, deselected, so the next command
    // doesn't act on them by accident; Reselect Previous brings them back.
    if (operation->kind() == FileOperation::Kind::Copy || operation->kind() == FileOperation::Kind::Extract) {
        QPointer<FolderTab> tab = source;
        const QString folder = source->currentPath();
        connect(runner, &OperationRunner::finished, source, [tab, folder](FileOperation *op) {
            if (!tab || tab->currentPath() != folder || !op->errors().isEmpty())
                return;
            QStringList keep;
            for (const QString &path : tab->selectedPaths())
                if (!op->sources().contains(path))
                    keep << QFileInfo(path).fileName();
            tab->selectNames(keep);
        });
    }
    // SEL-15: where they arrive, in every tab showing that folder.
    const auto kind = operation->kind();
    if (m_options.selectArrivals && !operation->destination().isEmpty() &&
        (kind == FileOperation::Kind::Copy || kind == FileOperation::Kind::Move ||
         kind == FileOperation::Kind::Extract || kind == FileOperation::Kind::Link)) {
        const QString destination = QDir::cleanPath(operation->destination());
        connect(runner, &OperationRunner::finished, this, [this, destination](FileOperation *op) {
            QStringList names;
            for (const QString &path : op->created())
                if (QFileInfo(path).path() == destination)
                    names << QFileInfo(path).fileName();
            if (names.isEmpty())
                return;
            for (FileDisplay *display : m_displays)
                for (int i = 0; i < display->tabCount(); ++i)
                    if (display->tab(i)->currentPath() == destination)
                        display->tab(i)->selectNew(names);
        });
    }
    return runner;
}

QString MainWindow::flatRoot(const FolderTab *tab) {
    // A collection's items are from anywhere, so they have no sub-folders.
    return tab && tab->model()->isFlat() && !Collections::isInside(tab->currentPath()) ? tab->currentPath()
                                                                                        : QString();
}

bool MainWindow::placeFlatItems(const QString &root, bool move, const QString &target, QStringList *paths,
                                QStringList *targets) {
    targets->clear();
    if (root.isEmpty())
        return true;
    const QDir rootDir(root);
    QStringList subs;
    for (const QString &path : std::as_const(*paths))
        subs << (path.startsWith(root + '/') ? QFileInfo(rootDir.relativeFilePath(path)).path() : QStringLiteral("."));
    if (std::all_of(subs.cbegin(), subs.cend(), [](const QString &sub) { return sub == QLatin1String("."); }))
        return true;
    QString choice = m_options.flatSubFolders;
    if (choice != QLatin1String("keep") && choice != QLatin1String("one")) {
        QMessageBox box(QMessageBox::Question, move ? tr("Move") : tr("Copy"),
                        tr("Some of these items are in sub-folders. Where should they go?"), QMessageBox::Cancel, this);
        box.setInformativeText(tr("Keeping their folders makes the same sub-folders where they go. In one folder, "
                                  "you're asked what to do when two have the same name."));
        QPushButton *keep = box.addButton(tr("Keep Their Folders"), QMessageBox::AcceptRole);
        QPushButton *one = box.addButton(tr("All in One Folder"), QMessageBox::AcceptRole);
        keep->setObjectName("keepFolders");
        one->setObjectName("oneFolder");
        // COPY-28: once for all, changed again in Preferences.
        auto *always = new QCheckBox(tr("Always do this, without asking"), &box);
        always->setObjectName("alwaysFlat");
        always->setToolTip(tr("Preferences → Copying and moving → Items from sub-folders in Flat View"));
        box.setCheckBox(always);
        box.setDefaultButton(keep);
        box.exec();
        if (box.clickedButton() != keep && box.clickedButton() != one)
            return false;
        choice = box.clickedButton() == keep ? QStringLiteral("keep") : QStringLiteral("one");
        if (always->isChecked()) {
            TabOptions options = m_options;
            options.flatSubFolders = choice;
            setTabOptions(options);
        }
    }
    if (choice != QLatin1String("keep"))
        return true;
    // A folder brings what's in it along, so what's in it isn't copied again.
    const QSet<QString> listed(paths->cbegin(), paths->cend());
    QStringList kept;
    for (int i = 0; i < paths->size(); ++i) {
        const QString &path = paths->at(i);
        bool inside = false;
        for (QString above = QFileInfo(path).path(); above.size() > root.size(); above = QFileInfo(above).path())
            inside = inside || listed.contains(above);
        if (inside)
            continue;
        kept << path;
        *targets << (subs.at(i) == QLatin1String(".") ? target : target + '/' + subs.at(i));
    }
    *paths = kept;
    return true;
}

OperationRunner *MainWindow::copySelection(bool move, const QString &folder, FolderTab *from) {
    FolderTab *source = from ? from : sourceTab();
    // A collection's members stand for their files (COLL-01).
    const bool fromCollection = Collections::isInside(source->currentPath());
    QStringList paths = Collections::resolve(source->selectedPaths());
    // Errors go where the user is, as the source can be the other side.
    if (paths.isEmpty()) {
        activeTab()->showError(tr("Select the items to copy or move first."));
        return nullptr;
    }
    // Out of an archive, copying is extracting (ARC-04), and moving is
    // extracting and then taking them out of it (ARC-17).
    QString target = folder;
    if (target.isEmpty()) {
        FolderTab *destination = from ? partnerTab() : destinationTab();
        if (!destination) {
            activeTab()->showError(tr("There's no other side to copy to. Turn on Dual Display, or use Copy To…"));
            return nullptr;
        }
        // A read-only tab takes nothing in (LST-23), nor does an archive
        // that can only be read.
        if (destination->refusesChanges()) {
            activeTab()->showError(destination->isInArchive() ? destination->whyRefused()
                                                              : tr("The other side is read-only."));
            return nullptr;
        }
        target = destination->currentPath();
    }
    // COPY-16: into a collection, they're added to it, never copied.
    if (Collections::isInside(target)) {
        addToCollection(target, paths);
        return nullptr;
    }
    if (source->isInArchive() && Archives::isInside(target)) {
        activeTab()->showError(tr("Items can't go straight from one archive into another yet. Copy them out first."));
        return nullptr;
    }
    if (move && source->refuseIfReadOnly())
        return nullptr;
    const auto kind = move                    ? FileOperation::Kind::Move
                      : source->isInArchive() ? FileOperation::Kind::Extract
                                              : FileOperation::Kind::Copy;
    // COPY-12, VIEW-14: items from sub-folders in Flat View can keep their
    // folders where they go, or all go into the one folder.
    QStringList targets;
    if (!placeFlatItems(flatRoot(source), move, target, &paths, &targets))
        return nullptr;
    auto *operation = new FileOperation(kind, paths, target);
    if (!targets.isEmpty())
        operation->setTargets(targets);
    OperationRunner *runner = startOperation(operation, source);
    // Files moved away from a collection leave it.
    if (move && fromCollection) {
        const QString collection = source->currentPath();
        connect(runner, &OperationRunner::finished, this, [collection] { Collections::prune(collection); });
    }
    return runner;
}

OperationRunner *MainWindow::linkSelection(FileOperation::LinkType type, const QString &folder) {
    FolderTab *source = sourceTab();
    const QStringList paths = source->selectedPaths();
    if (paths.isEmpty()) {
        activeTab()->showError(tr("Select the items to link to first."));
        return nullptr;
    }
    if (source->isInArchive()) {
        activeTab()->showError(tr("Links can't point inside an archive. Extract the items first."));
        return nullptr;
    }
    QString target = folder;
    if (target.isEmpty()) {
        FolderTab *destination = destinationTab();
        if (!destination) {
            activeTab()->showError(tr("There's no other side to make links on. Turn on Dual Display, or use Symbolic Links To…"));
            return nullptr;
        }
        if (destination->refusesChanges()) {
            activeTab()->showError(destination->isInArchive() ? tr("Links to files can't be made inside an archive.")
                                                              : tr("The other side is read-only."));
            return nullptr;
        }
        target = destination->currentPath();
    }
    if (Archives::isInside(target)) {
        activeTab()->showError(tr("Links to files can't be made inside an archive."));
        return nullptr;
    }
    auto *operation = new FileOperation(FileOperation::Kind::Link, paths, target);
    operation->setLinkType(type);
    return startOperation(operation, source);
}

namespace {

// What a folder dialog's prompt calls the items: “name” for one (shortened
// if it's long), "3 items" for more.
QString itemsForPrompt(const QStringList &paths) {
    if (paths.size() != 1)
        return MainWindow::tr("%n items", "", int(paths.size()));
    QString name = QFileInfo(paths.first()).fileName();
    if (name.size() > 40)
        name = name.left(37) + QStringLiteral("…");
    return QStringLiteral("“%1”").arg(name);
}

} // namespace

void MainWindow::linkSelectionTo() {
    FolderTab *source = sourceTab();
    if (source->selectedPaths().isEmpty()) {
        activeTab()->showError(tr("Select the items to link to first."));
        return;
    }
    const FolderTab *destination = destinationTab();
    ChooseFolderDialog dialog(tr("Make Symbolic Links In"),
                              destination ? destination->currentPath() : source->currentPath(), source->currentPath(),
                              folderPicker(), this);
    dialog.setPrompt(tr("Make links to %1 in:").arg(itemsForPrompt(source->selectedPaths())), tr("Make Links"));
    dialog.setCompletionOptions(m_options.completionOptions());
    if (dialog.exec() == QDialog::Accepted)
        linkSelection(FileOperation::LinkType::Symbolic, dialog.folder());
}

void MainWindow::copySelectionTo(bool move, FolderTab *from) {
    FolderTab *source = from ? from : sourceTab();
    if (source->selectedPaths().isEmpty()) {
        activeTab()->showError(tr("Select the items to copy or move first."));
        return;
    }
    const FolderTab *destination = from ? partnerTab() : destinationTab();
    ChooseFolderDialog dialog(move ? tr("Move To") : tr("Copy To"),
                              destination ? destination->currentPath() : source->currentPath(), source->currentPath(),
                              folderPicker(), this);
    const QString what = itemsForPrompt(source->selectedPaths());
    dialog.setPrompt(move ? tr("Move %1 to:").arg(what) : tr("Copy %1 to:").arg(what), move ? tr("Move") : tr("Copy"));
    dialog.setCompletionOptions(m_options.completionOptions());
    if (dialog.exec() == QDialog::Accepted)
        m_filterCopies ? copyFiltered(move, dialog.folder(), from) : copySelection(move, dialog.folder(), from);
}

OperationRunner *MainWindow::moveOrCopySelection() {
    const FolderTab *source = sourceTab(), *destination = destinationTab();
    bool move = false;
    // Out of an archive or into one is never the same drive.
    if (source && destination && !source->isInArchive() && !destination->isInArchive()) {
        const QStringList paths = Collections::resolve(source->selectedPaths());
        struct stat to;
        move = ::stat(QFile::encodeName(destination->currentPath()).constData(), &to) == 0 &&
               std::all_of(paths.cbegin(), paths.cend(), [&](const QString &path) {
                   struct stat s;
                   return ::lstat(QFile::encodeName(path).constData(), &s) == 0 && s.st_dev == to.st_dev;
               });
    }
    return m_filterCopies ? copyFiltered(move) : copySelection(move);
}

OperationRunner *MainWindow::moveIntoFolder(const QString &name) {
    FolderTab *tab = activeTab();
    if (tab->refuseIfReadOnly())
        return nullptr;
    if (tab->isInArchive() || Collections::isInside(tab->currentPath())) {
        tab->showError(tr("Items can only be moved into a new folder from a folder on the disk."));
        return nullptr;
    }
    const QStringList paths = tab->selectedPaths();
    if (paths.isEmpty()) {
        tab->showError(tr("Select the items to copy or move first."));
        return nullptr;
    }
    if (const QString error = CreateFolder::error(name); !error.isEmpty()) {
        tab->showError(error);
        return nullptr;
    }
    const QString folder = QDir::cleanPath(tab->currentPath() + '/' + name);
    auto *operation = new FileOperation(FileOperation::Kind::Move, paths, folder);
    operation->setIntoNewFolder(true);
    OperationRunner *runner = startOperation(operation, tab);
    QPointer<FolderTab> guard = tab;
    const QString base = tab->currentPath(), top = name.section('/', 0, 0, QString::SectionSkipEmpty);
    connect(runner, &OperationRunner::finished, tab, [guard, base, top] {
        if (guard && guard->currentPath() == base && QFileInfo(base + '/' + top).isDir())
            guard->selectNew({top});
    });
    return runner;
}

OperationRunner *MainWindow::moveIntoNewFolder() {
    FolderTab *tab = activeTab();
    const QStringList paths = tab->selectedPaths();
    QString name;
    // Where it would be refused, that's said without asking first.
    if (!paths.isEmpty() && !tab->refusesChanges() && !Collections::isInside(tab->currentPath())) {
        bool ok = false;
        name = QInputDialog::getText(this, tr("Move into New Folder"),
                                     tr("Move %1 into a new folder called:").arg(itemsForPrompt(paths)),
                                     QLineEdit::Normal, CreateFolder::defaultName(tab->currentPath()), &ok)
                   .trimmed();
        if (!ok || name.isEmpty())
            return nullptr;
    }
    return moveIntoFolder(name);
}

OperationRunner *MainWindow::moveIntoDatedFolder() {
    const QString base = activeTab()->currentPath();
    const QDateTime now = QDateTime::currentDateTime();
    QString name = CopyNames::fill(m_options.datedFolders, {}, now);
    if (name.isEmpty() || !CopyNames::fits(name))
        name = CopyNames::fill(CopyNames::usualDatedFolder(), {}, now);
    // Today's may be there already, and takes these as well; but not a file
    // of that name, or when it's one of the items itself.
    const QFileInfo there(base + '/' + name);
    if ((there.exists() || there.isSymLink()) &&
        (!there.isDir() || activeTab()->selectedPaths().contains(there.filePath())))
        name = CopyNames::duplicate({}, name, true, now, [&](const QString &n) { return QFileInfo::exists(base + '/' + n); });
    return moveIntoFolder(name);
}

void MainWindow::setFiltersCopies(bool on) {
    m_filterCopies = on;
    m_filterCopiesAction->setChecked(on);
}

void MainWindow::setFiltersDeletes(bool on) {
    m_filterDeletes = on;
    m_filterDeletesAction->setChecked(on);
}

namespace {

// What a filtered operation looks through: the selection, or everything in
// the folder if nothing is selected, hidden files too, as they're part of it.
QStringList filteredItems(FolderTab *tab) {
    QStringList paths = tab->selectedPaths();
    if (paths.isEmpty())
        for (int row = 0; row < tab->model()->itemCount(); ++row)
            if (!tab->model()->entry(row).isParent)
                paths << tab->model()->filePath(row);
    return paths;
}

} // namespace

OperationRunner *MainWindow::updateCopy() {
    FolderTab *source = sourceTab();
    if (source->isInArchive()) {
        activeTab()->showError(tr("Update Copy can't copy out of an archive. Copy the items out first."));
        return nullptr;
    }
    const bool fromCollection = Collections::isInside(source->currentPath());
    const QStringList all = Collections::resolve(filteredItems(source));
    // In Flat View a folder and what's in it are both in the list; the
    // folder brings the rest along.
    const QSet<QString> listed(all.cbegin(), all.cend());
    QStringList items;
    for (const QString &path : all) {
        QString above = QFileInfo(path).path();
        while (above.size() > 1 && !listed.contains(above))
            above = QFileInfo(above).path();
        if (!listed.contains(above))
            items << path;
    }
    if (items.isEmpty()) {
        activeTab()->showError(tr("There's nothing here to copy."));
        return nullptr;
    }
    QString target;
    if (FolderTab *destination = destinationTab()) {
        if (destination->refusesChanges()) {
            activeTab()->showError(destination->isInArchive() ? destination->whyRefused()
                                                              : tr("The other side is read-only."));
            return nullptr;
        }
        target = destination->currentPath();
    } else {
        ChooseFolderDialog dialog(tr("Update Copy"), source->currentPath(), source->currentPath(), folderPicker(),
                                  this);
        dialog.setPrompt(tr("Bring the copies up to date in:"), tr("Next"));
        dialog.setCompletionOptions(m_options.completionOptions());
        if (dialog.exec() != QDialog::Accepted)
            return nullptr;
        target = dialog.folder();
    }
    target = QDir::cleanPath(target);
    if (Archives::isInside(target) || Collections::isInside(target)) {
        activeTab()->showError(tr("Update Copy can only copy to a folder on the disk."));
        return nullptr;
    }
    // Each goes into the sub-folder it's in here (Flat View, folders open in
    // place); a collection's items are from anywhere, so they don't.
    QStringList targets;
    for (const QString &path : std::as_const(items)) {
        const QString sub = fromCollection ? QStringLiteral(".")
                                           : QDir(source->currentPath()).relativeFilePath(QFileInfo(path).path());
        targets << (sub == QLatin1String(".") ? target : target + '/' + sub);
        if (targets.last() == QFileInfo(path).path()) {
            activeTab()->showError(tr("The items are already in that folder. Choose another to copy them to."));
            return nullptr;
        }
    }
    UpdateRule rule;
    if (m_settings) {
        m_settings->beginGroup("updateCopy");
        rule = UpdateRule::load(*m_settings);
        m_settings->endGroup();
    }
    UpdateCopyDialog dialog(itemsForPrompt(items), target, rule, this);
    if (dialog.exec() != QDialog::Accepted)
        return nullptr;
    rule = dialog.rule();
    if (m_settings) {
        m_settings->beginGroup("updateCopy");
        rule.save(*m_settings);
        m_settings->endGroup();
    }
    auto *operation = new FileOperation(FileOperation::Kind::Copy, items, target);
    if (std::any_of(targets.cbegin(), targets.cend(), [&](const QString &folder) { return folder != target; }))
        operation->setTargets(targets);
    operation->setUpdate(rule);
    OperationRunner *runner = startOperation(operation, source);
    connect(runner, &OperationRunner::finished, this, [this](FileOperation *op) {
        if (op->isCancelled() || !op->errors().isEmpty())
            return;
        QStringList said;
        if (op->updated() > 0)
            said << tr("%n files copied.", "", op->updated());
        if (op->upToDate() > 0)
            said << tr("%n files were already up to date.", "", op->upToDate());
        showBriefly(said.isEmpty() ? tr("There was nothing to copy.") : said.join(' '));
    });
    return runner;
}

OperationRunner *MainWindow::copyFiltered(bool move, const QString &folder, FolderTab *from) {
    FolderTab *source = from ? from : sourceTab();
    if (source->isInArchive()) {
        activeTab()->showError(tr("Filters can't copy straight out of an archive. Copy the items out first."));
        return nullptr;
    }
    if (move && source->refuseIfReadOnly())
        return nullptr;
    const bool fromCollection = Collections::isInside(source->currentPath());
    const QStringList items = Collections::resolve(filteredItems(source));
    if (items.isEmpty()) {
        activeTab()->showError(tr("There's nothing here to copy or move."));
        return nullptr;
    }
    QString target = folder;
    if (target.isEmpty()) {
        FolderTab *destination = from ? partnerTab() : destinationTab();
        if (destination) {
            if (destination->refusesChanges()) {
                activeTab()->showError(destination->isInArchive() ? destination->whyRefused()
                                                                  : tr("The other side is read-only."));
                return nullptr;
            }
            target = destination->currentPath();
        } else {
            ChooseFolderDialog dialog(move ? tr("Move Filtered") : tr("Copy Filtered"), source->currentPath(),
                                      source->currentPath(), folderPicker(), this);
            dialog.setPrompt(move ? tr("Move the files that pass the filter to:")
                                  : tr("Copy the files that pass the filter to:"),
                             tr("Next"));
            dialog.setCompletionOptions(m_options.completionOptions());
            if (dialog.exec() != QDialog::Accepted)
                return nullptr;
            target = dialog.folder();
        }
    }
    if (Archives::isInside(target) || Collections::isInside(target)) {
        activeTab()->showError(tr("Filters can only copy and move to a folder on the disk."));
        return nullptr;
    }
    FilteredFilesDialog dialog(move ? FilteredFilesDialog::For::Move : FilteredFilesDialog::For::Copy, items,
                               QDir::cleanPath(target), m_settings, this);
    // Items from sub-folders (Flat View, folders open in place) keep them;
    // a collection's items are from anywhere, so they don't.
    if (!fromCollection)
        dialog.setRoot(source->currentPath());
    if (dialog.exec() != QDialog::Accepted)
        return nullptr;
    QStringList sources, targets, names;
    for (const FilterScan::File &file : dialog.scan().files) {
        sources << file.path;
        targets << (file.folder.isEmpty() ? target : target + '/' + file.folder);
        names << file.newName;
    }
    auto *operation =
        new FileOperation(move ? FileOperation::Kind::Move : FileOperation::Kind::Copy, sources, target);
    operation->setTargets(targets);
    operation->setTargetNames(names);
    OperationRunner *runner = startOperation(operation, source);
    if (move && fromCollection) {
        const QString collection = source->currentPath();
        connect(runner, &OperationRunner::finished, this, [collection] { Collections::prune(collection); });
    }
    return runner;
}

OperationRunner *MainWindow::deleteFiltered(bool reverse) {
    FolderTab *tab = activeTab();
    if (tab->refuseIfReadOnly())
        return nullptr;
    if (tab->isInArchive() || Collections::isInside(tab->currentPath())) {
        tab->showError(tr("Filters can only delete from a folder on the disk."));
        return nullptr;
    }
    const QStringList items = filteredItems(tab);
    if (items.isEmpty()) {
        tab->showError(tr("There's nothing here to delete."));
        return nullptr;
    }
    const bool permanently = m_options.useTrash == reverse;
    FilteredFilesDialog dialog(permanently ? FilteredFilesDialog::For::Delete : FilteredFilesDialog::For::Trash, items,
                               {}, m_settings, this);
    if (dialog.exec() != QDialog::Accepted)
        return nullptr;
    QStringList paths;
    for (const FilterScan::File &file : dialog.scan().files)
        paths << file.path;
    // The window has listed and counted them, so it isn't asked again.
    return startOperation(new FileOperation(permanently ? FileOperation::Kind::Delete : FileOperation::Kind::Trash,
                                            paths),
                          tab);
}

OperationRunner *MainWindow::duplicateSelection(bool dated) {
    FolderTab *tab = activeTab();
    if (tab->refuseIfReadOnly())
        return nullptr;
    // ARC-16: beside themselves inside the archive, written again.
    if (tab->isInArchive()) {
        const QStringList paths = tab->selectedPaths();
        if (paths.isEmpty()) {
            tab->showError(tr("Select the items to duplicate first."));
            return nullptr;
        }
        auto *operation = new FileOperation(FileOperation::Kind::DuplicateInArchive, paths);
        if (dated)
            operation->setDuplicateNames(CopyNames::datedDuplicate());
        OperationRunner *runner = startOperation(operation, tab);
        selectCreated(runner, tab);
        return runner;
    }
    const QStringList paths = tab->selectedPaths();
    if (paths.isEmpty()) {
        tab->showError(tr("Select the items to duplicate first."));
        return nullptr;
    }
    auto *operation = new FileOperation(FileOperation::Kind::Copy, paths, tab->currentPath());
    operation->setDuplicate(true);
    if (dated)
        operation->setDuplicateNames(CopyNames::datedDuplicate());
    return startOperation(operation, tab);
}

bool MainWindow::confirmRemoval(const QStringList &paths, bool permanently) {
    // Asking once per item is done during the delete; this asks up front.
    if (permanently ? m_options.confirmDelete : m_options.confirmTrash) {
        const QString name = QFileInfo(paths.first()).fileName();
        QString what;
        if (permanently)
            what = paths.size() == 1 ? tr("Delete %1 permanently?").arg(name)
                                     : tr("Delete %n items permanently?", "", int(paths.size()));
        else
            what = paths.size() == 1 ? tr("Move %1 to the trash?").arg(name)
                                     : tr("Move %n items to the trash?", "", int(paths.size()));
        QMessageBox box(permanently ? QMessageBox::Warning : QMessageBox::Question,
                        permanently ? tr("Delete Permanently") : tr("Move to Trash"), what, QMessageBox::Cancel, this);
        if (permanently)
            box.setInformativeText(paths.size() == 1
                                       ? tr("It won't go to the trash, and this can't be undone.")
                                       : tr("They won't go to the trash, and this can't be undone."));
        QPushButton *remove = box.addButton(permanently ? tr("Delete") : tr("Move to Trash"),
                                            permanently ? QMessageBox::DestructiveRole : QMessageBox::AcceptRole);
        box.setDefaultButton(permanently ? qobject_cast<QPushButton *>(box.button(QMessageBox::Cancel)) : remove);
        box.exec();
        if (box.clickedButton() != remove)
            return false;
    }
    return true;
}

OperationRunner *MainWindow::deletePaths(const QStringList &paths, bool reverse, FolderTab *tab, bool planned) {
    if (paths.isEmpty())
        return nullptr;
    // Drives, the home folder and / stay, whatever the tree offers.
    for (const QString &path : paths)
        if (path == QLatin1String("/") || path == QDir::homePath() || QStorageInfo(path).rootPath() == path) {
            activeTab()->showError(tr("%1 can't be deleted from here.").arg(path));
            return nullptr;
        }
    if (std::all_of(paths.cbegin(), paths.cend(), [](const QString &p) { return Collections::isInside(p); })) {
        removeFromCollections(paths);
        return nullptr;
    }
    const bool inArchive = Archives::isInside(paths.first());
    const bool permanently = inArchive || m_options.useTrash == reverse;
    if (!confirmRemoval(paths, permanently))
        return nullptr;
    const auto kind = permanently ? FileOperation::Kind::Delete : FileOperation::Kind::Trash;
    auto *operation = new FileOperation(kind, paths);
    if (!planned)
        operation->setFullFolders(FileOperation::fullFoldersFromId(m_options.fullFolders));
    return startOperation(operation, tab ? tab : activeTab());
}

OperationRunner *MainWindow::deleteSelection(bool reverse) {
    FolderTab *tab = activeTab();
    if (tab->refuseIfReadOnly())
        return nullptr;
    const QStringList paths = tab->selectedPaths();
    if (paths.isEmpty())
        return nullptr;
    // In a collection, Delete takes items out of it (COLL-01).
    if (Collections::isInside(tab->currentPath())) {
        removeFromCollections(paths);
        return nullptr;
    }
    // Nothing inside an archive can go to the trash (ARC-03).
    const bool permanently = tab->isInArchive() || m_options.useTrash == reverse;
    if (!confirmRemoval(paths, permanently))
        return nullptr;
    const auto kind = permanently ? FileOperation::Kind::Delete : FileOperation::Kind::Trash;
    const QString next = m_options.selectNextAfterDelete ? tab->nameAfterSelection() : QString();
    auto *operation = new FileOperation(kind, paths);
    operation->setFullFolders(FileOperation::fullFoldersFromId(m_options.fullFolders));
    OperationRunner *runner = startOperation(operation, tab);
    // Land on the item after the deleted ones, so the keyboard carries on.
    if (!next.isEmpty()) {
        QPointer<FolderTab> guard = tab;
        const QString folder = tab->currentPath();
        connect(runner, &OperationRunner::finished, tab, [guard, folder, next](FileOperation *op) {
            if (guard && guard->currentPath() == folder && !op->leftEverything())
                guard->focusName(next);
        });
    }
    return runner;
}

void MainWindow::showBriefly(const QString &message) {
    statusBar()->showMessage(message, 4000);
}

namespace {

// ARC-17: the private copies of items cut from an archive, and the items
// they stand for.
QHash<QString, QString> s_cutFromArchive;

} // namespace

Checkouts *MainWindow::checkouts() {
    static QPointer<Checkouts> instance;
    if (instance)
        return instance;
    instance = new Checkouts(qApp);
    QObject::connect(instance, &Checkouts::changed, qApp, [](const QString &copy, const QString &item) {
        QString archive;
        Archives::split(item, &archive);
        auto *operation = new FileOperation(FileOperation::Kind::Copy, {copy}, QFileInfo(item).path());
        operation->setWhenExists(WhenExists::Replace);
        auto *window = qobject_cast<MainWindow *>(QApplication::activeWindow());
        OperationRunner *runner = OperationRunner::start(operation, window);
        QObject::connect(runner, &OperationRunner::finished, qApp, [item, archive](FileOperation *done) {
            auto *shown = qobject_cast<MainWindow *>(QApplication::activeWindow());
            if (shown && done->errors().isEmpty())
                shown->showBriefly(tr("%1 was saved back into %2.")
                                       .arg(QFileInfo(item).fileName(), QFileInfo(archive).fileName()));
        });
    });
    return instance;
}

bool MainWindow::mayQuit() {
    const QStringList items = checkouts()->items();
    if (items.isEmpty())
        return true;
    QStringList names;
    QSet<QString> archives;
    for (const QString &item : items) {
        QString archive;
        Archives::split(item, &archive);
        archives.insert(archive);
        names << tr("%1 (from %2)").arg(QFileInfo(item).fileName(), QFileInfo(archive).fileName());
    }
    QMessageBox box(QMessageBox::Warning, tr("Quit"),
                    items.size() == 1 ? tr("%1 was opened from an archive and may still be open.").arg(names.first())
                                      : tr("These were opened from archives and may still be open:") + "\n\n" +
                                            names.join('\n'),
                    QMessageBox::Cancel, this);
    box.setInformativeText(archives.size() == 1 && items.size() == 1
                               ? tr("Save it and close it first: changes saved after CargoHatch quits won't go back "
                                    "into %1.").arg(QFileInfo(*archives.cbegin()).fileName())
                               : tr("Save them and close them first: changes saved after CargoHatch quits won't go "
                                    "back into the archives."));
    QPushButton *quit = box.addButton(tr("Quit Anyway"), QMessageBox::DestructiveRole);
    box.setDefaultButton(qobject_cast<QPushButton *>(box.button(QMessageBox::Cancel)));
    box.exec();
    return box.clickedButton() == quit;
}

OperationRunner *MainWindow::lastArchiveRemoval() const {
    return m_lastArchiveRemoval.data();
}

void MainWindow::copyToClipboard(bool cut) {
    // Cut files are moved by the paste.
    if (cut && activeTab()->refuseIfReadOnly())
        return;
    QStringList paths = Collections::resolve(activeTab()->selectedPaths());
    if (paths.isEmpty())
        return;
    if (activeTab()->isInArchive()) {
        // Pasting needs real files, here or in another application: they're
        // taken out into a private folder first (ARC-10).
        QString error;
        QApplication::setOverrideCursor(Qt::WaitCursor);
        paths = FileOperation::extractForHandOff(paths, FileOperation::kHandOffLimit, &error);
        QApplication::restoreOverrideCursor();
        if (!error.isEmpty() || paths.isEmpty()) {
            activeTab()->showError(error.isEmpty() ? tr("Nothing could be taken out of the archive.") : error);
            return;
        }
        // ARC-17: cut, they leave the archive once a paste here has moved
        // these copies; pasted elsewhere, the archive stays as it is.
        if (cut) {
            const QStringList items = activeTab()->selectedPaths();
            for (int i = 0; i < paths.size() && i < items.size(); ++i)
                s_cutFromArchive.insert(paths.at(i), items.at(i));
        }
    }
    // COPY-28: from Flat View, pasting can keep the sub-folders.
    FileClipboard::instance()->setFiles(paths, cut, activeTab()->isInArchive() ? QString() : flatRoot(activeTab()));
    showBriefly(cut ? tr("%n items cut. Paste moves them.", "", int(paths.size()))
                    : tr("%n items copied. Paste puts copies in a folder.", "", int(paths.size())));
}

void MainWindow::copyContents() {
    FolderTab *tab = activeTab();
    const QStringList paths = tab->selectedPaths();
    if (paths.isEmpty())
        return;
    struct Read {
        QString text;
        QImage image;
        QString error;
        int files = 0;
    };
    // A slow drive or a big photo takes a while; the newest request wins.
    auto *watcher = new QFutureWatcher<Read>(this);
    const int request = ++m_copyContentsRequest;
    QPointer<FolderTab> guard = tab;
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, request, guard, paths] {
        watcher->deleteLater();
        if (request != m_copyContentsRequest)
            return;
        const Read read = watcher->result();
        const QString name = QFileInfo(paths.first()).fileName();
        if (!read.error.isEmpty()) {
            if (guard)
                guard->showError(read.error);
        } else if (!read.image.isNull()) {
            FileClipboard::instance()->setImage(read.image);
            showBriefly(tr("Copied the picture in %1.").arg(name));
        } else {
            FileClipboard::instance()->setText(read.text);
            showBriefly(read.files == 1 ? tr("Copied the text in %1.").arg(name)
                                        : tr("Copied the text of %n files.", "", read.files));
        }
    });
    watcher->setFuture(QtConcurrent::run([paths] {
        Read read;
        Preview::Limits limits;
        limits.textBytes = 16 * 1024 * 1024;
        limits.imageSide = 16384;
        qint64 left = limits.textBytes;
        for (const QString &path : paths) {
            const Preview p = Preview::load(Collections::resolve({path}).value(0, path), limits);
            const QString name = QFileInfo(path).fileName();
            if (p.kind == Preview::Kind::Error) {
                read.error = p.error;
            } else if (p.kind == Preview::Kind::Text) {
                left -= p.text.size();
                if (p.truncated || left < 0)
                    read.error = tr("There's too much text to copy.");
                // Each file starts on a line of its own.
                if (!read.text.isEmpty() && !read.text.endsWith('\n'))
                    read.text += '\n';
                read.text += p.text;
                ++read.files;
            } else {
                read.image = p.kind == Preview::Kind::Animation ? QImage::fromData(p.data) : p.image;
                if (read.image.isNull())
                    read.error = tr("%1 is neither text nor a picture.").arg(name);
                else if (paths.size() > 1)
                    read.error = tr("The clipboard holds one picture at a time. Select just one.");
            }
            if (!read.error.isEmpty())
                break;
        }
        return read;
    }));
}

OperationRunner *MainWindow::startPaste(FileOperation *operation, FolderTab *tab) {
    OperationRunner *runner = startOperation(operation, tab);
    selectCreated(runner, tab);
    return runner;
}

QString MainWindow::templatesFolder() {
    for (const FolderAliases::Alias &alias : FolderAliases::all())
        if (alias.name == QLatin1String("templates"))
            return alias.path;
    return QDir::homePath() + QStringLiteral("/Templates");
}

void MainWindow::fillNewFileMenu() {
    // Everything after the text file is made afresh each time, so new
    // templates show straight away.
    const QList<QAction *> actions = m_newFileMenu->actions();
    for (QAction *a : actions)
        if (a != m_newTextFile) {
            m_newFileMenu->removeAction(a);
            if (a->menu())
                a->menu()->deleteLater();
            a->deleteLater();
        }
    const QString folder = templatesFolder();
    const QMimeDatabase mimes;
    // Templates in folders show as submenus, one level down.
    std::function<void(QMenu *, const QString &, int)> add = [&](QMenu *menu, const QString &dir, int depth) {
        const QFileInfoList items = QDir(dir).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable,
                                                            QDir::DirsFirst | QDir::Name | QDir::IgnoreCase | QDir::LocaleAware);
        for (const QFileInfo &item : items) {
            if (item.isDir()) {
                if (depth > 0)
                    continue;
                QMenu *sub = menu->addMenu(FileIcons::themed(QStringLiteral("folder")), item.fileName().replace('&', "&&"));
                add(sub, item.absoluteFilePath(), depth + 1);
                if (sub->isEmpty())
                    sub->menuAction()->setVisible(false);
                continue;
            }
            // KDE's template descriptions aren't templates themselves.
            if (item.suffix() == QLatin1String("desktop"))
                continue;
            const QMimeType mime = mimes.mimeTypeForFile(item);
            QAction *a = menu->addAction(FileIcons::forFile(item.fileName(), mime.name(), item.size()),
                                         item.completeBaseName().replace('&', "&&"));
            a->setToolTip(item.absoluteFilePath());
            const QString path = item.absoluteFilePath();
            connect(a, &QAction::triggered, this, [this, path] { newFile(path); });
        }
    };
    m_newFileMenu->addSeparator();
    const int before = int(m_newFileMenu->actions().size());
    if (QFileInfo(folder).isDir())
        add(m_newFileMenu, folder, 0);
    if (int(m_newFileMenu->actions().size()) == before)
        m_newFileMenu->addAction(tr("Files in %1 show here").arg(QDir(folder).dirName()))->setEnabled(false);
    m_newFileMenu->addSeparator();
    if (QFileInfo(folder).isDir())
        connect(m_newFileMenu->addAction(tr("Open the Templates Folder")), &QAction::triggered, this,
                [this, folder] { m_displays[m_active]->openInNewTab(folder); });
}

bool MainWindow::newFile(const QString &templateFile) {
    return makeFile({}, templateFile, {}, {});
}

bool MainWindow::pasteAsFile(const QString &format, const QString &into) {
    const FileClipboard::Content content = FileClipboard::instance()->content();
    // KDE's hint, which password managers of every desktop give.
    if (content.secret) {
        activeTab()->showError(tr("What's on the clipboard is marked as a password, so it isn't saved in a file."));
        return false;
    }
    const QString kind = !format.isEmpty() ? format : content.text ? QStringLiteral("txt") : QStringLiteral("png");
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const QByteArray bytes = FileClipboard::instance()->contentAs(kind);
    QApplication::restoreOverrideCursor();
    if (bytes.isEmpty()) {
        activeTab()->showError(kind == QLatin1String("txt") ? tr("There's no text on the clipboard.")
                                                            : tr("The picture on the clipboard couldn't be read."));
        return false;
    }
    return makeFile((kind == QLatin1String("txt") ? tr("Pasted Text") : tr("Pasted Picture")) + '.' + kind, {}, bytes, into);
}

bool MainWindow::makeFile(const QString &called, const QString &templateFile, const QByteArray &contents,
                          const QString &into) {
    FolderTab *tab = activeTab();
    const bool here = into.isEmpty() || into == tab->currentPath();
    if (here && tab->refuseIfReadOnly())
        return false;
    const QString folder = into.isEmpty() ? tab->currentPath() : into;
    // A new file is opened once it has its name; a pasted one is done.
    const bool pasted = !called.isEmpty();
    if (Collections::isInside(folder)) {
        tab->showError(tr("A collection only holds what's added to it. Make the file in a folder, then add it."));
        return false;
    }
    const QString wanted = pasted ? called
                           : templateFile.isEmpty() ? tr("New Text File.txt") : QFileInfo(templateFile).fileName();
    const auto write = [&contents](QFile &file) { return file.write(contents) == contents.size() && file.flush(); };
    if (!templateFile.isEmpty() && !QFileInfo(templateFile).isReadable()) {
        tab->showError(tr("The template %1 can't be read.").arg(templateFile));
        return false;
    }
    QString archive, inner;
    if (!QFileInfo(folder).isDir() && Archives::split(folder, &archive, &inner)) {
        // ARC-03: made in a private folder, then added like a copy.
        QString name = wanted;
        bool found = true;
        for (int n = 2; ; ++n) {
            Archives::entry(archive, inner.isEmpty() ? name : inner + '/' + name, &found);
            if (!found)
                break;
            const int dot = wanted.lastIndexOf('.');
            name = dot > 0 ? QStringLiteral("%1 (%2)%3").arg(wanted.left(dot)).arg(n).arg(wanted.mid(dot))
                           : QStringLiteral("%1 (%2)").arg(wanted).arg(n);
        }
        QString error;
        const QString scratch = Archives::privateFolder(&error);
        if (scratch.isEmpty()) {
            tab->showError(error);
            return false;
        }
        const QString made = scratch + '/' + name;
        QFile file(made);
        if (templateFile.isEmpty() ? !file.open(QIODevice::WriteOnly) || !write(file) : !QFile::copy(templateFile, made)) {
            tab->showError(tr("%1 couldn't be made.").arg(name));
            return false;
        }
        file.close();
        OperationRunner *runner = startOperation(new FileOperation(FileOperation::Kind::Copy, {made}, folder), tab);
        if (here)
            selectCreated(runner, tab, true, !pasted);
        return true;
    }
    const QString name = QFileInfo::exists(folder + '/' + wanted) || QFileInfo(folder + '/' + wanted).isSymLink()
                             ? FileOperation::freeName(folder, wanted)
                             : wanted;
    const QString path = folder + '/' + name;
    QString error;
    if (templateFile.isEmpty()) {
        QFile file(path);
        // NewOnly: never truncates something that appeared meanwhile.
        if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
            error = file.errorString();
        } else if (!write(file)) {
            // Half of it, on a full drive, is worse than none.
            error = file.errorString();
            file.remove();
        }
    } else {
        QFile source(templateFile);
        if (!source.copy(path))
            error = source.errorString();
        else
            // A template that's read-only would make a read-only file.
            QFile::setPermissions(path, QFile::permissions(path) | QFile::WriteOwner | QFile::WriteUser);
    }
    if (!error.isEmpty()) {
        tab->showError(tr("%1 couldn't be made: %2").arg(name, error));
        return false;
    }
    OperationLog::instance()->record(pasted ? tr("Paste as New File") : tr("New File"), {LoggedStep::created(path)}, {},
                                     false, tr("New file %1").arg(name));
    if (here)
        tab->selectNew({name}, true, !pasted);
    return true;
}

void MainWindow::selectCreated(OperationRunner *runner, FolderTab *tab, bool rename, bool openAfterNaming) {
    const QString folder = tab->currentPath();
    const QStringList before = tab->selectedPaths();
    QPointer<FolderTab> guard = tab;
    connect(runner, &OperationRunner::finished, tab, [guard, folder, before, rename, openAfterNaming](FileOperation *op) {
        if (!guard || guard->currentPath() != folder)
            return;
        // Unless the user has picked something else in the meantime.
        for (const QString &path : guard->selectedPaths())
            if (!before.contains(path))
                return;
        QStringList names;
        for (const QString &path : op->created())
            if (QFileInfo(path).path() == folder)
                names << QFileInfo(path).fileName();
        if (!names.isEmpty())
            guard->selectNew(names, rename, openAfterNaming);
    });
}

OperationRunner *MainWindow::pasteFiles(const QString &folder) {
    FolderTab *tab = activeTab();
    if (folder.isEmpty() && tab->refuseIfReadOnly())
        return nullptr;
    const FileClipboard::Files files = FileClipboard::instance()->files();
    if (files.paths.isEmpty()) {
        // CLIP-02: a picture or text becomes a file.
        const FileClipboard::Content content = FileClipboard::instance()->content();
        if (content.image || (content.text && !files.remote)) {
            // With an address, it's a picture from the web, whose text is
            // that address again.
            pasteAsFile(files.remote ? QStringLiteral("png") : QString(), folder);
            return nullptr;
        }
        showBriefly(files.remote ? tr("Only files on this computer can be pasted for now.")
                                 : tr("There are no files on the clipboard."));
        return nullptr;
    }
    if (Collections::isInside(folder.isEmpty() ? tab->currentPath() : folder)) {
        addToCollection(folder.isEmpty() ? tab->currentPath() : folder, files.paths);
        return nullptr;
    }
    // COPY-28: copied from Flat View, they can keep their sub-folders.
    const QString target = folder.isEmpty() ? tab->currentPath() : folder;
    QStringList paths = files.paths, targets;
    if (!placeFlatItems(files.root, files.cut, target, &paths, &targets))
        return nullptr;
    auto *operation =
        new FileOperation(files.cut ? FileOperation::Kind::Move : FileOperation::Kind::Copy, paths, target);
    if (!targets.isEmpty())
        operation->setTargets(targets);
    operation->setCopyOntoItself(true);
    OperationRunner *runner = startPaste(operation, tab);
    if (files.cut)
        connect(runner, &OperationRunner::finished, FileClipboard::instance(),
                [files] { FileClipboard::instance()->movedAway(files); });
    QStringList fromArchive;
    if (files.cut)
        for (const QString &path : files.paths)
            if (s_cutFromArchive.contains(path))
                fromArchive << s_cutFromArchive.value(path);
    if (!fromArchive.isEmpty()) {
        QPointer<FolderTab> guard = tab;
        connect(runner, &OperationRunner::finished, this, [this, guard, files, fromArchive](FileOperation *op) {
            for (const QString &path : files.paths)
                s_cutFromArchive.remove(path);
            // A copy still in the private folder was left out by the paste,
            // for its name being taken, say.
            const bool left = std::any_of(files.paths.cbegin(), files.paths.cend(), [](const QString &path) {
                return QFileInfo::exists(path) || QFileInfo(path).isSymLink();
            });
            if (left || op->isCancelled() || !op->errors().isEmpty() || !op->skipped().isEmpty()) {
                if (guard)
                    guard->showError(tr("Not everything was pasted, so nothing was taken out of the archive."));
                return;
            }
            auto *remove = new FileOperation(FileOperation::Kind::Delete, fromArchive);
            m_lastArchiveRemoval = OperationRunner::start(remove, this);
        });
    }
    return runner;
}

void MainWindow::describeDrop(const QString &text) {
    // Only what was said about dropping is cleared.
    if (!text.isEmpty())
        statusBar()->showMessage(text);
    else if (m_describingDrop)
        statusBar()->clearMessage();
    m_describingDrop = !text.isEmpty();
}

void MainWindow::receiveDrop(const FileDrag::Drop &drop) {
    if (drop.action == FileDrag::Action::Ask)
        dropMenu(drop)->popup(drop.position);
    else
        performDrop(drop);
}

QMenu *MainWindow::dropMenu(const FileDrag::Drop &drop) {
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    auto add = [&](const QString &text, FileDrag::Action action, bool can) {
        QAction *a = menu->addAction(text);
        a->setEnabled(can);
        connect(a, &QAction::triggered, this, [this, drop, action] {
            FileDrag::Drop chosen = drop;
            chosen.action = action;
            performDrop(chosen);
        });
    };
    add(tr("Copy Here"), FileDrag::Action::Copy, drop.canCopy);
    add(tr("Move Here"), FileDrag::Action::Move, drop.canMove);
    add(tr("Link Here"), FileDrag::Action::Link, drop.canLink);
    menu->addSeparator();
    menu->addAction(tr("Cancel"));
    return menu;
}

OperationRunner *MainWindow::performDrop(const FileDrag::Drop &drop) {
    auto tabOf = [](QObject *object) {
        while (object && !qobject_cast<FolderTab *>(object))
            object = object->parent();
        return static_cast<FolderTab *>(object);
    };
    // The tab they came from, perhaps in another window, and the one whose
    // list they were dropped on.
    FolderTab *from = tabOf(drop.source);
    FolderTab *to = tabOf(drop.area);
    FolderTab *source = from ? from : to ? to : activeTab();
    // Files dragged from a read-only tab are only copied or linked
    // (LST-23).
    if (from && from->refusesChanges() &&
        (drop.action == FileDrag::Action::Move || drop.action == FileDrag::Action::Trash)) {
        from->refuseIfReadOnly();
        return nullptr;
    }
    if (drop.action == FileDrag::Action::Link && Archives::isInside(drop.folder)) {
        (to ? to : activeTab())->showError(tr("Links to files can't be made inside an archive."));
        return nullptr;
    }
    if (drop.action == FileDrag::Action::Trash) {
        if (!confirmRemoval(drop.paths, false))
            return nullptr;
        auto *operation = new FileOperation(FileOperation::Kind::Trash, drop.paths);
        operation->setFullFolders(FileOperation::fullFoldersFromId(m_options.fullFolders));
        return startOperation(operation, source);
    }
    // COPY-16: dropped on a collection, they join it.
    if (Collections::isInside(drop.folder)) {
        addToCollection(drop.folder, drop.paths);
        return nullptr;
    }
    const auto kind = drop.action == FileDrag::Action::Move   ? FileOperation::Kind::Move
                      : drop.action == FileDrag::Action::Link ? FileOperation::Kind::Link
                                                              : FileOperation::Kind::Copy;
    // Dragged out of a collection, its members stand for their files.
    QStringList paths = Collections::resolve(drop.paths), targets;
    // COPY-28: dragged from Flat View, they can keep their sub-folders.
    if (kind != FileOperation::Kind::Link &&
        !placeFlatItems(flatRoot(from), kind == FileOperation::Kind::Move, drop.folder, &paths, &targets))
        return nullptr;
    auto *operation = new FileOperation(kind, paths, drop.folder);
    if (!targets.isEmpty())
        operation->setTargets(targets);
    operation->setCopyOntoItself(true);
    OperationRunner *runner = startOperation(operation, source);
    if (to && to->currentPath() == drop.folder)
        selectCreated(runner, to);
    return runner;
}

OperationRunner *MainWindow::pasteLinks(FileOperation::LinkType type) {
    FolderTab *tab = activeTab();
    if (tab->isInArchive()) {
        tab->showError(tr("Links to files can't be made inside an archive."));
        return nullptr;
    }
    if (tab->refuseIfReadOnly())
        return nullptr;
    const FileClipboard::Files files = FileClipboard::instance()->files();
    if (files.paths.isEmpty()) {
        showBriefly(tr("There are no files on the clipboard."));
        return nullptr;
    }
    auto *operation = new FileOperation(FileOperation::Kind::Link, files.paths, tab->currentPath());
    operation->setLinkType(type);
    return startPaste(operation, tab);
}

void MainWindow::copyNames(const QString &format) {
    QStringList paths = activeTab()->selectedPaths();
    if (paths.isEmpty())
        paths << activeTab()->currentPath();
    const QString text = NameFormat::applyAll(format, paths, m_options.copyNamesOneLine);
    FileClipboard::instance()->setText(text);
    // One line can be shown whole; more are counted.
    showBriefly(paths.size() == 1 ? tr("Copied: %1").arg(text) : tr("Copied %n items as text.", "", int(paths.size())));
}

void MainWindow::copyColumns(FolderTab *tab, bool csv, int only) {
    // One column on its own is a plain list, without a heading.
    const QString text = tab->columnsText(csv, only < 0 && m_options.copyHeadings, only, m_options.copyNoFormulas);
    if (text.isEmpty())
        return;
    FileClipboard::instance()->setText(text);
    const int rows = int(text.count('\n')) + 1 - (only < 0 && m_options.copyHeadings ? 1 : 0);
    showBriefly(tr("Copied %n rows.", "", rows));
}

void MainWindow::editColumnLooks(int column, QWidget *parent) {
    ColumnLooksDialog dialog(m_options.look.columns, column, parent ? parent : this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    TabOptions options = m_options;
    options.look.columns = dialog.looks();
    setTabOptions(options);
}

void MainWindow::editFileIcons(const QString &kind, QWidget *parent) {
    FileIconsDialog dialog(m_options.fileIcons, kind, parent ? parent : this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    TabOptions options = m_options;
    options.fileIcons = dialog.rules();
    setTabOptions(options);
}

void MainWindow::editDetailFields(bool tiles, QWidget *parent) {
    // A tile has room for a few lines; a tip for more.
    DetailFieldsDialog dialog(tiles ? tr("Details in Tiles") : tr("Details in Tips"),
                              tiles ? tr("Tick what shows under the name in Tiles, up to five lines, in this order. "
                                         "A detail a file doesn't have is left out.")
                                    : tr("Tick what shows when the pointer rests on a name, in this order. "
                                         "A detail a file doesn't have is left out."),
                              tiles ? m_options.look.tileFields : m_options.look.tipFields,
                              tiles ? &DetailFields::usualTile : &DetailFields::usualTip, tiles ? 5 : 20,
                              parent ? parent : this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    TabOptions options = m_options;
    (tiles ? options.look.tileFields : options.look.tipFields) = dialog.fields();
    setTabOptions(options);
}

void MainWindow::copyNamesAs() {
    QStringList paths = activeTab()->selectedPaths();
    if (paths.isEmpty())
        paths << activeTab()->currentPath();
    NameFormatDialog dialog(m_options.nameFormats, paths, m_options.copyNamesOneLine, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const QString format = dialog.format();
    copyNames(format);
    TabOptions options = m_options;
    options.nameFormats.removeAll(format);
    options.nameFormats.prepend(format);
    options.nameFormats = options.nameFormats.mid(0, 10);
    setTabOptions(options);
}

void MainWindow::openSelection(FolderTab *tab) {
    const QStringList paths = tab->selectedPaths();
    if (paths.size() == 1)
        tab->openName(tab->itemName(paths.first()));
    if (paths.size() < 2)
        return;
    if (paths.size() > kOpenWithoutAsking) {
        QMessageBox box(QMessageBox::Question, tr("Open"), tr("Open %n items?", "", int(paths.size())),
                        QMessageBox::Cancel, this);
        box.setInformativeText(tr("Each file opens in its application, and each folder in a new tab."));
        QPushButton *open = box.addButton(tr("Open"), QMessageBox::AcceptRole);
        box.setDefaultButton(open);
        box.exec();
        if (box.clickedButton() != open)
            return;
    }
    QStringList failed;
    QStringList folders;
    QStringList files;
    QStringList inArchive;
    for (const QString &path : paths) {
        if (tab->isInArchive()) {
            bool found = false;
            QString archive, inner;
            Archives::split(path, &archive, &inner);
            if (Archives::entry(archive, inner, &found).isDir)
                folders << path;
            else
                inArchive << path;
        } else if (QFileInfo(path).isDir()) {
            folders << path;
        } else {
            files << path;
        }
    }
    // FTYP-04: the sounds among them play one after another here.
    if (m_options.soundsInPlayer) {
        QStringList sounds;
        for (const QString &sound : tab->soundPaths(true))
            if (files.removeAll(sound))
                sounds << sound;
        if (!sounds.isEmpty())
            playSounds(tab, sounds.first());
    }
    FolderTab::openFiles(files, &failed);
    if (!inArchive.isEmpty())
        openFromArchive(tab, inArchive);
    // The folders in order after the tab, showing the first of them.
    const int side = sideOf(tab);
    if (!folders.isEmpty() && side >= 0) {
        FileDisplay *display = m_displays[side];
        int at = display->indexOf(tab) + 1;
        FolderTab *first = nullptr;
        for (const QString &folder : std::as_const(folders)) {
            FolderTab *opened = display->openInNewTab(folder, at);
            at = display->indexOf(opened) + 1;
            if (!first)
                first = opened;
        }
        display->setCurrentIndex(display->indexOf(first));
        first->setFocus();
    }
    if (failed.size() == 1)
        tab->showError(tr("No application is set up to open %1.").arg(failed.first()));
    else if (!failed.isEmpty())
        tab->showError(tr("%n items couldn't be opened, as no application is set up for them.", "", int(failed.size())));
}

OperationRunner *MainWindow::openFromArchive(FolderTab *tab, const QStringList &paths, const Applications::App &app) {
    QString error;
    const QString folder = Archives::privateFolder(&error);
    if (folder.isEmpty()) {
        tab->showError(error);
        return nullptr;
    }
    auto *operation = new FileOperation(FileOperation::Kind::Extract, paths, folder);
    OperationRunner *runner = OperationRunner::start(operation, this);
    QPointer<FolderTab> guard = tab;
    connect(runner, &OperationRunner::finished, this, [guard, paths, app](FileOperation *op) {
        QStringList failed, chosen;
        for (const QString &path : op->created()) {
            // ARC-15: a file from an archive that can be changed goes back
            // in when it's saved. Otherwise changes would be lost with the
            // folder, so it's plain they can't be saved there.
            QString item;
            for (const QString &candidate : paths)
                if (QFileInfo(candidate).fileName() == QFileInfo(path).fileName())
                    item = candidate;
            QString archive;
            if (!item.isEmpty() && QFileInfo(path).isFile() && Archives::split(item, &archive) &&
                Archives::canChange(archive))
                checkouts()->add(path, item);
            else
                QFile::setPermissions(path, QFile::permissions(path) &
                                                ~(QFile::WriteOwner | QFile::WriteUser | QFile::WriteGroup |
                                                  QFile::WriteOther));
            if (app.isValid())
                chosen << path;
            else if (!FolderTab::openFile(path))
                failed << QFileInfo(path).fileName();
        }
        // Open With: all of them in the program picked.
        if (!chosen.isEmpty()) {
            QString error;
            if (!Applications::launch(app, chosen, &error) && guard)
                guard->showError(error);
        }
        if (guard && failed.size() == 1)
            guard->showError(tr("No application is set up to open %1.").arg(failed.first()));
        else if (guard && !failed.isEmpty())
            guard->showError(
                tr("%n items couldn't be opened, as no application is set up for them.", "", int(failed.size())));
    });
    return runner;
}

OperationRunner *MainWindow::extractSelection(ExtractTo where, const QString &chosenFolder) {
    FolderTab *tab = activeTab();
    const QStringList selected = tab->selectedPaths();
    QStringList sources;
    QString folder = tab->currentPath();
    if (tab->isInArchive()) {
        // The chosen items, beside the archive they're in.
        sources = selected;
        QString archive;
        Archives::split(folder, &archive);
        folder = QFileInfo(archive).absolutePath();
    } else {
        for (const QString &path : selected)
            if (QFileInfo(path).isFile() && Archives::isArchive(path))
                sources << path;
    }
    if (sources.isEmpty()) {
        tab->showError(tr("Select the archives to extract first."));
        return nullptr;
    }
    if (where == ExtractTo::OtherSide) {
        FolderTab *destination = destinationTab();
        if (!destination) {
            tab->showError(tr("There's no other side to extract to. Turn on Dual Display."));
            return nullptr;
        }
        if (destination->isInArchive()) {
            tab->showError(tr("Items can't go straight from one archive into another yet. Extract them first."));
            return nullptr;
        }
        if (destination->refusesChanges()) {
            tab->showError(tr("The other side is read-only."));
            return nullptr;
        }
        folder = destination->currentPath();
    } else if (where == ExtractTo::Chosen) {
        if (chosenFolder.isEmpty()) {
            const FolderTab *destination = destinationTab();
            ChooseFolderDialog dialog(tr("Extract To"),
                                      destination && !destination->isInArchive() ? destination->currentPath() : folder,
                                      folder, folderPicker(), this);
            dialog.setPrompt(tr("Extract %1 to:").arg(itemsForPrompt(sources)), tr("Extract"));
            dialog.setCompletionOptions(m_options.completionOptions());
            if (dialog.exec() != QDialog::Accepted)
                return nullptr;
            folder = dialog.folder();
        } else {
            folder = chosenFolder;
        }
        if (Archives::isInside(folder)) {
            tab->showError(tr("Items can't go straight from one archive into another yet. Extract them first."));
            return nullptr;
        }
    } else if (!tab->isInArchive() && tab->refuseIfReadOnly()) {
        return nullptr;
    }
    auto *operation = new FileOperation(FileOperation::Kind::Extract, sources, folder);
    operation->setExtractToOwnFolders(where == ExtractTo::NewFolder);
    OperationRunner *runner = startOperation(operation, tab);
    if (where != ExtractTo::OtherSide && !tab->isInArchive())
        selectCreated(runner, tab);
    return runner;
}

namespace {

MainWindow::Mailer s_mailer;

// Asks the desktop's email program for a new message with `files`
// attached, through xdg-email, which knows how each program takes them.
bool sendByEmail(const QStringList &files, QString *error) {
    const QString xdgEmail = QStandardPaths::findExecutable(QStringLiteral("xdg-email"));
    if (xdgEmail.isEmpty()) {
        *error = QCoreApplication::translate("MainWindow", "Emailing needs xdg-email, from the xdg-utils package.");
        return false;
    }
    QStringList arguments;
    for (const QString &file : files)
        arguments << QStringLiteral("--attach") << file;
    if (!QProcess::startDetached(xdgEmail, arguments)) {
        *error = QCoreApplication::translate("MainWindow", "Couldn't start xdg-email.");
        return false;
    }
    return true;
}

} // namespace

OperationRunner *MainWindow::renameInArchive(FolderTab *tab, const QList<QPair<QString, QString>> &names) {
    if (tab->refuseIfReadOnly())
        return nullptr;
    QString archive, inner;
    if (!Archives::split(tab->currentPath(), &archive, &inner))
        return nullptr;
    QList<QPair<QString, QString>> paths;
    for (const auto &name : names) {
        const QString folder = inner.isEmpty() ? QString() : inner + '/';
        paths.append({folder + name.first, folder + name.second});
    }
    auto *operation = new FileOperation(FileOperation::Kind::RenameInArchive, {}, {});
    operation->setArchiveRenames(archive, paths);
    OperationRunner *runner = startOperation(operation, tab);
    selectCreated(runner, tab);
    return runner;
}

bool MainWindow::editZipComment(const QString &zip, const QString *text) {
    FolderTab *tab = activeTab();
    const ZipDirectory::Listing listing = ZipDirectory::read(zip);
    if (!listing.ok) {
        tab->showError(tr("%1 isn't a zip, or its end is damaged.").arg(QFileInfo(zip).fileName()));
        return false;
    }
    QString why;
    const bool changeable = Archives::canChange(zip, &why);
    QString comment = text ? *text : listing.comment;
    if (!text) {
        QDialog dialog(this);
        dialog.setWindowTitle(tr("Zip Comment"));
        auto *edit = new QPlainTextEdit(listing.comment, &dialog);
        edit->setReadOnly(!changeable);
        edit->setMinimumSize(fontMetrics().averageCharWidth() * 60, fontMetrics().lineSpacing() * 10);
        auto *note = new QLabel(changeable ? tr("The comment is saved in %1 itself, and other zip programs show it.")
                                                 .arg(QFileInfo(zip).fileName())
                                           : why,
                                &dialog);
        note->setWordWrap(true);
        note->setForegroundRole(QPalette::PlaceholderText);
        auto *buttons = new QDialogButtonBox(changeable ? QDialogButtonBox::Save | QDialogButtonBox::Cancel
                                                        : QDialogButtonBox::Close,
                                             &dialog);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        auto *layout = new QVBoxLayout(&dialog);
        layout->setSizeConstraint(QLayout::SetFixedSize); // see ChooseFolderDialog
        layout->addWidget(edit);
        layout->addWidget(note);
        layout->addWidget(buttons);
        edit->setFocus();
        if (dialog.exec() != QDialog::Accepted || !changeable)
            return false;
        comment = edit->toPlainText();
    } else if (!changeable) {
        tab->showError(why);
        return false;
    }
    if (comment == listing.comment)
        return true;
    if (!ZipDirectory::setComment(zip, comment, &why)) {
        tab->showError(why);
        return false;
    }
    Archives::forget(zip);
    showBriefly(tr("The comment on %1 was saved.").arg(QFileInfo(zip).fileName()));
    return true;
}

bool MainWindow::emailSelection() {
    FolderTab *tab = activeTab();
    const QStringList items = tab->selectedPaths();
    if (items.isEmpty()) {
        tab->showError(tr("Select the files to email first."));
        return false;
    }
    if (tab->isInArchive()) {
        tab->showError(tr("Files in an archive can't be emailed from it yet. Extract them, or email the archive."));
        return false;
    }
    for (const QString &item : items)
        if (!QFileInfo(item).isFile()) {
            tab->showError(tr("Folders can't be attached to an email. Use Archive and Email to send them in a zip."));
            return false;
        }
    QString why;
    const bool sent = s_mailer ? s_mailer(items, &why) : sendByEmail(items, &why);
    if (!sent)
        tab->showError(why);
    return sent;
}

void MainWindow::setMailer(Mailer mailer) {
    s_mailer = std::move(mailer);
}

OperationRunner *MainWindow::archiveAndEmail() {
    FolderTab *tab = activeTab();
    // From a collection, the items themselves, not its links to them.
    const QStringList items = Collections::resolve(tab->selectedPaths());
    if (items.isEmpty()) {
        tab->showError(tr("Select the items to email first."));
        return nullptr;
    }
    if (tab->isInArchive()) {
        tab->showError(tr("Archives can't be made from items inside an archive yet. Extract them first."));
        return nullptr;
    }
    QString error;
    // Private and tidied away after a day, like files opened from
    // archives: the email program reads it when the message is sent.
    const QString folder = Archives::privateFolder(&error);
    if (folder.isEmpty()) {
        tab->showError(error);
        return nullptr;
    }
    // Always a zip, which anyone receiving it can open, at the usual
    // compression.
    ArchiveOptions options = lastArchiveOptions();
    options.format = Archives::Format::Zip;
    options.name = FileOperation::archiveNameFor(items);
    options.password.clear();
    options.splitBytes = 0;
    options.eachItem = false;
    options.fullPaths = false;
    auto *operation = new FileOperation(FileOperation::Kind::Archive, items, folder);
    operation->setArchiveOptions(options);
    OperationRunner *runner = OperationRunner::start(operation, this);
    QPointer<FolderTab> guard = tab;
    connect(runner, &OperationRunner::finished, this, [guard](FileOperation *op) {
        if (op->created().isEmpty())
            return;
        QString why;
        const bool sent = s_mailer ? s_mailer(op->created(), &why) : sendByEmail(op->created(), &why);
        if (!sent && guard)
            guard->showError(why);
    });
    return runner;
}

OperationRunner *MainWindow::createArchive(const ArchiveOptions *chosen) {
    FolderTab *tab = activeTab();
    const QStringList items = Collections::resolve(tab->selectedPaths());
    if (items.isEmpty()) {
        tab->showError(tr("Select the items to put in an archive first."));
        return nullptr;
    }
    if (tab->isInArchive()) {
        tab->showError(tr("Archives can't be made from items inside an archive yet. Extract them first."));
        return nullptr;
    }
    if (tab->refuseIfReadOnly())
        return nullptr;
    const QString folder = tab->currentPath();
    ArchiveOptions options;
    if (chosen) {
        options = *chosen;
    } else {
        ArchiveDialog dialog(items, folder, lastArchiveOptions(), this);
        if (dialog.exec() != QDialog::Accepted)
            return nullptr;
        options = dialog.options();
        if (m_settings)
            ArchiveDialog::save(*m_settings, options);
    }
    auto *operation = new FileOperation(FileOperation::Kind::Archive, items, folder);
    operation->setArchiveOptions(options);
    OperationRunner *runner = startOperation(operation, tab);
    selectCreated(runner, tab);
    return runner;
}

OperationRunner *MainWindow::convertPictures(const ImageConvert::Options *chosen, const QString &destination) {
    FolderTab *tab = activeTab();
    if (tab->isInArchive()) {
        tab->showError(tr("Pictures inside an archive can't be converted. Extract them first."));
        return nullptr;
    }
    // A collection's pictures are converted where they are.
    const QStringList pictures = Collections::resolve(tab->picturePaths(true));
    if (pictures.isEmpty()) {
        tab->showError(tr("Select the pictures to convert first."));
        return nullptr;
    }
    ImageConvert::Options options;
    QString where = destination;
    if (chosen) {
        options = *chosen;
    } else {
        // The other side, when it's another folder on the disk.
        const FolderTab *side = destinationTab();
        QString other = side && !side->isInArchive() ? side->currentPath() : QString();
        if (other == tab->currentPath() || !QFileInfo(other).isDir() || Collections::isInside(other))
            other.clear();
        ConvertDialog dialog(pictures, other, m_settings ? ConvertDialog::load(*m_settings) : ImageConvert::Options(), this);
        if (dialog.exec() != QDialog::Accepted)
            return nullptr;
        options = dialog.options();
        where = dialog.destination();
        if (m_settings)
            ConvertDialog::save(*m_settings, options);
    }
    if ((where.isEmpty() || options.replace) && tab->refuseIfReadOnly())
        return nullptr;
    if (const FolderTab *side = where.isEmpty() ? nullptr : destinationTab();
        side && side->currentPath() == QDir::cleanPath(where) && side->refusesChanges()) {
        tab->showError(tr("The other side is read-only."));
        return nullptr;
    }
    auto *operation = new FileOperation(FileOperation::Kind::Convert, pictures, where);
    operation->setConversion(options);
    OperationRunner *runner = startOperation(operation, tab);
    if (where.isEmpty())
        selectCreated(runner, tab);
    return runner;
}

OperationRunner *MainWindow::splitFile(qint64 partBytes) {
    FolderTab *tab = activeTab();
    const QStringList paths = Collections::resolve(tab->selectedPaths());
    const QFileInfo info(paths.value(0));
    if (paths.size() != 1 || tab->isInArchive() || !info.isFile()) {
        tab->showError(tr("Select one file to split."));
        return nullptr;
    }
    if (tab->refuseIfReadOnly())
        return nullptr;
    if (partBytes <= 0) {
        SplitDialog dialog(info.filePath(), info.size(), m_settings, this);
        if (dialog.exec() != QDialog::Accepted)
            return nullptr;
        partBytes = dialog.partBytes();
        if (m_settings)
            dialog.remember(*m_settings);
    }
    // A collection's file is split where it is.
    auto *operation = new FileOperation(FileOperation::Kind::Split, {info.filePath()}, info.path());
    operation->setPartBytes(partBytes);
    OperationRunner *runner = startOperation(operation, tab);
    selectCreated(runner, tab);
    return runner;
}

OperationRunner *MainWindow::joinFiles(const QString &name) {
    FolderTab *tab = activeTab();
    QStringList files = Collections::resolve(tab->selectedPaths());
    if (tab->isInArchive() || files.isEmpty())
        return nullptr;
    for (const QString &file : std::as_const(files))
        if (!QFileInfo(file).isFile()) {
            tab->showError(tr("Only files can be joined."));
            return nullptr;
        }
    if (files.size() == 1) {
        QString error;
        files = SplitJoin::partsOf(files.first(), &error);
        if (files.size() < 2) {
            tab->showError(error.isEmpty() ? tr("There are no other parts here.") : error);
            return nullptr;
        }
    } else {
        files = SplitJoin::inOrder(files);
        if (const QString missing = SplitJoin::missingFrom(files); !missing.isEmpty()) {
            tab->showError(tr("%1 is missing.").arg(missing));
            return nullptr;
        }
    }
    if (tab->refuseIfReadOnly())
        return nullptr;
    QString called = name;
    if (called.isEmpty()) {
        JoinDialog dialog(files, this);
        if (dialog.exec() != QDialog::Accepted)
            return nullptr;
        files = dialog.files();
        called = dialog.name();
    }
    auto *operation = new FileOperation(FileOperation::Kind::Join, files, QFileInfo(files.first()).path());
    operation->setJoinedName(called);
    OperationRunner *runner = startOperation(operation, tab);
    selectCreated(runner, tab);
    return runner;
}

void MainWindow::openTerminal(const QString &folder) {
    QString where = folder.isEmpty() ? activeTab()->currentPath() : folder;
    // Inside an archive, in the folder the archive is in.
    if (QString archive; !QFileInfo(where).isDir() && Archives::split(where, &archive))
        where = QFileInfo(archive).absolutePath();
    QPointer<MainWindow> window = this;
    Terminal::open(where, this, [window](const QString &why) {
        if (window)
            window->activeTab()->showError(why);
    });
}

void MainWindow::createFolder(const QString &where) {
    FolderTab *tab = activeTab();
    // TREE-10: somewhere else than the tab, from the folder tree.
    const QString base = where.isEmpty() ? tab->currentPath() : where;
    const bool here = base == tab->currentPath();
    const bool baseInArchive = Archives::isInside(base);
    if (here && tab->refuseIfReadOnly())
        return;
    if (!here) {
        QString archive, why;
        if (baseInArchive ? (Archives::split(base, &archive) && !Archives::canChange(archive, &why))
                          : !QFileInfo(base).isWritable()) {
            tab->showError(why.isEmpty() ? tr("Nothing can be made in %1.").arg(base) : why);
            return;
        }
    }
    CreateFolderDialog::Setup setup;
    // ARC-16: inside an archive the names are only gathered here, and an
    // operation writes the archive again with them afterwards.
    QStringList inArchive;
    if (baseInArchive)
        setup.make = [&inArchive](const QString &, const QStringList &paths) {
            inArchive = paths;
            CreateFolder::Result result;
            result.created = paths;
            return result;
        };
    setup.base = base;
    setup.several = m_options.createSeveral;
    setup.then = CreateFolder::thenFromId(m_options.createThen);
    // A folder named for what is selected, for today, or as before.
    const QStringList selected = tab->selectedPaths();
    if (!selected.isEmpty() && QFileInfo(selected.first()).isFile())
        setup.suggestions << NameFormat::apply(NameFormat::format(NameFormat::Style::Stem), selected.first());
    setup.suggestions << QDate::currentDate().toString(Qt::ISODate) << m_options.createNames;
    CreateFolderDialog dialog(setup, this);
    if (dialog.exec() != QDialog::Accepted)
        return;

    if (baseInArchive) {
        QStringList sources;
        for (const QString &path : std::as_const(inArchive))
            sources << base + '/' + path;
        if (!sources.isEmpty()) {
            OperationRunner *runner = startOperation(new FileOperation(FileOperation::Kind::NewFolderInArchive, sources), tab);
            if (here)
                selectCreated(runner, tab);
        }
        return;
    }
    const CreateFolder::Result &result = dialog.result();
    TabOptions options = m_options;
    options.createSeveral = dialog.isSeveral();
    options.createThen = CreateFolder::thenId(dialog.then());
    if (!dialog.isSeveral())
        for (const QString &path : result.created) {
            options.createNames.removeAll(path);
            options.createNames.prepend(path);
        }
    options.createNames = options.createNames.mid(0, 15);
    setTabOptions(options);

    if (!result.errors.isEmpty()) {
        QMessageBox box(QMessageBox::Warning, tr("Create Folder"),
                        tr("%n folders couldn't be created.", "", int(result.errors.size())), QMessageBox::Ok, this);
        box.setInformativeText(result.errors.first());
        if (result.errors.size() > 1)
            box.setDetailedText(result.errors.join('\n'));
        box.exec();
    }
    if (result.created.isEmpty())
        return;
    QList<LoggedStep> made;
    for (const QString &path : result.created)
        made << LoggedStep::created(setup.base == "/" ? '/' + path : setup.base + '/' + path);
    OperationLog::instance()->record(
        made.size() > 1 ? tr("New Folders") : tr("New Folder"), made, {}, false,
        made.size() > 1 ? tr("%n new folders in %1", "", int(made.size())).arg(OperationLog::nameOf(setup.base))
                        : tr("New folder %1").arg(OperationLog::nameOf(made.first().to)));
    const QString first = setup.base == "/" ? '/' + result.created.first() : setup.base + '/' + result.created.first();
    switch (dialog.then()) {
    case CreateFolder::Then::Open:
        tab->openPath(first);
        return;
    case CreateFolder::Then::NewTab:
        m_displays[m_active]->openInNewTab(first)->setFocus();
        return;
    case CreateFolder::Then::OtherSide:
        otherSideTab()->openPath(first);
        break;
    case CreateFolder::Then::Select:
    case CreateFolder::Then::Count:
        break;
    }
    // Of a/b/c, a is what shows here.
    QStringList names;
    for (const QString &path : result.created)
        if (const QString name = path.section('/', 0, 0); !names.contains(name))
            names << name;
    if (here)
        tab->selectNew(names);
}

bool MainWindow::renameFolder(const QString &path, const QString *given) {
    const QFileInfo info(path);
    const QString oldName = info.fileName();
    const QString parent = info.path();
    if (path == QLatin1String("/") || path == QDir::homePath() || QStorageInfo(path).rootPath() == path ||
        Archives::isInside(path) || oldName.isEmpty()) {
        activeTab()->showError(Archives::isInside(path) ? tr("Rename folders inside archives in the file list.")
                                                        : tr("%1 can't be renamed from here.").arg(path));
        return false;
    }
    QString newName;
    if (given) {
        newName = *given;
    } else {
        QDialog dialog(this);
        dialog.setWindowTitle(tr("Rename Folder"));
        auto *layout = new QVBoxLayout(&dialog);
        layout->setSizeConstraint(QLayout::SetFixedSize); // see ChooseFolderDialog
        auto *label = new QLabel(tr("New name for %1:").arg(oldName), &dialog);
        label->setTextFormat(Qt::PlainText);
        auto *edit = new QLineEdit(oldName, &dialog);
        edit->setMinimumWidth(fontMetrics().averageCharWidth() * 44);
        edit->selectAll();
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
        buttons->button(QDialogButtonBox::Ok)->setText(tr("Rename"));
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        layout->addWidget(label);
        layout->addWidget(edit);
        layout->addWidget(buttons);
        if (dialog.exec() != QDialog::Accepted)
            return false;
        newName = edit->text();
    }
    newName = newName.trimmed();
    if (newName == oldName)
        return true;
    const QString error = FolderTab::renameOnDisk(parent, oldName, newName);
    if (!error.isEmpty()) {
        activeTab()->showError(error);
        return false;
    }
    // Undo takes it back, as for renames in the list.
    OperationLog::instance()->record(tr("Rename"), {LoggedStep::renamed(parent, {qMakePair(oldName, newName)})}, {},
                                     false, tr("Rename %1 to %2").arg(oldName, newName));
    followRename(path, (parent == QLatin1String("/") ? QString() : parent) + '/' + newName);
    return true;
}

void MainWindow::followRename(const QString &oldPath, const QString &newPath) {
    for (FileDisplay *display : m_displays)
        for (int i = 0; i < display->tabCount(); ++i) {
            FolderTab *tab = display->tab(i);
            const QString path = tab->currentPath();
            if (path == oldPath || path.startsWith(oldPath + '/'))
                tab->openPath(newPath + path.mid(oldPath.size()));
        }
    // So do the tree's pinned branches (TREE-05).
    TabOptions options = m_options;
    for (QString &pin : options.tree.pinned) {
        const QString path = TreeOptions::pinPath(pin);
        if (path == oldPath || path.startsWith(oldPath + '/'))
            pin = pin.section('\t', 0, 0) + '\t' + newPath + path.mid(oldPath.size());
    }
    // And the formats saved for it and the folders in it (FMT-02).
    options.folderFormats.follow(oldPath, newPath);
    if (options.tree.pinned != m_options.tree.pinned || options.folderFormats != m_options.folderFormats)
        setTabOptions(options);
}
