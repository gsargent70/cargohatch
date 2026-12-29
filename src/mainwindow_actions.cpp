// MainWindow: building the menus and actions, and naming them in the current language.

#include "mainwindow.h"
#include "updates.h"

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


void MainWindow::createActions() {
    auto action = [this](QMenu *menu, std::initializer_list<QKeySequence> keys, auto slot) {
        auto *a = new QAction(this);
        // A standard key can be the same as one given beside it (Redo is
        // Ctrl+Shift+Z on most desktops); listed twice, Qt finds the key
        // ambiguous and does nothing.
        QList<QKeySequence> unique;
        for (const QKeySequence &key : keys)
            if (!key.isEmpty() && !unique.contains(key))
                unique << key;
        a->setShortcuts(unique);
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
    m_labelMenu = m_fileMenu->addMenu(QString());
    connect(m_labelMenu, &QMenu::aboutToShow, this, &MainWindow::fillLabelMenu);
    m_editComment = action(m_fileMenu, {}, [this] { editComment(); });
    m_duplicate = action(m_fileMenu, {QKeySequence(Qt::CTRL | Qt::Key_D)}, [this] { duplicateSelection(); });
    m_duplicateDated = action(m_fileMenu, {}, [this] { duplicateSelection(true); });
    m_extractMenu = m_fileMenu->addMenu(QString());
    m_extractHere = action(m_extractMenu, {}, [this] { extractSelection(ExtractTo::Here); });
    m_extractToFolder = action(m_extractMenu, {}, [this] { extractSelection(ExtractTo::NewFolder); });
    m_extractToOther = action(m_extractMenu, {}, [this] { extractSelection(ExtractTo::OtherSide); });
    m_extractTo = action(m_extractMenu, {}, [this] { extractSelection(ExtractTo::Chosen); });
    m_createArchive = action(m_fileMenu, {}, [this] { createArchive(); });
    m_splitFile = action(m_fileMenu, {}, [this] { splitFile(); });
    m_joinFiles = action(m_fileMenu, {}, [this] { joinFiles(); });
    m_convertPictures = action(m_fileMenu, {}, [this] { convertPictures(); });
    m_fileMenu->addSeparator();
    // FCMD-13: the selection, or the folder itself when nothing is selected.
    m_properties = action(m_fileMenu, {QKeySequence(Qt::ALT | Qt::Key_Return), QKeySequence(Qt::ALT | Qt::Key_Enter)},
                          [this] { showProperties(); });
    m_checksums = action(m_fileMenu, {}, [this] { showChecksums(); });
    m_typeSummary = action(m_fileMenu, {}, [this] { showTypeSummary(); });
    m_saveList = action(m_fileMenu, {}, [this] { showListing(); });
    m_fileMenu->addSeparator();
    m_trash = action(m_fileMenu, {QKeySequence(Qt::Key_Delete)}, [this] { m_filterDeletes ? deleteFiltered(false) : deleteSelection(false); });
    m_deleteForever = action(m_fileMenu, {QKeySequence(Qt::SHIFT | Qt::Key_Delete)}, [this] { m_filterDeletes ? deleteFiltered(true) : deleteSelection(true); });
    m_emptyTrash = action(m_fileMenu, {}, [this] { showTrash(true); });
    m_fileMenu->addSeparator();
    m_newWindow = action(m_fileMenu, {QKeySequence(Qt::CTRL | Qt::Key_N)}, [this] {
        if (m_manager)
            m_manager->openDefault();
    });
    m_closeWindow = action(m_fileMenu, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_W)}, [this] { close(); });
    m_fileMenu->addSeparator();
    m_quit = action(m_fileMenu, {QKeySequence::Quit}, [this] {
        if (!mayQuit())
            return;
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
    m_pasteFileMenu = m_editMenu->addMenu(QString());
    for (const char *kind : {"txt", "png", "jpg", "webp", "bmp"}) {
        const QString format = QString::fromLatin1(kind);
        m_pasteFileActions.append({action(m_pasteFileMenu, {}, [this, format] { pasteAsFile(format); }), format});
    }
    // Looked at only as it opens: asking the clipboard can wait on the
    // program that filled it.
    connect(m_pasteFileMenu, &QMenu::aboutToShow, this, [this] {
        const FileClipboard::Content content = FileClipboard::instance()->content();
        for (const auto &[a, format] : std::as_const(m_pasteFileActions))
            a->setEnabled(format == QLatin1String("txt") ? content.text : content.image);
    });
    connect(m_pasteFileMenu, &QMenu::aboutToHide, this, [this] {
        for (const auto &[a, format] : std::as_const(m_pasteFileActions))
            a->setEnabled(true);
    }, Qt::QueuedConnection);
    m_copyContents = action(m_editMenu, {}, [this] { copyContents(); });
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
    // VIEW-23.
    m_copyNamesMenu->addSeparator();
    m_copyTable = action(m_copyNamesMenu, {}, [this] { copyColumns(activeTab(), false); });
    m_copyCsv = action(m_copyNamesMenu, {}, [this] { copyColumns(activeTab(), true); });
    choice(m_copyNamesMenu, &TabOptions::copyHeadings, QT_TR_NOOP("With Column Headings"));
    choice(m_copyNamesMenu, &TabOptions::copyNoFormulas, QT_TR_NOOP("Keep a Spreadsheet from Reading Names as Formulas"));
    m_editMenu->addSeparator();
    m_copyToOther = action(m_editMenu, {QKeySequence(Qt::Key_F5)}, [this] {
        const bool move = std::exchange(m_shiftInMenu, false);
        m_filterCopies ? copyFiltered(move) : copySelection(move);
    });
    m_moveToOther = action(m_editMenu, {QKeySequence(Qt::Key_F6)}, [this] { m_filterCopies ? copyFiltered(true) : copySelection(true); });
    m_moveOrCopy = action(m_editMenu, {QKeySequence(Qt::CTRL | Qt::Key_F5)}, [this] { moveOrCopySelection(); });
    m_copyTo = action(m_editMenu, {QKeySequence(Qt::SHIFT | Qt::Key_F5)},
                      [this] { copySelectionTo(std::exchange(m_shiftInMenu, false)); });
    m_moveTo = action(m_editMenu, {QKeySequence(Qt::SHIFT | Qt::Key_F6)}, [this] { copySelectionTo(true); });
    m_moveIntoNew = action(m_editMenu, {}, [this] { moveIntoNewFolder(); });
    m_moveIntoDated = action(m_editMenu, {}, [this] { moveIntoDatedFolder(); });
    m_updateCopy = action(m_editMenu, {}, [this] { updateCopy(); });
    m_filteredMenu = m_editMenu->addMenu(QString());
    m_copyFiltered = action(m_filteredMenu, {}, [this] { copyFiltered(false); });
    m_moveFiltered = action(m_filteredMenu, {}, [this] { copyFiltered(true); });
    m_deleteFiltered = action(m_filteredMenu, {}, [this] { deleteFiltered(false); });
    m_filteredMenu->addSeparator();
    m_filterCopiesAction = action(m_filteredMenu, {}, [this] { setFiltersCopies(!m_filterCopies); });
    m_filterDeletesAction = action(m_filteredMenu, {}, [this] { setFiltersDeletes(!m_filterDeletes); });
    for (QAction *a : {m_filterCopiesAction, m_filterDeletesAction})
        a->setCheckable(true);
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
    m_selectByFilter =
        action(m_selectMenu, {QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_S)}, [this] { selectByFilter(); });
    // SEL-04, SEL-06.
    m_selectMenu->addSeparator();
    using Extreme = FolderTab::Extreme;
    for (const auto which : {Extreme::Newest, Extreme::Oldest, Extreme::Largest, Extreme::Smallest})
        m_selectExtremes << action(m_selectMenu, {}, [this, which] {
            if (!activeTab()->selectExtreme(which))
                activeTab()->showError(tr("There are no files here."));
        });
    m_selectMenu->addSeparator();
    using Similar = FolderTab::Similar;
    for (const auto how : {Similar::Extension, Similar::Type, Similar::Sorted})
        m_selectSimilar << action(m_selectMenu, {}, [this, how] { activeTab()->selectSimilar(how); });
    connect(m_selectMenu, &QMenu::aboutToShow, this, [this] {
        const Column column = activeTab()->format().sortColumn;
        m_selectSimilar.last()->setText(column == Column::Name
                                            ? tr("Same Name, Any Extension")
                                            : tr("Same %1").arg(Columns::title(column).replace('&', "&&")));
    });
    // SEL-08.
    m_savedSelections = m_selectMenu->addMenu(QString());
    connect(m_savedSelections, &QMenu::aboutToShow, this, &MainWindow::fillSavedSelections);
    // SEL-09, with keys beside Find Next's.
    m_selectMenu->addSeparator();
    using Item = FolderTab::SelectedItem;
    m_firstSelected = action(m_selectMenu, {}, [this] { activeTab()->goToSelected(Item::First); });
    m_nextSelected = action(m_selectMenu, {QKeySequence(Qt::CTRL | Qt::Key_F3)},
                            [this] { activeTab()->goToSelected(Item::Next); });
    m_previousSelected = action(m_selectMenu, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F3)},
                                [this] { activeTab()->goToSelected(Item::Previous); });
    m_lastSelected = action(m_selectMenu, {}, [this] { activeTab()->goToSelected(Item::Last); });
    m_editMenu->addSeparator();
    // SEL-11. Typing a name in the list starts it.
    m_findNext = action(m_editMenu, {QKeySequence(Qt::Key_F3)}, [this] { activeTab()->findStep(1); });
    m_findPrevious = action(m_editMenu, {QKeySequence(Qt::SHIFT | Qt::Key_F3)}, [this] { activeTab()->findStep(-1); });
    // FIND-01.
    m_findFiles = action(m_editMenu, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F)}, [this] { findFiles(); });
    m_findDuplicates = action(m_editMenu, {}, [this] { findDuplicates(); });
    m_synchronise = action(m_editMenu, {}, [this] { synchroniseFolders(); });
    m_showTags = action(m_editMenu, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_I)}, [this] { showTags(); });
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
    m_thumbnailsMenu = m_viewMenu->addMenu(QString());
    connect(m_thumbnailsMenu, &QMenu::aboutToShow, this, &MainWindow::fillThumbnailsMenu);
    m_sortMenu = m_viewMenu->addMenu(QString());
    connect(m_sortMenu, &QMenu::aboutToShow, this, &MainWindow::fillSortMenu);
    m_groupMenu = m_viewMenu->addMenu(QString());
    connect(m_groupMenu, &QMenu::aboutToShow, this, &MainWindow::fillGroupMenu);
    m_flatMenu = m_viewMenu->addMenu(QString());
    connect(m_flatMenu, &QMenu::aboutToShow, this, &MainWindow::fillFlatMenu);
    m_formatMenu = m_viewMenu->addMenu(QString());
    connect(m_formatMenu, &QMenu::aboutToShow, this, &MainWindow::fillFormatMenu);
    m_viewMenu->addSeparator();
    // Reads the folder again: for shares that don't say when they change,
    // and big trees in Flat View (VIEW-14).
    m_refresh = action(m_viewMenu, {QKeySequence(Qt::CTRL | Qt::Key_R)}, [this] { activeTab()->model()->refresh(); });
    m_showHidden = action(m_viewMenu, {QKeySequence(Qt::CTRL | Qt::Key_H)}, [this] {
        TabOptions options = m_options;
        options.filter.showHidden = !options.filter.showHidden;
        setTabOptions(options);
    });
    m_showHidden->setCheckable(true);
    // FILT-05, FILT-08, SEL-07: for this tab, for now.
    m_showEverything = action(m_viewMenu, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_H)}, [this] {
        activeTab()->setShowEverything(!activeTab()->showsEverything());
    });
    m_showEverything->setCheckable(true);
    m_typeFilterMenu = m_viewMenu->addMenu(QString());
    connect(m_typeFilterMenu, &QMenu::aboutToShow, this, &MainWindow::fillTypeFilterMenu);
    m_hideMenu = m_viewMenu->addMenu(QString());
    m_hideSelected = action(m_hideMenu, {}, [this] { activeTab()->hideSelected(true); });
    m_hideUnselected = action(m_hideMenu, {}, [this] { activeTab()->hideSelected(false); });
    m_unhide = action(m_hideMenu, {}, [this] { activeTab()->unhide(); });
    m_addUpFolders = action(m_viewMenu, {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S)}, [this] { addUpFolders(); });
    m_filterBar = action(m_viewMenu, {QKeySequence(Qt::CTRL | Qt::Key_F)}, [this] { activeTab()->openFilterBar(); });
    m_viewMenu->addSeparator();
    // VIEW-16: the lists' and tree's text size, for every window; or a
    // tab's own (FMT-01).
    m_biggerText = action(m_viewMenu, {QKeySequence(Qt::CTRL | Qt::Key_Equal), QKeySequence(Qt::CTRL | Qt::Key_Plus)},
                          [this] { stepTextSize(1); });
    m_smallerText = action(m_viewMenu, {QKeySequence(Qt::CTRL | Qt::Key_Minus)},
                           [this] { stepTextSize(-1); });
    m_normalText = action(m_viewMenu, {QKeySequence(Qt::CTRL | Qt::Key_0)}, [this] { stepTextSize(0); });
    m_viewMenu->addSeparator();
    // LST-18.
    m_styleMenu = m_viewMenu->addMenu(QString());
    m_styleMenu->setToolTipsVisible(true);
    connect(m_styleMenu, &QMenu::aboutToShow, this, &MainWindow::fillStyleMenu);
    m_showTree = action(m_viewMenu, {QKeySequence(Qt::Key_F9)}, [this] { setTreeShown(!m_treeShown); });
    m_showTree->setCheckable(true);
    m_lockTree = action(m_viewMenu, {}, [this] { setTreeLocked(!m_treeLocked); });
    m_lockTree->setCheckable(true);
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
    m_playSounds = action(m_viewMenu, {}, [this] { playSounds(); });
    m_slideshow = action(m_viewMenu, {}, [this] { showSlides(); });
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
    // NAV-05.
    m_locationButtonsMenu = m_viewMenu->addMenu(QString());
    for (const QString &id : TabOptions::locationButtonIds()) {
        QAction *a = m_locationButtonsMenu->addAction(QString());
        a->setCheckable(true);
        a->setData(id);
        connect(a, &QAction::triggered, this, [this, id](bool on) {
            TabOptions options = m_options;
            options.locationButtons.removeAll(id);
            if (on)
                options.locationButtons << id;
            setTabOptions(options);
        });
    }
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
    m_quickGoAction = action(m_goMenu, {QKeySequence(Qt::CTRL | Qt::Key_G)}, [this] { quickGo(); });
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

    // Settings: the preferences window (CFG-01), which has every setting,
    // and the few choices changed most often, so they're a click away.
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
    m_settingsMenu->addSeparator();
    choice(m_settingsMenu, &TabOptions::autoFolderSizes, QT_TR_NOOP("Add Up Folder Sizes Automatically"));
    // Offered in the folder tree's own menu.
    m_treeOptions = new QAction(this);
    connect(m_treeOptions, &QAction::triggered, this, [this] { editTreeOptions(); });

    for (QAction *a : {m_newWindow, m_duplicateWindow})
        a->setVisible(m_manager);
    m_closedWindowsMenu->menuAction()->setVisible(m_manager);

    // CUST-17: every key, listed from these menus.
    // ? opens it too, from the file list (see eventFilter).
    // CFG-26: at the part about where you are.
    m_guide = action(m_helpMenu, {QKeySequence(Qt::SHIFT | Qt::Key_F1)}, [this] { helpHere(); });
    m_searchHelp = action(m_helpMenu, {QKeySequence(Qt::CTRL | Qt::Key_F1)}, [this] { searchHelp(); });
    m_shortcuts = action(m_helpMenu, {QKeySequence(Qt::Key_F1)}, [this] { showShortcuts(); });
    m_helpMenu->addSeparator();
    // CFG-09: only the AppImage looks for updates; packages get theirs from
    // the package manager.
    m_checkUpdates = action(m_helpMenu, {}, [this] { showUpdates(); });
    m_checkUpdates->setVisible(Updates::isOffered());
    m_about = action(m_helpMenu, {}, [this] { showAbout(); });
}

void MainWindow::retranslate() {
    nameDeleteActions();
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
    m_labelMenu->setTitle(tr("Label"));
    m_editComment->setText(tr("Comment…"));
    m_duplicate->setText(tr("Duplicate"));
    m_duplicateDated->setText(tr("Duplicate with Date and Time"));
    m_extractMenu->setTitle(tr("Extract"));
    m_extractHere->setText(tr("Here"));
    m_extractToFolder->setText(tr("To a New Folder"));
    m_extractToOther->setText(tr("To the Other Side"));
    m_extractTo->setText(tr("To a Folder…"));
    m_createArchive->setText(tr("Create Archive…"));
    m_splitFile->setText(tr("Split File…"));
    m_joinFiles->setText(tr("Join Files…"));
    m_convertPictures->setText(tr("Convert Pictures…"));
    m_properties->setText(tr("Properties"));
    m_checksums->setText(tr("Checksums…"));
    m_typeSummary->setText(tr("Summary of File Types…"));
    m_saveList->setText(tr("Save or Print List…"));
    m_newWindow->setText(tr("New Window"));
    m_closeWindow->setText(tr("Close Window"));
    m_quit->setText(tr("Quit"));

    m_editMenu->setTitle(tr("&Edit"));
    updateUndo();
    m_cut->setText(tr("Cut"));
    m_copy->setText(tr("Copy"));
    m_paste->setText(tr("Paste"));
    m_pasteLinkMenu->setTitle(tr("Paste as Link"));
    m_pasteFileMenu->setTitle(tr("Paste as New File"));
    for (const auto &[a, format] : std::as_const(m_pasteFileActions))
        a->setText(format == QLatin1String("txt") ? tr("Text") : tr("%1 Picture").arg(format == QLatin1String("jpg") ? QStringLiteral("JPEG")
                                                                                       : format == QLatin1String("webp") ? QStringLiteral("WebP")
                                                                                                                         : format.toUpper()));
    m_copyContents->setText(tr("Copy Contents"));
    m_pasteSymlink->setText(tr("Symbolic Link"));
    m_pasteRelative->setText(tr("Relative Symbolic Link"));
    m_pasteHardlink->setText(tr("Hard Link"));
    m_makeLinkMenu->setTitle(tr("Make Links"));
    m_linkSymbolic->setText(tr("Symbolic Links on the Other Side"));
    m_linkRelative->setText(tr("Relative Symbolic Links on the Other Side"));
    m_linkHard->setText(tr("Hard Links on the Other Side"));
    m_linkTo->setText(tr("Symbolic Links To…"));
    m_updateCopy->setText(tr("Update Copy…"));
    m_moveIntoNew->setText(tr("Move into New Folder…"));
    m_moveIntoDated->setText(tr("Move into Dated Folder"));
    m_filteredMenu->setTitle(tr("Filtered"));
    m_copyFiltered->setText(tr("Copy Filtered…"));
    m_moveFiltered->setText(tr("Move Filtered…"));
    m_deleteFiltered->setText(tr("Delete Filtered…"));
    m_filterCopiesAction->setText(tr("Always Filter Copies and Moves"));
    m_filterDeletesAction->setText(tr("Always Filter Deletes"));
    m_copyNamesMenu->setTitle(tr("Copy Names"));
    for (int i = 0; i < m_copyNameActions.size(); ++i)
        m_copyNameActions.at(i)->setText(NameFormat::title(NameFormat::Style(i)));
    m_copyNamesAs->setText(tr("Custom Format…"));
    m_copyTable->setText(tr("Columns as a Table"));
    m_copyCsv->setText(tr("Columns as CSV"));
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
    m_selectByFilter->setText(tr("Select by Filter…"));
    m_selectExtremes.at(0)->setText(tr("Newest File"));
    m_selectExtremes.at(1)->setText(tr("Oldest File"));
    m_selectExtremes.at(2)->setText(tr("Largest File"));
    m_selectExtremes.at(3)->setText(tr("Smallest File"));
    m_selectSimilar.at(0)->setText(tr("Same Extension"));
    m_selectSimilar.at(1)->setText(tr("Same Type"));
    m_selectSimilar.at(2)->setText(tr("Same Name, Any Extension"));
    m_savedSelections->setTitle(tr("Saved Selections"));
    m_firstSelected->setText(tr("Go to First Selected"));
    m_nextSelected->setText(tr("Go to Next Selected"));
    m_previousSelected->setText(tr("Go to Previous Selected"));
    m_lastSelected->setText(tr("Go to Last Selected"));
    m_findNext->setText(tr("Find Next"));
    m_findFiles->setText(tr("Find Files…"));
    m_findDuplicates->setText(tr("Find Duplicates…"));
    m_connect->setText(tr("Connect to Server…"));
    m_synchronise->setText(tr("Synchronise Folders…"));
    m_showLog->setText(tr("Operations Log"));
    m_showTags->setText(tr("Edit Tags…"));
    m_utility->setPageTitle(QStringLiteral("tags"), tr("Tags"));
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
    m_refresh->setText(tr("Refresh"));
    m_columnsMenu->setTitle(tr("Columns"));
    m_thumbnailsMenu->setTitle(tr("Thumbnails"));
    m_sortMenu->setTitle(tr("Sort By"));
    m_flatMenu->setTitle(tr("Flat View"));
    m_groupMenu->setTitle(tr("Group By"));
    m_formatMenu->setTitle(tr("Folder Format"));
    m_showHidden->setText(tr("Show Hidden Files"));
    m_showEverything->setText(tr("Show Everything in This Tab"));
    m_typeFilterMenu->setTitle(tr("Show Only"));
    m_hideMenu->setTitle(tr("Hide"));
    m_hideSelected->setText(tr("Hide Selected"));
    m_hideUnselected->setText(tr("Hide Unselected"));
    m_unhide->setText(tr("Show All Again"));
    m_addUpFolders->setText(tr("Add Up Folder Sizes"));
    m_filterBar->setText(tr("Filter Bar"));
    m_biggerText->setText(tr("Bigger Text"));
    m_smallerText->setText(tr("Smaller Text"));
    m_normalText->setText(tr("Normal Text Size"));
    m_styleMenu->setTitle(tr("Window Style"));
    m_showTree->setText(tr("Folder Tree"));
    m_lockTree->setText(tr("Lock Folder Tree"));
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
    m_quickGoAction->setText(tr("Quick Go…"));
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
    for (const OptionAction &o : std::as_const(m_optionActions))
        o.action->setText(tr(o.text));
    m_viewPicture->setText(tr("View Picture"));
    m_playSounds->setText(tr("Play Sounds"));
    m_slideshow->setText(tr("Slideshow"));
    m_locationButtonsMenu->setTitle(tr("Location Bar Buttons"));
    {
        const QStringList names{tr("Back"), tr("Forward"), tr("Up"), tr("Show This Folder on the Other Side"),
                                tr("Swap Folders with the Other Side"), tr("Dual Display"), tr("Close Tab")};
        const QList<QAction *> actions = m_locationButtonsMenu->actions();
        for (int i = 0; i < actions.size() && i < names.size(); ++i)
            actions.at(i)->setText(names.at(i));
    }
    m_statusBarMenu->setTitle(tr("Status Bar"));
    m_statusBarMenu->actions().at(0)->setText(tr("One for the Window"));
    m_statusBarMenu->actions().at(1)->setText(tr("One for Each Side"));
    m_statusBarMenu->actions().at(2)->setText(tr("Off"));
    m_treeOptions->setText(tr("Folder Tree Options…"));

    m_helpMenu->setTitle(tr("&Help"));
    m_guide->setText(tr("User Guide"));
    m_searchHelp->setText(tr("Search Help…"));
    m_shortcuts->setText(tr("Keyboard Shortcuts"));
    m_checkUpdates->setText(tr("Check for Updates…"));
    m_about->setText(tr("About CargoHatch"));
    updateChrome();
}
