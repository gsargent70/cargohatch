// MainWindow: the menus it builds as they open: columns, sorting, tab groups,
// layouts, closed windows and tabs, folder aliases, and the right-click menus.

#include "mainwindow.h"
#include "grouping.h"

#include <QAbstractItemView>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QClipboard>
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
#include "filefilter.h"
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
#include "thumbdelegate.h"
#include "collections.h"
#include "operationlog.h"
#include "networkplaces.h"

void MainWindow::fillColumnsMenu() {
    m_columnsMenu->clear();
    activeTab()->fillColumnsMenu(m_columnsMenu);
}

const QList<QPair<ListLook::Fit, QString>> &MainWindow::thumbnailFits() {
    static QList<QPair<ListLook::Fit, QString>> fits;
    fits = {{ListLook::Fit::Reduce, tr("Fit, Small Ones as They Are")},
            {ListLook::Fit::Enlarge, tr("Fit, Enlarging Small Ones")},
            {ListLook::Fit::Pixels, tr("Fit, Enlarging with Square Pixels")},
            {ListLook::Fit::Fill, tr("Fill, Cutting Off the Edges")}};
    return fits;
}

void MainWindow::fillThumbnailsMenu() {
    m_thumbnailsMenu->clear();
    FolderTab *tab = activeTab();
    const bool showing = tab->format().mode == ViewFormat::Mode::Thumbnails;
    const int size = tab->thumbnailSize();
    const auto resize = [this, tab](const QString &text, int to, bool enabled) {
        QAction *a = m_thumbnailsMenu->addAction(text);
        a->setEnabled(enabled);
        connect(a, &QAction::triggered, tab, [tab, to] { tab->setThumbnailSize(to); });
    };
    // Ctrl+wheel does it too; the sizes are this tab's own.
    resize(tr("Bigger Thumbnails"), ThumbDelegate::bigger(size), showing && size < ThumbDelegate::sizes().last());
    resize(tr("Smaller Thumbnails"), ThumbDelegate::smaller(size), showing && size > ThumbDelegate::sizes().first());
    resize(tr("Normal Thumbnail Size"), ViewFormat().thumbnailSize, showing && size != ViewFormat().thumbnailSize);
    const auto change = [this](auto edit) {
        TabOptions options = m_options;
        edit(options.look);
        setTabOptions(options);
    };
    m_thumbnailsMenu->addSeparator();
    const std::pair<bool ListLook::*, QString> extras[] = {
        {&ListLook::thumbNames, tr("Names")},
        {&ListLook::thumbBorders, tr("Borders")},
        {&ListLook::thumbBadges, tr("Type Icons")},
        {&ListLook::thumbDimensions, tr("Dimensions")},
        {&ListLook::thumbFilm, tr("Film Edges on Videos")},
    };
    for (const auto &[field, text] : extras) {
        QAction *a = m_thumbnailsMenu->addAction(text);
        a->setCheckable(true);
        a->setChecked(m_options.look.*field);
        connect(a, &QAction::triggered, this, [change, field](bool on) { change([&](ListLook &l) { l.*field = on; }); });
    }
    m_thumbnailsMenu->addSeparator();
    auto *fits = new QActionGroup(m_thumbnailsMenu);
    for (const auto &[fit, text] : thumbnailFits()) {
        QAction *a = m_thumbnailsMenu->addAction(text);
        a->setCheckable(true);
        a->setChecked(m_options.look.thumbFit == fit);
        fits->addAction(a);
        connect(a, &QAction::triggered, this, [change, fit] { change([&](ListLook &l) { l.thumbFit = fit; }); });
    }
}

void MainWindow::fillSortMenu() {
    m_sortMenu->clear();
    FolderTab *tab = activeTab();
    const ViewFormat format = tab->format();
    auto *columns = new QActionGroup(m_sortMenu);
    for (int c = 0; c < Columns::count(); ++c) {
        QAction *a = m_sortMenu->addAction(Columns::title(Column(c)));
        a->setCheckable(true);
        a->setChecked(!format.ownOrder && format.sortColumn == Column(c));
        columns->addAction(a);
        connect(a, &QAction::triggered, this, [tab, c] {
            tab->sortBy(Column(c), ListLook::current().startsReversed(Column(c)));
        });
    }
    // SORT-05: an order of one's own, dragged into place.
    m_sortMenu->addSeparator();
    QAction *own = m_sortMenu->addAction(tr("My Own Order"));
    own->setCheckable(true);
    own->setChecked(format.ownOrder);
    columns->addAction(own);
    connect(own, &QAction::triggered, tab, [tab] { tab->setOwnOrder(true); });
    QAction *earlier = m_sortMenu->addAction(tr("Move Selected Items Up"));
    earlier->setEnabled(tab->selectedCount() > 0);
    connect(earlier, &QAction::triggered, tab, [tab] { tab->moveSelectedInOrder(-1); });
    QAction *later = m_sortMenu->addAction(tr("Move Selected Items Down"));
    later->setEnabled(tab->selectedCount() > 0);
    connect(later, &QAction::triggered, tab, [tab] { tab->moveSelectedInOrder(1); });
    QAction *forget = m_sortMenu->addAction(tr("Forget My Order for This Folder"));
    forget->setEnabled(format.ownOrder);
    connect(forget, &QAction::triggered, tab, [tab] { tab->forgetOwnOrder(); });
    m_sortMenu->addSeparator();
    QAction *reverse = m_sortMenu->addAction(tr("Reverse Order"));
    reverse->setCheckable(true);
    reverse->setChecked(format.reverse);
    connect(reverse, &QAction::triggered, this, [tab](bool on) { tab->setReverse(on); });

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
        {&TabOptions::sortSkipsWords, tr("Ignore “The” and “A” at the Start")},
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

void MainWindow::fillGroupMenu() {
    // VIEW-15: groups under headings, in Details and Power.
    m_groupMenu->clear();
    FolderTab *tab = activeTab();
    const ViewFormat format = tab->format();
    auto *group = new QActionGroup(m_groupMenu);
    QAction *none = m_groupMenu->addAction(tr("No Groups"));
    none->setCheckable(true);
    none->setChecked(!format.grouped);
    group->addAction(none);
    connect(none, &QAction::triggered, tab, [tab] { tab->setGrouping(false); });
    m_groupMenu->addSeparator();
    for (int c = 0; c < Columns::count(); ++c) {
        if (!Grouping::canGroupBy(Column(c)))
            continue;
        QAction *a = m_groupMenu->addAction(Columns::title(Column(c)));
        a->setCheckable(true);
        a->setChecked(format.grouped && format.groupBy == Column(c));
        group->addAction(a);
        connect(a, &QAction::triggered, tab, [tab, c] { tab->setGrouping(true, Column(c)); });
    }
    m_groupMenu->addSeparator();
    QAction *reverse = m_groupMenu->addAction(tr("Groups in Reverse Order"));
    reverse->setCheckable(true);
    reverse->setChecked(format.groupsReversed);
    connect(reverse, &QAction::triggered, tab,
            [tab](bool on) { tab->setGroupOptions(on, tab->format().foldersApart, tab->format().onesTogether); });
    QAction *folders = m_groupMenu->addAction(tr("Folders in a Group of Their Own"));
    folders->setCheckable(true);
    folders->setChecked(format.foldersApart);
    connect(folders, &QAction::triggered, tab,
            [tab](bool on) { tab->setGroupOptions(tab->format().groupsReversed, on, tab->format().onesTogether); });
    // VIEW-28: dates years apart, say, each in a group of its own.
    QAction *ones = m_groupMenu->addAction(tr("Groups of One Together"));
    ones->setCheckable(true);
    ones->setChecked(format.onesTogether);
    ones->setToolTip(tr("Items alone in their group go under one heading, at the end"));
    connect(ones, &QAction::triggered, tab,
            [tab](bool on) { tab->setGroupOptions(tab->format().groupsReversed, tab->format().foldersApart, on); });
    m_groupMenu->addSeparator();
    const bool grouped = format.groupsNow();
    QAction *fold = m_groupMenu->addAction(tr("Fold All Groups"));
    fold->setEnabled(grouped);
    connect(fold, &QAction::triggered, tab, [tab] { tab->collapseAllGroups(true); });
    QAction *open = m_groupMenu->addAction(tr("Open All Groups"));
    open->setEnabled(grouped);
    connect(open, &QAction::triggered, tab, [tab] { tab->collapseAllGroups(false); });
}

void MainWindow::fillFlatMenu() {
    // VIEW-14: what's in every sub-folder, in one list.
    m_flatMenu->clear();
    FolderTab *tab = activeTab();
    auto *group = new QActionGroup(m_flatMenu);
    for (int f = 0; f < int(ViewFormat::Flat::Count); ++f) {
        const auto flat = ViewFormat::Flat(f);
        QAction *a = m_flatMenu->addAction(ViewFormat::flatTitle(flat));
        a->setCheckable(true);
        a->setChecked(tab->flat() == flat);
        // Archives are listed a folder at a time.
        a->setEnabled(!tab->isInArchive() || flat == ViewFormat::Flat::Off);
        group->addAction(a);
        connect(a, &QAction::triggered, tab, [tab, flat] { tab->setFlat(flat); });
        if (flat == ViewFormat::Flat::Off)
            m_flatMenu->addSeparator();
    }
}

void MainWindow::changeFolderFormats(const std::function<void(FolderFormats &)> &change) {
    TabOptions options = m_options;
    change(options.folderFormats);
    if (options.folderFormats != m_options.folderFormats)
        setTabOptions(options);
}

void MainWindow::saveFolderFormat(bool subfolders) {
    FolderTab *tab = activeTab();
    const QString format = tab->formatToSave().toString();
    changeFolderFormats([&](FolderFormats &formats) {
        // One saved for this folder alone would hide the one saved now for
        // it and its sub-folders.
        if (subfolders)
            formats.remove(tab->currentPath(), false);
        // FMT-05: what's saved by hand takes the place of what was remembered.
        formats.rememberFor(tab->currentPath(), QString());
        formats.set(tab->currentPath(), subfolders, format);
    });
}

void MainWindow::savePatternFormat() {
    FolderTab *tab = activeTab();
    const QString path = tab->currentPath();
    const QString format = tab->formatToSave().toString();
    FormatPatternDialog dialog(FormatPatternDialog::suggestion(path), false, path, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    changeFolderFormats([&](FolderFormats &formats) {
        // As above: this folder is to show what was just saved.
        if (FolderFormats::fits(path, dialog.pattern(), dialog.isRegex())) {
            formats.remove(path, false);
            formats.rememberFor(path, QString());
        }
        formats.setPattern(dialog.pattern(), dialog.isRegex(), format);
    });
}

void MainWindow::saveContentFormat() {
    FolderTab *tab = activeTab();
    const QString path = tab->currentPath();
    const QString format = tab->formatToSave().toString();
    const FolderContent content = tab->content();
    FormatContentDialog dialog(QString(), 75, 1, &content, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    changeFolderFormats([&](FolderFormats &formats) {
        if (content.fits(dialog.kind(), dialog.percent(), dialog.atLeast())) {
            formats.remove(path, false);
            formats.rememberFor(path, QString());
        }
        formats.setContent(dialog.kind(), dialog.percent(), dialog.atLeast(), format);
    });
}

void MainWindow::editFormatFilter() {
    FolderTab *tab = activeTab();
    FormatFilterDialog dialog(tab->formatFilter(), this);
    if (dialog.exec() == QDialog::Accepted)
        tab->setFormatFilter(dialog.filter());
}

void MainWindow::copyFormat() {
    const QString format = activeTab()->formatToSave().toString();
    FileClipboard::instance()->setText(format);
    showBriefly(tr("Copied the format as text: %1").arg(FolderFormats::describe(format)));
}

void MainWindow::pasteFormat() {
    const std::optional<ViewFormat> format = ViewFormat::findIn(QGuiApplication::clipboard()->text());
    if (!format) {
        showBriefly(tr("There's no format on the clipboard. Copy Format puts one there."));
        return;
    }
    activeTab()->applyFormat(*format);
    showBriefly(tr("Pasted the format: %1").arg(FolderFormats::describe(format->toString())));
}

void MainWindow::editFolderFormats() {
    FolderFormatsDialog dialog(m_options.folderFormats, this);
    if (dialog.exec() == QDialog::Accepted)
        changeFolderFormats([&](FolderFormats &formats) { formats = dialog.formats(); });
}

void MainWindow::fillFormatMenu() {
    m_formatMenu->clear();
    FolderTab *tab = activeTab();
    // FMT-05: a change made just now counts.
    tab->rememberFormat();
    const auto add = [](QMenu *menu, const QString &text, QObject *context, auto act) {
        QAction *a = menu->addAction(text);
        connect(a, &QAction::triggered, context, act);
        return a;
    };
    const auto nameOf = [](const QString &path) {
        const QString name = QFileInfo(path).fileName();
        return QString(name.isEmpty() ? path : name).replace('&', "&&");
    };
    const FolderFormats::Entry *entry = tab->folderFormat();
    using Kind = FolderFormats::Kind;
    const QString pattern = entry && entry->kind == Kind::Pattern ? QString(entry->path).replace('&', "&&") : QString();
    if (entry && tab->showsFolderFormat()) {
        // Says whose format it is; a saved one isn't always the folder's own.
        QString text = tr("Format of “%1”").arg(nameOf(entry->path));
        if (entry->kind == Kind::Remembered)
            text = tr("Format Remembered for “%1”").arg(nameOf(entry->path));
        else if (entry->kind == Kind::Pattern)
            text = tr("Format of Folders Matching “%1”").arg(pattern);
        else if (entry->kind == Kind::Content)
            text = tr("Format for Folders of %1").arg(FileTypes::title(entry->path));
        else if (entry->subfolders)
            text = tr("Format of “%1” and Its Sub-folders").arg(nameOf(entry->path));
        m_formatMenu->addAction(text)->setEnabled(false);
        m_formatMenu->addSeparator();
    }
    // FMT-02.
    add(m_formatMenu, tr("Save for This Folder"), this, [this] { saveFolderFormat(false); });
    add(m_formatMenu, tr("Save for This Folder and Its Sub-folders"), this, [this] { saveFolderFormat(true); });
    add(m_formatMenu, tr("Save for Matching Folders…"), this, [this] { savePatternFormat(); });
    add(m_formatMenu, tr("Save for Folders of One Kind of File…"), this, [this] { saveContentFormat(); });
    add(m_formatMenu, tr("Make This Format the Default"), this, [this] {
        TabOptions options = m_options;
        options.defaultFormat = activeTab()->format().toString();
        setTabOptions(options);
    });
    m_formatMenu->addSeparator();
    // What's remembered goes, for the one that was saved.
    const bool undo = entry && entry->kind == Kind::Remembered && tab->showsFolderFormat();
    const FolderFormats::Entry *back = undo ? tab->savedFormat() : entry;
    add(m_formatMenu, tr("Go Back to This Folder's Format"), tab, [this, tab, undo] {
        if (undo)
            changeFolderFormats([&](FolderFormats &formats) { formats.rememberFor(tab->currentPath(), QString()); });
        tab->returnToFolderFormat();
    })->setEnabled(back && tab->formatToSave().toString() != ViewFormat::fromString(back->format).toString());
    add(m_formatMenu, tr("Go Back to the Default Format"), this,
        [this] { activeTab()->setFormat(ViewFormat::fromString(m_options.defaultFormat)); });
    QString forget = tr("Forget This Folder's Format");
    if (entry && entry->kind == Kind::Pattern)
        forget = tr("Forget the Format of Folders Matching “%1”").arg(pattern);
    else if (entry && entry->kind == Kind::Content)
        forget = tr("Forget the Format for Folders of %1").arg(FileTypes::title(entry->path));
    else if (entry && entry->subfolders)
        forget = tr("Forget the Format of “%1” and Its Sub-folders").arg(nameOf(entry->path));
    const FolderFormats::Entry saved = entry ? *entry : FolderFormats::Entry();
    add(m_formatMenu, forget, this, [this, saved] {
        changeFolderFormats([&](FolderFormats &formats) { formats.forget(saved); });
    })->setEnabled(entry);

    m_formatMenu->addSeparator();
    QMenu *favourites = m_formatMenu->addMenu(tr("Favourite Formats"));
    for (const FolderFormats::Favourite &f : m_options.folderFormats.favourites)
        add(favourites, QString(f.name).replace('&', "&&"), tab,
            [tab, format = f.format] { tab->applyFormat(ViewFormat::fromString(format)); })
            ->setToolTip(FolderFormats::describe(f.format));
    favourites->addSeparator();
    add(favourites, tr("Add This Format…"), this, [this] {
        const QString format = activeTab()->formatToSave().toString();
        const QString name = askName(tr("Add Favourite Format"), tr("Name for this format:"),
                                     m_options.folderFormats.favouriteNames());
        changeFolderFormats([&](FolderFormats &formats) { formats.setFavourite(name, format); });
    });
    add(m_formatMenu, tr("Saved Formats…"), this, [this] { editFolderFormats(); })
        ->setEnabled(!m_options.folderFormats.folders.isEmpty() || !m_options.folderFormats.favourites.isEmpty() ||
                     !m_options.folderFormats.patterns.isEmpty() || !m_options.folderFormats.contents.isEmpty() ||
                     !m_options.folderFormats.remembered.isEmpty());

    // FMT-07.
    add(m_formatMenu, tr("Copy Format"), this, [this] { copyFormat(); });
    add(m_formatMenu, tr("Paste Format"), this, [this] { pasteFormat(); });

    // FMT-01.
    m_formatMenu->addSeparator();
    add(m_formatMenu, tr("Filters of This Format…"), this, [this] { editFormatFilter(); });
    QMenu *text = m_formatMenu->addMenu(tr("Text Size in This Tab"));
    auto *sizes = new QActionGroup(text);
    QList<int> percents = TextSize::steps();
    percents.prepend(0);
    for (int percent : std::as_const(percents)) {
        QAction *a = add(text, percent ? tr("%1%").arg(percent) : tr("As Everywhere"), tab,
                         [tab, percent] { tab->setOwnTextSize(percent); });
        a->setCheckable(true);
        a->setChecked(tab->ownTextSize() == percent);
        sizes->addAction(a);
        if (!percent)
            text->addSeparator();
    }

    // FMT-08.
    QMenu *colors = m_formatMenu->addMenu(tr("Tab Colour of This Format"));
    auto *hues = new QActionGroup(colors);
    QStringList names = Theme::hueNames();
    names.prepend(QString());
    for (const QString &name : std::as_const(names)) {
        QAction *a = add(colors, name.isEmpty() ? tr("No Colour") : Theme::hueLabel(name), tab, [this, tab, name] {
            tab->setFormatColor(name);
            if (!name.isEmpty() && !tab->colorName().isEmpty())
                showBriefly(tr("This tab has a colour of its own, which shows instead. Tabs → Colour → No Colour takes it away."));
        });
        if (!name.isEmpty())
            a->setIcon(m_displays[m_active]->swatch(name));
        a->setCheckable(true);
        a->setChecked(tab->formatColor() == name);
        hues->addAction(a);
        if (name.isEmpty())
            colors->addSeparator();
    }

    // FMT-05.
    m_formatMenu->addSeparator();
    QAction *remember = add(m_formatMenu, tr("Remember Changes for Each Folder"), this, [this](bool on) {
        changeFolderFormats([on](FolderFormats &formats) { formats.remember = on; });
    });
    remember->setCheckable(true);
    remember->setChecked(m_options.folderFormats.remember);

    // FMT-06.
    QAction *lock = add(m_formatMenu, tr("Keep This Format in This Tab"), tab, [tab](bool on) { tab->setFormatLocked(on); });
    lock->setCheckable(true);
    lock->setChecked(tab->hasFormatLock());
    FileDisplay *display = m_displays[m_active];
    QAction *side = add(m_formatMenu, tr("Keep Formats on This Side"), display,
                        [display](bool on) { display->setFormatLocked(on); });
    side->setCheckable(true);
    side->setChecked(display->isFormatLocked());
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

void MainWindow::changeStyles(const QList<WindowStyle> &styles) {
    TabOptions options = m_options;
    options.windowStyles.setAll(styles);
    if (options.windowStyles != m_options.windowStyles)
        setTabOptions(options);
}

void MainWindow::fillStyleMenu() {
    m_styleMenu->clear();
    const QList<WindowStyle> styles = m_options.windowStyles.all();
    const WindowStyle now = windowStyle();
    // One is ticked: the one chosen last, or the first that fits.
    int ticked = -1;
    for (int i = 0; i < styles.size(); ++i)
        if (now.fits(styles.at(i)) && (ticked < 0 || styles.at(i).name == m_styleName))
            ticked = i;
    for (int i = 0; i < styles.size(); ++i) {
        const WindowStyle &s = styles.at(i);
        QAction *a = m_styleMenu->addAction(QString(s.name).replace('&', "&&"));
        a->setCheckable(true);
        a->setChecked(i == ticked);
        a->setToolTip(s.describe());
        connect(a, &QAction::triggered, this, [this, s] { applyStyle(s); });
    }
    m_styleMenu->addSeparator();
    connect(m_styleMenu->addAction(tr("Save Window as Style…")), &QAction::triggered, this, [this] {
        WindowStyle s = windowStyle();
        s.name = askName(tr("Save Window Style"), tr("Name for this arrangement of the window:"),
                         m_options.windowStyles.names());
        if (s.name.isEmpty())
            return;
        WindowStyles changed = m_options.windowStyles;
        changed.set(s);
        m_styleName = s.name;
        changeStyles(changed.all());
    });
    QAction *edit = m_styleMenu->addAction(tr("Edit Styles…"));
    edit->setEnabled(!styles.isEmpty());
    connect(edit, &QAction::triggered, this, [this] {
        WindowStylesDialog dialog(m_options.windowStyles.all(), this);
        if (dialog.exec() == QDialog::Accepted)
            changeStyles(dialog.styles());
    });
}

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
    // TREE-11: none of cutting, renaming or deleting applies to a whole drive.
    const bool wholeDrive = Drives::isWholeDrive(path);
    if (!wholeDrive)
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
    if (!wholeDrive) {
        connect(menu->addAction(tr("Rename…") + QStringLiteral("\tF2")), &QAction::triggered, tree,
                [tree, path] { emit tree->renameRequested(path); });
        connect(menu->addAction(tr("Move to Trash") + QStringLiteral("\tDelete")), &QAction::triggered, tree,
                [tree, path] { emit tree->trashRequested(path); });
        connect(menu->addAction(tr("Delete Permanently") + QStringLiteral("\tShift+Delete")), &QAction::triggered,
                tree, [tree, path] { emit tree->deleteRequested(path); });
    }
    menu->addSeparator();
    connect(menu->addAction(tr("Open in Terminal")), &QAction::triggered, this, [this, path] { openTerminal(path); });
    connect(menu->addAction(tr("Add to Favourites…")), &QAction::triggered, this, [this, path] { addFavorite(path); });
    menu->addSeparator();
    const Devices::Device phone = Devices::Watcher::instance()->deviceFor(path);
    if (!Drives::ejectableMount(path).isEmpty() || (phone.mounted && phone.path == path))
        connect(menu->addAction(tr("Eject Drive")), &QAction::triggered, this, [this, path] { ejectDrive(path); });
    // TREE-05, in every window's tree.
    QAction *pin = menu->addAction(tr("Keep Expanded"));
    pin->setCheckable(true);
    pin->setChecked(m_options.tree.isPinned(path));
    connect(pin, &QAction::triggered, this, [this, tree, path](bool on) {
        TabOptions options = m_options;
        options.tree.unpin(path);
        if (on)
            options.tree.pinned << tree->pinFor(path);
        setTabOptions(options);
    });
    connect(menu->addAction(tr("Collapse All")), &QAction::triggered, tree, &FolderTree::collapseAll);
    menu->addAction(m_lockTree);
    menu->addAction(m_treeOptions);
    return menu;
}

void MainWindow::fillAliasMenu() {
    m_aliasMenu->clear();
    connect(m_aliasMenu->addAction(tr("Add Alias for This Folder…")), &QAction::triggered, this, &MainWindow::addAlias);
    connect(m_aliasMenu->addAction(tr("Edit Aliases…")), &QAction::triggered, this, &MainWindow::editAliases);
    auto add = [this](const FolderAliases::Alias &a) {
        const QString folder = FolderAliases::expand(a.path);
        QAction *go = m_aliasMenu->addAction(QStringLiteral("~%1\t%2").arg(a.name, fontMetrics().elidedText(
            a.path, Qt::ElideMiddle, 300)).replace('&', "&&"));
        go->setEnabled(NetworkPlaces::isFolder(folder));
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
        menu->addMenu(m_pasteFileMenu);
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
        if (tab->format().mode == ViewFormat::Mode::Thumbnails)
            menu->addMenu(m_thumbnailsMenu);
        menu->addSeparator();
        menu->addAction(m_filterBar);
        menu->addMenu(m_typeFilterMenu);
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
        // Inside an archive the files aren't on the drive yet: they're taken
        // out first, as Enter does.
        const bool inArchive = tab->isInArchive();
        if (inArchive ? tab->selectedFilePaths().size() != paths.size()
                      : !std::all_of(paths.cbegin(), paths.cend(), [](const QString &p) { return QFileInfo(p).isFile(); }))
            return;
        QPointer<FolderTab> guard = tab;
        QMenu *with = menu->addMenu(tr("Open With"));
        const QList<Applications::App> apps = Applications::forFiles(paths);
        const QStringList labels = Applications::labels(apps);
        for (int i = 0; i < apps.size() && i < 15; ++i) {
            const Applications::App app = apps.at(i);
            QString name = labels.at(i);
            name.replace('&', "&&");
            QAction *a = with->addAction(QIcon::fromTheme(app.icon), i == 0 ? tr("%1 (default)").arg(name) : name);
            connect(a, &QAction::triggered, this, [this, app, paths, inArchive, guard] {
                if (!inArchive)
                    openWith(app, paths);
                else if (guard)
                    openFromArchive(guard, paths, app);
            });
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
                guard->openName(guard->itemName(path));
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
        transfer(tr("Copy to Other Side"), m_copyToOther, [this](FolderTab *t) {
            const bool move = std::exchange(m_shiftInMenu, false);
            m_filterCopies ? copyFiltered(move, {}, t) : copySelection(move, {}, t);
        });
        transfer(tr("Move to Other Side"), m_moveToOther, [this](FolderTab *t) { m_filterCopies ? copyFiltered(true, {}, t) : copySelection(true, {}, t); });
    }
    transfer(tr("Copy To…"), m_copyTo, [this](FolderTab *t) { copySelectionTo(std::exchange(m_shiftInMenu, false), t); });
    transfer(tr("Move To…"), m_moveTo, [this](FolderTab *t) { copySelectionTo(true, t); });
    if (!tab->isInArchive() && !Collections::isInside(tab->currentPath()))
        menu->addAction(m_moveIntoNew);
    menu->addAction(m_duplicate);
    addArchiveMenu(menu, tab, paths);
    if (!tab->isInArchive() && !tab->picturePaths(true).isEmpty())
        menu->addAction(m_convertPictures);
    // Files as they are; folders go through Archive and Email.
    if (!tab->isInArchive() && std::all_of(paths.cbegin(), paths.cend(), [](const QString &p) { return QFileInfo(p).isFile(); }))
        connect(menu->addAction(tr("Send by Email")), &QAction::triggered, this, [this] { emailSelection(); });
    menu->addSeparator();
    menu->addAction(one ? m_rename : m_renameSeveral);
    if (!tab->isInArchive()) {
        menu->addMenu(m_labelMenu);
        menu->addAction(m_editComment);
    }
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
    if (one && !folder) {
        // FTYP-05: by its extension, or its type when it has none.
        const QString name = QFileInfo(paths.first()).fileName();
        const qsizetype dot = name.lastIndexOf('.');
        const QString kind = dot > 0 && dot < name.size() - 1
                                 ? name.mid(dot).toLower()
                                 : QMimeDatabase().mimeTypeForFile(name, QMimeDatabase::MatchExtension).name();
        connect(menu->addAction(tr("Change Icon…")), &QAction::triggered, this, [this, kind] { editFileIcons(kind); });
    }
    connect(menu->addAction(m_properties->text()), &QAction::triggered, this, [this, paths] { showProperties(paths); });
    return menu;
}
