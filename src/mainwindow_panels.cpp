// MainWindow: favourites and history menus, folder trees, undo, and the utility panel's tools.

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
#include "fileicons.h"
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
#include "tagspanel.h"
#include "viewerpane.h"
#include "utilitypanel.h"
#include "findpanel.h"
#include "duplicatespanel.h"
#include "syncpanel.h"
#include "labelsdialog.h"
#include "logpanel.h"
#include "jobsbar.h"
#include "jobs.h"
#include "thumbnails.h"
#include "collections.h"
#include "networkplaces.h"
#include "operationlog.h"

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


void collectPlaces(const QList<Favorite> &list, QList<QuickGo::Place> *places) {
    for (const Favorite &f : list) {
        if (f.type == Favorite::Type::Folder)
            *places << QuickGo::Place{f.realPath(), f.title(), QuickGo::Kind::Favorite};
        collectPlaces(f.children, places);
    }
}

} // namespace

QList<QuickGo::Place> MainWindow::quickGoPlaces() const {
    QList<QuickGo::Place> places;
    auto name = [](const QString &path) {
        const QString n = QFileInfo(path).fileName();
        return n.isEmpty() ? path : n;
    };
    for (FolderTab *tab : tabsByRecentUse())
        places << QuickGo::Place{tab->currentPath(), name(tab->currentPath()), QuickGo::Kind::Tab};
    collectPlaces(m_options.favorites.bar, &places);
    collectPlaces(m_options.favorites.items, &places);
    if (m_options.historyRecord) {
        QStringList favorites;
        collectFolders(m_options.favorites.items, &favorites);
        collectFolders(m_options.favorites.bar, &favorites);
        if (m_options.frequentShow)
            for (const FolderHistory::Visit &v : FolderHistory::instance()->frequent(
                     20, m_options.frequentMinimum, m_options.frequentExclusions, favorites))
                places << QuickGo::Place{v.path, name(v.path), QuickGo::Kind::Frequent};
        for (const FolderHistory::Visit &v : FolderHistory::instance()->recent(qMax(50, m_options.recentSize)))
            places << QuickGo::Place{v.path, name(v.path), QuickGo::Kind::Recent};
    }
    for (const FolderAliases::Alias &a : FolderAliases::all())
        places << QuickGo::Place{FolderAliases::expand('~' + a.name), '~' + a.name, QuickGo::Kind::Alias};
    // Only folders that are still there (or inside archives), and whose
    // server answers.
    places.removeIf([](const QuickGo::Place &p) {
        return p.path.isEmpty() || !NetworkPlaces::answers(p.path) ||
               (!Archives::isInside(p.path) && !QFileInfo(p.path).isDir());
    });
    return places;
}

QuickGo *MainWindow::quickGo() {
    if (!m_quickGo) {
        m_quickGo = new QuickGo(this);
        connect(m_quickGo, &QuickGo::chosen, this, [this](const QString &path, QuickGo::Where where) {
            switch (where) {
            case QuickGo::Where::Here:
                activeTab()->openPath(path);
                activeTab()->setFocus();
                break;
            case QuickGo::Where::NewTab: {
                FileDisplay *display = m_displays[m_active];
                display->openInNewTab(path, display->currentIndex() + 1)->setFocus();
                break;
            }
            case QuickGo::Where::OtherSide:
                if (FolderTab *there = otherSideTab())
                    there->openPath(path);
                break;
            }
        });
    }
    m_quickGo->open(quickGoPlaces());
    return m_quickGo;
}

void MainWindow::fillRecentMenu() {
    m_recentMenu->clear();
    const QString here = activeTab() ? activeTab()->currentPath() : QString();
    int shown = 0;
    if (m_options.historyRecord)
        for (const FolderHistory::Visit &v : FolderHistory::instance()->recent(m_options.recentSize + 1)) {
            if (v.path == here || shown >= m_options.recentSize)
                continue;
            if (!NetworkPlaces::answers(v.path) || (!Archives::isInside(v.path) && !QFileInfo(v.path).isDir()))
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
            if (!NetworkPlaces::answers(v.path) || (!Archives::isInside(v.path) && !QFileInfo(v.path).isDir()))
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
            if (refuseWholeDrive(path))
                return;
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
        connect(tree, &FolderTree::renameRequested, this, [this](const QString &path) {
            if (!refuseWholeDrive(path))
                renameFolder(path);
        });
        connect(tree, &FolderTree::createFolderRequested, this, [this](const QString &path) { createFolder(path); });
        connect(tree, &FolderTree::trashRequested, this, [this](const QString &path) {
            if (!refuseWholeDrive(path))
                deletePaths({path}, false);
        });
        connect(tree, &FolderTree::deleteRequested, this, [this](const QString &path) {
            if (!refuseWholeDrive(path))
                deletePaths({path}, true);
        });
        connect(tree, &FolderTree::closeRequested, this, [this] { setTreeShown(false); });
        connect(tree, &FolderTree::menuRequested, this, [this, t](const QString &path, const QPoint &position) {
            treeMenu(t, path)->popup(position);
        });
        tree->setOpenTabs([this] {
            QList<FolderTree::OpenTab> tabs;
            for (const FileDisplay *display : m_displays)
                for (int i = 0; i < display->tabCount(); ++i)
                    tabs.append({display->tab(i)->currentPath(), display->tabBar()->tabColor(i)});
            return tabs;
        });
    }
    // The displays get the room; trees keep their width. A width dragged
    // to is the one a tree goes back to after a narrow window squeezed it.
    m_outer->setStretchFactor(m_outer->indexOf(m_splitter), 1);
    connect(m_outer, &QSplitter::splitterMoved, this, [this] {
        if (m_trees[2]->isVisible())
            m_trees[2]->setPreferredWidth(m_trees[2]->width());
    });
    for (int side = 0; side < 2; ++side) {
        m_panels[side]->setStretchFactor(m_panels[side]->indexOf(m_displays[side]), 1);
        connect(m_panels[side], &QSplitter::splitterMoved, this, [this, side] {
            if (m_trees[side]->isVisible())
                m_trees[side]->setPreferredWidth(m_trees[side]->width());
        });
    }
}

void MainWindow::regrowTrees() {
    for (int t = 0; t < 3; ++t) {
        FolderTree *tree = m_trees[t];
        if (!tree->isVisible())
            continue;
        QSplitter *splitter = t < 2 ? m_panels[t] : m_outer;
        QWidget *rest = t < 2 ? static_cast<QWidget *>(m_displays[t]) : m_splitter;
        const int want = tree->sizeHint().width();
        if (tree->width() >= want)
            continue;
        const int total = splitter->width() - splitter->handleWidth();
        const int width = qMin(want, total - qMax(rest->minimumSizeHint().width(), rest->minimumWidth()));
        if (width <= tree->width())
            continue;
        splitter->setSizes(splitter->indexOf(tree) < splitter->indexOf(rest) ? QList<int>{width, total - width}
                                                                             : QList<int>{total - width, width});
    }
}

FolderTab *MainWindow::treeTab(int t) const {
    return t < 2 ? m_displays[t]->currentTab() : activeTab();
}

void MainWindow::showSide(int side, bool shown) {
    m_displays[side]->setVisible(shown);
    m_panels[side]->setVisible(shown);
}

void MainWindow::sizeTree(int t) {
    auto *splitter = t < 2 ? m_panels[t] : m_outer;
    const int width = m_trees[t]->sizeHint().width();
    const int rest = qMax(0, splitter->width() - width);
    splitter->setSizes(splitter->indexOf(m_trees[t]) == 0 ? QList<int>{width, rest} : QList<int>{rest, width});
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
            if (m_trees[t]->isAncestorOf(QApplication::focusWidget()))
                treeTab(t)->setFocus();
        }
        m_trees[t]->setVisible(show);
        if (show)
            sizeTree(t);
    }
    syncTrees();
    // The trees have their new sizes once the window has been laid out.
    QTimer::singleShot(0, this, [this] {
        for (FolderTree *tree : m_trees)
            if (tree->isVisible())
                tree->showCurrent();
    });
}

void MainWindow::updateTreeMarks() {
    if (m_options.tree.markTabs)
        for (FolderTree *tree : m_trees)
            tree->view()->viewport()->update();
}

void MainWindow::syncTrees() {
    if (!m_treeShown || m_closing)
        return;
    updateTreeMarks();
    for (int t = 0; t < 3; ++t) {
        FolderTab *tab = treeTab(t);
        // A locked tree keeps its branches too, whichever tab shows.
        // Nor does one move about under files being dragged (COPY-20).
        if (m_trees[t]->isHidden() || !tab || m_trees[t]->isHolding() || tab->isSprung())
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

void MainWindow::setTreeLocked(bool locked) {
    m_treeLocked = locked;
    for (FolderTree *tree : m_trees)
        tree->setLocked(locked);
    updateChrome(); // unlocked, they catch up with the tabs
}

WindowStyle MainWindow::windowStyle() const {
    const auto share = [](int size, int total) { return total > 0 ? qBound(1, qRound(1000.0 * size / total), 1000) : 0; };
    WindowStyle s;
    s.dual = m_dual;
    s.stacked = m_layout == Layout::Stacked;
    if (m_dual)
        s.split = qRound(splitRatio() * 1000);
    s.tree = m_treeShown;
    if (m_treeShown)
        s.treeWidth = m_trees[m_trees[2]->isHidden() ? 0 : 2]->sizeHint().width();
    s.viewer = m_viewerShown;
    s.viewerBelow = m_viewerBelow;
    if (m_viewerShown)
        s.viewerSize = m_viewerBelow ? share(m_viewer->height(), m_viewSplit->height())
                                     : share(m_viewer->width(), m_viewSplit->width());
    s.utility = m_utilityShown;
    s.utilityPage = m_utility->currentPage();
    if (m_utilityShown)
        s.utilitySize = share(m_utility->height(), m_utilitySplit->height());
    s.setsLocks = true;
    for (int side = 0; side < 2; ++side)
        s.locked[side] = m_displays[side]->isFormatLocked();
    return s;
}

void MainWindow::applyStyle(const WindowStyle &style) {
    m_styleName = style.name;
    // From the outside in, as each panel takes its room from the next.
    if (style.utility) {
        if (!style.utilityPage.isEmpty())
            m_utility->showPage(style.utilityPage);
        if (style.utilitySize > 0)
            m_utilitySize = qRound(m_utilitySplit->height() * style.utilitySize / 1000.0);
    }
    setUtilityShown(style.utility);
    if (style.utility && style.utilitySize > 0)
        placeUtility();
    if (style.viewer) {
        setViewerBelow(style.viewerBelow);
        if (style.viewerSize > 0)
            m_viewerSize = qRound((m_viewerBelow ? m_viewSplit->height() : m_viewSplit->width()) * style.viewerSize /
                                  1000.0);
    }
    setViewerShown(style.viewer);
    if (style.viewer && style.viewerSize > 0)
        placeViewer();
    if (style.dual) {
        if (style.stacked != (m_layout == Layout::Stacked))
            setLayout(style.stacked ? Layout::Stacked : Layout::SideBySide);
        turnOnDual();
    } else {
        setDual(false);
    }
    if (style.tree && style.treeWidth > 0) {
        for (FolderTree *tree : m_trees)
            tree->setPreferredWidth(style.treeWidth);
        for (int t = 0; t < 3; ++t)
            if (!m_trees[t]->isHidden())
                sizeTree(t);
    }
    setTreeShown(style.tree);
    if (style.dual && style.split > 0)
        setSplitRatio(style.split / 1000.0);
    if (style.setsLocks)
        for (int side = 0; side < 2; ++side)
            m_displays[side]->setFormatLocked(style.locked[side]);
    updateChrome();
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
    if (!tab->isInArchive())
        dialog.setFolder(tab->currentPath(), tab->showsHidden());
    const bool accepted = dialog.exec() == QDialog::Accepted;
    TabOptions options = m_options;
    options.renamePresets = dialog.presets();
    const BatchRename chosen = dialog.rules();
    if (accepted) {
        // What these files say, and a list of names, are for them only.
        options.renameRules = chosen;
        options.renameRules.details.clear();
        if (chosen.mode != BatchRename::Mode::List)
            options.rememberRename(options.renameRules);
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
    if (dialog.hasOwnItems()) {
        tab->renameItems(dialog.plan());
        return;
    }
    // The folder may have changed while the dialog was open.
    QSet<QString> now = tab->itemNames();
    for (const auto &item : dialog.items())
        now.remove(item.first);
    tab->renameItems(chosen.plan(dialog.items(), now));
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
    // Moving back across drives can take a while. It outlives this window:
    // closed meanwhile, the others would never hear that it's done.
    auto *watcher = new QFutureWatcher<Outcome>;
    QPointer<MainWindow> self = this;
    connect(watcher, &QFutureWatcher<Outcome>::finished, watcher, [self, watcher, id, title, undoing] {
        const Outcome out = watcher->result();
        watcher->deleteLater();
        s_turning = false;
        Jobs::instance()->otherWorkFinished(!out.problems.isEmpty());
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
        // A folder given its old name back takes the tabs in it along, as
        // renaming it did.
        for (const LoggedStep &s : out.inverse)
            if (s.kind == LoggedStep::Kind::Renamed)
                for (const auto &pair : s.names)
                    self->followRename(s.from + '/' + pair.first, s.from + '/' + pair.second);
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
    Jobs::instance()->otherWorkStarted();
    watcher->setFuture(QtConcurrent::run([steps] {
        Outcome out;
        OperationLog::invert(steps, &out.inverse, &out.problems);
        return out;
    }));
    return true;
}

void MainWindow::changeNotes(const QStringList &paths, const QString &title, const QString &what,
                             const std::function<FileTags::Values(const FileNotes &)> &change) {
    FolderTab *tab = activeTab();
    if (paths.isEmpty() || tab->isInArchive() || tab->refuseIfReadOnly())
        return;
    struct Outcome {
        QList<LoggedStep> steps;
        QStringList problems;
    };
    // It outlives this window, so the change is always there to undo.
    auto *watcher = new QFutureWatcher<Outcome>;
    connect(watcher, &QFutureWatcherBase::finished, watcher, [self = QPointer<MainWindow>(this), watcher, title, what, paths] {
        const Outcome out = watcher->result();
        watcher->deleteLater();
        Jobs::instance()->otherWorkFinished(!out.problems.isEmpty());
        if (!out.steps.isEmpty())
            OperationLog::instance()->record(title, out.steps, out.problems, false, what);
        FileModel::noteChanged(paths);
        if (self && !out.problems.isEmpty())
            self->activeTab()->showError(out.problems.size() == 1
                                             ? out.problems.first()
                                             : tr("%1 (and %n more)", "", int(out.problems.size() - 1)).arg(out.problems.first()));
    });
    Jobs::instance()->otherWorkStarted();
    // One change at a time: a second to the same files waits for the first.
    static QThreadPool *const pool = [] {
        auto *p = new QThreadPool(qApp);
        p->setMaxThreadCount(1);
        return p;
    }();
    watcher->setFuture(QtConcurrent::run(pool, [paths, change] {
        Outcome out;
        for (const QString &path : paths) {
            QString error;
            FileTags::Values before;
            const FileNotes now = FileNotes::read(path);
            if (!FileNotes::write(path, change(now), &error, &before))
                out.problems << error;
            if (!before.isEmpty())
                out.steps << LoggedStep::noted(path, before);
        }
        return out;
    }));
}

void MainWindow::toggleLabel(const QString &name) {
    FolderTab *tab = activeTab();
    const QStringList paths = tab->selectedPaths();
    const QString what = paths.size() == 1 ? OperationLog::nameOf(paths.first()) : tr("%n items", nullptr, int(paths.size()));
    if (name.isEmpty()) {
        changeNotes(paths, tr("Labels"), tr("Take the labels off %1").arg(what), [](const FileNotes &) { return FileTags::Values{{"labels", {}}}; });
        return;
    }
    // Known already from the list, so what the menu showed is what's done.
    const bool on = !allLabelled(name);
    changeNotes(paths, tr("Labels"), on ? tr("Label %1 “%2”").arg(what, name) : tr("Take the label “%2” off %1").arg(what, name),
                [name, on](const FileNotes &now) { return FileTags::Values{{"labels", Labels::with(now.labels, name, on)}}; });
}

bool MainWindow::allLabelled(const QString &name) const {
    FolderTab *tab = activeTab();
    const QStringList names = tab->selectedNames();
    return !names.isEmpty() && std::all_of(names.cbegin(), names.cend(), [&](const QString &item) {
        const int row = tab->model()->rowOf(item);
        return row >= 0 && Labels::has(tab->model()->entry(row).notes.labels, name);
    });
}

void MainWindow::fillLabelMenu() {
    m_labelMenu->clear();
    FolderTab *tab = activeTab();
    QStringList names;
    for (const Labels::Label &label : Labels::all())
        names << label.name;
    // Others that are on the files, to take off.
    bool any = false;
    for (const QString &item : tab->selectedNames())
        if (const int row = tab->model()->rowOf(item); row >= 0)
            for (const QString &label : Labels::namesNow(tab->model()->entry(row).notes.labels)) {
                any = true;
                if (!names.contains(label))
                    names << label;
            }
    for (const QString &name : std::as_const(names)) {
        QAction *a = m_labelMenu->addAction(Labels::icon(name, allLabelled(name)), QString(name).replace('&', "&&"), this, [this, name] { toggleLabel(name); });
        a->setCheckable(true);
        a->setChecked(allLabelled(name));
    }
    m_labelMenu->addSeparator();
    m_labelMenu->addAction(tr("No Labels"), this, [this] { toggleLabel({}); })->setEnabled(any);
    m_labelMenu->addAction(tr("Edit Labels…"), this, [this] { editLabels(); });
}

void MainWindow::editComment() {
    FolderTab *tab = activeTab();
    const QStringList names = tab->selectedNames();
    if (names.isEmpty() || tab->isInArchive() || tab->refuseIfReadOnly())
        return;
    const QStringList paths = tab->selectedPaths();
    // As the files say it now: the list may not have read them yet, on a
    // network drive, and what isn't seen would be written over.
    using Comments = QStringList;
    auto *watcher = new QFutureWatcher<Comments>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, names, paths, tab = QPointer<FolderTab>(tab)] {
        watcher->deleteLater();
        if (!tab || tab != activeTab() || tab->selectedNames() != names)
            return;
        const QStringList comments = watcher->result();
        const bool differ = comments.size() > 1;
        CommentDialog dialog(names.size() == 1 ? names.first().section('/', -1) : tr("%n items", nullptr, int(names.size())),
                             differ ? QString() : comments.value(0), differ, this);
        // The items it was opened for: a job that ends meanwhile changes
        // what's selected.
        if (dialog.exec() == QDialog::Accepted)
            setComment(paths, dialog.comment());
    });
    watcher->setFuture(QtConcurrent::run([paths] {
        Comments comments;
        for (const QString &path : paths)
            if (const QString comment = FileNotes::read(path).comment; !comments.contains(comment))
                comments << comment;
        return comments;
    }));
}

void MainWindow::setComment(const QString &comment) {
    setComment(activeTab()->selectedPaths(), comment);
}

void MainWindow::setComment(const QStringList &paths, const QString &comment) {
    changeNotes(paths, tr("Comment"), tr("Comment on %1").arg(paths.size() == 1 ? OperationLog::nameOf(paths.first()) : tr("%n items", nullptr, int(paths.size()))),
                [comment](const FileNotes &) { return FileTags::Values{{"comment", comment.isEmpty() ? QStringList() : QStringList{comment}}}; });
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
    m_tagsPanel = new TagsPanel(m_utility);
    m_utility->addPage(QStringLiteral("tags"), m_tagsPanel);
    m_tagsPanel->setRefuses([this] { return activeTab()->refuseIfReadOnly(); });
    connect(m_tagsPanel, &TagsPanel::saved, this, [this](const QStringList &files, const QStringList &problems) {
        if (!problems.isEmpty())
            activeTab()->showError(problems.size() == 1 ? problems.first()
                                                        : tr("%1 And %n more: see the log.", nullptr, int(problems.size()) - 1)
                                                              .arg(problems.first()));
        else if (!files.isEmpty())
            showBriefly(tr("Changed the tags of %n files.", nullptr, int(files.size())));
    });
    // Undo and Redo change tags too.
    connect(OperationLog::instance(), &OperationLog::changed, m_tagsPanel, &TagsPanel::reload);
    connect(m_utility, &UtilityPanel::pageChanged, this, &MainWindow::updateTags);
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

TagsPanel *MainWindow::showTags() {
    m_utility->showPage(QStringLiteral("tags"));
    setUtilityShown(true);
    updateTags();
    return m_tagsPanel;
}

void MainWindow::updateTags() {
    // A large selection takes a moment to list, so only when it's wanted.
    if (m_closing || !m_tagsPanel->isVisible())
        return;
    if (FolderTab *tab = activeTab())
        m_tagsPanel->setFiles(tab->selectedPaths());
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
        OperationRunner *runner = deletePaths(trash, !m_options.useTrash, nullptr, true);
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
    op->setCountFirst(m_options.countFirst);
    op->setCheckRoom(m_options.checkRoom);
    op->setKeep({m_options.keepNotes, m_options.keepOwner});
    op->setAskBeforeReplacingReadOnly(m_options.askBeforeReplacingReadOnly);
    OperationRunner *runner = OperationRunner::start(op, this);
    m_lastSync = runner;
    connect(runner, &OperationRunner::finished, this,
            [trashThen, panel](FileOperation *done) {
                // Stopped means stopped: the extras stay too.
                if (!done->isCancelled())
                    trashThen(done->errors());
                else if (panel)
                    panel->synchronised(done->errors());
            });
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
        menu->addAction(FileIcons::themed(QStringLiteral("folder-bookmark")), text.replace('&', "&&"), this,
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
    for (int row = 0; row < theirs->itemCount(); ++row)
        if (!theirs->entry(row).isParent)
            names.insert(theirs->entry(row).name, row);
    const FileModel *ours = tab->model();
    QStringList chosen;
    for (int row = 0; row < ours->itemCount(); ++row) {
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
        placeUtility();
        updateTags();
    }
    updateChrome();
}

void MainWindow::placeUtility() {
    if (!m_utilityShown)
        return;
    int total = m_utilitySplit->height();
    // Before the window is first laid out, the splitter has no size yet.
    if (!m_utilitySplit->isVisible() || total < 300)
        total = height() - 100;
    const int wanted = m_utilitySize > 0 ? m_utilitySize : qMax(fontMetrics().lineSpacing() * 15, total / 3);
    // As tall as it was, leaving the files some room: it was once kept
    // only when it took up to half, so a taller one came back short.
    const int size = qBound(120, wanted, qMax(120, total - 200));
    m_utilitySplit->setSizes({qMax(0, total - size), size});
}

bool MainWindow::selectEmptyFolders() {
    FolderTab *tab = activeTab();
    if (!tab)
        return false;
    const FileModel *model = tab->model();
    QStringList names;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    for (int row = 0; row < model->itemCount(); ++row) {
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

bool MainWindow::refuseWholeDrive(const QString &path) {
    // TREE-11: a drive or share is ejected or disconnected, not deleted.
    if (!Drives::isWholeDrive(path))
        return false;
    showBriefly(tr("That's a whole drive or share: it can't be cut, renamed or deleted."));
    return true;
}
