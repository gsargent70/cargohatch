#include "mainwindow.h"
#include "fileicons.h"
#include "settingsfile.h"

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
#include <QScrollBar>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QSplitter>
#include <QStatusBar>
#include <QTimer>
#include <QUrl>
#include <QFutureWatcher>
#include <QtConcurrent>
#include <QWheelEvent>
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
#include "helphere.h"
#include "helpsearch.h"
#include "aliasdialog.h"
#include "folderaliases.h"
#include "folderpairsdialog.h"
#include "quickshow.h"
#include "soundplayer.h"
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
#include "typesummary.h"
#include "listing.h"
#include "openwithdialog.h"
#include "trashdialog.h"
#include "selectpattern.h"
#include "filterdialogs.h"
#include "foldertab.h"
#include "foldertree.h"
#include "appimage.h"
#include "instance.h"
#include "updates.h"
#include "listermanager.h"
#include "nameformat.h"
#include "savedsets.h"
#include "tabsizedialog.h"
#include "labelsdialog.h"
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
#include "thumbdelegate.h"
#include "collections.h"
#include "operationlog.h"
#include "networkplaces.h"

MainWindow::MainWindow(const QString &startPath, QSettings *settings, QWidget *parent)
    : MainWindow(ListerState::startingIn(settings ? ListerState::load(*settings, "lister") : ListerState(), startPath),
                 settings, nullptr, parent) {}

MainWindow::MainWindow(const ListerState &state, QSettings *settings, ListerManager *manager, QWidget *parent)
    : QMainWindow(parent),
      m_settings(settings),
      m_manager(manager),
      m_viewSplit(new QSplitter(Qt::Horizontal, this)),
      m_viewer(new ViewerPane(m_viewSplit)),
      m_outer(new QSplitter(Qt::Horizontal, m_viewSplit)),
      m_splitter(new QSplitter(Qt::Horizontal, m_outer)),
      m_panels{new QSplitter(Qt::Horizontal, m_splitter), new QSplitter(Qt::Horizontal, m_splitter)},
      m_displays{new FileDisplay(m_panels[0]), new FileDisplay(m_panels[1])},
      m_status(new QLabel(this)),
      m_errorTimer(new QTimer(this)) {
    resize(1200, 760);
    m_splitter->setChildrenCollapsible(false);
    m_splitter->setHandleWidth(4);
    m_splitter->setObjectName("sides");
    for (QSplitter *splitter : {m_viewSplit, m_outer, m_panels[0], m_panels[1]}) {
        splitter->setChildrenCollapsible(false);
        splitter->setHandleWidth(4);
    }
    // The files come first; the pane goes after them, to the right or below.
    m_viewSplit->insertWidget(0, m_outer);
    m_viewSplit->setStretchFactor(0, 1);
    m_viewSplit->setStretchFactor(1, 0);
    m_viewer->hide();
    connect(m_viewer, &ViewerPane::previousRequested, this, [this] { activeTab()->stepSelection(-1); });
    m_quickShow = new QuickShow(this);
    m_quickShow->hide();
    for (ViewerPane *pane : {m_viewer, m_quickShow->pane()})
        connect(pane, &ViewerPane::gridChosen, this, [this](bool on) {
            TabOptions options = m_options;
            options.viewerGrid = on;
            setTabOptions(options);
        });
    connect(m_quickShow, &QuickShow::previousRequested, this, [this] { activeTab()->stepSelection(-1); });
    connect(m_quickShow, &QuickShow::nextRequested, this, [this] { activeTab()->stepSelection(1); });
    connect(m_viewer, &ViewerPane::nextRequested, this, [this] { activeTab()->stepSelection(1); });
    connect(m_viewer, &ViewerPane::lockChanged, this, [this](bool locked) {
        if (!locked)
            updatePreview();
        updateChrome();
    });
    createUtilityPanel();
    createTrees();
    m_favoritesBar = new FavoritesBar(this, this);
    addToolBar(Qt::TopToolBarArea, m_favoritesBar);
    connect(m_favoritesBar, &FavoritesBar::menuRequested, this, &MainWindow::showFavoriteMenu);
    // FAV-06: drops on the bar, and favourites dragged along it.
    connect(m_favoritesBar, &FavoritesBar::changed, this, [this](const QList<Favorite> &list) {
        TabOptions options = m_options;
        const bool added = list.size() > options.favorites.bar.size();
        options.favorites.bar = list;
        if (options.favoritesAutoSort) {
            FavoriteList::sort(&options.favorites.bar);
            if (!added)
                showBriefly(tr("The bar keeps itself in name order. Turn that off to arrange it by hand."));
        }
        setTabOptions(options);
    });
    // Not Qt's own menu of tool bars.
    setContextMenuPolicy(Qt::NoContextMenu);
    statusBar()->addWidget(m_status, 1);
    // A message shows even when the bar is off or split between the sides.
    connect(statusBar(), &QStatusBar::messageChanged, this, [this] { updateStatusBars(); });
    // VIEW-05.
    auto *day = new QTimer(this);
    day->setTimerType(Qt::VeryCoarseTimer);
    connect(day, &QTimer::timeout, this, [this] { checkDay(QDate::currentDate()); });
    day->start(60000);
    m_errorTimer->setSingleShot(true);
    m_errorTimer->setInterval(8000);
    connect(m_errorTimer, &QTimer::timeout, this, [this] {
        FolderTab *tab = activeTab();
        if (tab && tab->errorId() == m_shownError && !tab->errorLasts())
            tab->clearError();
    });
    m_switcher = new TabSwitcher(this);
    connect(m_switcher, &TabSwitcher::chosen, this, [this](int row) {
        FolderTab *tab = row < m_switcherTabs.size() ? m_switcherTabs.at(row).data() : nullptr;
        const int side = sideOf(tab);
        if (side < 0)
            return;
        m_displays[side]->setCurrentIndex(m_displays[side]->indexOf(tab));
        activateSide(side);
        tab->setFocus();
    });

    for (int side = 0; side < 2; ++side) {
        FileDisplay *display = m_displays[side];
        connect(display, &FileDisplay::currentTabChanged, this, [this, side](FolderTab *tab) {
            // Another tab on either side starts the lock afresh from where
            // the two current tabs are.
            m_lastPath[side] = tab ? tab->currentPath() : QString();
            if (m_navLock)
                for (int s = 0; s < 2; ++s)
                    if (const FolderTab *current = m_displays[s]->currentTab())
                        m_lockBase[s] = current->currentPath();
            if (side == m_active)
                noteActiveTab();
            // A linked tab brings its partner forward on the other side.
            if (m_dual && tab && tab->linkedTab()) {
                FileDisplay *other = m_displays[1 - side];
                const int partner = other->indexOf(tab->linkedTab());
                if (partner >= 0 && partner != other->currentIndex())
                    other->setCurrentIndex(partner);
            }
            updateChrome();
        });
        connect(display, &FileDisplay::linkRequested, this, [this, side](int index) { toggleLink(side, index); });
        connect(display, &FileDisplay::optionsChangeRequested, this, &MainWindow::setTabOptions);
        connect(display, &FileDisplay::columnLooksRequested, this, [this](int column) { editColumnLooks(column); });
        connect(display, &FileDisplay::copyColumnRequested, this,
                [this](FolderTab *tab, int column) { copyColumns(tab, false, column); });
        connect(display, &FileDisplay::contextMenuRequested, this,
                [this, side](FolderTab *, const QPoint &position, bool onItems) {
                    activateSide(side);
                    contextMenu(onItems)->popup(position);
                });
        connect(display, &FileDisplay::tabCountChanged, this, &MainWindow::updateChrome);
        connect(display, &FileDisplay::tabColorChanged, this, &MainWindow::updateTreeMarks);
        connect(display, &FileDisplay::tabClosed, this, [this, side](FolderTab *tab, int index) {
            m_closedTabs.prepend({side, index, FileDisplay::tabState(tab)});
            while (m_closedTabs.size() > kMaxClosedTabs)
                m_closedTabs.removeLast();
            updateChrome();
        });
        connect(display, &FileDisplay::lastTabCloseRequested, this, [this, side] { closeLastTab(side); });
        connect(display, &FileDisplay::openSelectionRequested, this, &MainWindow::openSelection);
        connect(display, &FileDisplay::findFilesRequested, this, [this, side] {
            activateSide(side);
            findFiles();
        });
        connect(display, &FileDisplay::locationButtonClicked, this,
                [this, side](FolderTab *tab, const QString &id) {
                    activateSide(side);
                    if (id == QLatin1String("other"))
                        showFolderOnOtherSide();
                    else if (id == QLatin1String("swap"))
                        swapFolders();
                    else if (id == QLatin1String("dual"))
                        m_dualAction->trigger();
                    else if (id == QLatin1String("close"))
                        m_displays[side]->closeTab(m_displays[side]->indexOf(tab));
                });
        connect(display, &FileDisplay::remoteRequested, this,
                [this](FolderTab *tab, const QString &uri) { connectToServer(uri, tab); });
        connect(display, &FileDisplay::openFromArchiveRequested, this,
                [this](FolderTab *tab, const QStringList &paths) { openFromArchive(tab, paths); });
        connect(display, &FileDisplay::moveAsRequested, this,
                [this](FolderTab *tab, const QString &path, const QString &folder, const QString &name) {
                    // REN-14: with the questions, progress and Undo of any move.
                    // A collection's members stand for their files, and
                    // what goes into one is added to it.
                    const QStringList files = Collections::resolve({path});
                    if (files.isEmpty())
                        return;
                    if (Collections::isInside(folder)) {
                        addToCollection(folder, files);
                        return;
                    }
                    const QString collection = QFileInfo(path).path();
                    auto *operation = new FileOperation(FileOperation::Kind::Move, files, folder);
                    operation->setTargets({folder});
                    operation->setTargetNames({name == QFileInfo(path).fileName() ? QFileInfo(files.constFirst()).fileName() : name});
                    OperationRunner *runner = startOperation(operation, tab);
                    if (runner && Collections::isInside(collection))
                        connect(runner, &OperationRunner::finished, this, [collection] { Collections::prune(collection); });
                });
        connect(display, &FileDisplay::archiveRenameRequested, this,
                [this](FolderTab *tab, const QList<QPair<QString, QString>> &names) { renameInArchive(tab, names); });
        connect(display, &FileDisplay::viewPictureRequested, this,
                [this](FolderTab *tab, const QString &path) { viewPictures(tab, path); });
        connect(display, &FileDisplay::playSoundRequested, this,
                [this](FolderTab *tab, const QString &path) { playSounds(tab, path); });
        connect(display, &FileDisplay::showTextRequested, this,
                [this](const QString &path) { m_quickShow->open(path, this, false); });
        connect(display, &FileDisplay::tabPathChanged, this,
                [this, side](FolderTab *tab) { sidePathChanged(side, tab); });
        connect(display, &FileDisplay::tabPathChanged, this, &MainWindow::updateChrome);
        connect(display, &FileDisplay::tabPathChanged, this,
                [](FolderTab *tab) {
                    if (!tab->isSprung())
                        FolderHistory::instance()->visit(tab, tab->currentPath());
                });
        connect(display, &FileDisplay::tabStatusChanged, this, &MainWindow::updateChrome);
        connect(display, &FileDisplay::tabRenamed, this,
                [this](const QString &folder, const QList<QPair<QString, QString>> &moves) {
                    // Tabs inside a renamed folder go with it.
                    for (const auto &[from, to] : moves)
                        followRename(folder + '/' + from, folder + '/' + to);
                    // FCMD-15: Undo puts the names back.
                    OperationLog::instance()->record(
                        moves.size() > 1 ? tr("Rename of %n Items", "", int(moves.size())) : tr("Rename"),
                        LoggedStep::renamedIn(folder, moves), {}, false,
                        moves.size() > 1
                            ? tr("Rename %n items in %1", "", int(moves.size())).arg(OperationLog::nameOf(folder))
                            : tr("Rename %1 to %2").arg(moves.first().first, moves.first().second));
                });
        connect(display, &FileDisplay::tabPreviewChanged, this, [this](FolderTab *tab) {
            if (tab == activeTab() && m_quickShow->isVisible() && !tab->previewPath().isEmpty())
                m_quickShow->pane()->showPath(tab->previewPath(), true);
            if (tab == activeTab())
                updatePreview();
        });
        connect(display, &FileDisplay::moveTabRequested, this,
                [this, side](int index) { moveTabToOtherSide(side, index); });
        connect(display, &FileDisplay::splitTabsRequested, this,
                [this, side](int index, bool newWindow) { splitTabs(side, index, newWindow); });
        display->setCanOpenWindows(m_manager);
    }

    // Whichever side the user clicks or moves the keyboard focus into becomes
    // the active one. Clicks are watched as well as focus because the tab bar
    // and location bar buttons don't take focus.
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
        const int side = sideOf(now);
        if (side >= 0)
            activateSide(side);
    });
    qApp->installEventFilter(this);
    connect(MountWatcher::instance(), &MountWatcher::removed, this, [this](const QStringList &points) {
        QStringList names;
        for (const QString &point : points)
            names << QFileInfo(point).fileName();
        sayDrivesGone(points, names);
    });
    // Phones, cameras and network shares are folders in gvfs's one mount,
    // so their going is told by gio rather than the mount table.
    for (const Devices::Device &device : Devices::Watcher::instance()->devices())
        if (device.mounted) {
            m_devicePaths << device.path;
            m_deviceNames.insert(device.path, device.name);
        }
    connect(Devices::Watcher::instance(), &Devices::Watcher::changed, this, [this] {
        QStringList present;
        for (const Devices::Device &device : Devices::Watcher::instance()->devices())
            if (device.mounted)
                present << device.path;
        QStringList gone;
        for (const QString &path : std::as_const(m_devicePaths))
            if (!present.contains(path))
                gone << path;
        QStringList names;
        for (const QString &path : std::as_const(gone))
            names << m_deviceNames.value(path, QFileInfo(path).fileName());
        m_devicePaths = present;
        m_deviceNames.clear();
        for (const Devices::Device &device : Devices::Watcher::instance()->devices())
            if (device.mounted)
                m_deviceNames.insert(device.path, device.name);
        if (!gone.isEmpty())
            sayDrivesGone(gone, names);
    });

    if (m_manager)
        connect(m_manager, &ListerManager::windowsChanged, this, &MainWindow::updateChrome);

    createActions();
    retranslate();
    applyTabOptions(m_manager    ? m_manager->tabOptions()
                    : m_settings ? TabOptions::load(*m_settings)
                                 : TabOptions());
    applyState(state);
    updateRoles();
    noteActiveTab();
    m_ready = true;
}

void MainWindow::applyState(const ListerState &state) {
    if (!state.geometry.isEmpty())
        restoreGeometry(state.geometry);
    setLayout(state.stacked ? Layout::Stacked : Layout::SideBySide);
    // FMT-06: first, so the tabs come back with the format they had.
    for (int side = 0; side < 2; ++side)
        m_displays[side]->setFormatLocked(state.sides[side].formatLocked);
    addStateTabs(state);
    m_active = qBound(0, state.active, 1);
    if (m_displays[m_active]->tabCount() == 0) {
        if (m_displays[1 - m_active]->tabCount() > 0)
            m_active = 1 - m_active;
        else
            m_displays[m_active]->addTab(QDir::homePath());
    }
    showSide(1 - m_active, false);
    m_splitterState = state.splitter;
    if (state.dual) {
        setDual(true);
        if (!state.splitter.isEmpty())
            m_splitter->restoreState(state.splitter);
    }
    // Branches first, so following the tabs adds to them.
    for (int t = 0; t < 3; ++t) {
        if (state.trees[t].width > 0)
            m_trees[t]->setPreferredWidth(state.trees[t].width);
        if (m_options.tree.remember && !state.trees[t].expanded.isEmpty())
            m_trees[t]->setExpanded(state.trees[t].expanded);
    }
    setTreeLocked(state.treeLocked);
    setTreeShown(state.treeShown);
    m_viewerSize = state.viewer.size;
    m_viewerBelow = state.viewer.below;
    m_viewer->setLocked(state.viewer.locked);
    m_layoutName = state.layoutName;
    if (state.navLock && m_dual)
        setNavigationLock(true);
    placeViewer();
    setViewerShown(state.viewer.shown);
    m_utilitySize = state.utility.size;
    if (!state.utility.page.isEmpty())
        m_utility->showPage(state.utility.page);
    setUtilityShown(state.utility.shown);
}

ListerState MainWindow::state() const {
    ListerState s;
    s.geometry = saveGeometry();
    s.dual = m_dual;
    s.stacked = m_layout == Layout::Stacked;
    s.splitter = m_dual ? m_splitter->saveState() : m_splitterState;
    s.active = m_active;
    s.treeShown = m_treeShown;
    s.treeLocked = m_treeLocked;
    s.viewer.shown = m_viewerShown;
    s.viewer.below = m_viewerBelow;
    s.viewer.size = m_viewerShown ? (m_viewerBelow ? m_viewer->height() : m_viewer->width()) : m_viewerSize;
    s.viewer.locked = m_viewer->isLocked();
    s.utility.shown = m_utilityShown;
    s.utility.size = m_utilityShown && m_utility->isVisible() ? m_utility->height() : m_utilitySize;
    s.utility.page = m_utility->currentPage();
    s.layoutName = m_layoutName;
    s.navLock = m_navLock;
    for (int t = 0; t < 3; ++t) {
        // The width it was given, not what a narrow window left it.
        s.trees[t].width = m_trees[t]->sizeHint().width();
        if (m_options.tree.remember)
            s.trees[t].expanded = m_trees[t]->expanded();
        // The tab showing hasn't had its branches put away yet.
        if (m_options.tree.rememberTabs && m_treeTabs[t] && !m_trees[t]->isHidden())
            m_treeTabs[t]->setTreeBranches(m_trees[t]->expanded());
    }
    for (int side = 0; side < 2; ++side) {
        const FileDisplay *display = m_displays[side];
        for (int i = 0; i < display->tabCount(); ++i) {
            ListerState::Tab tab = FileDisplay::tabState(display->tab(i));
            tab.link = m_displays[1 - side]->indexOf(display->tab(i)->linkedTab());
            s.sides[side].tabs << tab;
        }
        s.sides[side].current = qMax(0, display->currentIndex());
        s.sides[side].formatLocked = display->isFormatLocked();
    }
    return s;
}

void MainWindow::addStateTabs(const ListerState &state) {
    int offsets[2];
    for (int side = 0; side < 2; ++side) {
        FileDisplay *display = m_displays[side];
        offsets[side] = display->tabCount();
        for (const ListerState::Tab &tab : state.sides[side].tabs)
            display->restoreTab(tab, display->tabCount());
        if (!state.sides[side].tabs.isEmpty())
            display->setCurrentIndex(offsets[side] +
                                     qBound(0, state.sides[side].current, int(state.sides[side].tabs.size()) - 1));
    }
    const QList<ListerState::Tab> &left = state.sides[0].tabs;
    for (int i = 0; i < left.size(); ++i) {
        FolderTab *right = m_displays[1]->tab(offsets[1] + left.at(i).link);
        if (left.at(i).link >= 0 && right)
            m_displays[0]->tab(offsets[0] + i)->setLinkedTab(right);
    }
}

ListerState MainWindow::tabGroup() const {
    ListerState group = state();
    group.geometry.clear();
    group.splitter.clear();
    return group;
}

void MainWindow::openTabGroup(const ListerState &group, bool replace) {
    if (group.isEmpty())
        return;
    if (replace) {
        // Locked tabs stay: that is what locking them is for.
        for (FileDisplay *display : m_displays)
            for (int i = display->tabCount() - 1; i >= 0; --i)
                if (!display->tab(i)->isLocked()) {
                    FolderTab *tab = display->tab(i);
                    tab->setLinkedTab(nullptr);
                    display->takeTab(i);
                    tab->deleteLater();
                }
    }
    addStateTabs(group);
    if (m_displays[m_active]->tabCount() == 0) {
        if (!m_dual && m_displays[1 - m_active]->tabCount() > 0) {
            // The group only had tabs for the other side, so show that one.
            showSide(m_active, false);
            m_active = 1 - m_active;
            showSide(m_active, true);
        } else {
            m_displays[m_active]->addTab(QDir::homePath());
        }
    }
    if (group.dual && !m_dual)
        setDual(true);
    if (m_dual)
        for (FileDisplay *display : m_displays)
            if (display->tabCount() == 0)
                display->addTab(activeTab()->currentPath());
    updateRoles();
    noteActiveTab();
    if (FolderTab *tab = activeTab())
        tab->setFocus();
}

void MainWindow::toggleLink(int side, int index) {
    FolderTab *tab = m_displays[side]->tab(index);
    if (!tab)
        return;
    if (tab->linkedTab())
        tab->setLinkedTab(nullptr);
    else if (m_dual)
        tab->setLinkedTab(m_displays[1 - side]->currentTab());
}

void MainWindow::openInNewTab() {
    FolderTab *here = activeTab();
    const QString path = here->highlightedFolder();
    if (path.isEmpty()) {
        here->showError(tr("Highlight a folder to open it in a new tab."));
        return;
    }
    FileDisplay *display = m_displays[m_active];
    display->openInNewTab(path, display->currentIndex() + 1)->setFocus();
}

QString MainWindow::askName(const QString &title, const QString &label, const QStringList &taken) {
    bool ok = false;
    const QString name = QInputDialog::getText(this, title, label, QLineEdit::Normal, QString(), &ok).trimmed();
    if (!ok || name.isEmpty())
        return {};
    if (taken.contains(name) &&
        QMessageBox::question(this, title, tr("“%1” already exists. Replace it?").arg(name)) != QMessageBox::Yes)
        return {};
    return name;
}

void MainWindow::saveTabGroupAs() {
    if (!m_settings)
        return;
    const QString name = askName(tr("Save Tab Group"), tr("Name for this set of tabs:"),
                                 SavedSets::tabGroupNames(*m_settings));
    if (!name.isEmpty())
        SavedSets::saveTabGroup(*m_settings, name, tabGroup());
}

void MainWindow::saveLayoutAs() {
    if (!m_settings || !m_manager)
        return;
    const QString name =
        askName(tr("Save Layout"), tr("Name for this set of windows (a / puts it in a folder, as in Work/Photos):"),
                SavedSets::layoutNames(*m_settings));
    if (!name.isEmpty())
        m_manager->saveLayout(name);
}

MainWindow::~MainWindow() {
    qApp->removeEventFilter(this);
    // The manager may still announce changes while this window is going.
    if (m_manager)
        disconnect(m_manager, nullptr, this, nullptr);
}

void MainWindow::setTabOptions(const TabOptions &options) {
    if (m_manager) {
        m_manager->setTabOptions(options);
        return;
    }
    if (m_settings) {
        options.save(*m_settings);
        m_settings->sync();
    }
    applyTabOptions(options);
}

void MainWindow::applyTabOptions(const TabOptions &options) {
    m_options = options;
    // VIEW-16: every list and tree in the window takes up a new text size.
    TextSize::setPercent(options.textSize);
    if (m_textSize != TextSize::percent()) {
        m_textSize = TextSize::percent();
        for (FileDisplay *display : m_displays)
            for (int i = 0; i < display->tabCount(); ++i)
                display->tab(i)->applyTextSize();
        for (FolderTree *tree : m_trees)
            if (tree)
                tree->view()->applyTextSize();
    }
    FolderAliases::setUser(options.aliases);
    if (Labels::all() != options.labels) {
        Labels::setAll(options.labels);
        FileModel::labelsChanged();
    }
    // Before the lists read them.
    ListLook::setCurrent(options.look);
    FileIcons::setRules(options.fileIcons);
    if (m_fileIcons != options.fileIcons) {
        m_fileIcons = options.fileIcons;
        for (QAbstractItemView *view : findChildren<QAbstractItemView *>())
            view->viewport()->update();
    }
    for (FileDisplay *display : m_displays) {
        display->setOptions(options);
        display->setLastTabClosable(options.closeWindowWithLastTab);
    }
    // The bar's favourites show in the tree as a branch of their own.
    QList<Favorite> inTree = options.favorites.items;
    if (!options.favorites.bar.isEmpty())
        inTree.prepend(Favorite::branch(tr("Favourites Bar"), options.favorites.bar));
    // Archives show in the tree only while they open as folders (TREE-09).
    TreeOptions tree = options.tree;
    tree.archives = tree.archives && options.browseArchives;
    for (FolderTree *t : m_trees) {
        t->setOptions(tree, options.filter, inTree);
        t->setDragOpenDelay(options.folderDragOpenMs);
    }
    m_favoritesBar->setFavorites(options.favorites.bar);
    m_favoritesBar->setVisible(options.favoritesBar);
    m_viewer->setWrapText(options.viewerWrap);
    m_viewer->setModelGrid(options.viewerGrid);
    m_quickShow->pane()->setModelGrid(options.viewerGrid);
    m_viewer->setAutoPlay(options.viewerAutoPlay);
    m_viewer->setExclusions(options.viewerExclusions, options.viewerSkipNetwork);
    m_quickShow->pane()->setWrapText(options.viewerWrap);
    m_quickShow->pane()->setAutoPlay(options.viewerAutoPlay);
    m_quickShow->pane()->setExclusions(options.viewerExclusions, options.viewerSkipNetwork);
    ImageFormats::setConverters(ImageFormats::parse(options.imageConverters), options.useImageMagick);
    FolderTab::setBrowseArchives(options.browseArchives);
    FileModel::setAutoFolderSizes(options.autoFolderSizes);
    FileModel::setShowParent(options.parentItem);
    FolderTab::setClickToRename(options.clickToRename);
    FolderTab::setRenameNumbers(options.renameNumbers);
    RenameDelegate::setSuggests(options.renameSuggests);
    FolderTab::setSelectFirst(options.selectFirst);
    FileModel::setNewAtEnd(options.newAtEnd);
    FolderTab::setSingleClickOpens(options.singleClickOpens);
    ListMouse::setOptions(options.mouse);
    for (FileDisplay *display : m_displays)
        for (int i = 0; i < display->tabCount(); ++i)
            display->tab(i)->updateMouse();
    FileModel::setDetailTips(options.detailTips);
    FolderHistory::instance()->setOptions({options.historyRecord, options.historyArchives, options.historySkipTransit});
    OperationLog::instance()->setEnabled(options.logOperations);
    Jobs::instance()->setOnePerDrive(options.onePerDrive);
    Jobs::instance()->setSounds(options.soundWhenDone, options.soundOnProblem);
    Thumbnails::setSaving(options.thumbnailCache);
    Thumbnails::setThumbnailers(options.thumbnailers);
    if (m_look != options.look || m_thumbnailers != options.thumbnailers) {
        m_look = options.look;
        m_thumbnailers = options.thumbnailers;
        for (FileDisplay *display : m_displays)
            for (int i = 0; i < display->tabCount(); ++i)
                display->tab(i)->applyLook();
    }
    Jobs::instance()->setProgressWindows(options.progressWindows);
    OperationLog::instance()->setLimit(options.logLimit);
    updateQuickShowText();
    if (m_imageViewer)
        applyViewerOptions();
    if (Theme *theme = Theme::app())
        theme->setAppearance(Theme::appearanceFromId(options.appearance));
    placeTrees();
    updateOptionActions();
    updateChrome();
    refreshPreferences();
}

void MainWindow::checkDay(const QDate &today) {
    if (today == m_today)
        return;
    m_today = today;
    // What was Today is Yesterday now.
    if (m_options.look.friendlyDates)
        for (FileDisplay *display : m_displays)
            for (int i = 0; i < display->tabCount(); ++i)
                display->tab(i)->model()->datesChanged();
}

void MainWindow::setWindowRole(FileDisplay::Role role, bool locked) {
    if (role == m_windowRole && locked == m_windowLocked)
        return;
    m_windowRole = role;
    m_windowLocked = locked;
    updateRoles();
}

FolderTab *MainWindow::partnerTab() const {
    if (m_dual)
        return m_displays[1 - m_active]->currentTab();
    if (!m_manager)
        return nullptr;
    MainWindow *other = nullptr;
    if (m_manager->sourceWindow() == this)
        other = m_manager->destinationWindow();
    else if (m_manager->destinationWindow() == this)
        other = m_manager->sourceWindow();
    return other && other != this && m_windowRole != FileDisplay::Role::None ? other->activeTab() : nullptr;
}

FolderTab *MainWindow::otherSideTab() {
    if (FolderTab *partner = partnerTab())
        return partner;
    setDual(true);
    return partnerTab();
}

void MainWindow::swapFolders() {
    FolderTab *here = activeTab();
    FolderTab *there = partnerTab();
    if (!here || !there)
        return;
    const QString herePath = here->currentPath();
    const QString therePath = there->currentPath();
    here->openPath(therePath);
    there->openPath(herePath);
}

void MainWindow::showFolderOnOtherSide() {
    FolderTab *here = activeTab();
    if (FolderTab *there = otherSideTab())
        there->openPath(here->currentPath());
}

void MainWindow::openInOtherSide() {
    FolderTab *here = activeTab();
    const QString path = here->highlightedFolder();
    if (path.isEmpty()) {
        here->showError(tr("Highlight a folder to open it on the other side."));
        return;
    }
    if (FolderTab *there = otherSideTab())
        there->openPath(path);
}

double MainWindow::splitRatio() const {
    const QList<int> sizes = m_splitter->sizes();
    const int total = sizes.value(0) + sizes.value(1);
    return total > 0 ? double(sizes.value(0)) / total : 0.5;
}

void MainWindow::setSplitRatio(double first) {
    if (!m_dual)
        return;
    first = qBound(0.1, first, 0.9);
    const QList<int> sizes = m_splitter->sizes();
    int total = sizes.value(0) + sizes.value(1);
    if (total <= 0)
        total = m_layout == Layout::SideBySide ? m_splitter->width() : m_splitter->height();
    const int a = qRound(total * first);
    m_splitter->setSizes({a, total - a});
}

void MainWindow::nameDeleteActions() {
    // The two delete commands swap places when Delete deletes for good.
    m_trash->setText(m_options.useTrash ? tr("Move to Trash") : tr("Delete Permanently…"));
    m_deleteForever->setText(m_options.useTrash ? tr("Delete Permanently…") : tr("Move to Trash"));
}

void MainWindow::updateTextActions() {
    const FolderTab *tab = activeTab();
    const int own = tab ? tab->ownTextSize() : 0;
    const int size = own > 0 ? own : m_options.textSize;
    m_biggerText->setEnabled(size < TextSize::steps().last());
    m_smallerText->setEnabled(size > TextSize::steps().first());
    m_normalText->setEnabled(own > 0 || m_options.textSize != 100);
}

void MainWindow::stepTextSize(int step) {
    FolderTab *tab = activeTab();
    const int own = tab ? tab->ownTextSize() : 0;
    const int size = own > 0 ? own : m_options.textSize;
    const int next = step > 0 ? TextSize::bigger(size) : step < 0 ? TextSize::smaller(size) : 100;
    if (own > 0) {
        // Back to normal is the size everywhere else.
        tab->setOwnTextSize(step == 0 ? 0 : next);
        return;
    }
    TabOptions options = m_options;
    options.textSize = next;
    setTabOptions(options);
}

void MainWindow::updateOptionActions() {
    updateTextActions();
    for (QAction *a : std::as_const(m_dropActions))
        a->setChecked(a->data().toString() == m_options.dropAction);
    m_whenExistsActions.at(int(WhenExistsNames::fromId(m_options.whenExists)))->setChecked(true);
    for (const OptionAction &o : std::as_const(m_optionActions))
        o.action->setChecked(m_options.*(o.field));
    m_showHidden->setChecked(m_options.filter.showHidden);
    m_showFavoritesBar->setChecked(m_options.favoritesBar);
    nameDeleteActions();
    QAction *const positions[] = {m_tabsTop, m_tabsBottom, m_tabsLeft, m_tabsRight};
    positions[int(m_options.position)]->setChecked(true);
    for (QAction *a : m_statusBarMenu->actions())
        a->setChecked(a->data().toString() == m_options.statusBar);
    for (QAction *a : m_locationButtonsMenu->actions())
        a->setChecked(m_options.locationButtons.contains(a->data().toString()));
    m_otherSide->setText(m_options.tabMovesThroughWindow ? tr("Other Side")
                                                         : tr("Other Side") + QStringLiteral("\tTab"));
}

void MainWindow::chooseDualFolder() {
    // LST-05: the folder a new side opens in.
    FolderTab *tab = activeTab();
    const QString start = m_options.dualFolder.isEmpty() ? tab->currentPath()
                                                         : FolderAliases::expand(m_options.dualFolder, QDir::homePath());
    ChooseFolderDialog dialog(tr("Folder for the New Side"), start, tab->currentPath(), folderPicker(), this);
    dialog.setPrompt(tr("Folder the new side opens in:"), tr("Choose"));
    dialog.setCompletionOptions(m_options.completionOptions());
    if (dialog.exec() != QDialog::Accepted || dialog.folder().isEmpty())
        return;
    TabOptions options = m_options;
    options.dualOpens = QStringLiteral("folder");
    options.dualFolder = dialog.folder();
    setTabOptions(options);
}

void MainWindow::makeDefaultFileManager() {
    // NAV-16: folders opened anywhere on the desktop open here.
    QString error;
    // NAV-22: with "Show in folder" starting it while it's closed. CFG-18:
    // an AppImage writes its own launcher entry first, to be the default.
    if (AppImage::installDesktopEntry(&error) &&
        Applications::setDefault(QStringLiteral("cargohatch.desktop"), QStringLiteral("inode/directory"), &error) &&
        Instance::installService(Instance::program(), Instance::argumentsFor(m_settings ? SettingsFile::path(*m_settings)
                                                                                         : QString()),
                                 &error))
        showBriefly(tr("Folders now open in CargoHatch."));
    else
        activeTab()->showError(error);
}

void MainWindow::closeLastTab(int side) {
    if (!m_options.closeWindowWithLastTab)
        return;
    if (!m_dual) {
        close();
        return;
    }
    // In a dual display the side goes away and the other carries on.
    activateSide(1 - side);
    setDual(false);
    m_displays[side]->closeAllTabs();
    if (FolderTab *tab = activeTab())
        tab->setFocus();
}

FolderTab *MainWindow::reopenClosedTab(int i) {
    if (i < 0 || i >= m_closedTabs.size())
        return nullptr;
    const ClosedTab closed = m_closedTabs.takeAt(i);
    // Back on its own side if that side is showing, else on the active one.
    const int side = closed.side >= 0 && closed.side < 2 && !m_displays[closed.side]->isHidden() &&
                             m_displays[closed.side]->tabCount() > 0
                         ? closed.side : m_active;
    FolderTab *tab = m_displays[side]->restoreTab(closed.tab, closed.index);
    activateSide(side);
    tab->setFocus();
    updateChrome();
    return tab;
}

void MainWindow::noteActiveTab() {
    FolderTab *tab = activeTab();
    if (!tab)
        return;
    m_recentTabs.removeIf([tab](const QPointer<FolderTab> &p) { return !p || p == tab; });
    m_recentTabs.prepend(tab);
}

QList<FolderTab *> MainWindow::tabsByRecentUse() const {
    QList<FolderTab *> tabs;
    auto showing = [this](FolderTab *tab) {
        const int side = sideOf(tab);
        return side >= 0 && !m_displays[side]->isHidden();
    };
    for (const QPointer<FolderTab> &tab : m_recentTabs)
        if (tab && showing(tab) && !tabs.contains(tab.data()))
            tabs << tab.data();
    // Tabs never used yet follow, in the order they sit on screen.
    for (FileDisplay *display : m_displays)
        if (!display->isHidden())
            for (int i = 0; i < display->tabCount(); ++i)
                if (!tabs.contains(display->tab(i)))
                    tabs << display->tab(i);
    return tabs;
}

void MainWindow::openTabSwitcher(int step) {
    const QList<FolderTab *> tabs = tabsByRecentUse();
    if (tabs.size() < 2)
        return;
    m_switcherTabs.clear();
    QList<TabSwitcher::Entry> entries;
    for (FolderTab *tab : tabs) {
        m_switcherTabs << tab;
        QString side;
        if (m_dual) {
            const bool first = sideOf(tab) == 0;
            side = m_layout == Layout::SideBySide ? (first ? tr("Left") : tr("Right"))
                                                  : (first ? tr("Top") : tr("Bottom"));
        }
        entries << TabSwitcher::Entry{tab->title(), tab->currentPath(), side};
    }
    // The first step lands on the previous tab, so a quick Ctrl+Tab flips
    // between the last two.
    m_switcher->open(entries, step > 0 ? 1 : int(entries.size()) - 1);
}


void MainWindow::saveSettings() {
    if (!m_settings)
        return;
    m_settings->remove("lister");
    state().save(*m_settings, "lister");
    m_settings->sync();
}

void MainWindow::setDual(bool dual) {
    if (dual == m_dual)
        return;
    m_dual = dual;
    const int other = 1 - m_active;
    if (dual) {
        if (m_displays[other]->tabCount() == 0)
            m_displays[other]->addTab(activeTab()->currentPath());
        showSide(other, true);
        const int extent = m_layout == Layout::SideBySide ? m_splitter->width() : m_splitter->height();
        m_splitter->setSizes({extent / 2, extent / 2});
    } else {
        // The side the user is working in stays; the other keeps its tabs,
        // hidden, for when the dual display comes back.
        m_splitterState = m_splitter->saveState();
        showSide(other, false);
        m_navLock = false;
        m_lockedSide = -1;
        m_lockedRole = FileDisplay::Role::None;
    }
    updateRoles();
    placeTrees();
    if (m_manager)
        m_manager->windowDualChanged(this);
}

void MainWindow::setLayout(Layout layout) {
    m_layout = layout;
    m_splitter->setOrientation(layout == Layout::SideBySide ? Qt::Horizontal : Qt::Vertical);
    if (m_dual) {
        const int extent = layout == Layout::SideBySide ? m_splitter->width() : m_splitter->height();
        m_splitter->setSizes({extent / 2, extent / 2});
    }
    placeTrees();
    m_focusLeft->setText(m_layout == Layout::Stacked ? tr("Top Files") : tr("Left Files"));
    m_focusRight->setText(m_layout == Layout::Stacked ? tr("Bottom Files") : tr("Right Files"));
    updateChrome();
}

void MainWindow::assignRoles(bool dual, int active, int lockedSide, FileDisplay::Role lockedRole, int *source,
                             int *destination) {
    if (!dual) {
        *source = active;
        *destination = -1;
        return;
    }
    if (lockedSide >= 0 && lockedRole == FileDisplay::Role::Source)
        *source = lockedSide;
    else if (lockedSide >= 0 && lockedRole == FileDisplay::Role::Destination)
        *source = 1 - lockedSide;
    else
        *source = active;
    *destination = 1 - *source;
}

void MainWindow::activateSide(int side) {
    if (side < 0 || side > 1 || side == m_active || m_displays[side]->isHidden())
        return;
    m_active = side;
    updateRoles();
    noteActiveTab();
}

void MainWindow::lockActiveSide(FileDisplay::Role role) {
    if (!m_dual) {
        // A single display locks the whole window's role among the windows.
        if (m_manager)
            m_manager->lockWindow(this, role);
        return;
    }
    m_lockedSide = role == FileDisplay::Role::None ? -1 : m_active;
    m_lockedRole = role;
    updateRoles();
}

void MainWindow::moveTabToOtherSide(int fromSide, int index) {
    if (!m_dual || fromSide < 0 || fromSide > 1 || m_displays[fromSide]->tabCount() <= 1)
        return;
    if (FolderTab *moving = m_displays[fromSide]->tab(index))
        moving->setLinkedTab(nullptr); // linked tabs belong on opposite sides
    FolderTab *tab = m_displays[fromSide]->takeTab(index);
    if (!tab)
        return;
    m_displays[1 - fromSide]->insertTab(tab);
    activateSide(1 - fromSide);
    tab->setFocus();
}

void MainWindow::splitTabs(int side, int index, bool newWindow) {
    if (side < 0 || side > 1 || index < 1 || index >= m_displays[side]->tabCount())
        return;
    if (newWindow && !m_manager)
        return;
    FileDisplay *from = m_displays[side];
    // A link pairs tabs on opposite sides. The moving tabs' partners are on
    // the other side, which they're joining or leaving, so no pair would
    // still face each other.
    for (int i = index; i < from->tabCount(); ++i)
        from->tab(i)->setLinkedTab(nullptr);

    if (newWindow) {
        // Saved and opened again, as Duplicate Window does, with the
        // window's other choices (tree, viewer, size) kept.
        ListerState s = state();
        s.dual = false;
        s.active = 0;
        s.sides[0] = {};
        s.sides[1] = {};
        for (int i = index; i < from->tabCount(); ++i)
            s.sides[0].tabs << FileDisplay::tabState(from->tab(i));
        s.sides[0].current = qBound(0, from->currentIndex() - index, int(s.sides[0].tabs.size()) - 1);
        while (from->tabCount() > index)
            from->takeTab(index)->deleteLater();
        m_manager->openWindow(s);
        return;
    }

    FileDisplay *to = m_displays[1 - side];
    const int first = to->tabCount();
    while (from->tabCount() > index)
        to->insertTab(from->takeTab(index));
    to->setCurrentIndex(first);
    // Tabs go in first, so turning the dual display on doesn't add one of
    // its own.
    if (!m_dual) {
        activateSide(side);
        setDual(true);
    }
    activateSide(1 - side);
    if (FolderTab *tab = to->currentTab())
        tab->setFocus();
}

FolderTab *MainWindow::activeTab() const {
    return m_displays[m_active]->currentTab();
}

FolderTab *MainWindow::sourceTab() const {
    // A single window that is the destination takes things from its paired
    // window (IDEA-17).
    if (!m_dual && m_windowRole == FileDisplay::Role::Destination)
        if (FolderTab *partner = partnerTab())
            return partner;
    return m_displays[m_source]->currentTab();
}

FolderTab *MainWindow::destinationTab() const {
    if (m_destination >= 0)
        return m_displays[m_destination]->currentTab();
    // A single window that is the source sends things to its paired window.
    if (m_windowRole == FileDisplay::Role::Source)
        return partnerTab();
    return m_windowRole == FileDisplay::Role::Destination && partnerTab() ? activeTab() : nullptr;
}

int MainWindow::sideOf(const QWidget *widget) const {
    for (int side = 0; side < 2; ++side)
        if (widget && (widget == m_panels[side] || m_panels[side]->isAncestorOf(widget)))
            return side;
    return -1;
}

void MainWindow::updateRoles() {
    assignRoles(m_dual, m_active, m_lockedSide, m_lockedRole, &m_source, &m_destination);
    for (int side = 0; side < 2; ++side) {
        // A single display has no destination, so it shows no role at all.
        // Paired with another window, it shows the window's role instead.
        FileDisplay::Role role = FileDisplay::Role::None;
        bool locked = false;
        if (m_dual) {
            role = side == m_source ? FileDisplay::Role::Source : FileDisplay::Role::Destination;
            locked = side == m_lockedSide;
        } else if (side == m_active) {
            role = m_windowRole;
            locked = m_windowLocked;
        }
        m_displays[side]->setRole(role, locked);
        m_displays[side]->setCanMoveTabs(m_dual);
    }
    updateChrome();
}

void MainWindow::updateChrome() {
    FolderTab *tab = activeTab();
    FolderTab *source = m_displays[m_source]->currentTab();
    if (!tab || !source)
        return;
    setWindowTitle(windowTitleFor(source));
    // LST-24: the lock is noted after the folder's own status.
    auto withLock = [this](const FolderTab *shown) {
        QString text = shown->statusText();
        if (m_navLock && !shown->errorId())
            text += QStringLiteral("  ·  ") +
                    (m_lockOutOfStep ? tr("Navigation Lock, out of step") : tr("Navigation Lock"));
        return text;
    };
    m_status->setText(withLock(tab));
    for (FileDisplay *display : m_displays)
        if (FolderTab *shown = display->currentTab())
            display->setStatusLine(withLock(shown));
    if (tab->errorId() != m_shownError) {
        m_shownError = tab->errorId();
        m_errorTimer->stop();
        if (m_shownError) {
            // An earlier message would cover the error up.
            statusBar()->clearMessage();
            m_errorTimer->start();
        }
    }
    updateStatusBars();
    updateTextActions();
    syncTrees();
    m_showTree->setChecked(m_treeShown);
    m_lockTree->setChecked(m_treeLocked);
    m_lockTree->setEnabled(m_treeShown);
    m_showViewer->setChecked(m_viewerShown);
    m_showUtility->setChecked(m_utilityShown);
    updatePreview();
    m_viewerBeside->setChecked(!m_viewerBelow);
    m_viewerBelowAction->setChecked(m_viewerBelow);
    m_viewerLock->setChecked(m_viewer->isLocked());

    const FileDisplay *display = m_displays[m_active];
    m_closeTab->setEnabled((display->tabCount() > 1 || m_options.closeWindowWithLastTab) && !tab->isLocked());
    m_reopenTab->setEnabled(!m_closedTabs.isEmpty());
    m_closedMenu->setEnabled(!m_closedTabs.isEmpty());
    m_moveTab->setEnabled(m_dual && display->tabCount() > 1);
    m_splitMenu->setEnabled(display->currentIndex() > 0);
    m_splitToWindow->setEnabled(m_manager);
    m_back->setEnabled(tab->history().canGoBack());
    m_forward->setEnabled(tab->history().canGoForward());
    m_up->setEnabled(tab->currentPath() != "/");
    if (m_ejectCheckedFor != tab->currentPath()) {
        m_ejectCheckedFor = tab->currentPath();
        m_ejectMount = Drives::ejectableMount(m_ejectCheckedFor);
    }
    m_ejectDrive->setEnabled(!m_ejectMount.isEmpty() ||
                             Devices::Watcher::instance()->deviceFor(tab->currentPath()).mounted);
    m_nextTab->setEnabled(display->tabCount() > 1);
    m_previousTab->setEnabled(display->tabCount() > 1);
    const int allTabs = display->tabCount() + (m_dual ? m_displays[1 - m_active]->tabCount() : 0);
    m_switchTab->setEnabled(allTabs > 1);
    m_switchTabBack->setEnabled(allTabs > 1);
    m_tabList->setEnabled(display->tabCount() > 1);
    m_otherSide->setEnabled(m_dual);
    m_navLockAction->setChecked(m_navLock);
    m_goPaired->setEnabled(!FolderPairs::partnerOf(m_options.folderPairs, tab->currentPath()).isEmpty());
    m_pairWithOther->setEnabled(m_dual);
    const bool selected = tab->selectedCount() > 0;
    const bool items = tab->itemCount() > 0;
    for (QAction *a : {m_cut, m_copy, m_duplicate, m_duplicateDated, m_trash, m_deleteForever})
        a->setEnabled(selected);
    for (QAction *a : {m_moveIntoNew, m_moveIntoDated})
        a->setEnabled(selected && !tab->isInArchive());
    m_extractMenu->setEnabled(selected);
    m_createArchive->setEnabled(selected && !tab->isInArchive());
    m_convertPictures->setEnabled(selected && !tab->isInArchive());
    m_splitFile->setEnabled(selected && !tab->isInArchive());
    m_joinFiles->setEnabled(selected && !tab->isInArchive());
    m_checksums->setEnabled(selected && !tab->isInArchive());
    m_openWith->setEnabled(selected);
    m_extractToOther->setEnabled(m_dual);
    updateTransferActions();
    m_rename->setEnabled(items);
    m_renameSeveral->setEnabled(selected);
    m_labelMenu->setEnabled(selected && !tab->isInArchive());
    m_editComment->setEnabled(selected && !tab->isInArchive());
    for (QAction *a : {m_selectAll, m_selectFiles, m_selectFolders, m_selectEmpty, m_invertSelection, m_selectMatching,
                       m_selectByFilter})
        a->setEnabled(items);
    for (QAction *a : std::as_const(m_selectExtremes))
        a->setEnabled(items);
    for (QAction *a : std::as_const(m_selectSimilar))
        a->setEnabled(selected);
    for (QAction *a : {m_hideSelected, m_hideUnselected})
        a->setEnabled(selected);
    m_unhide->setEnabled(!tab->bannerText().isEmpty() && !tab->showsEverything());
    m_showEverything->setChecked(tab->showsEverything());
    for (QAction *a : {m_selectMissing, m_selectShared, m_selectNewer})
        a->setEnabled(items && partnerTab());
    for (QAction *a : {m_selectNone, m_firstSelected, m_nextSelected, m_previousSelected, m_lastSelected})
        a->setEnabled(selected);
    const ViewFormat::Mode mode = tab->format().mode;
    m_modeActions.at(int(mode))->setChecked(true);
    m_columnsMenu->setEnabled(mode == ViewFormat::Mode::Details || mode == ViewFormat::Mode::Power);
    m_tabHome->setEnabled(!tab->homePath().isEmpty() && tab->homePath() != tab->currentPath());
    m_makeHome->setEnabled(tab->homePath() != tab->currentPath());
    m_linkTab->setText(tab->linkedTab() ? tr("Unlink from Other Side") : tr("Link with Other Side's Current Tab"));
    m_linkTab->setEnabled(m_dual || tab->linkedTab());
    m_open->setEnabled(selected);
    m_swapFolders->setEnabled(partnerTab());
    for (QAction *a : {m_evenSplit, m_widenSide, m_narrowSide})
        a->setEnabled(m_dual);
    if (m_manager) {
        m_reopenWindow->setEnabled(!m_manager->closedWindows().isEmpty());
        m_closedWindowsMenu->setEnabled(!m_manager->closedWindows().isEmpty());
    }

    m_dualAction->setChecked(m_dual);
    (m_layout == Layout::SideBySide ? m_sideBySide : m_stacked)->setChecked(true);
    // A single window paired with another can be locked into its role too.
    m_lockMenu->setEnabled(m_dual || m_windowRole != FileDisplay::Role::None);
    const bool locked = m_dual ? m_lockedSide >= 0 : m_windowLocked;
    const FileDisplay::Role lockedRole = m_dual ? m_lockedRole : m_windowRole;
    if (!locked)
        m_unlock->setChecked(true);
    else
        (lockedRole == FileDisplay::Role::Source ? m_lockSource : m_lockDestination)->setChecked(true);
}

void MainWindow::updateTransferActions() {
    // These act on the source, which a lock can make the other side, or the
    // paired window.
    FolderTab *source = sourceTab();
    for (QAction *a : {m_copyToOther, m_moveToOther, m_moveOrCopy, m_copyTo, m_moveTo})
        a->setEnabled(source && source->selectedCount() > 0);
    m_makeLinkMenu->setEnabled(source && source->selectedCount() > 0 && !source->isInArchive());
    for (QAction *a : {m_linkSymbolic, m_linkRelative, m_linkHard})
        a->setEnabled(destinationTab());
    const bool here = source == activeTab();
    if (here) {
        m_copyToOther->setText(tr("Copy to Other Side"));
        m_moveToOther->setText(tr("Move to Other Side"));
        m_moveOrCopy->setText(tr("Move or Copy to Other Side"));
        m_copyTo->setText(tr("Copy To…"));
        m_moveTo->setText(tr("Move To…"));
    } else if (m_dual) {
        m_copyToOther->setText(tr("Copy from Source Side"));
        m_moveToOther->setText(tr("Move from Source Side"));
        m_moveOrCopy->setText(tr("Move or Copy from Source Side"));
        m_copyTo->setText(tr("Copy from Source Side To…"));
        m_moveTo->setText(tr("Move from Source Side To…"));
    } else {
        m_copyToOther->setText(tr("Copy from Source Window"));
        m_moveToOther->setText(tr("Move from Source Window"));
        m_moveOrCopy->setText(tr("Move or Copy from Source Window"));
        m_copyTo->setText(tr("Copy from Source Window To…"));
        m_moveTo->setText(tr("Move from Source Window To…"));
    }
    // What is selected here is what the paired destination window would
    // copy.
    if (!m_dual && m_windowRole == FileDisplay::Role::Source && m_manager)
        if (MainWindow *other = m_manager->destinationWindow(); other && other != this && !other->m_dual)
            other->updateTransferActions();
}

void MainWindow::setErrorTimeout(int ms) {
    m_errorTimer->setInterval(ms);
}

// Whether `event` is the start of the user doing something in a window, before
// anything has come of it. A key or button press itself won't do: those are
// offered to a widget's parents too, after the widget may have shown an error.
static bool startsUserAction(QObject *watched, QEvent *event) {
    if (event->type() == QEvent::MouseButtonPress)
        return watched->isWindowType();
    if (event->type() != QEvent::ShortcutOverride)
        return false;
    switch (static_cast<QKeyEvent *>(event)->key()) {
    case Qt::Key_Control:
    case Qt::Key_Shift:
    case Qt::Key_Alt:
    case Qt::Key_AltGr:
    case Qt::Key_Meta:
        return false;
    default:
        return true;
    }
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event) {
    if (startsUserAction(watched, event)) {
        const bool here = watched->isWidgetType() ? static_cast<QWidget *>(watched)->window() == this
                                                  : watched == windowHandle();
        if (FolderTab *tab = here ? activeTab() : nullptr)
            tab->clearError();
    }
    // Only in a menu: a key with Shift in it is a command of its own.
    if ((event->type() == QEvent::MouseButtonRelease || event->type() == QEvent::KeyPress) &&
        qobject_cast<QMenu *>(watched)) {
        m_shiftInMenu = static_cast<QInputEvent *>(event)->modifiers() & Qt::ShiftModifier;
        if (m_shiftInMenu)
            QTimer::singleShot(0, this, [this] { m_shiftInMenu = false; });
    }
    if (!watched->isWidgetType())
        return QMainWindow::eventFilter(watched, event);
    auto *widget = static_cast<QWidget *>(watched);
    // CFG-26: Shift+F1 in this window's own dialogs and other windows, where
    // its menu keys don't reach.
    if (event->type() == QEvent::KeyPress && widget->window() != this && widget->window() != m_guideWindow &&
        !qobject_cast<GuideWindow *>(widget->window())) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_F1 && (key->modifiers() & ~Qt::KeypadModifier) == Qt::ShiftModifier) {
            bool ours = false;
            for (QWidget *w = widget->window()->parentWidget(); w && !ours; w = w->parentWidget())
                ours = w == this;
            if (ours) {
                helpHere(widget);
                return true;
            }
        }
    }
    if (widget->window() != this)
        return QMainWindow::eventFilter(watched, event);
    if (event->type() == QEvent::Resize && (widget == m_outer || widget == m_panels[0] || widget == m_panels[1]))
        QTimer::singleShot(0, this, &MainWindow::regrowTrees);

    if (event->type() == QEvent::KeyRelease && m_switcher->isVisible() &&
        static_cast<QKeyEvent *>(event)->key() == Qt::Key_Control) {
        // Ctrl was let go before the switcher had the keyboard.
        m_switcher->commit();
        return true;
    }
    if (event->type() == QEvent::MouseButtonDblClick && widget == m_splitter->handle(1)) {
        setSplitRatio(0.5);
        return true;
    }
    if (event->type() == QEvent::MouseButtonPress) {
        const int side = sideOf(widget);
        if (side >= 0)
            activateSide(side);
        // NAV-14: the mouse's side buttons, anywhere in the window.
        const Qt::MouseButton button = static_cast<QMouseEvent *>(event)->button();
        if (button == Qt::BackButton || button == Qt::ForwardButton) {
            if (button == Qt::BackButton)
                activeTab()->goBack();
            else
                activeTab()->goForward();
            return true;
        }
    } else if (event->type() == QEvent::Wheel && m_options.shiftWheelHistory && sideOf(widget) >= 0 &&
               (static_cast<QWheelEvent *>(event)->modifiers() & ~Qt::KeypadModifier) == Qt::ShiftModifier) {
        // A notch at a time; touchpads send many small steps.
        auto *wheel = static_cast<QWheelEvent *>(event);
        m_wheelHistory += wheel->angleDelta().y() != 0 ? wheel->angleDelta().y() : wheel->angleDelta().x();
        while (qAbs(m_wheelHistory) >= 120) {
            if (m_wheelHistory > 0) {
                activeTab()->goBack();
                m_wheelHistory -= 120;
            } else {
                activeTab()->goForward();
                m_wheelHistory += 120;
            }
        }
        return true;
    } else if (event->type() == QEvent::Wheel && sideOf(widget) >= 0 &&
               (static_cast<QWheelEvent *>(event)->modifiers() & ~Qt::KeypadModifier) == Qt::ShiftModifier) {
        // VIEW-27: Shift and the wheel scroll the list sideways, as in
        // browsers, where there's more to see beside it.
        FolderTab *tab = m_displays[sideOf(widget)]->currentTab();
        QAbstractItemView *view = tab ? tab->fileView() : nullptr;
        auto *wheel = static_cast<QWheelEvent *>(event);
        if (view && view->isAncestorOf(widget) && wheel->angleDelta().x() == 0 &&
            view->horizontalScrollBar()->maximum() > view->horizontalScrollBar()->minimum()) {
            // Turned on its side, and without Shift, which would make the
            // bar move a page at a time.
            const auto swap = [](QPoint p) { return QPoint(p.y(), p.x()); };
            QWheelEvent sideways(wheel->position(), wheel->globalPosition(), swap(wheel->pixelDelta()),
                                 swap(wheel->angleDelta()), wheel->buttons(), Qt::NoModifier, wheel->phase(),
                                 wheel->inverted(), wheel->source());
            QCoreApplication::sendEvent(view->horizontalScrollBar(), &sideways);
            return true;
        }
    } else if (event->type() == QEvent::Wheel && sideOf(widget) >= 0 &&
               (static_cast<QWheelEvent *>(event)->modifiers() & ~Qt::KeypadModifier) == Qt::ControlModifier) {
        // VIEW-08: over thumbnails it's the pictures.
        if (FolderTab *tab = m_displays[sideOf(widget)]->currentTab();
            tab && tab->format().mode == ViewFormat::Mode::Thumbnails && widget == tab->fileView()->viewport()) {
            m_wheelThumbs += static_cast<QWheelEvent *>(event)->angleDelta().y();
            int size = tab->thumbnailSize();
            for (; qAbs(m_wheelThumbs) >= 120; m_wheelThumbs -= m_wheelThumbs > 0 ? 120 : -120)
                size = m_wheelThumbs > 0 ? ThumbDelegate::bigger(size) : ThumbDelegate::smaller(size);
            tab->setThumbnailSize(size);
            return true;
        }
        // VIEW-16: Ctrl+wheel makes the text bigger or smaller, a notch at a
        // time.
        m_wheelText += static_cast<QWheelEvent *>(event)->angleDelta().y();
        // FMT-01: a tab with a text size of its own, over its list.
        FolderTab *shown = m_displays[sideOf(widget)]->currentTab();
        FolderTab *own = shown && shown->ownTextSize() > 0 && shown->isAncestorOf(widget) ? shown : nullptr;
        int size = own ? own->ownTextSize() : m_options.textSize;
        for (; qAbs(m_wheelText) >= 120; m_wheelText -= m_wheelText > 0 ? 120 : -120)
            size = m_wheelText > 0 ? TextSize::bigger(size) : TextSize::smaller(size);
        if (own) {
            own->setOwnTextSize(size);
        } else if (size != m_options.textSize) {
            TabOptions options = m_options;
            options.textSize = size;
            setTabOptions(options);
        }
        return true;
    } else if (event->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Space &&
               (static_cast<QKeyEvent *>(event)->modifiers() & ~Qt::KeypadModifier) == Qt::NoModifier &&
               m_options.quickShowOnSpace && qobject_cast<QAbstractItemView *>(widget) &&
               !qobject_cast<FolderTreeView *>(widget) && sideOf(widget) >= 0) {
        // VWR-05. A held Space repeats; only the first press opens it.
        if (static_cast<QKeyEvent *>(event)->isAutoRepeat() || quickShow(true))
            return true;
    } else if (event->type() == QEvent::KeyPress) {
        auto *key = static_cast<QKeyEvent *>(event);
        const bool tab = key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab;
        const Qt::KeyboardModifiers modifiers = key->modifiers() & ~Qt::KeypadModifier;
        const bool plain = modifiers == Qt::NoModifier || (key->key() == Qt::Key_Backtab && modifiers == Qt::ShiftModifier);
        if (tab && plain && m_options.tabMovesThroughWindow) {
            // LST-33: Tab goes through the trees, file lists and viewer
            // pane, from any of them, rather than every button.
            const QList<QWidget *> parts = focusParts();
            const bool inPart = std::any_of(parts.cbegin(), parts.cend(), [widget](QWidget *part) {
                return part == widget || part->isAncestorOf(widget);
            });
            // The viewer's text keeps Tab out of it only when read-only,
            // which it is; a field being typed in keeps its own Tab.
            if (inPart && !qobject_cast<QLineEdit *>(widget)) {
                cycleFocus(key->key() == Qt::Key_Backtab ? -1 : 1);
                return true;
            }
        } else if (tab && key->modifiers() == Qt::NoModifier && m_dual && !qobject_cast<FolderTreeView *>(widget) &&
                   qobject_cast<QAbstractItemView *>(widget)) {
            // Tab in a file list jumps to the other side's list, the usual
            // dual-pane habit, instead of walking through every button.
            const int side = sideOf(widget);
            if (side >= 0) {
                m_displays[1 - side]->currentTab()->setFocus(Qt::TabFocusReason);
                return true;
            }
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::rememberFormats() {
    for (FileDisplay *display : m_displays)
        display->rememberFormats();
}

void MainWindow::closeEvent(QCloseEvent *event) {
    // ARC-18: closing the last window ends CargoHatch, and with it the
    // saving back into archives. Not when quitting (asked already) or when
    // the session ends.
    if (m_manager && !m_manager->isQuitting() && m_manager->windows() == QList<MainWindow *>{this} && !mayQuit()) {
        event->ignore();
        return;
    }
    rememberFormats();
    m_closing = true;
    if (m_manager)
        m_manager->windowClosing(this);
    else
        saveSettings();
    QMainWindow::closeEvent(event);
}

void MainWindow::changeEvent(QEvent *event) {
    if (event->type() == QEvent::LanguageChange)
        retranslate();
    else if (event->type() == QEvent::ActivationChange && isActiveWindow() && m_manager)
        m_manager->windowActivated(this);
    QMainWindow::changeEvent(event);
}

void MainWindow::setViewerBelow(bool below) {
    if (below == m_viewerBelow)
        return;
    // A width doesn't make a good height, so the new way starts afresh.
    m_viewerSize = 0;
    m_viewerBelow = below;
    placeViewer();
    updateChrome();
}

void MainWindow::showEvent(QShowEvent *event) {
    QMainWindow::showEvent(event);
    // Once laid out at its own size, the first time: the panel's height
    // was set against the size the window had before.
    if (!m_utilityPlaced) {
        m_utilityPlaced = true;
        QTimer::singleShot(0, this, &MainWindow::placeUtility);
    }
}

void MainWindow::placeViewer() {
    m_viewSplit->setOrientation(m_viewerBelow ? Qt::Vertical : Qt::Horizontal);
    if (!m_viewerShown)
        return;
    int total = m_viewerBelow ? m_viewSplit->height() : m_viewSplit->width();
    // Before the window is first laid out, the splitter has no size yet.
    if (!m_viewSplit->isVisible() || total < 300)
        total = m_viewerBelow ? height() - 100 : width();
    const int wanted = m_viewerSize > 0 ? m_viewerSize : (m_viewerBelow ? total * 2 / 5 : total / 3);
    const int pane = qBound(m_viewerBelow ? 120 : 160, wanted, qMax(160, total - 200));
    m_viewSplit->setSizes({qMax(0, total - pane), pane});
}

void MainWindow::updatePreview() {
    updateTags();
    followList();
    if (!m_viewerShown || m_closing || m_viewer->isLocked())
        return;
    FolderTab *tab = activeTab();
    const QString path = tab ? tab->previewPath() : QString();
    if (path.isEmpty() && m_options.viewerKeepLast)
        return;
    m_viewer->showPath(path);
}

bool MainWindow::quickShow(bool byKey) {
    FolderTab *tab = activeTab();
    const QString path = tab ? tab->previewPath() : QString();
    if (path.isEmpty())
        return false;
    m_quickShow->open(path, this, byKey);
    return true;
}

ImageViewer *MainWindow::imageViewer() const {
    return m_imageViewer;
}

bool MainWindow::viewPictures(FolderTab *tab, const QString &chosen) {
    if (!tab)
        tab = activeTab();
    if (!tab)
        return false;
    const QString path = chosen.isEmpty() ? tab->previewPath() : chosen;
    // Several pictures selected: those; otherwise all the list's.
    QStringList paths = tab->picturePaths(true);
    if (paths.size() < 2 || (!path.isEmpty() && !paths.contains(path)))
        paths = tab->picturePaths(false);
    const int index = path.isEmpty() ? 0 : int(paths.indexOf(path));
    if (paths.isEmpty() || index < 0) {
        tab->showError(path.isEmpty() || paths.isEmpty() ? tr("There are no pictures here.")
                                                         : tr("%1 isn't a picture.").arg(QFileInfo(path).fileName()));
        return false;
    }
    if (!m_imageViewer) {
        // Its own window, kept for next time; it floats over this one.
        m_imageViewer = new ImageViewer(this);
        applyViewerOptions();
        m_imageViewer->setCollectionFiller([this](QMenu *menu) {
            fillCollectionMenu(menu, [this](const QString &folder) { collectMarked(folder); }, false);
        });
        connect(m_imageViewer, &ImageViewer::pictureChanged, this, &MainWindow::followViewer);
        connect(m_imageViewer, &ImageViewer::linkedChanged, this, [this](bool on) {
            TabOptions options = m_options;
            options.viewerLinked = on;
            setTabOptions(options);
            if (on && !m_imageViewer->path().isEmpty())
                followViewer(m_imageViewer->path());
        });
        connect(m_imageViewer, &ImageViewer::selectMarkedWanted, this, &MainWindow::selectMarked);
        connect(m_imageViewer, &ImageViewer::saveRequested, this, &MainWindow::savePicture);
        connect(m_imageViewer, &ImageViewer::panelsChanged, this, [this](bool info, bool histogram) {
            TabOptions options = m_options;
            options.viewerInfo = info;
            options.viewerHistogram = histogram;
            setTabOptions(options);
        });
        connect(m_imageViewer, &ImageViewer::slidesChanged, this, [this](const ImageViewer::Slides &slides) {
            TabOptions options = m_options;
            options.slideSeconds = slides.seconds;
            options.slidesRandom = slides.random;
            options.slidesRepeat = slides.repeat;
            options.slidesFade = slides.fade;
            setTabOptions(options);
        });
        connect(m_imageViewer, &ImageViewer::enlargeChanged, this, [this](bool on) {
            TabOptions options = m_options;
            options.imageViewerEnlarge = on;
            setTabOptions(options);
        });
    }
    m_viewedTab = tab;
    m_followed = tab == activeTab() ? tab->previewPath() : QString();
    m_imageViewer->open(paths, index);
    m_imageViewer->show();
    m_imageViewer->raise();
    m_imageViewer->activateWindow();
    return true;
}

void MainWindow::savePicture(const QString &path, const ImageConvert::Options &options, const QString &target) {
    // Where nothing may be changed, neither may its pictures; a copy
    // somewhere else is fine.
    FolderTab *from = m_viewedTab && m_viewedTab->window() == this ? m_viewedTab.data() : nullptr;
    if (from && QFileInfo(target).absolutePath() == from->currentPath() && from->refuseIfReadOnly()) {
        m_imageViewer->savingDone(path, false);
        QMessageBox::warning(m_imageViewer, tr("Save"), tr("The tab this picture is in is read-only, so it can't be saved there."));
        return;
    }
    // A collection's picture is saved where it is.
    const QString real = Collections::resolve({path}).value(0, path);
    const QFileInfo to(target == path ? real : target);
    // A job like any other, so Undo puts the old picture back.
    auto *operation = new FileOperation(FileOperation::Kind::Convert, {real}, to.absolutePath());
    operation->setConversion(options);
    operation->setTargetNames({to.fileName()});
    OperationRunner *runner = startOperation(operation, activeTab());
    connect(runner, &OperationRunner::finished, m_imageViewer, [viewer = m_imageViewer, path](FileOperation *op) {
        viewer->savingDone(path, op->errors().isEmpty() && !op->isCancelled());
    });
}

void MainWindow::followViewer(const QString &path) {
    // Opened from this tab, unless it has gone.
    FolderTab *tab = m_viewedTab && m_viewedTab->window() == this ? m_viewedTab.data() : activeTab();
    if (!m_options.viewerLinked || !tab)
        return;
    tab->showItem(path);
    m_followed = tab == activeTab() ? tab->previewPath() : QString();
}

void MainWindow::followList() {
    FolderTab *tab = activeTab();
    if (!m_options.viewerLinked || !m_imageViewer || !m_imageViewer->isVisible() || m_closing || !tab ||
        m_imageViewer->isSlideshow())
        return;
    const QString path = tab->previewPath();
    // Only when the cursor has moved: the viewer may be showing something
    // that isn't in this list.
    if (path.isEmpty() || path == m_followed)
        return;
    m_followed = path;
    m_viewedTab = tab;
    if (path == m_imageViewer->path())
        return;
    if (const int at = int(m_imageViewer->paths().indexOf(path)); at >= 0) {
        m_imageViewer->goTo(at);
        return;
    }
    const QStringList pictures = tab->picturePaths(false);
    if (const int at = int(pictures.indexOf(path)); at >= 0)
        m_imageViewer->open(pictures, at);
}

void MainWindow::collectMarked(const QString &folder) {
    // Some may have been deleted since by something else.
    QStringList there;
    for (const QString &path : m_imageViewer->marked())
        if (Archives::isInside(path) || QFileInfo::exists(path))
            there << path;
    if (there.isEmpty()) {
        activeTab()->showError(tr("The marked pictures aren't there any more."));
        return;
    }
    addToCollection(folder, there);
}

void MainWindow::selectMarked() {
    FolderTab *tab = activeTab();
    const QStringList list = m_imageViewer->marked();
    const QSet<QString> marked(list.cbegin(), list.cend());
    const int found = tab->selectPaths(marked);
    if (found == 0)
        tab->showError(tr("None of the marked pictures are in this list."));
    else if (found < marked.size())
        showBriefly(tr("%1 of the %2 marked pictures are in this list.").arg(found).arg(marked.size()));
}

void MainWindow::applyViewerOptions() {
    m_imageViewer->setEnlarge(m_options.imageViewerEnlarge);
    m_imageViewer->setLinked(m_options.viewerLinked);
    ImageViewer::Mouse mouse;
    mouse.wheelSteps = m_options.viewerWheelSteps;
    mouse.edgeClicks = m_options.viewerEdgeClicks;
    mouse.doubleClick = ImageViewer::clickFromId(m_options.viewerDoubleClick, mouse.doubleClick);
    mouse.middleClick = ImageViewer::clickFromId(m_options.viewerMiddleClick, mouse.middleClick);
    m_imageViewer->setMouse(mouse);
    m_imageViewer->setPanels(m_options.viewerInfo, m_options.viewerHistogram);
    m_imageViewer->setSlides({m_options.slideSeconds, m_options.slidesRandom, m_options.slidesRepeat, m_options.slidesFade});
}

bool MainWindow::playSounds(FolderTab *tab, const QString &chosen) {
    if (!tab)
        tab = activeTab();
    if (!tab)
        return false;
    if (tab->isInArchive()) {
        tab->showError(tr("Sounds inside an archive can't be played. Extract them first."));
        return false;
    }
    const QString path = chosen.isEmpty() ? tab->previewPath() : chosen;
    QStringList paths = tab->soundPaths(true);
    if (paths.size() < 2 || !paths.contains(path))
        paths = tab->soundPaths(false);
    const int index = path.isEmpty() ? 0 : int(paths.indexOf(path));
    if (paths.isEmpty() || index < 0) {
        tab->showError(path.isEmpty() || paths.isEmpty() ? tr("There are no sound files here.")
                                                         : tr("%1 isn't a sound file.").arg(QFileInfo(path).fileName()));
        return false;
    }
    if (!m_soundPlayer) {
        m_soundPlayer = new SoundPlayer(this);
        m_soundPlayer->setVolume(m_options.soundVolume);
        connect(m_soundPlayer, &SoundPlayer::volumeChanged, this, [this](int percent) {
            TabOptions options = m_options;
            options.soundVolume = percent;
            setTabOptions(options);
        });
    }
    // A collection's members are links to the sounds themselves.
    m_soundPlayer->open(paths, index);
    m_soundPlayer->show();
    m_soundPlayer->raise();
    m_soundPlayer->activateWindow();
    return true;
}

bool MainWindow::showSlides() {
    if (!viewPictures())
        return false;
    m_imageViewer->startSlideshow();
    return true;
}

void MainWindow::updateQuickShowText() {
    // The key shows in the menu only when it does this.
    m_quickShowAction->setText(m_options.quickShowOnSpace ? tr("QuickShow") + QStringLiteral("\tSpace")
                                                          : tr("QuickShow"));
}

void MainWindow::focusTree() {
    setTreeShown(true);
    for (int t : {m_active, 2})
        if (!m_trees[t]->isHidden())
            m_trees[t]->setFocus();
}

void MainWindow::updateStatusBars() {
    const bool sides = m_options.statusBar == QLatin1String("sides");
    const bool off = m_options.statusBar == QLatin1String("off");
    for (FileDisplay *display : m_displays)
        display->setStatusLineShown(sides);
    // An error is the status text, so it needs the window's bar when the
    // bar is off.
    const FolderTab *tab = activeTab();
    const bool error = tab && tab->errorId() && tab->errorId() == m_shownError;
    const bool message = !statusBar()->currentMessage().isEmpty();
    // A message takes the bar's place while it shows; the bar hides its
    // text for it, so it mustn't be shown again here.
    m_status->setVisible(!message && !sides && (!off || error));
    statusBar()->setVisible(!(sides || off) || message || (off && error));
}

void MainWindow::setNavigationLock(bool on) {
    if (on && !m_dual)
        turnOnDual();
    m_navLock = on && m_dual;
    m_lockOutOfStep = false;
    if (m_navLock)
        for (int s = 0; s < 2; ++s)
            if (const FolderTab *tab = m_displays[s]->currentTab())
                m_lockBase[s] = tab->currentPath();
    updateChrome();
}

QString MainWindow::lockedPath(QString *movedBase, QString *otherBase, const QString &to) {
    auto parent = [](const QString &path) {
        const int slash = path.lastIndexOf('/');
        return slash <= 0 ? QStringLiteral("/") : path.left(slash);
    };
    auto contains = [](const QString &folder, const QString &path) {
        return path == folder || folder == QLatin1String("/") || path.startsWith(folder + '/');
    };
    // Going above the folder the lock started from takes both sides up.
    while (!contains(*movedBase, to)) {
        *movedBase = parent(*movedBase);
        *otherBase = parent(*otherBase);
    }
    const QString rest = to.mid(*movedBase == QLatin1String("/") ? 1 : movedBase->size() + 1);
    if (rest.isEmpty())
        return *otherBase;
    return *otherBase == QLatin1String("/") ? '/' + rest : *otherBase + '/' + rest;
}

void MainWindow::sidePathChanged(int side, FolderTab *tab) {
    // COPY-20: only looking, with files held; it comes round again if they
    // are dropped there.
    if (tab != m_displays[side]->currentTab() || tab->isSprung())
        return;
    const QString previous = m_lastPath[side];
    m_lastPath[side] = tab->currentPath();
    if (m_lockFollowing || !m_ready || previous == tab->currentPath())
        return;
    if (m_navLock && m_dual) {
        followLock(side);
        return;
    }
    // LST-25: coming into a pair from outside it shows the partner, if
    // the pair says to.
    const QList<FolderPairs::Pair> &pairs = m_options.folderPairs;
    int which = -1;
    const QString partner = FolderPairs::partnerOf(pairs, tab->currentPath(), &which);
    if (partner.isEmpty() || !pairs.at(which).automatic)
        return;
    int before = -1;
    if (!previous.isEmpty() && !FolderPairs::partnerOf(pairs, previous, &before).isEmpty() && before == which)
        return;
    const FolderPairs::Pair pair = pairs.at(which);
    if (!m_dual && !pair.turnsOnDual)
        return;
    if (showOnOtherSide(side, partner) && pair.locks)
        setNavigationLock(true);
}

void MainWindow::followLock(int side) {
    FolderTab *moved = m_displays[side]->currentTab();
    FolderTab *other = m_displays[1 - side]->currentTab();
    if (!moved || !other)
        return;
    const QString target = lockedPath(&m_lockBase[side], &m_lockBase[1 - side], moved->currentPath());
    if (target == other->currentPath()) {
        m_lockOutOfStep = false;
        return;
    }
    QString problem;
    if (!NetworkPlaces::isFolder(target, NetworkPlaces::kVisitMs))
        problem = tr("The other side has no folder “%1”, so it stayed where it was.")
                      .arg(QDir(m_lockBase[1 - side]).relativeFilePath(target));
    else if (other->lock() == FolderTab::Lock::Locked || other->lock() == FolderTab::Lock::Reuse)
        problem = tr("The other side's tab is locked to its folder, so it stayed where it was.");
    if (problem.isEmpty()) {
        m_lockFollowing = true;
        const bool followed = other->openPath(target);
        m_lockFollowing = false;
        m_lastPath[1 - side] = other->currentPath();
        m_lockOutOfStep = !followed;
        return;
    }
    m_lockOutOfStep = true;
    moved->showError(problem);
}

bool MainWindow::showOnOtherSide(int side, const QString &folder) {
    FolderTab *here = m_displays[side]->currentTab();
    if (!NetworkPlaces::isFolder(folder, NetworkPlaces::kVisitMs)) {
        if (here)
            here->showError(tr("The paired folder, “%1”, isn't there.").arg(FolderAliases::shorten(folder)));
        return false;
    }
    m_lockFollowing = true;
    if (!m_dual) {
        // The side being worked in stays active.
        activateSide(side);
        setDual(true);
    }
    FileDisplay *display = m_displays[1 - side];
    FolderTab *tab = display->currentTab();
    if (!tab) {
        display->addTab(folder);
    } else if (tab->currentPath() != folder) {
        if (tab->lock() == FolderTab::Lock::Locked || tab->lock() == FolderTab::Lock::Reuse)
            display->addTab(folder);
        else
            tab->openPath(folder);
    }
    m_lockFollowing = false;
    if (FolderTab *shown = display->currentTab())
        m_lastPath[1 - side] = shown->currentPath();
    updateChrome();
    return true;
}

bool MainWindow::showPairedFolder() {
    FolderTab *tab = activeTab();
    const QString partner = FolderPairs::partnerOf(m_options.folderPairs, tab->currentPath());
    if (partner.isEmpty()) {
        tab->showError(tr("This folder isn't paired with another."));
        return false;
    }
    return showOnOtherSide(m_active, partner);
}

void MainWindow::pairWithOtherSide() {
    const FolderTab *here = activeTab();
    const FolderTab *there = m_dual ? m_displays[1 - m_active]->currentTab() : nullptr;
    if (!here || !there)
        return;
    FolderPairs::Pair pair;
    pair.folder = FolderAliases::shorten(here->currentPath());
    pair.partner = FolderAliases::shorten(there->currentPath());
    pair.automatic = true;
    FolderPairEditDialog dialog(tr("Add Paired Folders"), pair, folderPicker(), this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    TabOptions options = m_options;
    options.folderPairs << dialog.pair();
    setTabOptions(options);
}

void MainWindow::editFolderPairs() {
    FolderPairsDialog dialog(m_options.folderPairs, folderPicker(), this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    TabOptions options = m_options;
    options.folderPairs = dialog.pairs();
    setTabOptions(options);
}

void MainWindow::turnOnDual() {
    if (m_dual)
        return;
    const int side = 1 - m_active;
    FileDisplay *display = m_displays[side];
    const FolderTab *here = activeTab();
    const QString herePath = here ? here->currentPath() : QDir::homePath();
    // Shows `folder` in the side's current tab, or a new one beside it if
    // that tab is locked to its folder.
    auto show = [display](const QString &folder) {
        FolderTab *tab = display->currentTab();
        if (!tab || tab->lock() == FolderTab::Lock::Locked || tab->lock() == FolderTab::Lock::Reuse)
            display->addTab(folder);
        else
            tab->openPath(folder);
    };
    QString problem;
    const QString &opens = m_options.dualOpens;
    if (opens == QLatin1String("same") && display->tabCount() > 0) {
        show(herePath);
    } else if (opens == QLatin1String("folder")) {
        const QString folder = FolderAliases::expand(m_options.dualFolder, QDir::homePath());
        if (!m_options.dualFolder.isEmpty() && QFileInfo(folder).isDir()) {
            if (display->tabCount() == 0)
                display->addTab(folder);
            else
                show(folder);
        } else {
            problem = tr("The folder set for the new side, “%1”, isn't there.").arg(m_options.dualFolder);
        }
    } else if (opens == QLatin1String("group")) {
        const ListerState group = m_settings && !m_options.dualGroup.isEmpty() &&
                                          SavedSets::hasTabGroup(*m_settings, m_options.dualGroup)
                                      ? SavedSets::loadTabGroup(*m_settings, m_options.dualGroup)
                                      : ListerState();
        // The group's tabs from the side it was using, or its other side's.
        const ListerState::Side &from = group.sides[group.active].tabs.isEmpty() ? group.sides[1 - group.active]
                                                                                 : group.sides[group.active];
        if (!from.tabs.isEmpty()) {
            // Locked tabs stay, as when a group is opened from the Tabs menu.
            for (int i = display->tabCount() - 1; i >= 0; --i)
                if (!display->tab(i)->isLocked()) {
                    FolderTab *tab = display->tab(i);
                    tab->setLinkedTab(nullptr);
                    display->takeTab(i);
                    tab->deleteLater();
                }
            const int first = display->tabCount();
            for (const ListerState::Tab &tab : from.tabs)
                display->restoreTab(tab, display->tabCount());
            display->setCurrentIndex(first + qBound(0, from.current, int(from.tabs.size()) - 1));
        } else {
            problem = tr("There's no tab group called “%1” for the new side.").arg(m_options.dualGroup);
        }
    }
    setDual(true);
    if (m_options.dualNewSource) {
        activateSide(side);
        if (FolderTab *tab = m_displays[side]->currentTab())
            tab->setFocus();
    }
    if (!problem.isEmpty())
        activeTab()->showError(problem);
}

void MainWindow::setLayoutName(const QString &name) {
    m_layoutName = name;
    updateChrome();
}

QString MainWindow::windowTitleFor(const FolderTab *source) const {
    QString folder = source->title();
    if (m_options.windowTitle == QLatin1String("path")) {
        // The home folder is written ~, as the shell does.
        // NET-15: a share by its name.
        folder = QDir::toNativeSeparators(Devices::shownPath(source->currentPath()));
        const QString home = QDir::homePath();
        if (folder == home || folder.startsWith(home + '/'))
            folder = '~' + folder.mid(home.size());
    }
    QStringList parts;
    if (m_options.titleShowsLayout && !m_layoutName.isEmpty())
        parts << m_layoutName;
    parts << folder << QApplication::applicationDisplayName();
    return parts.join(QStringLiteral(" — "));
}

bool MainWindow::focusPart(Part part) {
    switch (part) {
    case Part::LeftFiles:
    case Part::RightFiles: {
        // Right is the second side: below it, when the sides are stacked.
        const int side = part == Part::LeftFiles ? 0 : 1;
        if (side == 1 && !m_dual)
            setDual(true);
        FolderTab *tab = m_displays[side]->currentTab();
        if (!tab)
            return false;
        activateSide(side);
        tab->setFocus(Qt::OtherFocusReason);
        return true;
    }
    case Part::Tree:
        focusTree();
        return true;
    case Part::Location:
        if (FolderTab *tab = activeTab()) {
            tab->editPath();
            return true;
        }
        return false;
    case Part::Viewer:
        setViewerShown(true);
        m_viewer->takeFocus();
        return true;
    }
    return false;
}

QList<QWidget *> MainWindow::focusParts() const {
    QList<QWidget *> parts;
    auto add = [&parts](QWidget *widget) {
        if (widget && widget->isVisibleTo(widget->window()))
            parts << widget;
    };
    add(m_trees[2]);
    for (int side = 0; side < (m_dual ? 2 : 1); ++side) {
        const int s = m_dual ? side : m_active;
        add(m_trees[s]);
        if (FolderTab *tab = m_displays[s]->currentTab())
            add(tab);
    }
    if (m_viewerShown)
        add(m_viewer);
    return parts;
}

void MainWindow::cycleFocus(int step) {
    const QList<QWidget *> parts = focusParts();
    if (parts.isEmpty())
        return;
    const QWidget *focus = QApplication::focusWidget();
    int at = -1;
    for (int i = 0; i < parts.size(); ++i)
        if (focus && (parts.at(i) == focus || parts.at(i)->isAncestorOf(focus)))
            at = i;
    const int next = at < 0 ? 0 : (at + step + int(parts.size())) % int(parts.size());
    QWidget *part = parts.at(next);
    const int side = sideOf(part);
    if (side >= 0)
        activateSide(side);
    if (part == m_viewer)
        m_viewer->takeFocus();
    else
        part->setFocus(step < 0 ? Qt::BacktabFocusReason : Qt::TabFocusReason);
}

void MainWindow::editImageConverters(QWidget *over) {
    ImageConvertersDialog dialog(m_options.imageConverters, m_options.useImageMagick, over ? over : this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    TabOptions options = m_options;
    options.imageConverters = dialog.lines();
    options.useImageMagick = dialog.useImageMagick();
    setTabOptions(options);
    // What's on show may read differently now.
    if (m_viewerShown)
        m_viewer->showPath(m_viewer->path(), true);
}

void MainWindow::editViewerExclusions(QWidget *over) {
    ViewerExclusionsDialog dialog(m_options.viewerExclusions, m_options.viewerSkipNetwork,
                                  activeTab() ? activeTab()->currentPath() : QString(), over ? over : this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    TabOptions options = m_options;
    options.viewerExclusions = dialog.patterns();
    options.viewerSkipNetwork = dialog.network();
    setTabOptions(options);
}

void MainWindow::editTabSizes(QWidget *over) {
    TabSizeDialog dialog(m_options.sizing, over ? over : this);
    const TabOptions before = m_options;
    // Only this window previews; OK sends the choice to every window.
    connect(&dialog, &TabSizeDialog::changed, this, [this, before](const TabSizing &sizing) {
        TabOptions preview = before;
        preview.sizing = sizing;
        applyTabOptions(preview);
    });
    const bool ok = dialog.exec() == QDialog::Accepted;
    applyTabOptions(before);
    if (!ok)
        return;
    TabOptions options = before;
    options.sizing = dialog.sizing();
    setTabOptions(options);
}

void MainWindow::editLabels(QWidget *over) {
    LabelsDialog dialog(m_options.labels, over ? over : this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    TabOptions options = m_options;
    options.labels = dialog.labels();
    setTabOptions(options);
}

void MainWindow::editTabColors(QWidget *over) {
    TabColorsDialog dialog(m_options.colorRules, activeTab() ? activeTab()->currentPath() : QString(),
                           over ? over : this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    TabOptions options = m_options;
    options.colorRules = dialog.rules();
    setTabOptions(options);
}

void MainWindow::editTreeOptions() {
    TreeOptionsDialog dialog(m_options.tree, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    TabOptions options = m_options;
    options.tree = dialog.options();
    setTabOptions(options);
}

FolderPicker *MainWindow::folderPicker() const {
    static PortalFolderPicker portal;
    return m_picker ? m_picker : &portal;
}

void MainWindow::addAlias() {
    const QString path = activeTab()->currentPath();
    QStringList taken;
    for (const FolderAliases::Alias &a : m_options.aliases)
        taken << a.name;
    AliasEditDialog dialog(tr("Add Alias"), {FolderAliases::suggestName(path), path}, taken, folderPicker(), this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    TabOptions options = m_options;
    options.aliases << dialog.alias();
    setTabOptions(options);
    showBriefly(tr("Type ~%1 in a path to come here.").arg(dialog.alias().name));
}

void MainWindow::editAliases() {
    AliasDialog dialog(m_options.aliases, folderPicker(), this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    TabOptions options = m_options;
    options.aliases = dialog.aliases();
    setTabOptions(options);
}

void MainWindow::showUpdates() {
    if (!m_settings)
        return;
    auto *dialog = findChild<Updates::Dialog *>();
    if (!dialog) {
        dialog = new Updates::Dialog(m_settings, this);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
    }
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
}

void MainWindow::showAbout() {
    AboutDialog(this).exec();
}

GuideWindow *MainWindow::showGuide(const QString &heading) {
    // Like the shortcuts, it stays open beside the window.
    if (!m_guideWindow) {
        m_guideWindow = new GuideWindow(this);
        m_guideWindow->setAttribute(Qt::WA_DeleteOnClose);
    }
    m_guideWindow->show();
    m_guideWindow->raise();
    m_guideWindow->activateWindow();
    if (!heading.isEmpty())
        m_guideWindow->showHeading(heading);
    return m_guideWindow;
}

GuideWindow *MainWindow::helpHere(QWidget *widget) {
    if (!widget)
        widget = QApplication::focusWidget();
    if (!widget || widget->window() == m_guideWindow)
        widget = this;
    const QString heading = HelpHere::headingFor(widget);
    QWidget *top = widget->window();
    // A window that blocks the others lets only its own windows open.
    if (top != this && top->isModal()) {
        auto *guide = new GuideWindow(top);
        guide->setAttribute(Qt::WA_DeleteOnClose);
        guide->show();
        if (!heading.isEmpty())
            guide->showHeading(heading);
        return guide;
    }
    return showGuide(heading);
}

HelpSearch *MainWindow::searchHelp() {
    if (!m_helpSearch) {
        m_helpSearch = new HelpSearch(this);
        connect(m_helpSearch, &HelpSearch::commandChosen, this, [](QAction *action) {
            // Once the box is gone, so the command acts on the window.
            QPointer<QAction> run = action;
            QTimer::singleShot(0, run, [run] {
                if (run && run->isEnabled())
                    run->trigger();
            });
        });
        connect(m_helpSearch, &HelpSearch::sectionChosen, this, [this](const QString &heading) { showGuide(heading); });
    }
    m_helpSearch->open(HelpSearch::commands(menuBar()) + HelpSearch::sections(GuideWindow::markdown()));
    return m_helpSearch;
}

void MainWindow::showShortcuts() {
    // It stays open beside the window, so the keys can be tried.
    if (!m_shortcutsDialog) {
        m_shortcutsDialog = new ShortcutsDialog(menuBar(), this);
        m_shortcutsDialog->setAttribute(Qt::WA_DeleteOnClose);
    }
    m_shortcutsDialog->show();
    m_shortcutsDialog->raise();
    m_shortcutsDialog->activateWindow();
}

ArchiveOptions MainWindow::lastArchiveOptions() const {
    return m_settings ? ArchiveDialog::load(*m_settings) : ArchiveOptions();
}

bool MainWindow::openWith(const Applications::App &app, const QStringList &files) {
    QString error;
    if (!Applications::launch(app, Collections::resolve(files), &error)) {
        activeTab()->showError(error);
        return false;
    }
    return true;
}

bool MainWindow::chooseApplication(const std::function<void(OpenWithDialog *)> &dialogReady) {
    FolderTab *tab = activeTab();
    QStringList files;
    if (tab->isInArchive())
        files = tab->selectedFilePaths();
    else
        for (const QString &path : tab->selectedPaths())
            if (QFileInfo(path).isFile())
                files << path;
    if (files.isEmpty()) {
        tab->showError(tr("Select the files to open."));
        return false;
    }
    // The files' one type, or empty when they're of several.
    QString type;
    const QMimeDatabase mimes;
    for (const QString &file : std::as_const(files)) {
        const QString t = mimes.mimeTypeForFile(file).name();
        type = type.isNull() || type == t ? t : QStringLiteral("");
    }
    OpenWithDialog dialog(files, type, this);
    if (dialogReady)
        QTimer::singleShot(0, &dialog, [&dialog, &dialogReady] { dialogReady(&dialog); });
    if (dialog.exec() != QDialog::Accepted || !dialog.chosen().isValid())
        return false;
    if (dialog.makeDefault()) {
        QString error;
        if (!Applications::setDefault(dialog.chosen().id, type, &error))
            tab->showError(error);
    }
    if (tab->isInArchive())
        return openFromArchive(tab, files, dialog.chosen()) != nullptr;
    return openWith(dialog.chosen(), files);
}

bool MainWindow::goToLinkTarget() {
    FolderTab *tab = activeTab();
    const QStringList paths = tab->selectedPaths();
    const QFileInfo link(paths.value(0));
    if (paths.size() != 1 || !link.isSymLink()) {
        tab->showError(tr("Select a link to go to what it points to."));
        return false;
    }
    const QString target = link.symLinkTarget();
    if (!QFileInfo::exists(target)) {
        tab->showError(tr("The link points to %1, which isn't there.").arg(target));
        return false;
    }
    return tab->reveal(target);
}

TrashDialog *MainWindow::showTrash(bool empty) {
    // One window, brought back if it's open already.
    auto *dialog = findChild<TrashDialog *>();
    if (dialog) {
        dialog->reload();
    } else {
        dialog = new TrashDialog(this);
        // Items put back here are picked out.
        connect(dialog, &TrashDialog::restored, this, [this](const QStringList &paths) {
            FolderTab *tab = activeTab();
            QStringList names;
            for (const QString &path : paths)
                if (QFileInfo(path).path() == tab->currentPath())
                    names << QFileInfo(path).fileName();
            if (!names.isEmpty())
                tab->selectNew(names);
        });
    }
    dialog->show();
    dialog->raise();
    if (empty)
        dialog->emptyTrash();
    return dialog;
}

ChecksumDialog *MainWindow::showChecksums() {
    FolderTab *tab = activeTab();
    if (tab->isInArchive()) {
        tab->showError(tr("Checksums are worked out for files on the drive; extract them first."));
        return nullptr;
    }
    QStringList files;
    for (const QString &path : tab->selectedPaths())
        if (QFileInfo(path).isFile())
            files << path;
    if (files.isEmpty()) {
        tab->showError(tr("Select the files to work out checksums for."));
        return nullptr;
    }
    auto *dialog = new ChecksumDialog(files, this);
    dialog->show();
    return dialog;
}

TypeSummaryDialog *MainWindow::showTypeSummary() {
    FolderTab *tab = activeTab();
    QStringList paths = tab->selectedPaths();
    if (paths.isEmpty() && tab->isInArchive()) {
        // An archive's own path is that of a file, not of what's in it.
        for (int row = 0; row < tab->model()->itemCount(); ++row)
            if (tab->model()->entry(row).isItem())
                paths << tab->model()->filePath(row);
    } else if (paths.isEmpty()) {
        paths = {tab->currentPath()};
    }
    auto *dialog = new TypeSummaryDialog(paths, this);
    dialog->show();
    return dialog;
}

ListingDialog *MainWindow::showListing() {
    const FolderTab *tab = activeTab();
    // An archive's folders aren't places to save in.
    const QString saveIn = tab->isInArchive() ? QDir::homePath() : tab->currentPath();
    auto *dialog = new ListingDialog(tab->listing(false), tab->listing(true), saveIn, m_settings, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->show();
    return dialog;
}

void MainWindow::addUpFolders() {
    FolderTab *tab = activeTab();
    QStringList names;
    FileModel *model = tab->model();
    for (const QString &path : tab->selectedPaths()) {
        const int row = model->rowOf(tab->itemName(path));
        if (row >= 0 && model->entry(row).isDir)
            names << model->entry(row).name;
    }
    model->addUpFolders(names);
    if (!tab->model()->isAddingUp())
        tab->showError(tr("There are no folders here to add up."));
}

PropertiesDialog *MainWindow::showProperties(QStringList paths) {
    if (paths.isEmpty()) {
        paths = activeTab()->selectedPaths();
        if (paths.isEmpty())
            paths = {activeTab()->currentPath()};
    }
    // A window of its own, not blocking the list, so several can be open.
    auto *dialog = new PropertiesDialog(paths, this);
    dialog->show();
    return dialog;
}

void MainWindow::editGlobalFilters(QWidget *over) {
    GlobalFilterDialog dialog(m_options.filter, over ? over : this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    TabOptions options = m_options;
    options.filter = dialog.filter();
    setTabOptions(options);
}

void MainWindow::selectByFilter() {
    FolderTab *tab = activeTab();
    QList<FilterWorkDialog::Item> items;
    for (int row = 0; row < tab->proxy()->rowCount(); ++row) {
        const int at = tab->proxy()->mapToSource(tab->proxy()->index(row, 0)).row();
        if (!tab->model()->entry(at).isParent)
            items << FilterWorkDialog::Item{tab->model()->entry(at), tab->model()->filePath(at)};
    }
    SelectFilterDialog dialog(items, m_settings, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    using Action = SelectFilterDialog::Action;
    const QStringList matched = dialog.matched();
    QStringList now;
    for (const auto &item : tab->selectedItems())
        now << item.first;
    tab->rememberSelection();
    switch (dialog.action()) {
    case Action::SelectOnly:
        tab->selectNames(matched);
        break;
    case Action::Select:
        tab->selectNames(now + matched);
        break;
    case Action::Deselect: {
        const QSet<QString> out(matched.cbegin(), matched.cend());
        now.removeIf([&out](const QString &name) { return out.contains(name); });
        tab->selectNames(now);
        break;
    }
    case Action::Hide:
        tab->hideNames(matched);
        break;
    case Action::ShowOnly: {
        const QSet<QString> keep(matched.cbegin(), matched.cend());
        QStringList others;
        for (const auto &item : std::as_const(items))
            if (!keep.contains(item.entry.name))
                others << item.entry.name;
        tab->hideNames(others);
        break;
    }
    case Action::Count:
        break;
    }
}

QStringList MainWindow::savedSelections() const {
    QStringList names;
    if (!m_settings)
        return names;
    m_settings->beginGroup("selections");
    for (const QString &key : m_settings->childKeys())
        names << QUrl::fromPercentEncoding(key.toLatin1());
    m_settings->endGroup();
    std::sort(names.begin(), names.end(),
              [](const QString &a, const QString &b) { return QString::localeAwareCompare(a, b) < 0; });
    return names;
}

bool MainWindow::saveSelection(const QString &name) {
    QStringList names;
    for (const auto &item : activeTab()->selectedItems())
        names << item.first;
    if (names.isEmpty()) {
        activeTab()->showError(tr("Select the items to remember first."));
        return false;
    }
    if (!m_settings || name.trimmed().isEmpty())
        return false;
    m_settings->setValue("selections/" + QString::fromLatin1(QUrl::toPercentEncoding(name.trimmed())), names);
    m_settings->sync();
    return true;
}

bool MainWindow::restoreSelection(const QString &name) {
    if (!m_settings)
        return false;
    FolderTab *tab = activeTab();
    const QStringList names =
        m_settings->value("selections/" + QString::fromLatin1(QUrl::toPercentEncoding(name))).toStringList();
    QStringList here;
    for (const QString &item : names)
        if (const int row = tab->model()->rowOf(item);
            row >= 0 && tab->proxy()->mapFromSource(tab->model()->index(row, 0)).isValid())
            here << item;
    if (here.isEmpty()) {
        tab->showError(tr("None of the items in “%1” are here.").arg(name));
        return false;
    }
    tab->rememberSelection();
    tab->selectNames(here);
    if (here.size() < names.size())
        showBriefly(tr("%1 of the %n items in “%2” are here.", "", int(names.size())).arg(here.size()).arg(name));
    return true;
}

void MainWindow::removeSelection(const QString &name) {
    if (m_settings)
        m_settings->remove("selections/" + QString::fromLatin1(QUrl::toPercentEncoding(name)));
}

void MainWindow::fillSavedSelections() {
    m_savedSelections->clear();
    const QStringList names = savedSelections();
    const auto title = [](QString name) { return name.replace('&', "&&"); };
    for (const QString &name : names)
        m_savedSelections->addAction(title(name), this, [this, name] { restoreSelection(name); });
    if (!names.isEmpty())
        m_savedSelections->addSeparator();
    m_savedSelections
        ->addAction(tr("Save Selection…"), this,
                    [this] {
                        const QString name = askName(tr("Save Selection"), tr("Name:"), savedSelections());
                        if (!name.isEmpty())
                            saveSelection(name);
                    })
        ->setEnabled(activeTab()->selectedCount() > 0);
    if (!names.isEmpty()) {
        QMenu *remove = m_savedSelections->addMenu(tr("Delete"));
        for (const QString &name : names)
            remove->addAction(title(name), this, [this, name] { removeSelection(name); });
    }
}

void MainWindow::fillTypeFilterMenu() {
    m_typeFilterMenu->clear();
    FolderTab *tab = activeTab();
    // A label goes by its name now.
    const auto filterNow = [](const FolderTab *of) {
        QStringList types;
        for (const QString &type : of->typeFilter())
            types << (type.startsWith(QLatin1String("label:")) && type.size() > 6 ? "label:" + Labels::nameNow(type.mid(6)) : type);
        return types;
    };
    const QStringList now = filterNow(tab);
    QAction *all = m_typeFilterMenu->addAction(tr("All Files"), this, [tab = QPointer(tab)] {
        if (tab)
            tab->setTypeFilter({});
    });
    all->setCheckable(true);
    all->setChecked(now.isEmpty());
    // FILT-09: the labels here come first.
    QHash<QString, int> labels;
    int labelled = 0;
    for (int row = 0; row < tab->model()->itemCount(); ++row) {
        const FileEntry &e = tab->model()->entry(row);
        if (e.isParent || e.notes.labels.isEmpty() || tab->proxy()->isHidden(row))
            continue;
        ++labelled;
        for (const QString &label : Labels::namesNow(e.notes.labels))
            ++labels[label];
    }
    // What's here to choose from, and how many of each.
    QHash<QString, int> kinds;
    QMap<QString, int> extensions;
    for (int row = 0; row < tab->model()->itemCount(); ++row) {
        const FileEntry &e = tab->model()->entry(row);
        if (e.isDir || e.isParent || tab->proxy()->isHidden(row))
            continue;
        ++extensions[e.extension().toLower()];
    }
    for (int row = 0; row < tab->model()->itemCount(); ++row) {
        const FileEntry &e = tab->model()->entry(row);
        if (e.isDir || e.isParent || tab->proxy()->isHidden(row))
            continue;
        for (const QString &id : FileTypes::ids())
            kinds[id] += FileTypes::matches(id, e.mimeName);
    }
    // Several can be ticked; unticking the last shows everything again.
    const auto add = [&](const QString &type, const QString &title, int count) {
        QAction *a = m_typeFilterMenu->addAction(tr("%1 (%2)").arg(QString(title).replace('&', "&&")).arg(count));
        a->setCheckable(true);
        a->setChecked(now.contains(type));
        connect(a, &QAction::triggered, this, [tab = QPointer(tab), type, filterNow](bool on) {
            if (!tab)
                return;
            QStringList types = filterNow(tab);
            types.removeAll(type);
            if (on)
                types << type;
            tab->setTypeFilter(types);
        });
    };
    m_typeFilterMenu->addSeparator();
    for (const QString &type : now)
        if (type.startsWith(QLatin1String("label:")) && type.size() > 6 && !labels.contains(Labels::nameNow(type.mid(6))))
            labels[type.mid(6)] = 0;
    if (labelled || now.contains("label:"))
        add("label:", tr("With Any Label"), labelled);
    QStringList labelNames = labels.keys();
    std::sort(labelNames.begin(), labelNames.end(), [](const QString &a, const QString &b) {
        const int x = Labels::place(a), y = Labels::place(b);
        return x != y ? x < y : a.localeAwareCompare(b) < 0;
    });
    for (const QString &label : std::as_const(labelNames)) {
        add("label:" + label, label, labels.value(label));
        m_typeFilterMenu->actions().constLast()->setIcon(Labels::icon(label));
    }
    m_typeFilterMenu->addSeparator();
    for (const QString &id : FileTypes::ids())
        if (kinds.value(id) || now.contains("type:" + id))
            add("type:" + id, FileTypes::title(id), kinds.value(id));
    for (const QString &type : now)
        if (type.startsWith(QLatin1String("ext:")) && !extensions.contains(type.mid(4)))
            extensions[type.mid(4)] = 0;
    m_typeFilterMenu->addSeparator();
    // The commonest, so a folder of everything doesn't fill the screen.
    QList<QPair<int, QString>> byCount;
    for (auto it = extensions.cbegin(); it != extensions.cend(); ++it)
        byCount << qMakePair(now.contains("ext:" + it.key()) ? INT_MAX : it.value(), it.key());
    std::stable_sort(byCount.begin(), byCount.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    byCount = byCount.mid(0, 20);
    std::sort(byCount.begin(), byCount.end(), [](const auto &a, const auto &b) { return a.second < b.second; });
    for (const auto &[count, extension] : std::as_const(byCount))
        add("ext:" + extension, extension.isEmpty() ? tr("No extension") : "." + extension, extensions.value(extension));
}

void MainWindow::selectMatching() {
    FolderTab *tab = activeTab();
    SelectPatternDialog dialog(m_options.selectPatterns, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const SelectPattern pattern = dialog.pattern();
    if (tab->selectMatching(pattern) == 0)
        tab->showError(tr("Nothing here matches %1.").arg(pattern.text));
    TabOptions options = m_options;
    options.selectPatterns.removeAll(pattern.text);
    options.selectPatterns.prepend(pattern.text);
    while (options.selectPatterns.size() > 10)
        options.selectPatterns.removeLast();
    setTabOptions(options);
}
