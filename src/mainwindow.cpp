#include "mainwindow.h"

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

// Choices for switching to a tab files are dragged over (TAB-17), in
// milliseconds.
static constexpr int kDragSwitchTimes[] = {0, 400, 700, 1500};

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
        connect(display, &FileDisplay::contextMenuRequested, this,
                [this, side](FolderTab *, const QPoint &position, bool onItems) {
                    activateSide(side);
                    contextMenu(onItems)->popup(position);
                });
        connect(display, &FileDisplay::tabCountChanged, this, &MainWindow::updateChrome);
        connect(display, &FileDisplay::tabClosed, this, [this, side](FolderTab *tab, int index) {
            m_closedTabs.prepend({side, index, FileDisplay::tabState(tab)});
            while (m_closedTabs.size() > kMaxClosedTabs)
                m_closedTabs.removeLast();
            updateChrome();
        });
        connect(display, &FileDisplay::lastTabCloseRequested, this, [this, side] { closeLastTab(side); });
        connect(display, &FileDisplay::openSelectionRequested, this, &MainWindow::openSelection);
        connect(display, &FileDisplay::remoteRequested, this,
                [this](FolderTab *tab, const QString &uri) { connectToServer(uri, tab); });
        connect(display, &FileDisplay::openFromArchiveRequested, this,
                [this](FolderTab *tab, const QStringList &paths) { openFromArchive(tab, paths); });
        connect(display, &FileDisplay::archiveRenameRequested, this,
                [this](FolderTab *tab, const QList<QPair<QString, QString>> &names) { renameInArchive(tab, names); });
        connect(display, &FileDisplay::viewPictureRequested, this,
                [this](FolderTab *tab, const QString &path) { viewPictures(tab, path); });
        connect(display, &FileDisplay::tabPathChanged, this,
                [this, side](FolderTab *tab) { sidePathChanged(side, tab); });
        connect(display, &FileDisplay::tabPathChanged, this, &MainWindow::updateChrome);
        connect(display, &FileDisplay::tabPathChanged, this,
                [](FolderTab *tab) { FolderHistory::instance()->visit(tab, tab->currentPath()); });
        connect(display, &FileDisplay::tabStatusChanged, this, &MainWindow::updateChrome);
        connect(display, &FileDisplay::tabRenamed, this,
                [this](const QString &folder, const QList<QPair<QString, QString>> &moves) {
                    // Tabs inside a renamed folder go with it.
                    for (const auto &[from, to] : moves)
                        followRename(folder + '/' + from, folder + '/' + to);
                    // FCMD-15: Undo puts the names back.
                    OperationLog::instance()->record(
                        moves.size() > 1 ? tr("Rename of %n Items", "", int(moves.size())) : tr("Rename"),
                        {LoggedStep::renamed(folder, moves)});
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
    connect(MountWatcher::instance(), &MountWatcher::removed, this, &MainWindow::closeTabsOn);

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
        s.trees[t].width = m_trees[t]->isVisible() ? m_trees[t]->width() : m_trees[t]->sizeHint().width();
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

void MainWindow::fillColumnsMenu() {
    m_columnsMenu->clear();
    FolderTab *tab = activeTab();
    const ViewFormat format = tab->format();
    for (int c = 0; c < Columns::count(); ++c) {
        QAction *a = m_columnsMenu->addAction(Columns::title(Column(c)));
        a->setCheckable(true);
        a->setChecked(format.hasColumn(Column(c)));
        a->setEnabled(Column(c) != Column::Name);
        connect(a, &QAction::triggered, this, [tab, c](bool on) { tab->setColumnVisible(Column(c), on); });
    }
    m_columnsMenu->addSeparator();
    connect(m_columnsMenu->addAction(tr("Size All Columns to Fit")), &QAction::triggered, tab,
            &FolderTab::sizeColumnsToFit);
}

void MainWindow::fillSortMenu() {
    m_sortMenu->clear();
    FolderTab *tab = activeTab();
    const ViewFormat format = tab->format();
    auto *columns = new QActionGroup(m_sortMenu);
    for (int c = 0; c < Columns::count(); ++c) {
        QAction *a = m_sortMenu->addAction(Columns::title(Column(c)));
        a->setCheckable(true);
        a->setChecked(format.sortColumn == Column(c));
        columns->addAction(a);
        connect(a, &QAction::triggered, this, [tab, c] {
            tab->sortBy(Column(c), Columns::sortsDescendingFirst(Column(c)));
        });
    }
    m_sortMenu->addSeparator();
    QAction *reverse = m_sortMenu->addAction(tr("Reverse Order"));
    reverse->setCheckable(true);
    reverse->setChecked(format.reverse);
    connect(reverse, &QAction::triggered, this, [tab](bool on) { tab->sortBy(tab->format().sortColumn, on); });

    m_sortMenu->addSeparator();
    auto *orders = new QActionGroup(m_sortMenu);
    const std::pair<ViewFormat::FolderOrder, QString> folderOrders[] = {
        {ViewFormat::FolderOrder::FoldersFirst, tr("Folders First")},
        {ViewFormat::FolderOrder::FilesFirst, tr("Files First")},
        {ViewFormat::FolderOrder::Mixed, tr("Folders and Files Mixed")},
    };
    for (const auto &[order, text] : folderOrders) {
        QAction *a = m_sortMenu->addAction(text);
        a->setCheckable(true);
        a->setChecked(format.folderOrder == order);
        orders->addAction(a);
        connect(a, &QAction::triggered, this, [tab, order] { tab->setFolderOrder(order); });
    }

    // These apply to every tab.
    m_sortMenu->addSeparator();
    const std::pair<bool TabOptions::*, QString> global[] = {
        {&TabOptions::foldersAlphabetical, tr("Keep Folders in Name Order")},
        {&TabOptions::naturalSort, tr("Sort Numbers by Value (2 before 10)")},
        {&TabOptions::wordSort, tr("Ignore Hyphens and Apostrophes")},
        {&TabOptions::extensionsSeparately, tr("Sort Names Before Extensions")},
        {&TabOptions::newAtEnd, tr("Put New Items at the End")},
    };
    for (const auto &[field, text] : global) {
        QAction *a = m_sortMenu->addAction(text);
        a->setCheckable(true);
        a->setChecked(m_options.*field);
        connect(a, &QAction::triggered, this, [this, field](bool on) {
            TabOptions options = m_options;
            options.*field = on;
            setTabOptions(options);
        });
    }
}

void MainWindow::fillTabGroupMenus() {
    for (QMenu *menu : {m_openGroupMenu, m_addGroupMenu, m_deleteGroupMenu})
        menu->clear();
    const QStringList names = m_settings ? SavedSets::tabGroupNames(*m_settings) : QStringList();
    for (const QString &name : names) {
        const QString text = QString(name).replace('&', "&&");
        connect(m_openGroupMenu->addAction(text), &QAction::triggered, this,
                [this, name] { openTabGroup(SavedSets::loadTabGroup(*m_settings, name), true); });
        connect(m_addGroupMenu->addAction(text), &QAction::triggered, this,
                [this, name] { openTabGroup(SavedSets::loadTabGroup(*m_settings, name), false); });
        connect(m_deleteGroupMenu->addAction(text), &QAction::triggered, this, [this, name] {
            if (QMessageBox::question(this, tr("Delete Tab Group"), tr("Delete the tab group “%1”?").arg(name)) ==
                QMessageBox::Yes)
                SavedSets::removeTabGroup(*m_settings, name);
        });
    }
    for (QMenu *menu : {m_openGroupMenu, m_addGroupMenu, m_deleteGroupMenu})
        menu->setEnabled(!names.isEmpty());
}

namespace {

// The menu for `folders` inside `root`, made if need be (LST-31).
QMenu *folderMenu(QMenu *root, const QStringList &folders) {
    QMenu *menu = root;
    for (const QString &folder : folders) {
        QMenu *found = nullptr;
        for (QAction *a : menu->actions())
            if (a->menu() && a->data().toString() == folder)
                found = a->menu();
        if (!found) {
            found = new QMenu(QString(folder).replace('&', "&&"), menu);
            found->menuAction()->setData(folder);
            // Folders come before the layouts beside them.
            QAction *before = nullptr;
            for (QAction *a : menu->actions())
                if (!a->menu()) {
                    before = a;
                    break;
                }
            menu->insertMenu(before, found);
        }
        menu = found;
    }
    return menu;
}

void clearMenu(QMenu *menu) {
    menu->clear();
    qDeleteAll(menu->findChildren<QMenu *>(Qt::FindDirectChildrenOnly));
}

} // namespace

void MainWindow::fillLayoutMenus() {
    for (QMenu *menu : {m_openLayoutMenu, m_deleteLayoutMenu, m_hideLayoutMenu})
        clearMenu(menu);
    const QStringList names = m_settings ? SavedSets::layoutNames(*m_settings) : QStringList();
    int shown = 0;
    for (const QString &name : names) {
        const QStringList folders = SavedSets::layoutFolders(name);
        const QString text = SavedSets::layoutTitle(name).replace('&', "&&");
        const bool hidden = SavedSets::isLayoutHidden(*m_settings, name);
        if (!hidden) {
            ++shown;
            connect(folderMenu(m_openLayoutMenu, folders)->addAction(text), &QAction::triggered, this, [this, name] {
                if (m_manager)
                    m_manager->openLayout(name);
            });
        }
        QAction *show = folderMenu(m_hideLayoutMenu, folders)->addAction(text);
        show->setCheckable(true);
        show->setChecked(!hidden);
        connect(show, &QAction::triggered, this,
                [this, name](bool on) { SavedSets::setLayoutHidden(*m_settings, name, !on); });
        connect(folderMenu(m_deleteLayoutMenu, folders)->addAction(text), &QAction::triggered, this, [this, name] {
            if (QMessageBox::question(this, tr("Delete Layout"), tr("Delete the layout “%1”?").arg(name)) ==
                QMessageBox::Yes)
                SavedSets::removeLayout(*m_settings, name);
        });
    }
    m_openLayoutMenu->setEnabled(shown > 0);
    m_hideLayoutMenu->setEnabled(!names.isEmpty());
    m_deleteLayoutMenu->setEnabled(!names.isEmpty());
}

MainWindow::~MainWindow() {
    qApp->removeEventFilter(this);
    // The manager may still announce changes while this window is going.
    if (m_manager)
        disconnect(m_manager, nullptr, this, nullptr);
}

void MainWindow::createActions() {
    auto action = [this](QMenu *menu, std::initializer_list<QKeySequence> keys, auto slot) {
        auto *a = new QAction(this);
        a->setShortcuts(QList<QKeySequence>(keys));
        a->setShortcutContext(Qt::WindowShortcut);
        connect(a, &QAction::triggered, this, slot);
        if (menu)
            menu->addAction(a);
        addAction(a);
        return a;
    };

    // The menu bar holds commands; the choices that stay set are gathered
    // under Settings. Every action is also the window's own (see `action`),
    // so its keys work wherever in the menus it sits.
    m_fileMenu = menuBar()->addMenu(QString());
    m_editMenu = menuBar()->addMenu(QString());
    m_viewMenu = menuBar()->addMenu(QString());
    m_goMenu = menuBar()->addMenu(QString());
    m_tabsMenu = menuBar()->addMenu(QString());
    m_favoritesMenu = menuBar()->addMenu(QString());
    m_windowMenu = menuBar()->addMenu(QString());
    m_settingsMenu = menuBar()->addMenu(QString());
    m_helpMenu = menuBar()->addMenu(QString());

    // A check box in a menu for one of the shared options.
    auto choice = [this](QMenu *menu, bool TabOptions::*field, const char *text) {
        QAction *a = menu->addAction(QString());
        a->setCheckable(true);
        connect(a, &QAction::triggered, this, [this, field](bool on) {
            TabOptions options = m_options;
            options.*field = on;
            setTabOptions(options);
        });
        m_optionActions.append({a, field, text});
        return a;
    };
    auto option = [this, &action](QMenu *menu, bool TabOptions::*field) {
        QAction *a = action(menu, {}, [this, field](bool on) {
            TabOptions options = m_options;
            options.*field = on;
            setTabOptions(options);
        });
        a->setCheckable(true);
        return a;
    };

    // File: what acts on the items themselves, and the window.
    // Enter itself is handled by the file list; the menu shows the key.
    m_open = action(m_fileMenu, {}, [this] {
        FolderTab *tab = activeTab();
        const QStringList paths = tab->selectedPaths();
        if (paths.size() > 1)
            openSelection(tab);
        else if (paths.size() == 1)
            tab->openName(QFileInfo(paths.first()).fileName());
    });
    m_openInNewTab = action(m_fileMenu, {QKeySequence(Qt::CTRL | Qt::Key_Return), QKeySequence(Qt::CTRL | Qt::Key_Enter)},
                            [this] { openInNewTab(); });
    m_openInOtherSide = action(m_fileMenu, {QKeySequence(Qt::SHIFT | Qt::Key_Return), QKeySequence(Qt::SHIFT | Qt::Key_Enter)},
                               [this] { openInOtherSide(); });
    m_openWith = action(m_fileMenu, {}, [this] { chooseApplication(); });
    m_openTerminal = action(m_fileMenu, {QKeySequence(Qt::SHIFT | Qt::Key_F4)}, [this] { openTerminal(); });
    m_connect = action(m_fileMenu, {}, [this] { askToConnect(); });
    m_fileMenu->addSeparator();
    m_createFolder = action(m_fileMenu, {QKeySequence(Qt::Key_F7)}, [this] { createFolder(); });
    // FCMD-02: an empty text file, and the files in the templates folder.
    m_newFileMenu = m_fileMenu->addMenu(QString());
    m_newTextFile = action(m_newFileMenu, {QKeySequence(Qt::SHIFT | Qt::Key_F7)}, [this] { newFile(); });
    connect(m_newFileMenu, &QMenu::aboutToShow, this, &MainWindow::fillNewFileMenu);
    m_rename = action(m_fileMenu, {QKeySequence(Qt::Key_F2)}, [this] { activeTab()->startRename(); });
    m_renameSeveral = action(m_fileMenu, {QKeySequence(Qt::SHIFT | Qt::Key_F2)}, [this] { renameSeveral(); });
    m_duplicate = action(m_fileMenu, {QKeySequence(Qt::CTRL | Qt::Key_D)}, [this] { duplicateSelection(); });
    m_extractMenu = m_fileMenu->addMenu(QString());
    m_extractHere = action(m_extractMenu, {}, [this] { extractSelection(ExtractTo::Here); });
    m_extractToFolder = action(m_extractMenu, {}, [this] { extractSelection(ExtractTo::NewFolder); });
    m_extractToOther = action(m_extractMenu, {}, [this] { extractSelection(ExtractTo::OtherSide); });
    m_extractTo = action(m_extractMenu, {}, [this] { extractSelection(ExtractTo::Chosen); });
    m_createArchive = action(m_fileMenu, {}, [this] { createArchive(); });
    m_fileMenu->addSeparator();
    // FCMD-13: the selection, or the folder itself when nothing is selected.
    m_properties = action(m_fileMenu, {QKeySequence(Qt::ALT | Qt::Key_Return), QKeySequence(Qt::ALT | Qt::Key_Enter)},
                          [this] { showProperties(); });
    m_checksums = action(m_fileMenu, {}, [this] { showChecksums(); });
    m_fileMenu->addSeparator();
    m_trash = action(m_fileMenu, {QKeySequence(Qt::Key_Delete)}, [this] { deleteSelection(false); });
    m_deleteForever = action(m_fileMenu, {QKeySequence(Qt::SHIFT | Qt::Key_Delete)}, [this] { deleteSelection(true); });
    m_emptyTrash = action(m_fileMenu, {}, [this] { showTrash(true); });
    m_fileMenu->addSeparator();
    m_newWindow = action(m_fileMenu, {QKeySequence(Qt::CTRL | Qt::Key_N)}, [this] {
        if (m_manager)
            m_manager->openDefault();
    });
    m_closeWindow = action(m_fileMenu, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_W)}, [this] { close(); });
    m_fileMenu->addSeparator();
    m_quit = action(m_fileMenu, {QKeySequence::Quit}, [this] {
        if (m_manager)
            m_manager->quit(this);
        else
            close();
    });

    // Edit: the clipboard, copying and moving, selecting and finding.
    // Text fields take the clipboard keys first, so typing a path or a name
    // copies and pastes text as usual.
    m_undo = action(m_editMenu, {QKeySequence::Undo}, [this] { undo(); });
    m_redo = action(m_editMenu, {QKeySequence::Redo, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z)}, [this] { redo(); });
    connect(OperationLog::instance(), &OperationLog::changed, this, &MainWindow::updateUndo);
    m_editMenu->addSeparator();
    m_cut = action(m_editMenu, {QKeySequence::Cut}, [this] { copyToClipboard(true); });
    m_copy = action(m_editMenu, {QKeySequence::Copy}, [this] { copyToClipboard(false); });
    m_paste = action(m_editMenu, {QKeySequence::Paste}, [this] { pasteFiles(); });
    m_pasteLinkMenu = m_editMenu->addMenu(QString());
    m_pasteSymlink = action(m_pasteLinkMenu, {}, [this] { pasteLinks(FileOperation::LinkType::Symbolic); });
    m_pasteRelative = action(m_pasteLinkMenu, {}, [this] { pasteLinks(FileOperation::LinkType::Relative); });
    m_pasteHardlink = action(m_pasteLinkMenu, {}, [this] { pasteLinks(FileOperation::LinkType::Hard); });
    m_copyNamesMenu = m_editMenu->addMenu(QString());
    for (int i = 0; i < int(NameFormat::Style::Count); ++i) {
        const auto style = NameFormat::Style(i);
        QList<QKeySequence> keys;
        if (style == NameFormat::Style::FullPath)
            keys << QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C);
        else if (style == NameFormat::Style::Name)
            keys << QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_C);
        QAction *a = action(m_copyNamesMenu, {}, [this, style] { copyNames(NameFormat::format(style)); });
        a->setShortcuts(keys);
        m_copyNameActions << a;
    }
    m_copyNamesMenu->addSeparator();
    m_copyNamesAs = action(m_copyNamesMenu, {}, [this] { copyNamesAs(); });
    m_copyNamesMenu->addSeparator();
    choice(m_copyNamesMenu, &TabOptions::copyNamesOneLine, QT_TR_NOOP("On One Line"));
    m_editMenu->addSeparator();
    m_copyToOther = action(m_editMenu, {QKeySequence(Qt::Key_F5)}, [this] { copySelection(false); });
    m_moveToOther = action(m_editMenu, {QKeySequence(Qt::Key_F6)}, [this] { copySelection(true); });
    m_copyTo = action(m_editMenu, {QKeySequence(Qt::SHIFT | Qt::Key_F5)}, [this] { copySelectionTo(false); });
    m_moveTo = action(m_editMenu, {QKeySequence(Qt::SHIFT | Qt::Key_F6)}, [this] { copySelectionTo(true); });
    // COPY-11.
    m_makeLinkMenu = m_editMenu->addMenu(QString());
    m_linkSymbolic = action(m_makeLinkMenu, {}, [this] { linkSelection(FileOperation::LinkType::Symbolic); });
    m_linkRelative = action(m_makeLinkMenu, {}, [this] { linkSelection(FileOperation::LinkType::Relative); });
    m_linkHard = action(m_makeLinkMenu, {}, [this] { linkSelection(FileOperation::LinkType::Hard); });
    m_makeLinkMenu->addSeparator();
    m_linkTo = action(m_makeLinkMenu, {}, [this] { linkSelectionTo(); });
    // COLL-01, COPY-16.
    m_addToCollectionMenu = m_editMenu->addMenu(QString());
    connect(m_addToCollectionMenu, &QMenu::aboutToShow, this, [this] {
        fillCollectionMenu(m_addToCollectionMenu, [this](const QString &folder) { addToCollection(folder); }, false);
    });
    m_editMenu->addSeparator();
    m_selectAll = action(m_editMenu, {QKeySequence::SelectAll}, [this] { activeTab()->selectAll(); });
    m_selectMenu = m_editMenu->addMenu(QString());
    m_selectFiles = action(m_selectMenu, {}, [this] { activeTab()->selectFiles(); });
    m_selectFolders = action(m_selectMenu, {}, [this] { activeTab()->selectFolders(); });
    m_selectEmpty = action(m_selectMenu, {}, [this] { selectEmptyFolders(); });
    // SEL-05.
    m_selectMissing = action(m_selectMenu, {}, [this] { selectAgainstOtherSide(Against::Missing); });
    m_selectShared = action(m_selectMenu, {}, [this] { selectAgainstOtherSide(Against::Shared); });
    m_selectNewer = action(m_selectMenu, {}, [this] { selectAgainstOtherSide(Against::Newer); });
    // Escape itself is handled by the file list (see FolderTab), so that it
    // keeps working everywhere else; the menu only shows it.
    m_selectNone = action(m_selectMenu, {}, [this] { activeTab()->selectNone(); });
    m_invertSelection = action(m_selectMenu, {QKeySequence(Qt::CTRL | Qt::Key_I)}, [this] { activeTab()->invertSelection(); });
    m_selectMenu->addSeparator();
    m_reselect = action(m_selectMenu, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_R)}, [this] {
        if (!activeTab()->reselectPrevious())
            activeTab()->showError(tr("There's no earlier selection in this folder."));
    });
    m_selectMatching = action(m_selectMenu, {QKeySequence(Qt::CTRL | Qt::Key_S)}, [this] { selectMatching(); });
    m_editMenu->addSeparator();
    // SEL-11. Typing a name in the list starts it.
    m_findNext = action(m_editMenu, {QKeySequence(Qt::Key_F3)}, [this] { activeTab()->findStep(1); });
    m_findPrevious = action(m_editMenu, {QKeySequence(Qt::SHIFT | Qt::Key_F3)}, [this] { activeTab()->findStep(-1); });
    // FIND-01.
    m_findFiles = action(m_editMenu, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F)}, [this] { findFiles(); });
    m_findDuplicates = action(m_editMenu, {}, [this] { findDuplicates(); });
    m_synchronise = action(m_editMenu, {}, [this] { synchroniseFolders(); });
    m_showLog = action(m_editMenu, {}, [this] { showLog(); });

    // View: how the list looks, and how the window is laid out.
    // View modes (VIEW-01), Ctrl+1 to Ctrl+7 in menu order.
    m_modeMenu = m_viewMenu->addMenu(QString());
    m_modeGroup = new QActionGroup(this);
    for (int m = 0; m < int(ViewFormat::Mode::Count); ++m) {
        QAction *a = action(m_modeMenu, {QKeySequence(Qt::CTRL | (Qt::Key_1 + m))},
                            [this, m] { activeTab()->setViewMode(ViewFormat::Mode(m)); });
        a->setCheckable(true);
        m_modeGroup->addAction(a);
        m_modeActions << a;
    }
    m_modeMenu->addSeparator();
    m_cycleMode = action(m_modeMenu, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V)}, [this] {
        const int next = (int(activeTab()->format().mode) + 1) % int(ViewFormat::Mode::Count);
        activeTab()->setViewMode(ViewFormat::Mode(next));
    });
    m_columnsMenu = m_viewMenu->addMenu(QString());
    connect(m_columnsMenu, &QMenu::aboutToShow, this, &MainWindow::fillColumnsMenu);
    m_sortMenu = m_viewMenu->addMenu(QString());
    connect(m_sortMenu, &QMenu::aboutToShow, this, &MainWindow::fillSortMenu);
    m_defaultFormatMenu = m_viewMenu->addMenu(QString());
    m_saveFormat = action(m_defaultFormatMenu, {}, [this] {
        TabOptions options = m_options;
        options.defaultFormat = activeTab()->format().toString();
        setTabOptions(options);
    });
    m_resetFormat = action(m_defaultFormatMenu, {}, [this] {
        activeTab()->setFormat(ViewFormat::fromString(m_options.defaultFormat));
    });
    m_viewMenu->addSeparator();
    m_showHidden = action(m_viewMenu, {QKeySequence(Qt::CTRL | Qt::Key_H)}, [this] {
        TabOptions options = m_options;
        options.filter.showHidden = !options.filter.showHidden;
        setTabOptions(options);
    });
    m_showHidden->setCheckable(true);
    m_addUpFolders = action(m_viewMenu, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S)}, [this] { addUpFolders(); });
    m_filterBar = action(m_viewMenu, {QKeySequence(Qt::CTRL | Qt::Key_F)}, [this] { activeTab()->openFilterBar(); });
    m_viewMenu->addSeparator();
    m_showTree = action(m_viewMenu, {QKeySequence(Qt::Key_F9)}, [this] { setTreeShown(!m_treeShown); });
    m_showTree->setCheckable(true);
    m_tabBarMenu = m_viewMenu->addMenu(QString());
    m_tabPositionGroup = new QActionGroup(this);
    const std::pair<QAction **, TabOptions::Position> positions[] = {
        {&m_tabsTop, TabOptions::Position::Top},
        {&m_tabsBottom, TabOptions::Position::Bottom},
        {&m_tabsLeft, TabOptions::Position::Left},
        {&m_tabsRight, TabOptions::Position::Right}};
    for (const auto &[slot, position] : positions) {
        *slot = action(m_tabBarMenu, {}, [this, position] {
            TabOptions options = m_options;
            options.position = position;
            setTabOptions(options);
        });
        (*slot)->setCheckable(true);
        m_tabPositionGroup->addAction(*slot);
    }
    m_showViewer = action(m_viewMenu, {QKeySequence(Qt::Key_F11)}, [this] { setViewerShown(!m_viewerShown); });
    m_showViewer->setCheckable(true);
    m_showUtility = action(m_viewMenu, {}, [this] { setUtilityShown(!m_utilityShown); });
    m_showUtility->setCheckable(true);
    m_viewerLayoutMenu = m_viewMenu->addMenu(QString());
    auto *viewerGroup = new QActionGroup(this);
    m_viewerBeside = action(m_viewerLayoutMenu, {}, [this] { setViewerBelow(false); });
    m_viewerBelowAction = action(m_viewerLayoutMenu, {}, [this] { setViewerBelow(true); });
    for (QAction *a : {m_viewerBeside, m_viewerBelowAction}) {
        a->setCheckable(true);
        viewerGroup->addAction(a);
    }
    m_viewerSwitch = action(m_viewerLayoutMenu, {}, [this] { setViewerBelow(!m_viewerBelow); });
    m_viewerLayoutMenu->addSeparator();
    m_viewerLock = action(m_viewerLayoutMenu, {}, [this](bool on) { m_viewer->setLocked(on); });
    // Space itself is caught in eventFilter, from the file lists only.
    m_quickShowAction = action(m_viewMenu, {}, [this] { quickShow(); });
    m_viewPicture = action(m_viewMenu, {QKeySequence(Qt::SHIFT | Qt::Key_Space)}, [this] { viewPictures(); });
    // When the file shown goes, the pane follows the selection again, once
    // the list has caught up (VWR-14).
    connect(m_viewer, &ViewerPane::fileRemoved, this, [this] {
        m_viewer->setLocked(false);
        QTimer::singleShot(600, this, [this] {
            // With nothing selected now, the pane keeps saying what happened.
            if (FolderTab *tab = activeTab(); tab && !tab->previewPath().isEmpty())
                updatePreview();
        });
    });
    m_viewerLock->setCheckable(true);
    // LST-12.
    m_statusBarMenu = m_viewMenu->addMenu(QString());
    auto *statusBars = new QActionGroup(this);
    for (const char *id : {"window", "sides", "off"}) {
        QAction *a = m_statusBarMenu->addAction(QString());
        a->setCheckable(true);
        a->setData(QString::fromLatin1(id));
        statusBars->addAction(a);
        connect(a, &QAction::triggered, this, [this, a] {
            TabOptions options = m_options;
            options.statusBar = a->data().toString();
            setTabOptions(options);
        });
    }
    m_viewMenu->addSeparator();
    m_dualAction = action(m_viewMenu, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_D)},
                          [this] {
                              if (m_dual)
                                  setDual(false);
                              else
                                  turnOnDual();
                          });
    m_dualAction->setCheckable(true);
    m_dualLayoutMenu = m_viewMenu->addMenu(QString());
    m_layoutGroup = new QActionGroup(this);
    m_sideBySide = action(m_dualLayoutMenu, {}, [this] { setLayout(Layout::SideBySide); });
    m_stacked = action(m_dualLayoutMenu, {}, [this] { setLayout(Layout::Stacked); });
    for (QAction *a : {m_sideBySide, m_stacked}) {
        a->setCheckable(true);
        m_layoutGroup->addAction(a);
    }
    m_toggleLayout = action(m_dualLayoutMenu, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_L)}, [this] {
        setLayout(m_layout == Layout::SideBySide ? Layout::Stacked : Layout::SideBySide);
    });
    // Sizing the split from the keyboard (LST-07); the handle can also be
    // dragged, or double-clicked to even it out.
    m_dualLayoutMenu->addSeparator();
    m_evenSplit = action(m_dualLayoutMenu, {QKeySequence(Qt::ALT | Qt::Key_Equal)}, [this] { setSplitRatio(0.5); });
    auto resize = [this](double step) {
        // Grows or shrinks the active side, whichever one it is.
        setSplitRatio(splitRatio() + (m_active == 0 ? step : -step));
    };
    m_widenSide = action(m_dualLayoutMenu, {QKeySequence(Qt::ALT | Qt::Key_BracketRight)}, [resize] { resize(0.1); });
    m_narrowSide = action(m_dualLayoutMenu, {QKeySequence(Qt::ALT | Qt::Key_BracketLeft)}, [resize] { resize(-0.1); });
    m_lockMenu = m_viewMenu->addMenu(QString());
    m_lockGroup = new QActionGroup(this);
    m_unlock = action(m_lockMenu, {}, [this] { lockActiveSide(FileDisplay::Role::None); });
    m_lockSource = action(m_lockMenu, {}, [this] { lockActiveSide(FileDisplay::Role::Source); });
    m_lockDestination = action(m_lockMenu, {}, [this] { lockActiveSide(FileDisplay::Role::Destination); });
    for (QAction *a : {m_unlock, m_lockSource, m_lockDestination}) {
        a->setCheckable(true);
        m_lockGroup->addAction(a);
    }

    // Go: moving between folders and sides.
    m_back = action(m_goMenu, {QKeySequence(Qt::ALT | Qt::Key_Left), QKeySequence::Back},
                    [this] { activeTab()->goBack(); });
    m_forward = action(m_goMenu, {QKeySequence(Qt::ALT | Qt::Key_Right), QKeySequence::Forward},
                       [this] { activeTab()->goForward(); });
    m_up = action(m_goMenu, {QKeySequence(Qt::ALT | Qt::Key_Up), QKeySequence(Qt::Key_Backspace)},
                  [this] { activeTab()->goUp(); });
    m_root = action(m_goMenu, {QKeySequence(Qt::CTRL | Qt::Key_Backslash)}, [this] { activeTab()->goRoot(); });
    m_editPath = action(m_goMenu, {QKeySequence(Qt::CTRL | Qt::Key_L), QKeySequence(Qt::ALT | Qt::Key_D)},
                        [this] { activeTab()->editPath(); });
    m_goToTarget = action(m_goMenu, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_G)}, [this] { goToLinkTarget(); });
    m_recentMenu = m_goMenu->addMenu(QString());
    m_recentMenu->setToolTipsVisible(true);
    connect(m_recentMenu, &QMenu::aboutToShow, this, &MainWindow::fillRecentMenu);
    m_collectionsMenu = m_goMenu->addMenu(QString());
    connect(m_collectionsMenu, &QMenu::aboutToShow, this, [this] {
        fillCollectionMenu(m_collectionsMenu, [this](const QString &folder) { openCollection(folder); }, true);
    });
    m_goMenu->addSeparator();
    // Plain Tab is handled in eventFilter so it only switches sides from the
    // file list; this entry shows the key in the menu.
    m_otherSide = action(m_goMenu, {}, [this] {
        if (m_dual)
            m_displays[1 - m_active]->currentTab()->setFocus(Qt::TabFocusReason);
    });
    m_swapFolders = action(m_goMenu, {QKeySequence(Qt::CTRL | Qt::Key_U)}, [this] { swapFolders(); });
    m_folderToOtherSide =
        action(m_goMenu, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O)}, [this] { showFolderOnOtherSide(); });
    m_navLockAction = action(m_goMenu, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_K)},
                             [this] { setNavigationLock(!m_navLock); });
    m_navLockAction->setCheckable(true);
    m_pairsMenu = m_goMenu->addMenu(QString());
    m_goPaired = action(m_pairsMenu, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P)}, [this] { showPairedFolder(); });
    m_pairWithOther = action(m_pairsMenu, {}, [this] { pairWithOtherSide(); });
    m_pairsMenu->addSeparator();
    m_editPairs = action(m_pairsMenu, {}, [this] { editFolderPairs(); });
    m_goMenu->addSeparator();
    // LST-27: putting the keyboard in a given part of the window.
    m_focusMenu = m_goMenu->addMenu(QString());
    m_focusLeft = action(m_focusMenu, {}, [this] { focusPart(Part::LeftFiles); });
    m_focusRight = action(m_focusMenu, {}, [this] { focusPart(Part::RightFiles); });
    m_focusTree = action(m_focusMenu, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_E)}, [this] { focusTree(); });
    m_focusLocation = action(m_focusMenu, {}, [this] { focusPart(Part::Location); });
    m_focusViewer = action(m_focusMenu, {}, [this] { focusPart(Part::Viewer); });
    m_focusMenu->addSeparator();
    m_focusNext = action(m_focusMenu, {QKeySequence(Qt::CTRL | Qt::Key_F6)}, [this] { cycleFocus(1); });
    m_focusPrevious =
        action(m_focusMenu, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F6)}, [this] { cycleFocus(-1); });
    m_goMenu->addSeparator();
    m_ejectDrive = action(m_goMenu, {}, [this] { ejectDrive(activeTab()->currentPath()); });
    m_showTrash = action(m_goMenu, {}, [this] { showTrash(); });

    // Tabs: every tab command, and what the tab's own menu offers.
    m_newTab = action(m_tabsMenu, {QKeySequence(Qt::CTRL | Qt::Key_T)}, [this] {
        FileDisplay *display = m_displays[m_active];
        const FolderTab *current = display->currentTab();
        display->addTab(current ? current->currentPath() : QDir::homePath())->setFocus();
    });
    m_duplicateTab = action(m_tabsMenu, {}, [this] {
        FileDisplay *display = m_displays[m_active];
        if (FolderTab *copy = display->duplicateTab(display->currentIndex()))
            copy->setFocus();
    });
    m_closeTab = action(m_tabsMenu, {QKeySequence(Qt::CTRL | Qt::Key_W)},
                        [this] { m_displays[m_active]->closeTab(m_displays[m_active]->currentIndex()); });
    // Reopening the last one is the first entry of the list.
    m_closedMenu = m_tabsMenu->addMenu(QString());
    m_reopenTab = action(m_closedMenu, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_T)}, [this] { reopenClosedTab(); });
    connect(m_closedMenu, &QMenu::aboutToShow, this, &MainWindow::fillClosedTabsMenu);
    m_tabsMenu->addSeparator();
    m_nextTab = action(m_tabsMenu, {QKeySequence(Qt::CTRL | Qt::Key_PageDown)},
                       [this] { m_displays[m_active]->cycleTab(1); });
    m_previousTab = action(m_tabsMenu, {QKeySequence(Qt::CTRL | Qt::Key_PageUp)},
                           [this] { m_displays[m_active]->cycleTab(-1); });
    // Ctrl+Tab opens the switcher, or simply steps through the tabs when the
    // switcher is turned off.
    m_switchTab = action(m_tabsMenu, {QKeySequence(Qt::CTRL | Qt::Key_Tab)}, [this] {
        if (m_options.ctrlTabSwitcher)
            openTabSwitcher(1);
        else
            m_displays[m_active]->cycleTab(1);
    });
    m_switchTabBack = action(nullptr, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Tab)}, [this] {
        if (m_options.ctrlTabSwitcher)
            openTabSwitcher(-1);
        else
            m_displays[m_active]->cycleTab(-1);
    });
    m_tabList = action(m_tabsMenu, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_A)},
                       [this] { m_displays[m_active]->showTabList(); });
    m_tabsMenu->addSeparator();
    m_renameTab = action(m_tabsMenu, {}, [this] { m_displays[m_active]->renameTab(activeTab()); });
    m_tabLockMenu = m_tabsMenu->addMenu(QString());
    connect(m_tabLockMenu, &QMenu::aboutToShow, this,
            [this] { m_displays[m_active]->fillLockMenu(m_tabLockMenu, activeTab()); });
    m_tabColorMenu = m_tabsMenu->addMenu(QString());
    connect(m_tabColorMenu, &QMenu::aboutToShow, this,
            [this] { m_displays[m_active]->fillColorMenu(m_tabColorMenu, activeTab()); });
    m_tabHome = action(m_tabsMenu, {QKeySequence(Qt::ALT | Qt::Key_Home)}, [this] { activeTab()->goHome(); });
    m_makeHome = action(m_tabsMenu, {}, [this] {
        activeTab()->setHomePath(activeTab()->currentPath());
        updateChrome();
    });
    m_linkTab = action(m_tabsMenu, {}, [this] { toggleLink(m_active, m_displays[m_active]->currentIndex()); });
    m_moveTab = action(m_tabsMenu, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M)},
                       [this] { moveTabToOtherSide(m_active, m_displays[m_active]->currentIndex()); });
    m_splitMenu = m_tabsMenu->addMenu(QString());
    m_splitToSide = action(m_splitMenu, {}, [this] { splitTabs(m_active, m_displays[m_active]->currentIndex(), false); });
    m_splitToWindow = action(m_splitMenu, {}, [this] { splitTabs(m_active, m_displays[m_active]->currentIndex(), true); });
    m_tabsMenu->addSeparator();
    m_groupsMenu = m_tabsMenu->addMenu(QString());
    m_saveGroup = action(m_groupsMenu, {}, [this] { saveTabGroupAs(); });
    m_groupsMenu->addSeparator();
    m_openGroupMenu = m_groupsMenu->addMenu(QString());
    m_addGroupMenu = m_groupsMenu->addMenu(QString());
    m_deleteGroupMenu = m_groupsMenu->addMenu(QString());
    connect(m_groupsMenu, &QMenu::aboutToShow, this, &MainWindow::fillTabGroupMenus);
    m_groupsMenu->menuAction()->setVisible(m_settings);

    // FAV-01. The favourites themselves are put in each time it opens.
    m_favoritesMenu->setToolTipsVisible(true);
    m_addFavorite = action(m_favoritesMenu, {QKeySequence(Qt::CTRL | Qt::Key_B)}, [this] { addFavorite(); });
    m_editFavorites = action(m_favoritesMenu, {}, [this] { editFavorites(); });
    m_showFavoritesBar = action(m_favoritesMenu, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_B)}, [this] {
        TabOptions options = m_options;
        options.favoritesBar = !options.favoritesBar;
        setTabOptions(options);
    });
    m_showFavoritesBar->setCheckable(true);
    m_frequentMenu = m_favoritesMenu->addMenu(QString());
    m_frequentMenu->setToolTipsVisible(true);
    connect(m_frequentMenu, &QMenu::aboutToShow, this, &MainWindow::fillFrequentMenu);
    // Aliases are saved places too, reached by typing them (NAV-07).
    m_favoritesMenu->addSeparator();
    m_aliasMenu = m_favoritesMenu->addMenu(QString());
    connect(m_aliasMenu, &QMenu::aboutToShow, this, &MainWindow::fillAliasMenu);
    connect(m_favoritesMenu, &QMenu::aboutToShow, this, &MainWindow::fillFavoritesMenu);

    // Windows (LST-01, LST-04, LST-20, LST-21). They need the manager; a
    // window made on its own (as in tests) leaves most of these off.
    m_duplicateWindow = action(m_windowMenu, {}, [this] {
        if (m_manager)
            m_manager->duplicateWindow(this);
    });
    m_closedWindowsMenu = m_windowMenu->addMenu(QString());
    m_reopenWindow = action(m_closedWindowsMenu, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_N)}, [this] {
        if (m_manager)
            m_manager->reopenClosedWindow();
    });
    connect(m_closedWindowsMenu, &QMenu::aboutToShow, this, &MainWindow::fillClosedWindowsMenu);
    m_layoutsMenu = m_windowMenu->addMenu(QString());
    m_saveLayout = action(m_layoutsMenu, {}, [this] { saveLayoutAs(); });
    m_layoutsMenu->addSeparator();
    m_openLayoutMenu = m_layoutsMenu->addMenu(QString());
    m_hideLayoutMenu = m_layoutsMenu->addMenu(QString());
    m_deleteLayoutMenu = m_layoutsMenu->addMenu(QString());
    connect(m_layoutsMenu, &QMenu::aboutToShow, this, &MainWindow::fillLayoutMenus);
    m_layoutsMenu->menuAction()->setVisible(m_manager && m_settings);
    m_windowMenu->addSeparator();
    m_saveDefault = action(m_windowMenu, {}, [this] {
        if (m_manager)
            m_manager->saveAsDefault(this);
        else
            saveSettings();
    });

    // Settings: the choices that stay set, each applying at once and
    // remembered. All of them, and those kept only in the config file, are
    // in the preferences window too (CFG-01).
    m_preferences = action(m_settingsMenu, {QKeySequence(Qt::CTRL | Qt::Key_Comma)}, [this] { showPreferences(); });
    m_settingsMenu->addSeparator();
    m_whenExistsMenu = m_settingsMenu->addMenu(QString());
    auto *policies = new QActionGroup(this);
    for (int i = 0; i < int(WhenExists::Count); ++i) {
        QAction *a = m_whenExistsMenu->addAction(QString());
        a->setCheckable(true);
        policies->addAction(a);
        m_whenExistsActions << a;
        connect(a, &QAction::triggered, this, [this, i] {
            TabOptions options = m_options;
            options.whenExists = WhenExistsNames::id(WhenExists(i));
            setTabOptions(options);
        });
    }
    m_whenExistsMenu->addSeparator();
    choice(m_whenExistsMenu, &TabOptions::askBeforeMerging, QT_TR_NOOP("Ask Before Merging Folders"));
    choice(m_whenExistsMenu, &TabOptions::askBeforeReplacingReadOnly, QT_TR_NOOP("Ask Before Replacing Read-Only Files"));
    choice(m_whenExistsMenu, &TabOptions::skipIdentical, QT_TR_NOOP("Skip Files Already There"));
    m_dropMenu = m_settingsMenu->addMenu(QString());
    auto *drops = new QActionGroup(this);
    for (const QString &id : FileDrag::behaviours()) {
        QAction *a = m_dropMenu->addAction(QString());
        a->setCheckable(true);
        a->setData(id);
        drops->addAction(a);
        m_dropActions << a;
        connect(a, &QAction::triggered, this, [this, id] {
            TabOptions options = m_options;
            options.dropAction = id;
            setTabOptions(options);
        });
    }
    m_deleteOptionsMenu = m_settingsMenu->addMenu(QString());
    m_useTrash = choice(m_deleteOptionsMenu, &TabOptions::useTrash, QT_TR_NOOP("Delete Moves to Trash"));
    m_deleteOptionsMenu->addSeparator();
    choice(m_deleteOptionsMenu, &TabOptions::confirmTrash, QT_TR_NOOP("Ask Before Moving to Trash"));
    choice(m_deleteOptionsMenu, &TabOptions::confirmDelete, QT_TR_NOOP("Ask Before Deleting Permanently"));
    choice(m_deleteOptionsMenu, &TabOptions::confirmEachFile, QT_TR_NOOP("Ask About Each File When Deleting Permanently"));
    choice(m_deleteOptionsMenu, &TabOptions::confirmEachFolder, QT_TR_NOOP("Ask About Each Folder When Deleting Permanently"));
    choice(m_deleteOptionsMenu, &TabOptions::deleteReadOnlyWithoutAsking, QT_TR_NOOP("Delete Read-Only Files Without Asking"));
    m_deleteOptionsMenu->addSeparator();
    choice(m_deleteOptionsMenu, &TabOptions::selectNextAfterDelete, QT_TR_NOOP("Select the Next Item After Deleting"));
    m_renameSelectMenu = m_settingsMenu->addMenu(QString());
    auto *renameSelections = new QActionGroup(this);
    for (int i = 0; i < 5; ++i) {
        QAction *a = m_renameSelectMenu->addAction(QString());
        a->setCheckable(true);
        renameSelections->addAction(a);
        m_renameSelectActions << a;
        connect(a, &QAction::triggered, this, [this, i] {
            TabOptions options = m_options;
            options.renameSelect = TabOptions::renameSelectId(RenameDelegate::Selection(i));
            setTabOptions(options);
        });
    }
    choice(m_settingsMenu, &TabOptions::clickToRename, QT_TR_NOOP("Rename by Clicking a Selected Name"));
    choice(m_settingsMenu, &TabOptions::selectFirst, QT_TR_NOOP("Select the First Item in a Folder"));
    choice(m_settingsMenu, &TabOptions::selectArrivals, QT_TR_NOOP("Select Items Copied or Moved Into a Folder"));
    m_settingsMenu->addSeparator();
    m_findMenu = m_settingsMenu->addMenu(QString());
    choice(m_findMenu, &TabOptions::findAnywhere, QT_TR_NOOP("Anywhere in the Name"));
    choice(m_findMenu, &TabOptions::findIgnoreAccents, QT_TR_NOOP("Ignore Accents"));
    choice(m_findMenu, &TabOptions::findIgnoreExtensions, QT_TR_NOOP("Ignore Extensions"));
    choice(m_findMenu, &TabOptions::findPreferShorter, QT_TR_NOOP("Prefer Shorter Names"));
    choice(m_findMenu, &TabOptions::findRepeatFirst, QT_TR_NOOP("Repeating a Letter Steps Through Names"));
    m_findMenu->addSeparator();
    choice(m_findMenu, &TabOptions::findHighlight, QT_TR_NOOP("Highlight Matches"));
    choice(m_findMenu, &TabOptions::findScrollMarks, QT_TR_NOOP("Mark Matches on the Scroll Bar"));
    choice(m_findMenu, &TabOptions::findKeepHighlights, QT_TR_NOOP("Keep Highlights Until Escape"));
    m_findMenu->addSeparator();
    choice(m_findMenu, &TabOptions::findEnterOpens, QT_TR_NOOP("Enter Opens the Found Item"));
    m_filterBarMenu = m_settingsMenu->addMenu(QString());
    choice(m_filterBarMenu, &TabOptions::filterRealTime, QT_TR_NOOP("Filter While Typing"));
    choice(m_filterBarMenu, &TabOptions::filterSelectFirst, QT_TR_NOOP("Select the First Match"));
    choice(m_filterBarMenu, &TabOptions::filterClearOnNavigate, QT_TR_NOOP("Clear When Changing Folders"));
    m_completionMenu = m_settingsMenu->addMenu(QString());
    choice(m_completionMenu, &TabOptions::completePaths, QT_TR_NOOP("Complete Paths"));
    m_completionMenu->addSeparator();
    choice(m_completionMenu, &TabOptions::completePopup, QT_TR_NOOP("Show a List"));
    choice(m_completionMenu, &TabOptions::completeOnArrows, QT_TR_NOOP("Only When an Arrow Key Is Pressed"));
    choice(m_completionMenu, &TabOptions::completeLocalOnly, QT_TR_NOOP("Local Drives Only"));
    choice(m_settingsMenu, &TabOptions::autoFolderSizes, QT_TR_NOOP("Add Up Folder Sizes Automatically"));
    choice(m_settingsMenu, &TabOptions::shiftWheelHistory, QT_TR_NOOP("Shift+Mouse Wheel Goes Back and Forward"));
    choice(m_settingsMenu, &TabOptions::parentItem, QT_TR_NOOP("Show .. at the Top of the List"));
    // NAV-16: folders opened anywhere on the desktop open here.
    m_makeDefaultManager = action(m_settingsMenu, {}, [this] {
        QString error;
        if (Applications::setDefault(QStringLiteral("cargohatch.desktop"), QStringLiteral("inode/directory"), &error))
            showBriefly(tr("Folders now open in CargoHatch."));
        else
            activeTab()->showError(error);
    });
    connect(m_settingsMenu, &QMenu::aboutToShow, this, [this] {
        m_makeDefaultManager->setEnabled(Applications::defaultFor(QStringLiteral("inode/directory")).id !=
                                         QLatin1String("cargohatch.desktop"));
    });
    m_settingsMenu->addSeparator();
    m_tabSettingsMenu = m_settingsMenu->addMenu(QString());
    m_optNewTabButton = option(m_tabSettingsMenu, &TabOptions::newTabButton);
    m_optCloseButtons = option(m_tabSettingsMenu, &TabOptions::closeButtons);
    m_optNextToCurrent = option(m_tabSettingsMenu, &TabOptions::openNextToCurrent);
    m_optFindExisting = option(m_tabSettingsMenu, &TabOptions::findExistingTab);
    m_tabSettingsMenu->addSeparator();
    m_optDoubleClickCloses = option(m_tabSettingsMenu, &TabOptions::doubleClickCloses);
    m_optCloseWithLastTab = option(m_tabSettingsMenu, &TabOptions::closeWindowWithLastTab);
    m_optCloseOnEject = option(m_tabSettingsMenu, &TabOptions::closeTabsOnEject);
    m_tabSettingsMenu->addSeparator();
    m_optSwitcher = option(m_tabSettingsMenu, &TabOptions::ctrlTabSwitcher);
    m_tabSettingsMenu->addSeparator();
    m_tabSizes = action(m_tabSettingsMenu, {}, [this] { editTabSizes(); });
    m_tabColorRules = action(m_tabSettingsMenu, {}, [this] { editTabColors(); });
    m_optTabIcons = option(m_tabSettingsMenu, &TabOptions::tabFolderIcons);
    m_optTabNumbers = option(m_tabSettingsMenu, &TabOptions::tabNumbers);
    m_optTabDrives = option(m_tabSettingsMenu, &TabOptions::tabDriveNames);
    m_optBackgroundTabs = option(m_tabSettingsMenu, &TabOptions::updateBackgroundTabs);
    m_dragSwitchMenu = m_tabSettingsMenu->addMenu(QString());
    auto *dragSwitches = new QActionGroup(this);
    for (int ms : kDragSwitchTimes) {
        QAction *a = m_dragSwitchMenu->addAction(QString());
        a->setCheckable(true);
        a->setData(ms);
        dragSwitches->addAction(a);
        connect(a, &QAction::triggered, this, [this, ms] {
            TabOptions options = m_options;
            options.tabDragSwitchMs = ms;
            setTabOptions(options);
        });
    }
    m_shortenMenu = m_tabSettingsMenu->addMenu(QString());
    auto *shortenings = new QActionGroup(this);
    for (int i = 0; i < 3; ++i) {
        QAction *a = m_shortenMenu->addAction(QString());
        a->setCheckable(true);
        shortenings->addAction(a);
        m_shortenActions << a;
        connect(a, &QAction::triggered, this, [this, i] {
            TabOptions options = m_options;
            options.tabShortening = FolderTabBar::Shortening(i);
            setTabOptions(options);
        });
    }
    m_viewerSettingsMenu = m_settingsMenu->addMenu(QString());
    choice(m_viewerSettingsMenu, &TabOptions::viewerKeepLast, QT_TR_NOOP("Keep the Last Item When Nothing Is Selected"));
    choice(m_viewerSettingsMenu, &TabOptions::viewerWrap, QT_TR_NOOP("Wrap Long Lines of Text"));
    choice(m_viewerSettingsMenu, &TabOptions::viewerAutoPlay, QT_TR_NOOP("Play Audio and Video When Shown"));
    choice(m_viewerSettingsMenu, &TabOptions::quickShowOnSpace, QT_TR_NOOP("Space Opens QuickShow"));
    choice(m_viewerSettingsMenu, &TabOptions::picturesInViewer, QT_TR_NOOP("Open Pictures in the Image Viewer"));
    m_viewerSettingsMenu->addSeparator();
    m_viewerExclusions = action(m_viewerSettingsMenu, {}, [this] { editViewerExclusions(); });
    m_imageConverters = action(m_viewerSettingsMenu, {}, [this] { editImageConverters(); });
    choice(m_settingsMenu, &TabOptions::browseArchives, QT_TR_NOOP("Open Archives as Folders"));
    m_windowSettingsMenu = m_settingsMenu->addMenu(QString());
    m_rememberOnClose = action(m_windowSettingsMenu, {}, [this](bool on) {
        if (m_manager)
            m_manager->setRemembersOnClose(on);
    });
    m_rememberOnClose->setCheckable(true);
    m_pairWindows = action(m_windowSettingsMenu, {}, [this](bool on) {
        if (m_manager)
            m_manager->setPairsWindows(on);
    });
    m_pairWindows->setCheckable(true);
    for (QAction *a : {m_rememberOnClose, m_pairWindows})
        a->setVisible(m_manager);
    m_windowSettingsMenu->addSeparator();
    // LST-05.
    m_dualOpensMenu = m_windowSettingsMenu->addMenu(QString());
    auto *dualOpens = new QActionGroup(this);
    auto opensChoice = [this, dualOpens](const char *id) {
        QAction *a = m_dualOpensMenu->addAction(QString());
        a->setCheckable(true);
        a->setData(QString::fromLatin1(id));
        dualOpens->addAction(a);
        return a;
    };
    m_dualKeep = opensChoice("keep");
    m_dualSame = opensChoice("same");
    m_dualFolderAction = opensChoice("folder");
    for (QAction *a : {m_dualKeep, m_dualSame})
        connect(a, &QAction::triggered, this, [this, a] {
            TabOptions options = m_options;
            options.dualOpens = a->data().toString();
            setTabOptions(options);
        });
    connect(m_dualFolderAction, &QAction::triggered, this, [this] {
        FolderTab *tab = activeTab();
        const QString start = m_options.dualFolder.isEmpty() ? tab->currentPath()
                                                             : FolderAliases::expand(m_options.dualFolder, QDir::homePath());
        ChooseFolderDialog dialog(tr("Folder for the New Side"), start, tab->currentPath(), folderPicker(), this);
        dialog.setPrompt(tr("Folder the new side opens in:"));
        dialog.setCompletionOptions(m_options.completionOptions());
        TabOptions options = m_options;
        if (dialog.exec() == QDialog::Accepted && !dialog.folder().isEmpty()) {
            options.dualOpens = QStringLiteral("folder");
            options.dualFolder = dialog.folder();
        }
        // Cancelled, the choice stays as it was.
        setTabOptions(options);
    });
    m_dualGroupMenu = m_dualOpensMenu->addMenu(QString());
    connect(m_dualGroupMenu, &QMenu::aboutToShow, this, [this] {
        m_dualGroupMenu->clear();
        const QStringList names = m_settings ? SavedSets::tabGroupNames(*m_settings) : QStringList();
        for (const QString &name : names) {
            QAction *a = m_dualGroupMenu->addAction(QString(name).replace('&', "&&"));
            a->setCheckable(true);
            a->setChecked(m_options.dualOpens == QLatin1String("group") && m_options.dualGroup == name);
            connect(a, &QAction::triggered, this, [this, name] {
                TabOptions options = m_options;
                options.dualOpens = QStringLiteral("group");
                options.dualGroup = name;
                setTabOptions(options);
            });
        }
        if (names.isEmpty())
            m_dualGroupMenu->addAction(tr("No tab groups saved"))->setEnabled(false);
    });
    m_dualOpensMenu->addSeparator();
    choice(m_dualOpensMenu, &TabOptions::dualNewSource, QT_TR_NOOP("Make the New Side the Source"));
    // LST-29.
    m_appearanceMenu = m_windowSettingsMenu->addMenu(QString());
    auto *appearances = new QActionGroup(this);
    for (Theme::Appearance appearance : {Theme::Appearance::Follow, Theme::Appearance::Dark, Theme::Appearance::Light}) {
        QAction *a = m_appearanceMenu->addAction(QString());
        a->setCheckable(true);
        a->setData(Theme::appearanceId(appearance));
        appearances->addAction(a);
        connect(a, &QAction::triggered, this, [this, a] {
            TabOptions options = m_options;
            options.appearance = a->data().toString();
            setTabOptions(options);
        });
    }
    // LST-16: what the title shows.
    m_titleMenu = m_windowSettingsMenu->addMenu(QString());
    auto *titles = new QActionGroup(this);
    m_titleFolder = m_titleMenu->addAction(QString());
    m_titlePath = m_titleMenu->addAction(QString());
    for (QAction *a : {m_titleFolder, m_titlePath}) {
        a->setCheckable(true);
        titles->addAction(a);
        connect(a, &QAction::triggered, this, [this, a] {
            TabOptions options = m_options;
            options.windowTitle = a == m_titlePath ? QStringLiteral("path") : QStringLiteral("folder");
            setTabOptions(options);
        });
    }
    m_titleMenu->addSeparator();
    choice(m_titleMenu, &TabOptions::titleShowsLayout, QT_TR_NOOP("Show the Layout's Name"));
    // LST-33: what plain Tab does.
    m_tabKeyMenu = m_windowSettingsMenu->addMenu(QString());
    auto *tabKeys = new QActionGroup(this);
    m_tabKeySwaps = m_tabKeyMenu->addAction(QString());
    m_tabKeyMoves = m_tabKeyMenu->addAction(QString());
    for (QAction *a : {m_tabKeySwaps, m_tabKeyMoves}) {
        a->setCheckable(true);
        tabKeys->addAction(a);
        connect(a, &QAction::triggered, this, [this, a] {
            TabOptions options = m_options;
            options.tabMovesThroughWindow = a == m_tabKeyMoves;
            setTabOptions(options);
        });
    }
    m_settingsMenu->addSeparator();
    m_treeOptions = action(m_settingsMenu, {}, [this] { editTreeOptions(); });
    m_globalFilters = action(m_settingsMenu, {}, [this] { editGlobalFilters(); });

    for (QAction *a : {m_newWindow, m_duplicateWindow})
        a->setVisible(m_manager);
    m_closedWindowsMenu->menuAction()->setVisible(m_manager);

    // CUST-17: every key, listed from these menus.
    // ? opens it too, from the file list (see eventFilter).
    m_guide = action(m_helpMenu, {QKeySequence(Qt::SHIFT | Qt::Key_F1)}, [this] { showGuide(); });
    m_shortcuts = action(m_helpMenu, {QKeySequence(Qt::Key_F1)}, [this] { showShortcuts(); });
    m_helpMenu->addSeparator();
    m_about = action(m_helpMenu, {}, [this] { showAbout(); });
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
    FolderAliases::setUser(options.aliases);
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
    for (FolderTree *t : m_trees)
        t->setOptions(tree, options.filter, inTree);
    m_favoritesBar->setFavorites(options.favorites.bar);
    m_favoritesBar->setVisible(options.favoritesBar);
    m_viewer->setWrapText(options.viewerWrap);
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
    FolderTab::setSelectFirst(options.selectFirst);
    FileModel::setNewAtEnd(options.newAtEnd);
    FolderTab::setSingleClickOpens(options.singleClickOpens);
    FileModel::setDetailTips(options.detailTips);
    FolderHistory::instance()->setOptions({options.historyRecord, options.historyArchives, options.historySkipTransit});
    OperationLog::instance()->setEnabled(options.logOperations);
    Jobs::instance()->setOnePerDrive(options.onePerDrive);
    Thumbnails::setSaving(options.thumbnailCache);
    Thumbnails::setThumbnailers(options.thumbnailers);
    Jobs::instance()->setProgressWindows(options.progressWindows);
    OperationLog::instance()->setLimit(options.logLimit);
    updateQuickShowText();
    if (m_imageViewer)
        m_imageViewer->setEnlarge(options.imageViewerEnlarge);
    if (Theme *theme = Theme::app())
        theme->setAppearance(Theme::appearanceFromId(options.appearance));
    placeTrees();
    updateOptionActions();
    updateChrome();
    refreshPreferences();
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

void MainWindow::fillClosedWindowsMenu() {
    m_closedWindowsMenu->clear();
    m_closedWindowsMenu->addAction(m_reopenWindow);
    if (!m_manager || m_manager->closedWindows().isEmpty())
        return;
    m_closedWindowsMenu->addSeparator();
    const QList<ListerState> &closed = m_manager->closedWindows();
    for (int i = 0; i < closed.size(); ++i) {
        const QString path = closed.at(i).activePath();
        QString name = QFileInfo(path).fileName();
        if (name.isEmpty())
            name = path;
        const QString text = tr("%1 (%n tabs)", "", closed.at(i).tabCount()).arg(name.replace('&', "&&"));
        QAction *a = m_closedWindowsMenu->addAction(text + '\t' + path);
        connect(a, &QAction::triggered, this, [this, i] { m_manager->reopenClosedWindow(i); });
    }
}

void MainWindow::updateOptionActions() {
    for (QAction *a : std::as_const(m_dropActions))
        a->setChecked(a->data().toString() == m_options.dropAction);
    m_whenExistsActions.at(int(WhenExistsNames::fromId(m_options.whenExists)))->setChecked(true);
    for (const OptionAction &o : std::as_const(m_optionActions))
        o.action->setChecked(m_options.*(o.field));
    m_renameSelectActions.at(int(m_options.renameSelection()))->setChecked(true);
    m_showHidden->setChecked(m_options.filter.showHidden);
    m_showFavoritesBar->setChecked(m_options.favoritesBar);
    // The two delete commands swap places when Delete deletes for good.
    m_trash->setText(m_options.useTrash ? tr("Move to Trash") : tr("Delete Permanently…"));
    m_deleteForever->setText(m_options.useTrash ? tr("Delete Permanently…") : tr("Move to Trash"));
    QAction *const positions[] = {m_tabsTop, m_tabsBottom, m_tabsLeft, m_tabsRight};
    positions[int(m_options.position)]->setChecked(true);
    m_optNewTabButton->setChecked(m_options.newTabButton);
    m_optNextToCurrent->setChecked(m_options.openNextToCurrent);
    m_optCloseButtons->setChecked(m_options.closeButtons);
    m_optDoubleClickCloses->setChecked(m_options.doubleClickCloses);
    m_optCloseWithLastTab->setChecked(m_options.closeWindowWithLastTab);
    m_optCloseOnEject->setChecked(m_options.closeTabsOnEject);
    m_optFindExisting->setChecked(m_options.findExistingTab);
    m_optSwitcher->setChecked(m_options.ctrlTabSwitcher);
    m_optTabIcons->setChecked(m_options.tabFolderIcons);
    m_optTabNumbers->setChecked(m_options.tabNumbers);
    m_optTabDrives->setChecked(m_options.tabDriveNames);
    m_shortenActions.at(int(m_options.tabShortening))->setChecked(true);
    m_optBackgroundTabs->setChecked(m_options.updateBackgroundTabs);
    for (QAction *a : m_dragSwitchMenu->actions())
        a->setChecked(a->data().toInt() == m_options.tabDragSwitchMs);
    (m_options.tabMovesThroughWindow ? m_tabKeyMoves : m_tabKeySwaps)->setChecked(true);
    (m_options.windowTitle == QLatin1String("path") ? m_titlePath : m_titleFolder)->setChecked(true);
    for (QAction *a : m_statusBarMenu->actions())
        a->setChecked(a->data().toString() == m_options.statusBar);
    for (QAction *a : {m_dualKeep, m_dualSame, m_dualFolderAction})
        a->setChecked(a->data().toString() == m_options.dualOpens);
    m_dualGroupMenu->menuAction()->setCheckable(true);
    m_dualGroupMenu->menuAction()->setChecked(m_options.dualOpens == QLatin1String("group"));
    m_dualFolderAction->setText(m_options.dualFolder.isEmpty()
                                    ? tr("Show a Set Folder…")
                                    : tr("Show a Set Folder (%1)…").arg(m_options.dualFolder));
    for (QAction *a : m_appearanceMenu->actions())
        a->setChecked(a->data().toString() == Theme::appearanceId(Theme::appearanceFromId(m_options.appearance)));
    m_otherSide->setText(m_options.tabMovesThroughWindow ? tr("Other Side")
                                                         : tr("Other Side") + QStringLiteral("\tTab"));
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

void MainWindow::fillClosedTabsMenu() {
    m_closedMenu->clear();
    m_closedMenu->addAction(m_reopenTab);
    if (!m_closedTabs.isEmpty())
        m_closedMenu->addSeparator();
    for (int i = 0; i < m_closedTabs.size(); ++i) {
        const QString &path = m_closedTabs.at(i).tab.path;
        QString name = QFileInfo(path).fileName();
        if (name.isEmpty())
            name = path;
        QAction *a = m_closedMenu->addAction(name.replace('&', "&&") + '\t' + path);
        connect(a, &QAction::triggered, this, [this, i] { reopenClosedTab(i); });
    }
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

void MainWindow::ejectDrive(const QString &path) {
    // ARC-09: a phone or camera goes through gvfs.
    const Devices::Device phone = Devices::Watcher::instance()->deviceFor(path);
    if (!phone.uri.isEmpty()) {
        showBriefly(tr("Ejecting %1…").arg(phone.name));
        Devices::Watcher::instance()->eject(path, this, [this, phone](const QString &error) {
            if (error.isEmpty()) {
                const QString text = tr("%1 can be unplugged now.").arg(phone.name);
                statusBar()->showMessage(text, 10000);
                Notify::send(text, {}, QStringLiteral("phone"));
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
    showBriefly(tr("Ejecting %1…").arg(name));
    static UDisksEjector udisks;
    DriveEjector *ejector = m_ejector ? m_ejector : &udisks;
    ejector->eject(device, this, [this, mountPoint, name](const DriveEjector::Result &result) {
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

void MainWindow::closeTabsOn(const QStringList &mountPoints) {
    // Go > Eject This Drive looks again.
    m_ejectCheckedFor.clear();
    if (!m_options.closeTabsOnEject)
        return;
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
    syncTrees();
    m_showTree->setChecked(m_treeShown);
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
    for (QAction *a : {m_cut, m_copy, m_duplicate, m_trash, m_deleteForever})
        a->setEnabled(selected);
    m_extractMenu->setEnabled(selected);
    m_createArchive->setEnabled(selected && !tab->isInArchive());
    m_checksums->setEnabled(selected && !tab->isInArchive());
    m_openWith->setEnabled(selected && !tab->isInArchive());
    m_extractToOther->setEnabled(m_dual);
    updateTransferActions();
    m_rename->setEnabled(items);
    m_renameSeveral->setEnabled(selected);
    for (QAction *a : {m_selectAll, m_selectFiles, m_selectFolders, m_selectEmpty, m_invertSelection, m_selectMatching})
        a->setEnabled(items);
    for (QAction *a : {m_selectMissing, m_selectShared, m_selectNewer})
        a->setEnabled(items && partnerTab());
    m_selectNone->setEnabled(selected);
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
        m_rememberOnClose->setChecked(m_manager->remembersOnClose());
        m_pairWindows->setChecked(m_manager->pairsWindows());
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
    for (QAction *a : {m_copyToOther, m_moveToOther, m_copyTo, m_moveTo})
        a->setEnabled(source && source->selectedCount() > 0);
    m_makeLinkMenu->setEnabled(source && source->selectedCount() > 0 && !source->isInArchive());
    for (QAction *a : {m_linkSymbolic, m_linkRelative, m_linkHard})
        a->setEnabled(destinationTab());
    const bool here = source == activeTab();
    if (here) {
        m_copyToOther->setText(tr("Copy to Other Side"));
        m_moveToOther->setText(tr("Move to Other Side"));
        m_copyTo->setText(tr("Copy To…"));
        m_moveTo->setText(tr("Move To…"));
    } else if (m_dual) {
        m_copyToOther->setText(tr("Copy from Source Side"));
        m_moveToOther->setText(tr("Move from Source Side"));
        m_copyTo->setText(tr("Copy from Source Side To…"));
        m_moveTo->setText(tr("Move from Source Side To…"));
    } else {
        m_copyToOther->setText(tr("Copy from Source Window"));
        m_moveToOther->setText(tr("Move from Source Window"));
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
    if (!watched->isWidgetType())
        return QMainWindow::eventFilter(watched, event);
    auto *widget = static_cast<QWidget *>(watched);
    if (widget->window() != this)
        return QMainWindow::eventFilter(watched, event);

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
    } else if (event->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(event)->text() == QStringLiteral("?") &&
               qobject_cast<QAbstractItemView *>(widget) && !qobject_cast<FolderTreeView *>(widget) && sideOf(widget) >= 0) {
        // Read from the typed text, so it is ? on any keyboard layout.
        showShortcuts();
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

void MainWindow::closeEvent(QCloseEvent *event) {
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

void MainWindow::retranslate() {
    m_fileMenu->setTitle(tr("&File"));
    m_open->setText(tr("Open") + QStringLiteral("\tEnter"));
    m_openInNewTab->setText(tr("Open in New Tab"));
    m_openInOtherSide->setText(tr("Open on Other Side"));
    m_openTerminal->setText(tr("Open Terminal Here"));
    m_openWith->setText(tr("Open With…"));
    m_createFolder->setText(tr("Create Folder…"));
    m_newFileMenu->setTitle(tr("New File"));
    m_newTextFile->setText(tr("Empty Text File"));
    m_rename->setText(tr("Rename"));
    m_renameSeveral->setText(tr("Rename Several…"));
    m_duplicate->setText(tr("Duplicate"));
    m_extractMenu->setTitle(tr("Extract"));
    m_extractHere->setText(tr("Here"));
    m_extractToFolder->setText(tr("To a New Folder"));
    m_extractToOther->setText(tr("To the Other Side"));
    m_extractTo->setText(tr("To a Folder…"));
    m_createArchive->setText(tr("Create Archive…"));
    m_properties->setText(tr("Properties"));
    m_checksums->setText(tr("Checksums…"));
    m_newWindow->setText(tr("New Window"));
    m_closeWindow->setText(tr("Close Window"));
    m_quit->setText(tr("Quit"));

    m_editMenu->setTitle(tr("&Edit"));
    updateUndo();
    m_cut->setText(tr("Cut"));
    m_copy->setText(tr("Copy"));
    m_paste->setText(tr("Paste"));
    m_pasteLinkMenu->setTitle(tr("Paste as Link"));
    m_pasteSymlink->setText(tr("Symbolic Link"));
    m_pasteRelative->setText(tr("Relative Symbolic Link"));
    m_pasteHardlink->setText(tr("Hard Link"));
    m_makeLinkMenu->setTitle(tr("Make Links"));
    m_linkSymbolic->setText(tr("Symbolic Links on the Other Side"));
    m_linkRelative->setText(tr("Relative Symbolic Links on the Other Side"));
    m_linkHard->setText(tr("Hard Links on the Other Side"));
    m_linkTo->setText(tr("Symbolic Links To…"));
    m_copyNamesMenu->setTitle(tr("Copy Names"));
    for (int i = 0; i < m_copyNameActions.size(); ++i)
        m_copyNameActions.at(i)->setText(NameFormat::title(NameFormat::Style(i)));
    m_copyNamesAs->setText(tr("Custom Format…"));
    updateTransferActions();
    m_selectAll->setText(tr("Select All"));
    m_selectMenu->setTitle(tr("Select"));
    m_selectFiles->setText(tr("Files Only"));
    m_selectFolders->setText(tr("Folders Only"));
    m_selectEmpty->setText(tr("Empty Folders"));
    m_selectNone->setText(tr("None") + QStringLiteral("\tEsc"));
    m_invertSelection->setText(tr("Invert Selection"));
    m_reselect->setText(tr("Reselect Previous"));
    m_selectMatching->setText(tr("Select Matching…"));
    m_findNext->setText(tr("Find Next"));
    m_findFiles->setText(tr("Find Files…"));
    m_findDuplicates->setText(tr("Find Duplicates…"));
    m_connect->setText(tr("Connect to Server…"));
    m_synchronise->setText(tr("Synchronise Folders…"));
    m_showLog->setText(tr("Operations Log"));
    m_utility->setPageTitle(QStringLiteral("log"), tr("Log"));
    m_utility->setPageTitle(QStringLiteral("sync"), tr("Synchronise"));
    m_selectMissing->setText(tr("Not on the Other Side"));
    m_selectShared->setText(tr("Also on the Other Side"));
    m_selectNewer->setText(tr("Newer Than on the Other Side"));
    m_utility->setPageTitle(QStringLiteral("find"), tr("Find"));
    m_utility->setPageTitle(QStringLiteral("duplicates"), tr("Duplicates"));
    m_findPrevious->setText(tr("Find Previous"));

    m_viewMenu->setTitle(tr("&View"));
    m_modeMenu->setTitle(tr("View Mode"));
    for (int m = 0; m < m_modeActions.size(); ++m)
        m_modeActions.at(m)->setText(ViewFormat::modeTitle(ViewFormat::Mode(m)));
    m_cycleMode->setText(tr("Next View Mode"));
    m_columnsMenu->setTitle(tr("Columns"));
    m_sortMenu->setTitle(tr("Sort By"));
    m_defaultFormatMenu->setTitle(tr("Default Format"));
    m_saveFormat->setText(tr("Make This Format the Default"));
    m_resetFormat->setText(tr("Go Back to the Default Format"));
    m_showHidden->setText(tr("Show Hidden Files"));
    m_addUpFolders->setText(tr("Add Up Folder Sizes"));
    m_filterBar->setText(tr("Filter Bar"));
    m_showTree->setText(tr("Folder Tree"));
    m_tabBarMenu->setTitle(tr("Tab Position"));
    m_showViewer->setText(tr("Viewer Pane"));
    m_showUtility->setText(tr("Utility Panel"));
    updateQuickShowText();
    m_viewerLayoutMenu->setTitle(tr("Viewer Pane Layout"));
    m_viewerBeside->setText(tr("Beside the Files"));
    m_viewerBelowAction->setText(tr("Below the Files"));
    m_viewerSwitch->setText(tr("Switch Layout"));
    m_viewerLock->setText(tr("Lock Viewer Pane"));
    m_tabsTop->setText(tr("Top"));
    m_tabsBottom->setText(tr("Bottom"));
    m_tabsLeft->setText(tr("Left"));
    m_tabsRight->setText(tr("Right"));
    m_dualAction->setText(tr("Dual Display"));
    m_dualLayoutMenu->setTitle(tr("Dual Display Layout"));
    m_sideBySide->setText(tr("Side by Side"));
    m_stacked->setText(tr("Stacked"));
    m_toggleLayout->setText(tr("Switch Layout"));
    m_evenSplit->setText(tr("Even Split"));
    m_widenSide->setText(tr("Widen This Side"));
    m_narrowSide->setText(tr("Narrow This Side"));
    // Named apart from a tab's lock, which keeps a tab on its folder.
    m_lockMenu->setTitle(tr("Source and Destination"));
    m_unlock->setText(tr("Follow the Active Side"));
    m_lockSource->setText(tr("Keep This Side as Source"));
    m_lockDestination->setText(tr("Keep This Side as Destination"));

    m_goMenu->setTitle(tr("&Go"));
    m_back->setText(tr("Back"));
    m_forward->setText(tr("Forward"));
    m_up->setText(tr("Up"));
    m_root->setText(tr("Root"));
    m_editPath->setText(tr("Edit Path"));
    // Tab may go through the window instead (LST-33).
    m_otherSide->setText(m_options.tabMovesThroughWindow ? tr("Other Side")
                                                         : tr("Other Side") + QStringLiteral("\tTab"));
    m_swapFolders->setText(tr("Swap Folders with Other Side"));
    m_folderToOtherSide->setText(tr("Show This Folder on Other Side"));
    m_focusMenu->setTitle(tr("Move the Keyboard To"));
    m_navLockAction->setText(tr("Navigation Lock"));
    m_pairsMenu->setTitle(tr("Paired Folders"));
    m_goPaired->setText(tr("Show the Paired Folder on Other Side"));
    m_pairWithOther->setText(tr("Pair This Folder with Other Side's…"));
    m_editPairs->setText(tr("Edit Paired Folders…"));
    m_focusLeft->setText(m_layout == Layout::Stacked ? tr("Top Files") : tr("Left Files"));
    m_focusRight->setText(m_layout == Layout::Stacked ? tr("Bottom Files") : tr("Right Files"));
    m_focusTree->setText(tr("Folder Tree"));
    m_focusLocation->setText(tr("Location Bar"));
    m_focusViewer->setText(tr("Viewer Pane"));
    m_focusNext->setText(tr("Next Part of the Window"));
    m_focusPrevious->setText(tr("Previous Part of the Window"));
    m_ejectDrive->setText(tr("Eject This Drive"));
    m_showTrash->setText(tr("Trash…"));
    m_goToTarget->setText(tr("Go to Link Target"));
    m_makeDefaultManager->setText(tr("Open Folders from Other Programs Here"));
    m_emptyTrash->setText(tr("Empty Trash…"));

    m_tabsMenu->setTitle(tr("&Tabs"));
    m_newTab->setText(tr("New Tab"));
    m_duplicateTab->setText(tr("Duplicate Tab"));
    m_closeTab->setText(tr("Close Tab"));
    m_closedMenu->setTitle(tr("Recently Closed Tabs"));
    m_reopenTab->setText(tr("Reopen Last Closed Tab"));
    m_nextTab->setText(tr("Next Tab"));
    m_previousTab->setText(tr("Previous Tab"));
    m_switchTab->setText(tr("Switch Tab…"));
    m_tabList->setText(tr("All Tabs…"));
    m_renameTab->setText(tr("Rename Tab…"));
    m_tabLockMenu->setTitle(tr("Lock Tab"));
    m_tabColorMenu->setTitle(tr("Colour"));
    m_tabHome->setText(tr("Go to the Tab's Home Folder"));
    m_makeHome->setText(tr("Make This Folder the Tab's Home"));
    m_moveTab->setText(tr("Move Tab to Other Side"));
    m_splitMenu->setTitle(tr("Split Tabs to the Right"));
    m_splitToSide->setText(tr("To the Other Side"));
    m_splitToWindow->setText(tr("To a New Window"));
    m_groupsMenu->setTitle(tr("Tab Groups"));
    m_saveGroup->setText(tr("Save Tabs as Group…"));
    m_openGroupMenu->setTitle(tr("Open Group"));
    m_addGroupMenu->setTitle(tr("Add Group's Tabs"));
    m_deleteGroupMenu->setTitle(tr("Delete Group"));

    m_favoritesMenu->setTitle(tr("F&avourites"));
    m_addFavorite->setText(tr("Add to Favourites…"));
    m_editFavorites->setText(tr("Edit Favourites…"));
    m_showFavoritesBar->setText(tr("Show Favourites Bar"));
    m_aliasMenu->setTitle(tr("Folder Aliases"));

    m_windowMenu->setTitle(tr("&Window"));
    m_duplicateWindow->setText(tr("Duplicate Window"));
    m_closedWindowsMenu->setTitle(tr("Recently Closed Windows"));
    m_reopenWindow->setText(tr("Reopen Last Closed Window"));
    m_layoutsMenu->setTitle(tr("Layouts"));
    m_saveLayout->setText(tr("Save Windows as Layout…"));
    m_openLayoutMenu->setTitle(tr("Open Layout"));
    m_hideLayoutMenu->setTitle(tr("Show in Open Layout"));
    m_deleteLayoutMenu->setTitle(tr("Delete Layout"));
    m_saveDefault->setText(tr("Save as Default Window"));

    m_settingsMenu->setTitle(tr("&Settings"));
    m_preferences->setText(tr("Preferences…"));
    m_recentMenu->setTitle(tr("Recent Folders"));
    m_collectionsMenu->setTitle(tr("Collections"));
    m_addToCollectionMenu->setTitle(tr("Add to Collection"));
    m_frequentMenu->setTitle(tr("Frequent Folders"));
    m_whenExistsMenu->setTitle(tr("When Names Are Taken"));
    for (int i = 0; i < m_whenExistsActions.size(); ++i)
        m_whenExistsActions.at(i)->setText(WhenExistsNames::title(WhenExists(i)));
    m_dropMenu->setTitle(tr("When Dropping Files"));
    for (QAction *a : std::as_const(m_dropActions))
        a->setText(FileDrag::behaviourTitle(a->data().toString()));
    m_deleteOptionsMenu->setTitle(tr("Deleting"));
    m_renameSelectMenu->setTitle(tr("Rename Starts With"));
    const char *const renameParts[] = {QT_TR_NOOP("The Name Without Extension Selected"), QT_TR_NOOP("The Whole Name Selected"),
                                       QT_TR_NOOP("The Extension Selected"), QT_TR_NOOP("The Cursor at the Start"),
                                       QT_TR_NOOP("The Cursor at the End")};
    for (int i = 0; i < m_renameSelectActions.size(); ++i)
        m_renameSelectActions.at(i)->setText(tr(renameParts[i]));
    m_findMenu->setTitle(tr("Find as You Type"));
    m_filterBarMenu->setTitle(tr("Filter Bar"));
    m_completionMenu->setTitle(tr("Path Completion"));
    for (const OptionAction &o : std::as_const(m_optionActions))
        o.action->setText(tr(o.text));
    m_tabSettingsMenu->setTitle(tr("Tabs"));
    m_optNewTabButton->setText(tr("Show New Tab Button"));
    m_optCloseButtons->setText(tr("Close Buttons on Tabs"));
    m_optNextToCurrent->setText(tr("Open New Tabs Next to Current"));
    m_optFindExisting->setText(tr("Switch to an Open Tab Instead of Duplicating"));
    m_optDoubleClickCloses->setText(tr("Double-Click Closes Tab"));
    m_optCloseWithLastTab->setText(tr("Closing Last Tab Closes Window"));
    m_optCloseOnEject->setText(tr("Close Tabs When Their Drive Is Removed"));
    m_optCloseOnEject->setToolTip(tr("When a USB stick is ejected or a share disconnected, its tabs close. "
                                     "Reopen Closed Tab brings them back."));
    m_optSwitcher->setText(tr("Ctrl+Tab Opens Switcher"));
    m_tabSizes->setText(tr("Tab Sizes…"));
    m_tabColorRules->setText(tr("Tab Colour Rules…"));
    m_optTabIcons->setText(tr("Show Folder Icons on Tabs"));
    m_optTabNumbers->setText(tr("Number the Tabs"));
    m_optTabDrives->setText(tr("Show Drive Names on Tabs"));
    m_optTabDrives->setToolTip(tr("For folders on a drive other than the system's, such as a USB stick or a "
                                  "network share"));
    m_optBackgroundTabs->setText(tr("Update Background Tabs as Files Change"));
    m_optBackgroundTabs->setToolTip(tr("Off, tabs you can't see catch up when you switch to them"));
    m_dragSwitchMenu->setTitle(tr("Switch to a Tab When Dragging Over It"));
    for (QAction *a : m_dragSwitchMenu->actions()) {
        const int ms = a->data().toInt();
        a->setText(ms == 0 ? tr("Never") : tr("After %1 Seconds").arg(QLocale().toString(ms / 1000.0, 'g', 2)));
    }
    m_shortenMenu->setTitle(tr("Shorten Long Names"));
    m_shortenActions.at(0)->setText(tr("In the Middle"));
    m_shortenActions.at(1)->setText(tr("At the End"));
    m_shortenActions.at(2)->setText(tr("By Fading Out"));
    m_viewerSettingsMenu->setTitle(tr("Viewer Pane"));
    m_viewerExclusions->setText(tr("Folders Without Previews…"));
    m_imageConverters->setText(tr("Image Converters…"));
    m_viewPicture->setText(tr("View Picture"));
    m_windowSettingsMenu->setTitle(tr("Windows"));
    m_rememberOnClose->setText(tr("Remember Window on Close"));
    m_pairWindows->setText(tr("Pair Windows as Source and Destination"));
    m_statusBarMenu->setTitle(tr("Status Bar"));
    m_statusBarMenu->actions().at(0)->setText(tr("One for the Window"));
    m_statusBarMenu->actions().at(1)->setText(tr("One for Each Side"));
    m_statusBarMenu->actions().at(2)->setText(tr("Off"));
    m_dualOpensMenu->setTitle(tr("Turning On Dual Display"));
    m_dualKeep->setText(tr("Keep the Other Side's Tabs"));
    m_dualSame->setText(tr("Show the Same Folder"));
    m_dualFolderAction->setText(m_options.dualFolder.isEmpty()
                                    ? tr("Show a Set Folder…")
                                    : tr("Show a Set Folder (%1)…").arg(m_options.dualFolder));
    m_dualGroupMenu->setTitle(tr("Show a Tab Group"));
    m_appearanceMenu->setTitle(tr("Appearance"));
    m_appearanceMenu->actions().at(0)->setText(tr("Follow the Desktop Theme"));
    m_appearanceMenu->actions().at(1)->setText(tr("Always Dark"));
    m_appearanceMenu->actions().at(2)->setText(tr("Always Light"));
    m_titleMenu->setTitle(tr("Window Title"));
    m_titleFolder->setText(tr("Folder Name"));
    m_titlePath->setText(tr("Full Path"));
    m_tabKeyMenu->setTitle(tr("Tab Key"));
    m_tabKeySwaps->setText(tr("Switches Between the Sides"));
    m_tabKeyMoves->setText(tr("Moves Through the Window"));
    m_treeOptions->setText(tr("Folder Tree Options…"));
    m_globalFilters->setText(tr("Global Filters…"));

    m_helpMenu->setTitle(tr("&Help"));
    m_guide->setText(tr("User Guide"));
    m_shortcuts->setText(tr("Keyboard Shortcuts"));
    m_about->setText(tr("About CargoHatch"));
    updateChrome();
}

OperationRunner *MainWindow::startOperation(FileOperation *operation, FolderTab *source) {
    operation->setWhenExists(WhenExistsNames::fromId(m_options.whenExists));
    operation->setAskBeforeMerging(m_options.askBeforeMerging);
    operation->setSkipIdentical(m_options.skipIdentical);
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

OperationRunner *MainWindow::copySelection(bool move, const QString &folder, FolderTab *from) {
    FolderTab *source = from ? from : sourceTab();
    // A collection's members stand for their files (COLL-01).
    const bool fromCollection = Collections::isInside(source->currentPath());
    const QStringList paths = Collections::resolve(source->selectedPaths());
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
    OperationRunner *runner = startOperation(new FileOperation(kind, paths, target), source);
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
        copySelection(move, dialog.folder(), from);
}

OperationRunner *MainWindow::duplicateSelection() {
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
        OperationRunner *runner = startOperation(new FileOperation(FileOperation::Kind::DuplicateInArchive, paths), tab);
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
            box.setInformativeText(tr("They won't go to the trash, and this can't be undone."));
        QPushButton *remove = box.addButton(permanently ? tr("Delete") : tr("Move to Trash"),
                                            permanently ? QMessageBox::DestructiveRole : QMessageBox::AcceptRole);
        box.setDefaultButton(permanently ? qobject_cast<QPushButton *>(box.button(QMessageBox::Cancel)) : remove);
        box.exec();
        if (box.clickedButton() != remove)
            return false;
    }
    return true;
}

OperationRunner *MainWindow::deletePaths(const QStringList &paths, bool reverse, FolderTab *tab) {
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
    return startOperation(new FileOperation(kind, paths), tab ? tab : activeTab());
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
    OperationRunner *runner = startOperation(new FileOperation(kind, paths), tab);
    // Land on the item after the deleted ones, so the keyboard carries on.
    if (!next.isEmpty()) {
        QPointer<FolderTab> guard = tab;
        const QString folder = tab->currentPath();
        connect(runner, &OperationRunner::finished, tab, [guard, folder, next] {
            if (guard && guard->currentPath() == folder)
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
    FileClipboard::instance()->setFiles(paths, cut);
    showBriefly(cut ? tr("%n items cut. Paste moves them.", "", int(paths.size()))
                    : tr("%n items copied. Paste puts copies in a folder.", "", int(paths.size())));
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
                QMenu *sub = menu->addMenu(QIcon::fromTheme(QStringLiteral("folder")), item.fileName().replace('&', "&&"));
                add(sub, item.absoluteFilePath(), depth + 1);
                if (sub->isEmpty())
                    sub->menuAction()->setVisible(false);
                continue;
            }
            // KDE's template descriptions aren't templates themselves.
            if (item.suffix() == QLatin1String("desktop"))
                continue;
            const QMimeType mime = mimes.mimeTypeForFile(item);
            QAction *a = menu->addAction(QIcon::fromTheme(mime.iconName(), QIcon::fromTheme(mime.genericIconName())),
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
    FolderTab *tab = activeTab();
    if (tab->refuseIfReadOnly())
        return false;
    const QString folder = tab->currentPath();
    if (Collections::isInside(folder)) {
        tab->showError(tr("A collection only holds what's added to it. Make the file in a folder, then add it."));
        return false;
    }
    const QString wanted = templateFile.isEmpty() ? tr("New Text File.txt") : QFileInfo(templateFile).fileName();
    if (!templateFile.isEmpty() && !QFileInfo(templateFile).isReadable()) {
        tab->showError(tr("The template %1 can't be read.").arg(templateFile));
        return false;
    }
    if (tab->isInArchive()) {
        // ARC-03: made in a private folder, then added like a copy.
        QString archive, inner;
        Archives::split(folder, &archive, &inner);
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
        if (templateFile.isEmpty() ? !QFile(made).open(QIODevice::WriteOnly) : !QFile::copy(templateFile, made)) {
            tab->showError(tr("%1 couldn't be made.").arg(name));
            return false;
        }
        selectCreated(startOperation(new FileOperation(FileOperation::Kind::Copy, {made}, folder), tab), tab, true);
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
        if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly))
            error = file.errorString();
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
    OperationLog::instance()->record(tr("New File"), {LoggedStep::created(path)});
    tab->selectNew({name}, true);
    return true;
}

void MainWindow::selectCreated(OperationRunner *runner, FolderTab *tab, bool rename) {
    const QString folder = tab->currentPath();
    const QStringList before = tab->selectedPaths();
    QPointer<FolderTab> guard = tab;
    connect(runner, &OperationRunner::finished, tab, [guard, folder, before, rename](FileOperation *op) {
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
            guard->selectNew(names, rename);
    });
}

OperationRunner *MainWindow::pasteFiles(const QString &folder) {
    FolderTab *tab = activeTab();
    if (folder.isEmpty() && tab->refuseIfReadOnly())
        return nullptr;
    const FileClipboard::Files files = FileClipboard::instance()->files();
    if (files.paths.isEmpty()) {
        showBriefly(files.remote ? tr("Only files on this computer can be pasted for now.")
                                 : tr("There are no files on the clipboard."));
        return nullptr;
    }
    if (Collections::isInside(folder.isEmpty() ? tab->currentPath() : folder)) {
        addToCollection(folder.isEmpty() ? tab->currentPath() : folder, files.paths);
        return nullptr;
    }
    auto *operation = new FileOperation(files.cut ? FileOperation::Kind::Move : FileOperation::Kind::Copy, files.paths,
                                        folder.isEmpty() ? tab->currentPath() : folder);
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
            if (op->isCancelled() || !op->errors().isEmpty() || !op->skipped().isEmpty()) {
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
        return startOperation(new FileOperation(FileOperation::Kind::Trash, drop.paths), source);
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
    auto *operation = new FileOperation(kind, Collections::resolve(drop.paths), drop.folder);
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
        tab->openName(QFileInfo(paths.first()).fileName());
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

OperationRunner *MainWindow::openFromArchive(FolderTab *tab, const QStringList &paths) {
    QString error;
    const QString folder = Archives::privateFolder(&error);
    if (folder.isEmpty()) {
        tab->showError(error);
        return nullptr;
    }
    auto *operation = new FileOperation(FileOperation::Kind::Extract, paths, folder);
    OperationRunner *runner = OperationRunner::start(operation, this);
    QPointer<FolderTab> guard = tab;
    connect(runner, &OperationRunner::finished, this, [guard, paths](FileOperation *op) {
        QStringList failed;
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
            if (!FolderTab::openFile(path))
                failed << QFileInfo(path).fileName();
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
            dialog.setPrompt(tr("Extract to:"), tr("Extract"));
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
    const QStringList items = tab->selectedPaths();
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
    const QStringList items = tab->selectedPaths();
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
    OperationLog::instance()->record(made.size() > 1 ? tr("New Folders") : tr("New Folder"), made);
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
    OperationLog::instance()->record(tr("Rename"), {LoggedStep::renamed(parent, {qMakePair(oldName, newName)})});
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
}

void MainWindow::addFavorite(const QString &path, bool onBar) {
    const QString item = path.isEmpty() ? activeTab()->currentPath() : path;
    Favorite f = Favorite::folder(item);
    const QFileInfo info(item);
    if (info.exists() && !info.isDir())
        f.type = Favorite::Type::File;
    f.name = f.title();
    TabOptions options = m_options;
    if (onBar) {
        options.favorites.bar << f;
        if (options.favoritesAutoSort)
            FavoriteList::sort(&options.favorites.bar);
    } else {
        FavoriteDialog dialog(options.favorites, f, options.favoritesAutoSort, folderPicker(), this);
        if (dialog.exec() != QDialog::Accepted)
            return;
        options.favorites = dialog.list();
        // Adding to a bar that isn't there would look as if nothing happened.
        options.favoritesBar |= dialog.isOnBar();
    }
    setTabOptions(options);
}

void MainWindow::editFavorites(QWidget *over) {
    FavoritesDialog dialog(m_options.favorites, m_options.favoritesAutoSort, folderPicker(), over ? over : this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    TabOptions options = m_options;
    options.favorites = dialog.list();
    options.favoritesAutoSort = dialog.autoSort();
    setTabOptions(options);
}

namespace {

// "~/Work" for a folder in the home folder.
QString homeShortened(const QString &path) {
    const QString home = QDir::homePath();
    return path == home ? QStringLiteral("~") : path.startsWith(home + '/') ? '~' + path.mid(home.size()) : path;
}

void collectFolders(const QList<Favorite> &list, QStringList *paths) {
    for (const Favorite &f : list) {
        if (f.type == Favorite::Type::Folder)
            *paths << f.realPath();
        collectFolders(f.children, paths);
    }
}

} // namespace

void MainWindow::fillRecentMenu() {
    m_recentMenu->clear();
    const QString here = activeTab() ? activeTab()->currentPath() : QString();
    int shown = 0;
    if (m_options.historyRecord)
        for (const FolderHistory::Visit &v : FolderHistory::instance()->recent(m_options.recentSize + 1)) {
            if (v.path == here || shown >= m_options.recentSize)
                continue;
            if (!Archives::isInside(v.path) && !QFileInfo(v.path).isDir())
                continue;
            QAction *a = m_recentMenu->addAction(homeShortened(v.path).replace('&', "&&"));
            a->setToolTip(v.path);
            const QString path = v.path;
            connect(a, &QAction::triggered, this, [this, path] { activeTab()->openPath(path); });
            ++shown;
        }
    if (shown == 0)
        m_recentMenu->addAction(m_options.historyRecord ? tr("No folders yet") : tr("Turned off in Preferences"))
            ->setEnabled(false);
    m_recentMenu->addSeparator();
    m_recentMenu->addAction(tr("Clear Recent Folders"), this, &MainWindow::clearFoldersVisited)->setEnabled(shown);
}

void MainWindow::fillFrequentMenu() {
    m_frequentMenu->clear();
    QStringList favorites;
    collectFolders(m_options.favorites.items, &favorites);
    collectFolders(m_options.favorites.bar, &favorites);
    int shown = 0;
    if (m_options.historyRecord && m_options.frequentShow)
        for (const FolderHistory::Visit &v :
             FolderHistory::instance()->frequent(10, m_options.frequentMinimum, m_options.frequentExclusions, favorites)) {
            if (!Archives::isInside(v.path) && !QFileInfo(v.path).isDir())
                continue;
            QAction *a = m_frequentMenu->addAction(homeShortened(v.path).replace('&', "&&"));
            a->setToolTip(tr("%1, visited %n times", "", v.count).arg(v.path));
            const QString path = v.path;
            connect(a, &QAction::triggered, this, [this, path] { activeTab()->openPath(path); });
            ++shown;
        }
    if (shown == 0)
        m_frequentMenu->addAction(m_options.historyRecord && m_options.frequentShow ? tr("None yet")
                                                                                     : tr("Turned off in Preferences"))
            ->setEnabled(false);
    m_frequentMenu->addSeparator();
    const QString here = activeTab() ? activeTab()->currentPath() : QString();
    QAction *stop = m_frequentMenu->addAction(tr("Never Suggest This Folder"), this, [this, here] {
        TabOptions options = m_options;
        options.frequentExclusions << homeShortened(here);
        setTabOptions(options);
    });
    stop->setEnabled(!here.isEmpty() && !m_options.frequentExclusions.contains(homeShortened(here)));
}

void MainWindow::clearFoldersVisited() {
    FolderHistory::instance()->clear();
}

void MainWindow::clearClosed() {
    if (m_manager) {
        m_manager->clearClosedWindows();
        for (MainWindow *window : m_manager->windows())
            window->m_closedTabs.clear();
    } else {
        m_closedTabs.clear();
    }
    updateChrome();
}

void MainWindow::clearBackAndForward() {
    const QList<MainWindow *> windows = m_manager ? m_manager->windows() : QList<MainWindow *>{this};
    for (MainWindow *window : windows)
        for (FileDisplay *display : window->m_displays)
            for (int i = 0; i < display->tabCount(); ++i) {
                FolderTab *tab = display->tab(i);
                tab->setHistory(History::fromEntries({tab->currentPath()}, 0));
            }
    updateChrome();
}

void MainWindow::clearTyped() {
    TabOptions options = m_options;
    options.selectPatterns.clear();
    options.renameRecent.clear();
    options.createNames.clear();
    setTabOptions(options);
}

void MainWindow::fillFavoritesMenu() {
    for (QAction *a : std::as_const(m_favoriteItems)) {
        // A branch's entry belongs to its menu.
        if (a->menu())
            delete a->menu();
        else
            delete a;
    }
    m_favoriteItems.clear();
    if (m_options.favorites.isEmpty())
        return;
    m_favoriteItems << m_favoritesMenu->addSeparator();
    QList<Favorite> list = m_options.favorites.items;
    if (!m_options.favorites.bar.isEmpty())
        list.prepend(Favorite::branch(tr("Favourites Bar"), m_options.favorites.bar));
    m_favoriteItems << FavoriteMenus::fill(m_favoritesMenu, list, this);
}

void MainWindow::openFavorite(const Favorite &f, bool newTab, bool otherSide) {
    const QString path = f.realPath();
    if (f.type == Favorite::Type::File) {
        if (!QFileInfo::exists(path) || !QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
            activeTab()->showError(tr("Couldn't open %1.").arg(path));
        return;
    }
    if (f.type != Favorite::Type::Folder)
        return;
    QString error;
    // A new tab on a folder that isn't there would show home instead.
    if (FolderTab::checkFolder(path, &error).isEmpty()) {
        activeTab()->showError(error);
        return;
    }
    if (newTab)
        m_displays[m_active]->openInNewTab(path);
    else if (otherSide)
        otherSideTab()->openPath(path);
    else
        activeTab()->openPath(path);
}

void MainWindow::openAll(const QList<Favorite> &favorites) {
    constexpr int kAsk = 15;
    QList<Favorite> folders;
    for (const Favorite &f : favorites)
        if (f.type == Favorite::Type::Folder)
            folders << f;
    if (folders.size() > kAsk &&
        QMessageBox::question(this, tr("Open All in Tabs"), tr("Open %n folders in tabs?", "", int(folders.size()))) !=
            QMessageBox::Yes)
        return;
    for (const Favorite &f : std::as_const(folders))
        openFavorite(f, true, false);
}

void MainWindow::showFavoriteMenu(int index, const QPoint &position) {
    auto *menu = new QMenu(this);
    connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
    const QList<Favorite> bar = m_options.favorites.bar;
    if (index >= 0 && index < bar.size()) {
        const Favorite f = bar.at(index);
        // Another window may have changed the bar while the menu was open.
        auto change = [this, index, f](auto edit) {
            TabOptions options = m_options;
            if (index >= options.favorites.bar.size() || !(options.favorites.bar.at(index) == f))
                return;
            edit(&options.favorites.bar);
            setTabOptions(options);
        };
        if (f.type == Favorite::Type::Branch) {
            connect(menu->addAction(tr("Open All in Tabs")), &QAction::triggered, this, [this, f] { openAll(f.children); });
        } else {
            QAction *open = menu->addAction(tr("Open"));
            menu->setDefaultAction(open);
            connect(open, &QAction::triggered, this, [this, f] { openFavorite(f, false, false); });
            if (f.type == Favorite::Type::Folder) {
                connect(menu->addAction(tr("Open in New Tab")), &QAction::triggered, this,
                        [this, f] { openFavorite(f, true, false); });
                connect(menu->addAction(tr("Open on Other Side")), &QAction::triggered, this,
                        [this, f] { openFavorite(f, false, true); });
            }
            menu->addSeparator();
            connect(menu->addAction(tr("Edit…")), &QAction::triggered, this, [this, change, f, index] {
                FavoriteDialog dialog(f, folderPicker(), this);
                if (dialog.exec() != QDialog::Accepted)
                    return;
                const Favorite edited = dialog.favorite();
                change([&](QList<Favorite> *list) { (*list)[index] = edited; });
            });
        }
        connect(menu->addAction(tr("Remove")), &QAction::triggered, this, [this, change, f, index] {
            if (!f.children.isEmpty() &&
                QMessageBox::question(this, tr("Delete Branch"),
                                      tr("Delete the branch %1 and everything in it?").arg(f.title())) != QMessageBox::Yes)
                return;
            change([&](QList<Favorite> *list) { list->removeAt(index); });
        });
        menu->addSeparator();
    }
    connect(menu->addAction(tr("Add This Folder to the Bar")), &QAction::triggered, this, [this] { addFavorite({}, true); });
    menu->addAction(m_editFavorites);
    menu->addAction(m_showFavoritesBar);
    menu->popup(position);
}

void MainWindow::createTrees() {
    for (int t = 0; t < 3; ++t) {
        FolderTree *tree = new FolderTree(t < 2 ? static_cast<QWidget *>(m_panels[t]) : m_outer);
        m_trees[t] = tree;
        tree->hide();
        connect(tree, &FolderTree::openRequested, this, [this, t](const QString &path) {
            // A phone or camera is mounted first (ARC-09).
            Devices::Watcher::instance()->ensureMounted(path, this, [this, t, path](const QString &error) {
                if (!error.isEmpty())
                    treeTab(t)->showError(error);
                else
                    treeTab(t)->openPath(path);
                // A locked tab opens it elsewhere, and some can't be
                // opened; the tree goes back to where the tab is.
                syncTrees();
            });
        });
        connect(tree, &FolderTree::newTabRequested, this, [this, t](const QString &path) {
            const int side = t < 2 ? t : m_active;
            activateSide(side);
            m_displays[side]->openInNewTab(path);
        });
        connect(tree, &FolderTree::otherSideRequested, this, [this, t](const QString &path) {
            if (t < 2)
                activateSide(t);
            otherSideTab()->openPath(path);
        });
        connect(tree, &FolderTree::leaveRequested, this, [this, t] { treeTab(t)->setFocus(); });
        connect(tree, &FolderTree::cutRequested, this, [this](const QString &path) {
            FileClipboard::instance()->setFiles({path}, true);
            showBriefly(tr("%n items cut. Paste moves them.", "", 1));
        });
        connect(tree, &FolderTree::copyRequested, this, [this](const QString &path) {
            FileClipboard::instance()->setFiles({path}, false);
            showBriefly(tr("%n items copied. Paste puts copies in a folder.", "", 1));
        });
        connect(tree, &FolderTree::pasteRequested, this, [this](const QString &path) { pasteFiles(path); });
        connect(tree, &FolderTree::refused, this, [this] { showBriefly(tr("Use the file list to duplicate or select.")); });
        // TREE-10.
        connect(tree, &FolderTree::renameRequested, this, [this](const QString &path) { renameFolder(path); });
        connect(tree, &FolderTree::createFolderRequested, this, [this](const QString &path) { createFolder(path); });
        connect(tree, &FolderTree::trashRequested, this, [this](const QString &path) { deletePaths({path}, false); });
        connect(tree, &FolderTree::deleteRequested, this, [this](const QString &path) { deletePaths({path}, true); });
        connect(tree, &FolderTree::closeRequested, this, [this] { setTreeShown(false); });
        connect(tree, &FolderTree::menuRequested, this, [this, t](const QString &path, const QPoint &position) {
            treeMenu(t, path)->popup(position);
        });
        tree->setOpenFolders([this] {
            QStringList folders;
            for (const FileDisplay *display : m_displays)
                for (int i = 0; i < display->tabCount(); ++i)
                    folders << display->tab(i)->currentPath();
            return folders;
        });
    }
    // The displays get the room; trees keep their width.
    m_outer->setStretchFactor(m_outer->indexOf(m_splitter), 1);
    for (int side = 0; side < 2; ++side)
        m_panels[side]->setStretchFactor(m_panels[side]->indexOf(m_displays[side]), 1);
}

FolderTab *MainWindow::treeTab(int t) const {
    return t < 2 ? m_displays[t]->currentTab() : activeTab();
}

void MainWindow::showSide(int side, bool shown) {
    m_displays[side]->setVisible(shown);
    m_panels[side]->setVisible(shown);
}

void MainWindow::placeTrees() {
    const TreeOptions &o = m_options.tree;
    const bool each = m_dual && !o.shared;
    auto put = [](QSplitter *splitter, FolderTree *tree, QWidget *rest, bool right) {
        const bool isRight = splitter->indexOf(tree) > splitter->indexOf(rest);
        if (isRight != right) {
            splitter->insertWidget(right ? 1 : 0, tree);
            splitter->setStretchFactor(splitter->indexOf(tree), 0);
            splitter->setStretchFactor(splitter->indexOf(rest), 1);
        }
    };
    put(m_outer, m_trees[2], m_splitter, o.right);
    put(m_panels[0], m_trees[0], m_displays[0], o.right);
    put(m_panels[1], m_trees[1], m_displays[1], o.right || (o.secondOnRight && m_layout == Layout::SideBySide));
    for (int t = 0; t < 3; ++t) {
        const bool show = m_treeShown && (t == 2 ? !each : each);
        if (show != m_trees[t]->isHidden())
            continue;
        if (!show) {
            // Its width, for when it is next shown.
            if (m_trees[t]->isVisible())
                m_trees[t]->setPreferredWidth(m_trees[t]->width());
            if (m_trees[t]->isAncestorOf(QApplication::focusWidget()))
                treeTab(t)->setFocus();
        }
        m_trees[t]->setVisible(show);
        if (show) {
            auto *splitter = t < 2 ? m_panels[t] : m_outer;
            const int width = m_trees[t]->sizeHint().width();
            const int rest = qMax(0, splitter->width() - width);
            splitter->setSizes(splitter->indexOf(m_trees[t]) == 0 ? QList<int>{width, rest} : QList<int>{rest, width});
        }
    }
    syncTrees();
    // The trees have their new sizes once the window has been laid out.
    QTimer::singleShot(0, this, [this] {
        for (FolderTree *tree : m_trees)
            if (tree->isVisible())
                tree->showCurrent();
    });
}

void MainWindow::syncTrees() {
    if (!m_treeShown || m_closing)
        return;
    for (int t = 0; t < 3; ++t) {
        FolderTab *tab = treeTab(t);
        if (m_trees[t]->isHidden() || !tab)
            continue;
        if (m_options.tree.rememberTabs && m_treeTabs[t] != tab) {
            if (m_treeTabs[t]) {
                m_treeTabs[t]->setTreeBranches(m_trees[t]->expanded());
                m_trees[t]->follow(tab->currentPath());
                // A tab not seen before starts with what there is.
                if (tab->hasTreeBranches())
                    m_trees[t]->setExpanded(tab->treeBranches());
            }
        }
        m_treeTabs[t] = tab;
        m_trees[t]->follow(tab->currentPath());
    }
}

void MainWindow::setTreeShown(bool shown) {
    if (shown == m_treeShown)
        return;
    m_treeShown = shown;
    placeTrees();
    updateChrome();
}

void MainWindow::renameSeveral() {
    FolderTab *tab = activeTab();
    if (tab->refuseIfReadOnly())
        return;
    const QList<QPair<QString, bool>> items = tab->selectedItems();
    if (items.isEmpty())
        return;
    QSet<QString> others = tab->itemNames();
    for (const auto &item : items)
        others.remove(item.first);
    RenameDialog dialog(m_options.renameRules, items, others, this);
    dialog.setPresets(m_options.renamePresets);
    dialog.setRecent(m_options.renameRecent);
    const bool accepted = dialog.exec() == QDialog::Accepted;
    TabOptions options = m_options;
    options.renamePresets = dialog.presets();
    const BatchRename chosen = dialog.rules();
    if (accepted) {
        options.renameRules = chosen;
        // A list of names is for these items only.
        if (chosen.mode != BatchRename::Mode::List)
            options.rememberRename(chosen);
    }
    auto same = [](const QMap<QString, BatchRename> &a, const QMap<QString, BatchRename> &b) {
        if (a.keys() != b.keys())
            return false;
        for (auto it = a.begin(); it != a.end(); ++it)
            if (it.value().toMap() != b.value(it.key()).toMap())
                return false;
        return true;
    };
    // Presets saved or deleted stay so, even if the rename is cancelled.
    if (accepted || !same(options.renamePresets, m_options.renamePresets))
        setTabOptions(options);
    if (!accepted)
        return;
    // The folder may have changed while the dialog was open.
    QSet<QString> now = tab->itemNames();
    for (const auto &item : items)
        now.remove(item.first);
    tab->renameItems(chosen.plan(items, now));
}

namespace {
// One undo or redo at a time, for every window, as they share the log.
bool s_turning = false;
} // namespace

bool MainWindow::isTurning() {
    return s_turning;
}

bool MainWindow::undo() {
    return turn(true);
}

bool MainWindow::redo() {
    return turn(false);
}

bool MainWindow::turn(bool undoing) {
    OperationLog *log = OperationLog::instance();
    const LoggedOperation *next = undoing ? log->nextUndo() : log->nextRedo();
    if (s_turning) {
        showBriefly(tr("Wait for the last undo to finish."));
        return false;
    }
    if (!next) {
        showBriefly(undoing ? tr("There's nothing to undo.") : tr("There's nothing to redo."));
        return false;
    }
    if (!next->canBeUndone()) {
        activeTab()->showError(tr("%1 can't be undone, nor anything before it.").arg(next->title));
        return false;
    }
    const qint64 id = next->id;
    const QString title = next->title;
    const QList<LoggedStep> steps = next->steps;
    s_turning = true;
    updateUndo();
    showBriefly(undoing ? tr("Undoing %1…").arg(title) : tr("Redoing %1…").arg(title));
    struct Outcome {
        QList<LoggedStep> inverse;
        QStringList problems;
    };
    // Moving back across drives can take a while.
    auto *watcher = new QFutureWatcher<Outcome>(this);
    QPointer<MainWindow> self = this;
    connect(watcher, &QFutureWatcher<Outcome>::finished, this, [self, watcher, id, title, undoing] {
        const Outcome out = watcher->result();
        watcher->deleteLater();
        s_turning = false;
        OperationLog::instance()->turned(id, out.inverse, undoing);
        if (!self)
            return;
        // What came back is picked out wherever its folder shows.
        QHash<QString, QStringList> back;
        for (const LoggedStep &s : out.inverse) {
            if (s.kind == LoggedStep::Kind::Renamed)
                for (const auto &pair : s.names)
                    back[s.from] << pair.second;
            else if (s.kind == LoggedStep::Kind::Moved || s.kind == LoggedStep::Kind::Created)
                back[QFileInfo(s.to).path()] << QFileInfo(s.to).fileName();
        }
        for (FolderTab *tab : self->tabsByRecentUse())
            if (back.contains(tab->currentPath()))
                tab->selectNew(back.value(tab->currentPath()));
        QStringList touched;
        for (const LoggedStep &s : out.inverse)
            touched << s.from << s.to;
        FileModel::noteChanged(touched);
        if (!out.problems.isEmpty())
            self->activeTab()->showError(out.problems.size() == 1
                                             ? out.problems.first()
                                             : tr("%1 (and %n more)", "", int(out.problems.size() - 1))
                                                   .arg(out.problems.first()));
        else
            self->showBriefly(undoing ? tr("Undid %1.").arg(title) : tr("Redid %1.").arg(title));
        self->updateUndo();
    });
    watcher->setFuture(QtConcurrent::run([steps] {
        Outcome out;
        OperationLog::invert(steps, &out.inverse, &out.problems);
        return out;
    }));
    return true;
}

void MainWindow::updateUndo() {
    if (!m_undo)
        return;
    const OperationLog *log = OperationLog::instance();
    const LoggedOperation *undo = log->nextUndo();
    const LoggedOperation *redo = log->nextRedo();
    m_undo->setText(!undo                 ? tr("Undo")
                    : undo->canBeUndone() ? tr("Undo %1").arg(undo->title)
                                          : tr("Can't Undo %1").arg(undo->title));
    m_redo->setText(redo ? tr("Redo %1").arg(redo->title) : tr("Redo"));
    m_undo->setEnabled(undo && undo->canBeUndone() && !s_turning);
    m_redo->setEnabled(redo && !s_turning);
}

void MainWindow::setViewerShown(bool shown) {
    if (shown == m_viewerShown && m_viewer->isHidden() == !shown)
        return;
    if (!shown) {
        if (m_viewer->isVisible())
            m_viewerSize = m_viewerBelow ? m_viewer->height() : m_viewer->width();
        if (m_viewer->isAncestorOf(QApplication::focusWidget()))
            activeTab()->setFocus();
        m_viewer->stop();
    }
    m_viewerShown = shown;
    m_viewer->setVisible(shown);
    if (shown) {
        placeViewer();
        updatePreview();
    }
    updateChrome();
}

void MainWindow::createUtilityPanel() {
    m_utilitySplit = new QSplitter(Qt::Vertical, this);
    m_utilitySplit->setChildrenCollapsible(false);
    m_utilitySplit->setHandleWidth(4);
    m_utilitySplit->addWidget(m_viewSplit);
    m_utility = new UtilityPanel(m_utilitySplit);
    m_utilitySplit->addWidget(m_utility);
    m_utilitySplit->setStretchFactor(0, 1);
    m_utilitySplit->setStretchFactor(1, 0);
    m_utility->hide();
    // LST-13: the jobs under way, below everything, when there are any.
    auto *central = new QWidget(this);
    auto *centralLayout = new QVBoxLayout(central);
    centralLayout->setContentsMargins(0, 0, 0, 0);
    centralLayout->setSpacing(0);
    centralLayout->addWidget(m_utilitySplit, 1);
    m_jobsBar = new JobsBar(central);
    centralLayout->addWidget(m_jobsBar);
    setCentralWidget(central);
    connect(m_utility, &UtilityPanel::closeRequested, this, [this] { setUtilityShown(false); });

    m_findPanel = new FindPanel(m_settings, m_utility);
    m_utility->addPage(QStringLiteral("find"), m_findPanel);
    connect(m_findPanel, &FindPanel::openRequested, this, &MainWindow::openFound);
    connect(m_findPanel, &FindPanel::revealRequested, this, [this](const QString &path) {
        if (FolderTab *tab = activeTab())
            tab->reveal(path);
    });
    connect(m_findPanel, &FindPanel::copyRequested, this, [this](QStringList paths, bool cut) {
        if (Archives::isInside(paths.first())) {
            QString error;
            QApplication::setOverrideCursor(Qt::WaitCursor);
            paths = FileOperation::extractForHandOff(paths, FileOperation::kHandOffLimit, &error);
            QApplication::restoreOverrideCursor();
            if (!error.isEmpty() || paths.isEmpty()) {
                activeTab()->showError(error.isEmpty() ? tr("Nothing could be taken out of the archive.") : error);
                return;
            }
            cut = false;
        }
        FileClipboard::instance()->setFiles(paths, cut);
        showBriefly(cut ? tr("Cut %n items: paste them in a folder to move them.", nullptr, int(paths.size()))
                        : tr("Copied %n items.", nullptr, int(paths.size())));
    });
    connect(m_findPanel, &FindPanel::copyPathsRequested, this, [this](const QStringList &paths) {
        FileClipboard::instance()->setText(paths.join('\n'));
        showBriefly(tr("Copied the paths of %n items.", nullptr, int(paths.size())));
    });
    connect(m_findPanel, &FindPanel::propertiesRequested, this, [this](const QStringList &paths) { showProperties(paths); });
    // FIND-04.
    connect(m_findPanel, &FindPanel::showInTabRequested, this, [this](const QStringList &paths) { showFoundInTab(paths); });
    connect(m_findPanel, &FindPanel::addToCollectionRequested, this, [this](QString folder, const QStringList &paths) {
        if (folder.isEmpty())
            folder = newCollection();
        if (!folder.isEmpty())
            addToCollection(folder, paths);
    });
    connect(m_findPanel, &FindPanel::deleteRequested, this, [this](const QStringList &paths, bool reverse) {
        OperationRunner *runner = deletePaths(paths, reverse);
        if (!runner)
            return;
        // What went is taken out of the list.
        QPointer<FindPanel> panel = m_findPanel;
        connect(runner, &OperationRunner::finished, this, [panel, paths] {
            QStringList gone;
            for (const QString &path : paths)
                if (!QFileInfo::exists(path) && !QFileInfo(path).isSymLink())
                    gone << path;
            if (panel)
                panel->forget(gone);
        });
    });
    createDuplicatesPage();
    createSyncPage();
    m_logPanel = new LogPanel(m_utility);
    m_utility->addPage(QStringLiteral("log"), m_logPanel);
    connect(m_logPanel, &LogPanel::undoRequested, this, &MainWindow::undo);
    connect(m_logPanel, &LogPanel::redoRequested, this, &MainWindow::redo);
}

namespace {

// NET-14: asks for a login to a share; false if cancelled.
bool askLogin(QWidget *parent, const QString &message, bool withUser, bool withDomain, QString *user, QString *domain,
              QString *password) {
    QDialog dialog(parent);
    dialog.setWindowTitle(QCoreApplication::translate("MainWindow", "Log In"));
    auto *layout = new QFormLayout(&dialog);
    layout->setSizeConstraint(QLayout::SetFixedSize); // see ChooseFolderDialog
    auto *about = new QLabel(message, &dialog);
    about->setWordWrap(true);
    about->setMaximumWidth(dialog.fontMetrics().averageCharWidth() * 60);
    layout->addRow(about);
    auto *userEdit = new QLineEdit(*user, &dialog);
    auto *domainEdit = new QLineEdit(*domain, &dialog);
    auto *passwordEdit = new QLineEdit(&dialog);
    passwordEdit->setEchoMode(QLineEdit::Password);
    if (withUser)
        layout->addRow(QCoreApplication::translate("MainWindow", "&User:"), userEdit);
    if (withDomain)
        layout->addRow(QCoreApplication::translate("MainWindow", "&Domain:"), domainEdit);
    layout->addRow(QCoreApplication::translate("MainWindow", "&Password:"), passwordEdit);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QCoreApplication::translate("MainWindow", "Connect"));
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addRow(buttons);
    (withUser && user->isEmpty() ? userEdit : passwordEdit)->setFocus();
    if (dialog.exec() != QDialog::Accepted)
        return false;
    *user = userEdit->text();
    *domain = domainEdit->text();
    *password = passwordEdit->text();
    return true;
}

} // namespace

void MainWindow::askToConnect() {
    bool ok = false;
    QStringList offered = m_options.recentServers;
    if (offered.isEmpty())
        offered << QString();
    const QString uri = QInputDialog::getItem(
        this, tr("Connect to Server"),
        tr("The share's address, such as smb://nas/photos, sftp://me@server/home/me or ftp://ftp.example.org:"),
        offered, 0, true, &ok);
    if (!ok || uri.trimmed().isEmpty())
        return;
    if (!Devices::isRemoteAddress(uri)) {
        activeTab()->showError(tr("%1 isn't an address CargoHatch can connect to. It starts smb://, sftp://, "
                                  "ftp://, ftps://, dav://, davs://, nfs:// or afp://.").arg(uri.trimmed()));
        return;
    }
    connectToServer(uri.trimmed());
}

void MainWindow::connectToServer(const QString &uri, FolderTab *tab) {
    QPointer<FolderTab> target = tab ? tab : activeTab();
    showBriefly(tr("Connecting to %1…").arg(uri));
    Devices::Answerer answer = m_answerer;
    if (!answer) {
        // The user, domain and password come from one window, asked when
        // gio first wants any of them, and again if it asks again.
        struct Login {
            bool asked = false;
            int tries = 0;
            QString user, domain, password;
        };
        auto login = std::make_shared<Login>();
        const bool smb = uri.startsWith(QLatin1String("smb"), Qt::CaseInsensitive);
        QPointer<MainWindow> self = this;
        answer = [self, login, smb](const Devices::Prompt &p) -> std::optional<QString> {
            if (!self)
                return std::nullopt;
            if (p.label == QLatin1String("User") || (p.label == QLatin1String("Password") && !login->asked)) {
                const bool withUser = p.label == QLatin1String("User");
                if (withUser && login->user.isEmpty())
                    login->user = p.preset;
                // gio asks again after every failure, even when the server
                // isn't there at all, so three tries is enough.
                if (++login->tries > 3) {
                    self->activeTab()->showError(tr("Couldn't log in. Check the address, and that the server is on."));
                    return std::nullopt;
                }
                const QString message =
                    login->tries > 1 ? tr("That didn't work: check the user name and password, or that the server is "
                                          "there.") + "\n\n" + p.message
                                     : p.message;
                if (!askLogin(self, message, withUser, smb, &login->user, &login->domain, &login->password))
                    return std::nullopt;
                login->asked = true;
                if (withUser)
                    return login->user;
            }
            if (p.label == QLatin1String("Domain"))
                return login->domain.isEmpty() ? p.preset : login->domain;
            if (p.label == QLatin1String("Password")) {
                // A wrong password is asked for again, with the window.
                login->asked = false;
                return login->password;
            }
            if (!p.choices.isEmpty()) {
                QMessageBox box(QMessageBox::Question, tr("Connect to Server"), p.message, QMessageBox::NoButton, self);
                QList<QAbstractButton *> buttons;
                for (const QString &choice : p.choices)
                    buttons << box.addButton(choice, QMessageBox::AcceptRole);
                box.addButton(QMessageBox::Cancel);
                box.exec();
                const int i = int(buttons.indexOf(box.clickedButton()));
                if (i < 0)
                    return std::nullopt;
                return QString::number(i + 1);
            }
            bool ok = false;
            const QString text = QInputDialog::getText(self, tr("Connect to Server"), p.message + '\n' + p.label,
                                                       p.secret ? QLineEdit::Password : QLineEdit::Normal, p.preset, &ok);
            return ok ? std::optional<QString>(text) : std::nullopt;
        };
    }
    Devices::Watcher::instance()->connectTo(uri, this, answer, [this, target, uri](const QString &path, const QString &error) {
        FolderTab *tab = target ? target.data() : activeTab();
        if (!error.isEmpty()) {
            tab->showError(error);
            return;
        }
        statusBar()->clearMessage();
        tab->openPath(path);
        TabOptions options = m_options;
        options.recentServers.removeAll(uri);
        options.recentServers.prepend(uri);
        options.recentServers = options.recentServers.mid(0, 10);
        setTabOptions(options);
    });
}

LogPanel *MainWindow::showLog() {
    m_utility->showPage(QStringLiteral("log"));
    setUtilityShown(true);
    return m_logPanel;
}

void MainWindow::createSyncPage() {
    m_syncPanel = new SyncPanel(m_settings, m_utility);
    m_utility->addPage(QStringLiteral("sync"), m_syncPanel);
    connect(m_syncPanel, &SyncPanel::revealRequested, this, [this](const QString &path) {
        if (FolderTab *tab = activeTab())
            tab->reveal(path);
    });
    connect(m_syncPanel, &SyncPanel::syncRequested, this,
            [this](const SyncPanel::Plan &plan) { runSync(plan.sources, plan.targets, plan.trash); });
}

void MainWindow::runSync(const QStringList &sources, const QStringList &targets, const QStringList &trash) {
    QPointer<SyncPanel> panel = m_syncPanel;
    auto trashThen = [this, panel, trash](QStringList errors) {
        if (trash.isEmpty()) {
            if (panel)
                panel->synchronised(errors);
            return;
        }
        // Extras go to the trash, never for good, whatever Delete does.
        OperationRunner *runner = deletePaths(trash, !m_options.useTrash);
        if (!runner) {
            if (panel)
                panel->synchronised(errors);
            return;
        }
        connect(runner, &OperationRunner::finished, this, [panel, errors](FileOperation *op) {
            if (panel)
                panel->synchronised(errors + op->errors());
        });
    };
    if (sources.isEmpty()) {
        trashThen({});
        return;
    }
    auto *op = new FileOperation(FileOperation::Kind::Copy, sources);
    op->setTargets(targets);
    // What's different is what was chosen to be replaced; folders merge.
    op->setWhenExists(WhenExists::Replace);
    op->setAskBeforeMerging(false);
    op->setSkipIdentical(m_options.skipIdentical);
    op->setAskBeforeReplacingReadOnly(m_options.askBeforeReplacingReadOnly);
    OperationRunner *runner = OperationRunner::start(op, this);
    m_lastSync = runner;
    connect(runner, &OperationRunner::finished, this,
            [trashThen](FileOperation *done) { trashThen(done->errors()); });
}

OperationRunner *MainWindow::lastSync() const {
    return m_lastSync;
}

SyncPanel *MainWindow::synchroniseFolders() {
    if (!m_syncPanel->isComparing()) {
        FolderTab *left = m_dual ? m_displays[0]->currentTab() : sourceTab();
        FolderTab *right = m_dual ? m_displays[1]->currentTab() : destinationTab();
        auto folderOf = [](FolderTab *tab) { return tab && !tab->isInArchive() ? tab->currentPath() : QString(); };
        if (left || right)
            m_syncPanel->setFolders(folderOf(left), folderOf(right));
    }
    m_utility->showPage(QStringLiteral("sync"));
    setUtilityShown(true);
    m_syncPanel->focusFolders();
    return m_syncPanel;
}

void MainWindow::fillCollectionMenu(QMenu *menu, const std::function<void(const QString &)> &chosen,
                                    bool everything) {
    menu->clear();
    if (everything) {
        menu->addAction(tr("All Collections"), this, [chosen] {
            QDir().mkpath(Collections::root());
            chosen(Collections::root());
        });
        menu->addSeparator();
    }
    const QStringList names = Collections::names();
    for (const QString &name : names) {
        QString text = name;
        menu->addAction(QIcon::fromTheme(QStringLiteral("folder-bookmark")), text.replace('&', "&&"), this,
                        [chosen, name] { chosen(Collections::folderOf(name)); });
    }
    if (names.isEmpty())
        menu->addAction(tr("No collections yet"))->setEnabled(false);
    menu->addSeparator();
    menu->addAction(tr("New Collection…"), this, [this, chosen] {
        const QString folder = newCollection();
        if (!folder.isEmpty())
            chosen(folder);
    });
}

bool MainWindow::removeFromCollections(const QStringList &paths) {
    FolderTab *tab = activeTab();
    // Whole collections (or sub-collections) are asked about; members just go.
    QStringList collections;
    for (const QString &path : paths)
        if (!QFileInfo(path).isSymLink() && QFileInfo(path).isDir())
            collections << QFileInfo(path).fileName();
    if (!collections.isEmpty() &&
        QMessageBox::question(this, tr("Delete Collections"),
                              tr("Delete %1? The files in it stay where they are.", nullptr, int(collections.size()))
                                  .arg(collections.join(QStringLiteral(", ")))) != QMessageBox::Yes)
        return false;
    QString error;
    const int removed = Collections::remove(paths, &error);
    if (!error.isEmpty())
        tab->showError(error);
    if (removed > 0)
        showBriefly(tr("Took %n items out of the collection. The files are where they were.", nullptr, removed));
    return removed > 0;
}

QString MainWindow::newCollection(const QString *given) {
    QString name;
    if (given) {
        name = *given;
    } else {
        bool ok = false;
        name = QInputDialog::getText(this, tr("New Collection"), tr("Name:"), QLineEdit::Normal, QString(), &ok);
        if (!ok)
            return {};
    }
    QString error;
    if (!Collections::create(name, &error)) {
        activeTab()->showError(error);
        return {};
    }
    return Collections::folderOf(name.trimmed());
}

bool MainWindow::addToCollection(const QString &folder, QStringList paths) {
    FolderTab *tab = activeTab();
    if (paths.isEmpty() && tab)
        paths = tab->selectedPaths();
    if (paths.isEmpty()) {
        tab->showError(tr("Select the items to add first."));
        return false;
    }
    if (std::any_of(paths.cbegin(), paths.cend(), [](const QString &p) { return Archives::isInside(p); })) {
        tab->showError(tr("Items inside an archive can't be added to a collection. Extract them first."));
        return false;
    }
    QString error;
    const QStringList added = Collections::add(folder, paths, &error);
    if (!error.isEmpty())
        tab->showError(error);
    const QString name = QFileInfo(folder).fileName();
    if (added.isEmpty()) {
        if (error.isEmpty())
            showBriefly(tr("Already in %1.").arg(name));
        return false;
    }
    showBriefly(tr("Added %n items to %1.", nullptr, int(added.size())).arg(name));
    return true;
}

FolderTab *MainWindow::openCollection(const QString &folder) {
    FileDisplay *display = m_displays[m_active];
    FolderTab *tab = display->addTab(folder);
    display->setCurrentIndex(display->indexOf(tab));
    tab->setFocus();
    return tab;
}

FolderTab *MainWindow::showFoundInTab(const QStringList &paths) {
    QString error;
    Collections::fill(Collections::findResults(), paths, &error);
    if (!error.isEmpty())
        activeTab()->showError(error);
    // A tab already showing them is read again rather than another made.
    for (int i = 0; i < m_displays[m_active]->tabCount(); ++i) {
        FolderTab *tab = m_displays[m_active]->tab(i);
        if (Collections::isInside(tab->currentPath()) &&
            QFileInfo(tab->currentPath()).canonicalFilePath() ==
                QFileInfo(Collections::findResults()).canonicalFilePath()) {
            m_displays[m_active]->setCurrentIndex(i);
            tab->model()->refresh();
            return tab;
        }
    }
    return openCollection(Collections::findResults());
}

bool MainWindow::selectAgainstOtherSide(Against against) {
    FolderTab *tab = activeTab();
    FolderTab *other = partnerTab();
    if (!tab)
        return false;
    if (!other) {
        tab->showError(tr("There's no other side to compare with."));
        return false;
    }
    const FileModel *theirs = other->model();
    QHash<QString, int> names;
    for (int row = 0; row < theirs->rowCount(); ++row)
        if (!theirs->entry(row).isParent)
            names.insert(theirs->entry(row).name, row);
    const FileModel *ours = tab->model();
    QStringList chosen;
    for (int row = 0; row < ours->rowCount(); ++row) {
        const FileEntry &e = ours->entry(row);
        if (e.isParent)
            continue;
        const int match = names.value(e.name, -1);
        switch (against) {
        case Against::Missing:
            if (match < 0)
                chosen << e.name;
            break;
        case Against::Shared:
            if (match >= 0)
                chosen << e.name;
            break;
        case Against::Newer:
            // Files only, a couple of seconds' slack for drives that keep
            // dates roughly.
            if (match >= 0 && !e.isDir && !theirs->entry(match).isDir &&
                theirs->entry(match).modified.msecsTo(e.modified) > 2000)
                chosen << e.name;
            break;
        }
    }
    if (chosen.isEmpty()) {
        tab->showError(against == Against::Missing  ? tr("Everything here is on the other side too.")
                       : against == Against::Shared ? tr("Nothing here is on the other side.")
                                                    : tr("Nothing here is newer than on the other side."));
        return false;
    }
    tab->rememberSelection();
    tab->selectNames(chosen);
    return true;
}

void MainWindow::createDuplicatesPage() {
    m_duplicatesPanel = new DuplicatesPanel(m_settings, m_utility);
    m_utility->addPage(QStringLiteral("duplicates"), m_duplicatesPanel);
    connect(m_duplicatesPanel, &DuplicatesPanel::openRequested, this, &MainWindow::openFound);
    connect(m_duplicatesPanel, &DuplicatesPanel::revealRequested, this, [this](const QString &path) {
        if (FolderTab *tab = activeTab())
            tab->reveal(path);
    });
    connect(m_duplicatesPanel, &DuplicatesPanel::copyPathsRequested, this, [this](const QStringList &paths) {
        FileClipboard::instance()->setText(paths.join('\n'));
        showBriefly(tr("Copied the paths of %n items.", nullptr, int(paths.size())));
    });
    connect(m_duplicatesPanel, &DuplicatesPanel::deleteRequested, this, [this](const QStringList &paths, bool permanently) {
        // `reverse` turns the trash setting around, so it's worked out
        // from what's wanted.
        OperationRunner *runner = deletePaths(paths, m_options.useTrash == permanently);
        if (!runner)
            return;
        QPointer<DuplicatesPanel> panel = m_duplicatesPanel;
        connect(runner, &OperationRunner::finished, this, [panel, paths] {
            QStringList gone;
            for (const QString &path : paths)
                if (!QFileInfo::exists(path) && !QFileInfo(path).isSymLink())
                    gone << path;
            if (panel)
                panel->forget(gone);
        });
    });
}

DuplicatesPanel *MainWindow::findDuplicates() {
    if (!m_duplicatesPanel->isSearching()) {
        QStringList folders;
        for (FolderTab *tab : {sourceTab(), destinationTab()})
            if (tab && !tab->isInArchive() && !folders.contains(tab->currentPath()))
                folders << tab->currentPath();
        if (!folders.isEmpty())
            m_duplicatesPanel->setFolders(folders);
    }
    m_utility->showPage(QStringLiteral("duplicates"));
    setUtilityShown(true);
    m_duplicatesPanel->focusFolders();
    return m_duplicatesPanel;
}

void MainWindow::setUtilityShown(bool shown) {
    if (shown == m_utilityShown && m_utility->isHidden() == !shown)
        return;
    if (!shown) {
        if (m_utility->isVisible())
            m_utilitySize = m_utility->height();
        if (m_utility->isAncestorOf(QApplication::focusWidget()))
            activeTab()->setFocus();
    }
    m_utilityShown = shown;
    m_utility->setVisible(shown);
    if (shown) {
        const int total = m_utilitySplit->height();
        const int size = m_utilitySize > 0 ? m_utilitySize : qMax(fontMetrics().lineSpacing() * 15, total / 3);
        if (total > 2 * size)
            m_utilitySplit->setSizes({total - size, size});
    }
    updateChrome();
}

bool MainWindow::selectEmptyFolders() {
    FolderTab *tab = activeTab();
    if (!tab)
        return false;
    const FileModel *model = tab->model();
    QStringList names;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    for (int row = 0; row < model->rowCount(); ++row) {
        const FileEntry &e = model->entry(row);
        if (e.isDir && !e.isParent && !e.isLink && Finder::isEmptyFolder(model->filePath(row)))
            names << e.name;
    }
    QApplication::restoreOverrideCursor();
    if (names.isEmpty()) {
        tab->showError(tr("There are no empty folders here."));
        return false;
    }
    tab->rememberSelection();
    tab->selectNames(names);
    return true;
}

FindPanel *MainWindow::findFiles() {
    if (FolderTab *tab = activeTab(); tab && !m_findPanel->isSearching())
        m_findPanel->setFolder(tab->currentPath());
    m_utility->showPage(QStringLiteral("find"));
    setUtilityShown(true);
    m_findPanel->focusName();
    return m_findPanel;
}

void MainWindow::openFound(const QStringList &paths) {
    FolderTab *tab = activeTab();
    if (!tab || paths.isEmpty())
        return;
    QStringList files, inArchives;
    QString folder;
    for (const QString &path : paths) {
        QString archive, inner;
        const bool inside = Archives::split(path, &archive, &inner) && !inner.isEmpty();
        bool isDir = false;
        if (inside) {
            bool found = false;
            isDir = Archives::entry(archive, inner, &found).isDir;
        } else {
            isDir = QFileInfo(path).isDir();
        }
        if (isDir) {
            if (folder.isEmpty())
                folder = path;
        } else if (inside) {
            inArchives << path;
        } else {
            files << path;
        }
    }
    if (files.size() + inArchives.size() > kOpenWithoutAsking &&
        QMessageBox::question(this, tr("Open"), tr("Open %n items?", "", int(files.size() + inArchives.size()))) !=
            QMessageBox::Yes)
        return;
    QStringList failed;
    FolderTab::openFiles(files, &failed);
    if (!failed.isEmpty())
        tab->showError(tr("Couldn't open %1.").arg(failed.join(", ")));
    if (!inArchives.isEmpty())
        openFromArchive(tab, inArchives);
    if (!folder.isEmpty())
        tab->openPath(folder);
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
        m_imageViewer->setEnlarge(m_options.imageViewerEnlarge);
        connect(m_imageViewer, &ImageViewer::enlargeChanged, this, [this](bool on) {
            TabOptions options = m_options;
            options.imageViewerEnlarge = on;
            setTabOptions(options);
        });
    }
    m_imageViewer->open(paths, index);
    m_imageViewer->show();
    m_imageViewer->raise();
    m_imageViewer->activateWindow();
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
    if (tab != m_displays[side]->currentTab())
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
    if (!QFileInfo(target).isDir())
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
    if (!QFileInfo(folder).isDir()) {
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
        folder = QDir::toNativeSeparators(source->currentPath());
        const QString home = QDir::homePath();
        if (folder == home || folder.startsWith(home + '/'))
            folder = '~' + folder.mid(home.size());
    }
    QStringList parts;
    if (m_options.titleShowsLayout && !m_layoutName.isEmpty())
        parts << m_layoutName;
    parts << folder << QStringLiteral("CargoHatch");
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

QMenu *MainWindow::treeMenu(int t, const QString &path) {
    FolderTree *tree = m_trees[t];
    auto *menu = new QMenu(this);
    connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
    QAction *open = menu->addAction(tr("Open"));
    menu->setDefaultAction(open);
    connect(open, &QAction::triggered, tree, [tree, path] { emit tree->openRequested(path); });
    connect(menu->addAction(tr("Open in New Tab")), &QAction::triggered, tree,
            [tree, path] { emit tree->newTabRequested(path); });
    connect(menu->addAction(tr("Open on Other Side")), &QAction::triggered, tree,
            [tree, path] { emit tree->otherSideRequested(path); });
    menu->addSeparator();
    connect(menu->addAction(tr("Cut")), &QAction::triggered, tree, [tree, path] { emit tree->cutRequested(path); });
    connect(menu->addAction(tr("Copy")), &QAction::triggered, tree, [tree, path] { emit tree->copyRequested(path); });
    connect(menu->addAction(tr("Paste Into Folder")), &QAction::triggered, tree,
            [tree, path] { emit tree->pasteRequested(path); });
    connect(menu->addAction(tr("Copy Folder Path")), &QAction::triggered, this, [this, path] {
        FileClipboard::instance()->setText(path);
        showBriefly(tr("Copied: %1").arg(path));
    });
    menu->addSeparator();
    // TREE-10, with the keys that do it in the tree.
    connect(menu->addAction(tr("Create Folder…") + QStringLiteral("\tF7")), &QAction::triggered, tree,
            [tree, path] { emit tree->createFolderRequested(path); });
    connect(menu->addAction(tr("Rename…") + QStringLiteral("\tF2")), &QAction::triggered, tree,
            [tree, path] { emit tree->renameRequested(path); });
    connect(menu->addAction(tr("Move to Trash") + QStringLiteral("\tDelete")), &QAction::triggered, tree,
            [tree, path] { emit tree->trashRequested(path); });
    connect(menu->addAction(tr("Delete Permanently") + QStringLiteral("\tShift+Delete")), &QAction::triggered, tree,
            [tree, path] { emit tree->deleteRequested(path); });
    menu->addSeparator();
    connect(menu->addAction(tr("Open in Terminal")), &QAction::triggered, this, [this, path] { openTerminal(path); });
    connect(menu->addAction(tr("Add to Favourites…")), &QAction::triggered, this, [this, path] { addFavorite(path); });
    menu->addSeparator();
    const Devices::Device phone = Devices::Watcher::instance()->deviceFor(path);
    if (!Drives::ejectableMount(path).isEmpty() || (phone.mounted && phone.path == path))
        connect(menu->addAction(tr("Eject Drive")), &QAction::triggered, this, [this, path] { ejectDrive(path); });
    connect(menu->addAction(tr("Collapse All")), &QAction::triggered, tree, &FolderTree::collapseAll);
    menu->addAction(m_treeOptions);
    return menu;
}

FolderPicker *MainWindow::folderPicker() const {
    static PortalFolderPicker portal;
    return m_picker ? m_picker : &portal;
}

void MainWindow::fillAliasMenu() {
    m_aliasMenu->clear();
    connect(m_aliasMenu->addAction(tr("Add Alias for This Folder…")), &QAction::triggered, this, &MainWindow::addAlias);
    connect(m_aliasMenu->addAction(tr("Edit Aliases…")), &QAction::triggered, this, &MainWindow::editAliases);
    auto add = [this](const FolderAliases::Alias &a) {
        const QString folder = FolderAliases::expand(a.path);
        QAction *go = m_aliasMenu->addAction(QStringLiteral("~%1\t%2").arg(a.name, fontMetrics().elidedText(
            a.path, Qt::ElideMiddle, 300)).replace('&', "&&"));
        go->setEnabled(QFileInfo(folder).isDir());
        connect(go, &QAction::triggered, this, [this, folder] { activeTab()->openPath(folder); });
    };
    QStringList own;
    if (!m_options.aliases.isEmpty())
        m_aliasMenu->addSeparator();
    for (const FolderAliases::Alias &a : FolderAliases::all())
        if (m_options.aliases.contains(a)) {
            add(a);
            own << a.name;
        }
    m_aliasMenu->addSeparator();
    for (const FolderAliases::Alias &a : FolderAliases::all())
        if (!own.contains(a.name))
            add(a);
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

void MainWindow::showAbout() {
    AboutDialog(this).exec();
}

void MainWindow::showGuide() {
    // Like the shortcuts, it stays open beside the window.
    if (!m_guideWindow) {
        m_guideWindow = new GuideWindow(this);
        m_guideWindow->setAttribute(Qt::WA_DeleteOnClose);
    }
    m_guideWindow->show();
    m_guideWindow->raise();
    m_guideWindow->activateWindow();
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

void MainWindow::addArchiveMenu(QMenu *menu, FolderTab *tab, const QStringList &paths) {
    QStringList archives;
    if (!tab->isInArchive())
        for (const QString &path : paths)
            if (QFileInfo(path).isFile() && Archives::isArchive(path))
                archives << path;
    QMenu *sub = menu->addMenu(tr("Archive"));
    if (!tab->isInArchive()) {
        // The type and compression chosen last time, under a free name.
        ArchiveOptions quick = lastArchiveOptions();
        const QString extension = Archives::extensionOf(quick.format);
        quick.name = FileOperation::freeArchiveName(tab->currentPath(), FileOperation::archiveNameFor(paths), extension);
        quick.eachItem = false;
        quick.password.clear();
        // One file, as the menu says.
        quick.splitBytes = 0;
        connect(sub->addAction(tr("Add to \"%1\"").arg(quick.name + extension)), &QAction::triggered, this,
                [this, quick] { createArchive(&quick); });
        sub->addAction(m_createArchive);
        connect(sub->addAction(tr("Archive and Email")), &QAction::triggered, this, [this] { archiveAndEmail(); });
    }
    // ARC-06: the comment of the zip chosen, or the one being shown.
    QString zip;
    QString shown;
    if (tab->isInArchive() && Archives::split(tab->currentPath(), &shown))
        zip = shown;
    else if (archives.size() == 1)
        zip = archives.first();
    if (!zip.isEmpty() && !Archives::isFirstPart(zip) &&
        QMimeDatabase().mimeTypeForFile(zip).name() == QLatin1String("application/zip")) {
        if (!sub->isEmpty())
            sub->addSeparator();
        connect(sub->addAction(tr("Zip Comment…")), &QAction::triggered, this, [this, zip] { editZipComment(zip); });
    }
    // Inside an archive, the chosen items come out; outside, the chosen
    // archives do.
    if (!archives.isEmpty() || tab->isInArchive()) {
        if (!sub->isEmpty())
            sub->addSeparator();
        connect(sub->addAction(tr("Extract Here")), &QAction::triggered, this,
                [this] { extractSelection(ExtractTo::Here); });
        if (!tab->isInArchive()) {
            const QString text = archives.size() == 1
                                     ? tr("Extract to \"%1/\"").arg(FileOperation::folderNameFor(archives.first()))
                                     : tr("Extract Each to a Folder of Its Own");
            connect(sub->addAction(text), &QAction::triggered, this,
                    [this] { extractSelection(ExtractTo::NewFolder); });
        }
        connect(sub->addAction(tr("Extract To…")), &QAction::triggered, this,
                [this] { extractSelection(ExtractTo::Chosen); });
        if (partnerTab())
            connect(sub->addAction(tr("Extract to Other Side")), &QAction::triggered, this,
                    [this] { extractSelection(ExtractTo::OtherSide); });
    }
}

QMenu *MainWindow::contextMenu(bool onItems) {
    FolderTab *tab = activeTab();
    // The menu bar's own actions, which show their keys, wherever they act
    // on the tab that was clicked.
    auto *menu = new QMenu(this);
    connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
    updateChrome();

    if (!onItems) {
        menu->addAction(m_createFolder);
        menu->addMenu(m_newFileMenu);
        menu->addSeparator();
        menu->addAction(m_paste);
        menu->addMenu(m_pasteLinkMenu);
        const QString folder = tab->currentPath();
        connect(menu->addAction(tr("Copy Folder Path")), &QAction::triggered, this, [this, folder] {
            FileClipboard::instance()->setText(folder);
            showBriefly(tr("Copied: %1").arg(folder));
        });
        menu->addAction(m_openTerminal);
        menu->addSeparator();
        menu->addAction(m_selectAll);
        menu->addAction(m_selectMatching);
        menu->addSeparator();
        menu->addMenu(m_modeMenu);
        menu->addMenu(m_sortMenu);
        menu->addMenu(m_columnsMenu);
        menu->addSeparator();
        menu->addAction(m_filterBar);
        menu->addAction(m_showHidden);
        menu->addAction(m_addUpFolders);
        menu->addSeparator();
        menu->addAction(m_addFavorite);
        connect(menu->addAction(tr("Folder Properties")), &QAction::triggered, this,
                [this, folder] { showProperties({folder}); });
        return menu;
    }

    const QStringList paths = tab->selectedPaths();
    const bool one = paths.size() == 1;
    const bool folder = one && QFileInfo(paths.first()).isDir();
    QPointer<FolderTab> guard = tab;
    // FCMD-19: the applications for every selected file, default first.
    auto addOpenWith = [this, menu, tab, paths] {
        if (tab->isInArchive() || !std::all_of(paths.cbegin(), paths.cend(), [](const QString &p) { return QFileInfo(p).isFile(); }))
            return;
        QMenu *with = menu->addMenu(tr("Open With"));
        const QList<Applications::App> apps = Applications::forFiles(paths);
        for (int i = 0; i < apps.size() && i < 15; ++i) {
            const Applications::App app = apps.at(i);
            QString name = app.name;
            name.replace('&', "&&");
            QAction *a = with->addAction(QIcon::fromTheme(app.icon), i == 0 ? tr("%1 (default)").arg(name) : name);
            connect(a, &QAction::triggered, this, [this, app, paths] { openWith(app, paths); });
        }
        if (!apps.isEmpty())
            with->addSeparator();
        with->addAction(m_openWith);
    };
    if (!one) {
        QAction *open = menu->addAction(tr("Open"));
        connect(open, &QAction::triggered, this, [this, guard] {
            if (guard)
                openSelection(guard);
        });
        menu->setDefaultAction(open);
        addOpenWith();
        menu->addSeparator();
    }
    if (one) {
        const QString path = paths.first();
        QAction *open = menu->addAction(tr("Open"));
        connect(open, &QAction::triggered, this, [guard, path] {
            if (guard)
                guard->openName(QFileInfo(path).fileName());
        });
        // Double-clicking does the same, so it stands out.
        menu->setDefaultAction(open);
        addOpenWith();
        if (folder) {
            menu->addAction(m_openInNewTab);
            menu->addAction(m_openInOtherSide);
            connect(menu->addAction(tr("Open in Terminal")), &QAction::triggered, this, [this, path] { openTerminal(path); });
        }
        menu->addSeparator();
    }
    menu->addAction(m_cut);
    menu->addAction(m_copy);
    if (folder) {
        const QString path = paths.first();
        connect(menu->addAction(tr("Paste Into Folder")), &QAction::triggered, this, [this, path] { pasteFiles(path); });
    }
    menu->addMenu(m_copyNamesMenu);
    if (!activeTab()->isInArchive())
        menu->addMenu(m_addToCollectionMenu);
    menu->addSeparator();
    // F5 and F6 copy from the source side, which a lock can make the other
    // one; here it is always what was clicked.
    auto transfer = [this, menu, guard](const QString &text, QAction *shown, auto slot) {
        QAction *a = shown && guard == sourceTab() ? shown : menu->addAction(text);
        if (a == shown)
            menu->addAction(a);
        else
            connect(a, &QAction::triggered, this, [guard, slot] {
                if (guard)
                    slot(guard.data());
            });
    };
    if (partnerTab()) {
        transfer(tr("Copy to Other Side"), m_copyToOther, [this](FolderTab *t) { copySelection(false, {}, t); });
        transfer(tr("Move to Other Side"), m_moveToOther, [this](FolderTab *t) { copySelection(true, {}, t); });
    }
    transfer(tr("Copy To…"), m_copyTo, [this](FolderTab *t) { copySelectionTo(false, t); });
    transfer(tr("Move To…"), m_moveTo, [this](FolderTab *t) { copySelectionTo(true, t); });
    menu->addAction(m_duplicate);
    addArchiveMenu(menu, tab, paths);
    // Files as they are; folders go through Archive and Email.
    if (!tab->isInArchive() && std::all_of(paths.cbegin(), paths.cend(), [](const QString &p) { return QFileInfo(p).isFile(); }))
        connect(menu->addAction(tr("Send by Email")), &QAction::triggered, this, [this] { emailSelection(); });
    menu->addSeparator();
    menu->addAction(one ? m_rename : m_renameSeveral);
    menu->addAction(m_trash);
    menu->addAction(m_deleteForever);
    if (one) {
        menu->addSeparator();
        const QString path = paths.first();
        connect(menu->addAction(tr("Add to Favourites…")), &QAction::triggered, this, [this, path] { addFavorite(path); });
    }
    menu->addSeparator();
    if (!tab->isInArchive() && std::any_of(paths.cbegin(), paths.cend(), [](const QString &p) { return QFileInfo(p).isFile(); }))
        menu->addAction(m_checksums);
    connect(menu->addAction(m_properties->text()), &QAction::triggered, this, [this, paths] { showProperties(paths); });
    return menu;
}

bool MainWindow::openWith(const Applications::App &app, const QStringList &files) {
    QString error;
    if (!Applications::launch(app, files, &error)) {
        activeTab()->showError(error);
        return false;
    }
    return true;
}

bool MainWindow::chooseApplication(const std::function<void(OpenWithDialog *)> &dialogReady) {
    FolderTab *tab = activeTab();
    QStringList files;
    for (const QString &path : tab->selectedPaths())
        if (QFileInfo(path).isFile())
            files << path;
    if (tab->isInArchive() || files.isEmpty()) {
        tab->showError(tab->isInArchive() ? tr("Open files inside archives with Enter; Open With needs them on the drive.")
                                          : tr("Select the files to open."));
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

void MainWindow::addUpFolders() {
    FolderTab *tab = activeTab();
    QStringList names;
    FileModel *model = tab->model();
    for (const QString &path : tab->selectedPaths()) {
        const int row = model->rowOf(QFileInfo(path).fileName());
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
