// MainWindow: building the menus and actions, and naming them in the current language.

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

// Choices for switching to a tab files are dragged over (TAB-17), in
// milliseconds.
static constexpr int kDragSwitchTimes[] = {0, 400, 700, 1500};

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
    // VIEW-16: the lists' and tree's text size, for every window.
    const auto textSize = [this](int percent) {
        TabOptions options = m_options;
        options.textSize = percent;
        setTabOptions(options);
    };
    m_biggerText = action(m_viewMenu, {QKeySequence(Qt::CTRL | Qt::Key_Equal), QKeySequence(Qt::CTRL | Qt::Key_Plus)},
                          [this, textSize] { textSize(TextSize::bigger(m_options.textSize)); });
    m_smallerText = action(m_viewMenu, {QKeySequence(Qt::CTRL | Qt::Key_Minus)},
                           [this, textSize] { textSize(TextSize::smaller(m_options.textSize)); });
    m_normalText = action(m_viewMenu, {QKeySequence(Qt::CTRL | Qt::Key_0)}, [textSize] { textSize(100); });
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
    m_biggerText->setText(tr("Bigger Text"));
    m_smallerText->setText(tr("Smaller Text"));
    m_normalText->setText(tr("Normal Text Size"));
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
