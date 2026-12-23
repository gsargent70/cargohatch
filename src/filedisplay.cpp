#include "filedisplay.h"
#include "fileicons.h"
#include "applications.h"
#include "imageviewer.h"
#include "preview.h"
#include "soundplayer.h"

#include "breadcrumb.h"

#include <QApplication>
#include <QBoxLayout>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QMimeDatabase>
#include <QMouseEvent>
#include <QStackedWidget>
#include <QStorageInfo>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QtConcurrent>
#include <functional>

#include "filedrag.h"
#include "foldertab.h"
#include "icons.h"
#include "tabbar.h"
#include "theme.h"

namespace {

// FTYP-04: what a file no application opens by its listed type turns out to
// be, read on a worker thread: it may be on a slow drive.
struct Unknown {
    QString mimeName;
    // An empty file isn't: it's left to be typed into.
    bool isText = false;
};
Unknown lookInto(const QString &path) {
    Unknown found;
    const QFileInfo info(path);
    if (!info.isFile() || info.size() == 0)
        return found;
    found.mimeName = QMimeDatabase().mimeTypeForFile(info).name();
    QFile file(path);
    if (file.open(QIODevice::ReadOnly))
        Preview::decodeText(file.read(64 * 1024), &found.isText);
    return found;
}


QString escaped(const QString &text) {
    return QString(text).replace('&', "&&");
}

QToolButton *barButton(QWidget *parent) {
    auto *button = new QToolButton(parent);
    button->setAutoRaise(true);
    button->setFocusPolicy(Qt::NoFocus);
    button->setIconSize(QSize(14, 14));
    return button;
}

QTabBar::Shape shapeFor(TabOptions::Position position) {
    switch (position) {
    case TabOptions::Position::Bottom:
        return QTabBar::RoundedSouth;
    case TabOptions::Position::Left:
        return QTabBar::RoundedWest;
    case TabOptions::Position::Right:
        return QTabBar::RoundedEast;
    case TabOptions::Position::Top:
        break;
    }
    return QTabBar::RoundedNorth;
}

// A thin strip that reports being dragged sideways, and double-clicked.
class EdgeHandle : public QWidget {
public:
    std::function<void()> pressed;
    std::function<void(int dx)> dragged;
    std::function<void()> released;
    std::function<void()> doubleClicked;

    explicit EdgeHandle(QWidget *parent) : QWidget(parent) {
        setCursor(Qt::SizeHorCursor);
        setFixedWidth(5);
    }

protected:
    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() != Qt::LeftButton)
            return;
        m_start = event->globalPosition().toPoint().x();
        m_dragging = true;
        pressed();
    }
    void mouseMoveEvent(QMouseEvent *event) override {
        if (m_dragging)
            dragged(event->globalPosition().toPoint().x() - m_start);
    }
    void mouseReleaseEvent(QMouseEvent *event) override {
        if (m_dragging && event->button() == Qt::LeftButton) {
            m_dragging = false;
            released();
        }
    }
    void mouseDoubleClickEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton)
            doubleClicked();
    }

private:
    int m_start = 0;
    bool m_dragging = false;
};

} // namespace

FileDisplay::FileDisplay(QWidget *parent)
    : QWidget(parent),
      m_tabBar(nullptr),
      m_stack(new QStackedWidget(this)),
      m_header(new QWidget(this)),
      m_strip(new QWidget(this)),
      m_roleLabel(new QLabel(m_header)),
      m_statusLine(new QLabel(this)),
      m_newTabButton(barButton(m_header)),
      m_listButton(barButton(m_header)),
      m_listMenu(new QMenu(this)) {
    m_tabBar = new FolderTabBar(m_header);
    m_statusLine->setContentsMargins(6, 2, 6, 2);
    m_statusLine->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_statusLine->hide();
    auto *edge = new EdgeHandle(this);
    m_edge = edge;
    edge->setToolTip(tr("Drag to set how wide the tabs are; double-click to fit them to their names"));
    edge->pressed = [this] { m_dragStartWidth = m_tabBar->count() ? m_tabBar->tabRect(0).width() : m_tabBar->width(); };
    // Dragging shows the width here as it changes; letting go sets it for
    // every window, as Tab Sizes does.
    edge->dragged = [this](int dx) {
        TabSizing sizing = m_options.sizing;
        sizing.verticalFixed = true;
        const int towards = m_options.position == TabOptions::Position::Left ? dx : -dx;
        sizing.verticalWidth = qBound(TabSizing::kSmallest, m_dragStartWidth + towards, TabSizing::kLargest);
        m_tabBar->setSizing(sizing);
    };
    edge->released = [this] {
        TabOptions options = m_options;
        options.sizing = m_tabBar->sizing();
        if (options.sizing != m_options.sizing)
            emit optionsChangeRequested(options);
    };
    edge->doubleClicked = [this] {
        TabOptions options = m_options;
        options.sizing.verticalFixed = false;
        emit optionsChangeRequested(options);
    };
    m_tabBar->setDocumentMode(true);
    m_tabBar->setMovable(true);
    m_tabBar->setUsesScrollButtons(true);
    m_tabBar->setElideMode(Qt::ElideMiddle);
    m_tabBar->setExpanding(false);
    m_tabBar->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tabBar->installEventFilter(this);
    // Files can be dropped on a tab, or held over it to show its folder.
    auto *drops = m_tabDrops = new FileDropTarget(m_tabBar, [this](const QPoint &pos) -> FileDropTarget::Place {
        const int index = m_tabBar->tabAt(pos);
        // Not on a read-only tab (LST-23).
        return index < 0 || tab(index)->refusesChanges()
                   ? FileDropTarget::Place{}
                   : FileDropTarget::Place{tab(index)->currentPath(), m_tabBar->tabRect(index)};
    });
    drops->setHover([this](const QPoint &pos) {
        if (const int index = m_tabBar->tabAt(pos); index >= 0)
            m_tabBar->setCurrentIndex(index);
    });
    m_header->installEventFilter(this);
    m_roleLabel->setContentsMargins(8, 0, 8, 0);

    // The list of tabs is filled each time it opens, so it is never stale.
    m_listButton->setPopupMode(QToolButton::InstantPopup);
    m_listButton->setMenu(m_listMenu);
    m_listButton->setStyleSheet("QToolButton::menu-indicator { image: none; width: 0; }");
    m_listButton->hide();
    connect(m_listMenu, &QMenu::aboutToShow, this, &FileDisplay::fillTabList);
    connect(m_newTabButton, &QToolButton::clicked, this, &FileDisplay::newTabFromCurrent);

    // A thin bar across the top in the accent color marks the source; the
    // destination's is a raised background color, plainly different from the
    // accent even in themes whose muted text is close to it.
    m_strip->setFixedHeight(3);
    m_strip->setAutoFillBackground(true);

    connect(m_tabBar, &QTabBar::currentChanged, this, [this](int index) {
        if (index < 0 || index >= m_stack->count())
            return;
        m_stack->setCurrentIndex(index);
        updatePausing();
        emit currentTabChanged(currentTab());
    });
    connect(m_tabBar, &QTabBar::tabMoved, this, [this](int from, int to) {
        QWidget *moved = m_stack->widget(from);
        m_stack->removeWidget(moved);
        m_stack->insertWidget(to, moved);
        m_stack->setCurrentIndex(m_tabBar->currentIndex());
        updateNumbers();
    });
    connect(m_tabBar, &QWidget::customContextMenuRequested, this, &FileDisplay::showTabMenu);

    updateIcons();
    retranslate();
    rebuildLayout();
    setOptions(m_options);
    updateRoleIndicator();
}

int FileDisplay::tabCount() const { return m_stack->count(); }

int FileDisplay::currentIndex() const { return m_tabBar->currentIndex(); }

FolderTab *FileDisplay::tab(int index) const {
    return qobject_cast<FolderTab *>(m_stack->widget(index));
}

FolderTab *FileDisplay::currentTab() const {
    return tab(currentIndex());
}

int FileDisplay::indexOf(const FolderTab *tab) const {
    return m_stack->indexOf(const_cast<FolderTab *>(tab));
}

QString FileDisplay::tabText(int index) const { return m_tabBar->tabText(index); }

QString FileDisplay::tabToolTip(int index) const { return m_tabBar->tabToolTip(index); }

void FileDisplay::setOptions(const TabOptions &options) {
    const bool moved = options.position != m_options.position;
    m_options = options;
    m_newTabButton->setVisible(options.newTabButton);
    m_tabBar->setSizing(options.sizing);
    m_tabBar->setShortening(options.tabShortening);
    m_tabDrops->setHoverDelay(options.tabDragSwitchMs);
    if (moved)
        rebuildLayout();
    for (int i = 0; i < tabCount(); ++i) {
        const auto side = QTabBar::ButtonPosition(
            style()->styleHint(QStyle::SH_TabBar_CloseButtonPosition, nullptr, m_tabBar));
        QWidget *button = m_tabBar->tabButton(i, side);
        if (options.closeButtons && !button) {
            addCloseButton(tab(i));
        } else if (!options.closeButtons && button) {
            m_tabBar->setTabButton(i, side, nullptr);
            button->deleteLater();
        }
    }
    // Colour rules and sort options may have changed.
    for (int i = 0; i < tabCount(); ++i) {
        updateTabLabel(tab(i));
        applySortOptions(tab(i));
    }
    updateCloseButtons();
    updatePausing();
    scheduleOverflowCheck();
}

void FileDisplay::setLastTabClosable(bool closable) {
    m_lastTabClosable = closable;
    updateCloseButtons();
}

void FileDisplay::rebuildLayout() {
    const bool vertical = m_options.position == TabOptions::Position::Left ||
                          m_options.position == TabOptions::Position::Right;
    m_tabBar->setShape(shapeFor(m_options.position));
    // The bar may be squeezed along its length, where it scrolls, but not
    // across it.
    if (vertical)
        m_tabBar->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    else
        m_tabBar->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);

    delete m_header->layout();
    if (vertical) {
        // A column: the role, the tabs, then the buttons under the last tab.
        auto *column = new QVBoxLayout(m_header);
        column->setContentsMargins(0, 2, 0, 2);
        column->setSpacing(2);
        column->addWidget(m_roleLabel);
        column->addWidget(m_tabBar);
        auto *buttons = new QHBoxLayout;
        buttons->setSpacing(0);
        buttons->addWidget(m_newTabButton);
        buttons->addStretch(1);
        buttons->addWidget(m_listButton);
        column->addLayout(buttons);
        column->addStretch(1);
    } else {
        auto *row = new QHBoxLayout(m_header);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(0);
        row->addWidget(m_tabBar);
        row->addWidget(m_newTabButton);
        row->addStretch(1);
        row->addWidget(m_listButton);
        row->addWidget(m_roleLabel);
    }

    delete layout();
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(m_strip);
    switch (m_options.position) {
    case TabOptions::Position::Top:
        outer->addWidget(m_header);
        outer->addWidget(m_stack, 1);
        break;
    case TabOptions::Position::Bottom:
        outer->addWidget(m_stack, 1);
        outer->addWidget(m_header);
        break;
    case TabOptions::Position::Left:
    case TabOptions::Position::Right: {
        auto *row = new QHBoxLayout;
        row->setSpacing(0);
        if (m_options.position == TabOptions::Position::Left) {
            row->addWidget(m_header);
            row->addWidget(m_edge);
        }
        row->addWidget(m_stack, 1);
        if (m_options.position == TabOptions::Position::Right) {
            row->addWidget(m_edge);
            row->addWidget(m_header);
        }
        outer->addLayout(row, 1);
        break;
    }
    }
    outer->addWidget(m_statusLine);
    m_edge->setVisible(vertical);
    m_roleLabel->setAlignment(vertical ? Qt::AlignLeft | Qt::AlignVCenter : Qt::AlignRight | Qt::AlignVCenter);
}

FolderTab *FileDisplay::makeTab(const QString &path) const {
    auto *tab = new FolderTab(path);
    tab->restoreFormat(ViewFormat::fromString(m_options.defaultFormat));
    tab->setSideFormatLocked(m_formatLocked);
    applySortOptions(tab);
    return tab;
}

void FileDisplay::applySortOptions(FolderTab *tab) const {
    FileModel::SortOptions sort;
    sort.natural = m_options.naturalSort;
    sort.wordSort = m_options.wordSort;
    sort.extensionsSeparately = m_options.extensionsSeparately;
    sort.skipWords = m_options.skippedWords();
    tab->setSortOptions(sort, m_options.foldersAlphabetical);
    // Not sorting, but shared by every tab in the same way.
    tab->setRenameSelection(m_options.renameSelection());
    tab->setGlobalFilter(m_options.filter);
    tab->breadcrumb()->setCompletionOptions(m_options.completionOptions());
    // NAV-04: archives in the location bar's menus, as in the tree.
    tab->breadcrumb()->setArchivesShown(m_options.tree.archives && m_options.browseArchives);
    RootMenuOptions root;
    root.favorites = m_options.rootMenuFavorites;
    root.drives = m_options.rootMenuDrives;
    root.emptyDrives = m_options.rootMenuEmptyDrives;
    root.systemFolders = m_options.rootMenuSystem;
    tab->breadcrumb()->setRootMenu(root, m_options.favorites.bar + m_options.favorites.items);
    tab->setFindOptions(m_options.findOptions());
    tab->setDropOptions(m_options.folderDragOpenMs, m_options.dropIntoFolders);
    tab->setLocationButtons(m_options.locationButtons);
    tab->setFilterOptions(m_options.filterMode, {m_options.filterRealTime, m_options.filterClearOnNavigate,
                                                 m_options.filterSelectFirst});
    // FMT-02: last, as it can put up a filter.
    tab->setFolderFormats(m_options.folderFormats, ViewFormat::fromString(m_options.defaultFormat));
}

FolderTab *FileDisplay::addTab(const QString &path) {
    FolderTab *tab = makeTab(path);
    insertTab(tab, m_options.openNextToCurrent && tabCount() > 0 ? currentIndex() + 1 : -1);
    return tab;
}

FolderTab *FileDisplay::restoreTab(const ListerState::Tab &state, int index) {
    FolderTab *tab = makeTab(state.path);
    // A folder that has gone away opens home instead, and the old history
    // would no longer match it.
    if (QFileInfo(tab->currentPath()) == QFileInfo(state.path))
        tab->setHistory(state.history);
    if (!state.format.isEmpty()) {
        std::optional<ViewFormat> own;
        if (!state.ownFormat.isEmpty())
            own = ViewFormat::fromString(state.ownFormat);
        tab->restoreFormat(ViewFormat::fromString(state.format), own, state.formatLocked);
    }
    tab->setLabel(state.label);
    tab->setColorName(state.color);
    if (!state.tree.isEmpty())
        tab->setTreeBranches(state.tree);
    if (!state.home.isEmpty())
        tab->setHomePath(state.home);
    if (state.lock != 0)
        tab->setLock(FolderTab::Lock(state.lock), state.lockedPath);
    tab->setReadOnly(state.readOnly);
    tab->setLimit(state.limit);
    insertTab(tab, qBound(0, index, tabCount()));
    return tab;
}

ListerState::Tab FileDisplay::tabState(const FolderTab *tab) {
    ListerState::Tab state;
    state.path = tab->currentPath();
    state.history = tab->history();
    state.label = tab->label();
    state.lock = int(tab->lock());
    state.lockedPath = tab->lockedPath();
    state.home = tab->homePath();
    state.color = tab->colorName();
    state.format = tab->format().toString();
    if (tab->ownFormat())
        state.ownFormat = tab->ownFormat()->toString();
    state.formatLocked = tab->hasFormatLock();
    state.tree = tab->treeBranches();
    state.readOnly = tab->isReadOnly();
    state.limit = tab->limit();
    return state;
}

FolderTab *FileDisplay::openInNewTab(const QString &path, int index) {
    if (m_options.findExistingTab) {
        const QFileInfo wanted(path);
        for (int i = 0; i < tabCount(); ++i)
            if (QFileInfo(tab(i)->currentPath()) == wanted) {
                setCurrentIndex(i);
                return tab(i);
            }
    }
    if (index < 0)
        return addTab(path);
    FolderTab *opened = makeTab(path);
    insertTab(opened, index);
    return opened;
}

void FileDisplay::openRedirected(FolderTab *from, const QString &path) {
    const bool hadFocus = from->isAncestorOf(QApplication::focusWidget());
    FolderTab *target = from->reuseTarget();
    if (from->lock() == FolderTab::Lock::Reuse && target && indexOf(target) >= 0 && !target->isLocked()) {
        target->openPath(path);
        setCurrentIndex(indexOf(target));
    } else {
        target = openInNewTab(path, indexOf(from) + 1);
        if (from->lock() == FolderTab::Lock::Reuse && target != from)
            from->setReuseTarget(target);
    }
    if (hadFocus)
        target->setFocus();
}

FolderTab *FileDisplay::duplicateTab(int index) {
    FolderTab *source = tab(index);
    if (!source)
        return nullptr;
    FolderTab *copy = makeTab(source->currentPath());
    copy->setHistory(source->history());
    copy->restoreFormat(source->format(), source->ownFormat(), source->hasFormatLock());
    copy->setLabel(source->label());
    copy->setColorName(source->colorName());
    copy->setHomePath(source->homePath());
    insertTab(copy, index + 1);
    return copy;
}

bool FileDisplay::closeTab(int index, bool evenIfLocked) {
    if (index < 0 || index >= tabCount())
        return false;
    FolderTab *closing = tab(index);
    if (closing->isLocked() && !evenIfLocked) {
        closing->showError(tr("This tab is locked. Unlock it to close it."));
        return false;
    }
    if (tabCount() == 1) {
        emit lastTabCloseRequested();
        return false;
    }
    closing->rememberFormat();
    closing->setLinkedTab(nullptr);
    emit tabClosed(closing, index);
    takeTab(index);
    closing->deleteLater();
    return true;
}

void FileDisplay::rememberFormats() {
    for (int i = 0; i < tabCount(); ++i)
        tab(i)->rememberFormat();
}

void FileDisplay::closeAllTabs() {
    rememberFormats();
    while (tabCount() > 0) {
        const int index = tabCount() - 1;
        FolderTab *closing = tab(index);
        closing->setLinkedTab(nullptr);
        emit tabClosed(closing, index);
        takeTab(index);
        closing->deleteLater();
    }
}

FolderTab *FileDisplay::takeTab(int index) {
    FolderTab *taken = tab(index);
    if (!taken)
        return nullptr;
    disconnect(taken, nullptr, this, nullptr);
    // The page goes first, so the tab bar's currentChanged (sent while it
    // removes the tab) finds the remaining pages in the same order.
    m_stack->removeWidget(taken);
    m_tabBar->removeTab(index);
    taken->setParent(nullptr);
    if (tabCount() > 0)
        m_stack->setCurrentIndex(m_tabBar->currentIndex());
    updateNumbers();
    updateCloseButtons();
    scheduleOverflowCheck();
    emit tabCountChanged();
    return taken;
}

void FileDisplay::setFormatLocked(bool locked) {
    m_formatLocked = locked;
    for (int i = 0; i < tabCount(); ++i)
        tab(i)->setSideFormatLocked(locked);
}

void FileDisplay::insertTab(FolderTab *tab, int index) {
    tab->setSideFormatLocked(m_formatLocked);
    connectTab(tab);
    const int at = index < 0 || index > tabCount() ? tabCount() : index;
    m_stack->insertWidget(at, tab);
    m_tabBar->insertTab(at, QString());
    if (m_options.closeButtons)
        addCloseButton(tab);
    updateTabLabel(tab);
    updateNumbers();
    m_tabBar->setCurrentIndex(at);
    m_stack->setCurrentIndex(at);
    updatePausing();
    updateCloseButtons();
    scheduleOverflowCheck();
    emit tabCountChanged();
}

void FileDisplay::setCurrentIndex(int index) {
    m_tabBar->setCurrentIndex(index);
}

void FileDisplay::cycleTab(int step) {
    if (tabCount() > 1)
        setCurrentIndex((currentIndex() + step + tabCount()) % tabCount());
}

void FileDisplay::newTabFromCurrent() {
    const FolderTab *current = currentTab();
    addTab(current ? current->currentPath() : QString())->setFocus();
}

void FileDisplay::connectTab(FolderTab *tab) {
    connect(tab, &FolderTab::pathChanged, this, [this, tab] {
        updateTabLabel(tab);
        emit tabPathChanged(tab);
    });
    connect(tab, &FolderTab::statusChanged, this, [this, tab] { emit tabStatusChanged(tab); });
    connect(tab, &FolderTab::previewChanged, this, [this, tab] { emit tabPreviewChanged(tab); });
    connect(tab, &FolderTab::renamed, this, &FileDisplay::tabRenamed);
    // The window's View menu shows the tab's mode, so it hears of changes too.
    connect(tab, &FolderTab::formatChanged, this, [this, tab] { emit tabStatusChanged(tab); });
    connect(tab, &FolderTab::formatRemembered, this, [this](const QString &path, const QString &format) {
        TabOptions options = m_options;
        options.folderFormats.rememberFor(path, format);
        emit optionsChangeRequested(options);
    });
    connect(tab, &FolderTab::decorationChanged, this, [this, tab] {
        updateTabLabel(tab);
        updateCloseButtons();
    });
    connect(tab, &FolderTab::redirectRequested, this,
            [this, tab](const QString &path) { openRedirected(tab, path); });
    connect(tab, &FolderTab::filterDefaultsRequested, this, [this](const QuickFilter::Mode &mode) {
        TabOptions options = m_options;
        options.filterMode = mode;
        emit optionsChangeRequested(options);
    });
    connect(tab, &FolderTab::graphsRequested, this, [this](bool on) {
        TabOptions options = m_options;
        options.look.graphs = on;
        emit optionsChangeRequested(options);
    });
    connect(tab, &FolderTab::columnLooksRequested, this, &FileDisplay::columnLooksRequested);
    connect(tab, &FolderTab::copyColumnRequested, this, [this, tab](int column) { emit copyColumnRequested(tab, column); });
    connect(tab, &FolderTab::contextMenuRequested, this, [this, tab](const QPoint &position, bool onItems) {
        emit contextMenuRequested(tab, position, onItems);
    });
    connect(tab, &FolderTab::openSelectionRequested, this, [this, tab] { emit openSelectionRequested(tab); });
    connect(tab, &FolderTab::findFilesRequested, this, [this, tab] { emit findFilesRequested(tab); });
    connect(tab, &FolderTab::locationButtonClicked, this,
            [this, tab](const QString &id) { emit locationButtonClicked(tab, id); });
    connect(tab, &FolderTab::openFromArchiveRequested, this,
            [this, tab](const QStringList &paths) { emit openFromArchiveRequested(tab, paths); });
    connect(tab, &FolderTab::remoteRequested, this, [this, tab](const QString &uri) { emit remoteRequested(tab, uri); });
    connect(tab, &FolderTab::moveAsRequested, this, [this, tab](const QString &path, const QString &folder, const QString &name) {
        emit moveAsRequested(tab, path, folder, name);
    });
    connect(tab, &FolderTab::archiveRenameRequested, this,
            [this, tab](const QList<QPair<QString, QString>> &names) { emit archiveRenameRequested(tab, names); });
    tab->setFileHandler([this, tab](const QString &path, const QString &mimeName) {
        if (m_options.picturesInViewer && ImageViewer::isPicture(path, mimeName)) {
            emit viewPictureRequested(tab, path);
            return true;
        }
        if (tab->isInArchive())
            return false;
        if (m_options.soundsInPlayer && SoundPlayer::isSound(mimeName)) {
            emit playSoundRequested(tab, path);
            return true;
        }
        // Known to be something else, such as a film, or to have its program.
        const QMimeType listed = QMimeDatabase().mimeTypeForName(mimeName);
        if (!m_options.textInQuickShow || Applications::defaultFor(mimeName).isValid() ||
            (listed.isValid() && !listed.isDefault() && !listed.inherits(QStringLiteral("text/plain"))))
            return false;
        auto *watcher = new QFutureWatcher<Unknown>(tab);
        connect(watcher, &QFutureWatcherBase::finished, tab, [this, tab, watcher, path] {
            watcher->deleteLater();
            const Unknown found = watcher->result();
            if (found.isText && !Applications::defaultFor(found.mimeName).isValid())
                emit showTextRequested(path);
            else
                tab->openInApplication(path);
        });
        watcher->setFuture(QtConcurrent::run(lookInto, path));
        return true;
    });
    connect(tab, &FolderTab::newTabRequested, this,
            [this, tab](const QString &path) { openInNewTab(path, indexOf(tab) + 1); });
}

void FileDisplay::updateTabLabel(FolderTab *tab) {
    const int index = indexOf(tab);
    if (index < 0)
        return;
    QString label = tab->displayName();
    if (m_options.tabDriveNames) {
        if (const QString drive = driveName(tab->currentPath()); !drive.isEmpty())
            label = tr("[%1] %2", "a drive's name, then a folder's").arg(drive, label);
    }
    if (m_options.tabNumbers)
        label = tr("%1: %2", "a tab's number, then its label").arg(index + 1).arg(label);
    m_tabBar->setTabText(index, escaped(label));
    QStringList tip{tab->currentPath()};
    switch (tab->lock()) {
    case FolderTab::Lock::Locked:
        tip << tr("Locked: other folders open in a new tab");
        break;
    case FolderTab::Lock::AllowChanges:
        tip << tr("Locked on %1, changes allowed").arg(tab->lockedPath());
        break;
    case FolderTab::Lock::Reuse:
        tip << tr("Locked: other folders open in the tab beside it");
        break;
    case FolderTab::Lock::None:
        break;
    }
    if (tab->linkedTab())
        tip << tr("Linked with %1 on the other side").arg(tab->linkedTab()->displayName());
    m_tabBar->setTabToolTip(index, tip.join('\n'));
    // A lock or a link says more than the folder's icon, so it shows
    // instead.
    m_tabBar->setTabIcon(index, tab->isLocked()           ? Icons::padlock(palette())
                                : tab->linkedTab()       ? Icons::link(palette())
                                : m_options.tabFolderIcons ? folderIcon(tab->currentPath())
                                                         : QIcon());
    // The tab's own, its format's (FMT-08), or that of a rule.
    const QString colorName = !tab->colorName().isEmpty()     ? tab->colorName()
                              : !tab->formatColor().isEmpty() ? tab->formatColor()
                                                              : m_options.colorFor(tab->currentPath());
    const QColor color = colorName.isEmpty() ? QColor() : hue(colorName);
    if (color != m_tabBar->tabColor(index)) {
        m_tabBar->setTabColor(index, color);
        emit tabColorChanged();
    }
    scheduleOverflowCheck();
}

void FileDisplay::updatePausing() {
    const bool shown = isVisible();
    for (int i = 0; i < tabCount(); ++i)
        tab(i)->model()->setPaused(!m_options.updateBackgroundTabs && (!shown || i != currentIndex()));
}

void FileDisplay::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    updatePausing();
}

void FileDisplay::hideEvent(QHideEvent *event) {
    QWidget::hideEvent(event);
    updatePausing();
}

void FileDisplay::updateNumbers() {
    if (!m_options.tabNumbers)
        return;
    for (int i = 0; i < tabCount(); ++i)
        updateTabLabel(tab(i));
}

QString FileDisplay::driveName(const QString &path) {
    // Only real drives and network shares: the drive holding the system or
    // the home folder is where most folders are, and isn't worth saying,
    // and /proc, /tmp and the like aren't drives at all.
    static const QStringList network{"nfs", "nfs4", "cifs", "smb3", "fuse.sshfs", "fuse.rclone", "9p"};
    const QStorageInfo storage(path);
    if (!storage.isValid() || storage.isRoot() || storage.rootPath() == QStorageInfo(QDir::homePath()).rootPath())
        return {};
    if (!storage.device().startsWith("/dev/") && !network.contains(QString::fromLatin1(storage.fileSystemType())))
        return {};
    // A tab on the drive's own top folder already shows its name.
    if (QDir(path) == QDir(storage.rootPath()))
        return {};
    const QString name = storage.name();
    return name.isEmpty() ? QFileInfo(storage.rootPath()).fileName() : name;
}

QIcon FileDisplay::folderIcon(const QString &path) {
    // The theme's icon for this folder, so Home, Downloads and the like get
    // their own where the theme has them.
    static QFileIconProvider provider;
    const QIcon icon = provider.icon(QFileInfo(path));
    return icon.isNull() ? FileIcons::folder() : FileIcons::sharp(icon);
}

void FileDisplay::addCloseButton(FolderTab *tab) {
    auto *button = barButton(m_tabBar);
    button->setIcon(Icons::close(palette()));
    button->setIconSize(QSize(10, 10));
    button->setFixedSize(18, 18);
    button->setToolTip(tr("Close Tab"));
    button->setProperty("closeButton", true);
    // The tab, not its index, is captured: indexes change as tabs move.
    connect(button, &QToolButton::clicked, this, [this, tab] { closeTab(indexOf(tab)); });
    const auto side =
        QTabBar::ButtonPosition(style()->styleHint(QStyle::SH_TabBar_CloseButtonPosition, nullptr, m_tabBar));
    m_tabBar->setTabButton(indexOf(tab), side, button);
}

void FileDisplay::updateCloseButtons() {
    // A lone tab that can't be closed, or a locked one, shows no button that
    // would do nothing.
    const bool show = tabCount() > 1 || m_lastTabClosable;
    const auto side =
        QTabBar::ButtonPosition(style()->styleHint(QStyle::SH_TabBar_CloseButtonPosition, nullptr, m_tabBar));
    for (int i = 0; i < tabCount(); ++i)
        if (QWidget *button = m_tabBar->tabButton(i, side))
            button->setVisible(show && !tab(i)->isLocked());
}

void FileDisplay::scheduleOverflowCheck() {
    // QTabBar only tells the layout its size changed while it is on screen,
    // so tabs added to a window that isn't showing yet would be squeezed.
    m_tabBar->updateGeometry();
    if (m_overflowCheckPending)
        return;
    m_overflowCheckPending = true;
    // After the layout has given the tab bar its new size.
    QTimer::singleShot(0, this, &FileDisplay::checkOverflow);
}

void FileDisplay::checkOverflow() {
    m_overflowCheckPending = false;
    m_listButton->setVisible(isOverflowing());
}

bool FileDisplay::isOverflowing() const {
    if (!m_tabBar->isVisible() || tabCount() < 2)
        return false;
    const QSize wanted = m_tabBar->sizeHint();
    return m_tabBar->isVertical() ? m_tabBar->height() < wanted.height() : m_tabBar->width() < wanted.width();
}

void FileDisplay::fillTabList() {
    m_listMenu->clear();
    const QIcon folder = FileIcons::folder();
    for (int i = 0; i < tabCount(); ++i) {
        // The folder path sits in the shortcut column, to the right.
        QAction *action = m_listMenu->addAction(folder, escaped(tab(i)->title()) + '\t' + tab(i)->currentPath());
        action->setCheckable(true);
        action->setChecked(i == currentIndex());
        connect(action, &QAction::triggered, this, [this, i] {
            setCurrentIndex(i);
            if (FolderTab *chosen = currentTab())
                chosen->setFocus();
        });
    }
}

QMenu *FileDisplay::tabListMenu() {
    fillTabList();
    return m_listMenu;
}

void FileDisplay::showTabList() {
    // Under the list button when it is showing, otherwise under the current
    // tab.
    QPoint at;
    if (m_listButton->isVisible())
        at = m_listButton->mapToGlobal(QPoint(0, m_listButton->height()));
    else
        at = m_tabBar->mapToGlobal(m_tabBar->tabRect(qMax(0, currentIndex())).bottomLeft());
    m_listMenu->popup(at);
}

void FileDisplay::setRole(Role role, bool locked) {
    if (role == m_role && locked == m_locked)
        return;
    m_role = role;
    m_locked = locked;
    updateRoleIndicator();
}

void FileDisplay::setCanMoveTabs(bool canMove) {
    m_canMoveTabs = canMove;
}

void FileDisplay::updateRoleIndicator() {
    QColor color;
    QString text;
    switch (m_role) {
    case Role::Source:
        color = palette().color(QPalette::Accent);
        text = m_locked ? tr("Source (locked)") : tr("Source");
        break;
    case Role::Destination:
        color = palette().color(QPalette::AlternateBase);
        text = m_locked ? tr("Destination (locked)") : tr("Destination");
        break;
    case Role::None:
        break;
    }

    m_strip->setVisible(m_role != Role::None);
    m_roleLabel->setVisible(m_role != Role::None);
    QPalette stripPalette = m_strip->palette();
    stripPalette.setColor(QPalette::Window, color);
    m_strip->setPalette(stripPalette);
    QPalette labelPalette = m_roleLabel->palette();
    labelPalette.setColor(QPalette::WindowText,
                          m_role == Role::Source ? color : palette().color(QPalette::PlaceholderText));
    m_roleLabel->setPalette(labelPalette);
    m_roleLabel->setText(text);
}

void FileDisplay::updateIcons() {
    m_newTabButton->setIcon(Icons::plus(palette()));
    m_listButton->setIcon(Icons::chevron(palette()));
    for (QToolButton *button : m_tabBar->findChildren<QToolButton *>())
        if (button->property("closeButton").toBool())
            button->setIcon(Icons::close(palette()));
}

// The tab's lock (TAB-08), as a submenu of the tab's own menu and of the
// menu bar's Tabs menu.
void FileDisplay::fillLockMenu(QMenu *menu, FolderTab *target) {
    menu->clear();
    const std::pair<FolderTab::Lock, QString> locks[] = {
        {FolderTab::Lock::None, tr("Unlocked")},
        {FolderTab::Lock::Locked, tr("Locked")},
        {FolderTab::Lock::AllowChanges, tr("Locked, Changes Allowed")},
        {FolderTab::Lock::Reuse, tr("Locked, Reusing One Tab")},
    };
    for (const auto &[lock, text] : locks) {
        QAction *a = menu->addAction(text);
        a->setCheckable(true);
        a->setChecked(target->lock() == lock);
        connect(a, &QAction::triggered, this, [target, lock] { target->setLock(lock); });
    }
    if (target->lock() == FolderTab::Lock::AllowChanges) {
        menu->addSeparator();
        QAction *back = menu->addAction(tr("Return to Locked Folder"));
        back->setEnabled(target->currentPath() != target->lockedPath());
        connect(back, &QAction::triggered, target, &FolderTab::returnToLockedFolder);
    }
    // LST-23: locking the files, rather than the folder.
    menu->addSeparator();
    QAction *readOnly = menu->addAction(tr("Read Only"));
    readOnly->setCheckable(true);
    readOnly->setChecked(target->isReadOnly());
    connect(readOnly, &QAction::triggered, target, &FolderTab::setReadOnly);
    // FMT-06.
    QAction *format = menu->addAction(tr("Keep This Format"));
    format->setCheckable(true);
    format->setChecked(target->hasFormatLock());
    connect(format, &QAction::triggered, target, &FolderTab::setFormatLocked);
    // NAV-12: kept inside the folder it's in now.
    QAction *inside = menu->addAction(target->limit().isEmpty()
                                          ? tr("Keep Inside This Folder")
                                          : tr("Keep Inside %1").arg(QFileInfo(target->limit()).fileName().isEmpty()
                                                                         ? target->limit()
                                                                         : QFileInfo(target->limit()).fileName()));
    inside->setCheckable(true);
    inside->setChecked(!target->limit().isEmpty());
    connect(inside, &QAction::triggered, target,
            [target](bool on) { target->setLimit(on ? target->currentPath() : QString()); });
}

// Colours (TAB-10), named after the theme's hues so they follow it.
void FileDisplay::fillColorMenu(QMenu *menu, FolderTab *target) {
    menu->clear();
    QAction *none = menu->addAction(tr("No Colour"));
    none->setCheckable(true);
    none->setChecked(target->colorName().isEmpty());
    connect(none, &QAction::triggered, this, [target] { target->setColorName({}); });
    for (const QString &name : Theme::hueNames()) {
        QAction *a = menu->addAction(swatch(name), Theme::hueLabel(name));
        a->setCheckable(true);
        a->setChecked(target->colorName() == name);
        connect(a, &QAction::triggered, this, [target, name] { target->setColorName(name); });
    }
    menu->addSeparator();
    // A rule colours every tab showing this folder or anything inside it.
    const QString folder = target->currentPath();
    QAction *remember = menu->addAction(tr("Use This Colour for This Folder and Below"));
    remember->setEnabled(!target->colorName().isEmpty());
    connect(remember, &QAction::triggered, this, [this, target, folder] {
        TabOptions options = m_options;
        options.setColorRule(folder, target->colorName());
        target->setColorName({});
        emit optionsChangeRequested(options);
    });
    const bool hasOwnRule = std::any_of(m_options.colorRules.begin(), m_options.colorRules.end(),
                                        [&](const TabOptions::ColorRule &r) { return r.pattern == folder; });
    QAction *forget = menu->addAction(tr("Forget the Colour for This Folder"));
    forget->setEnabled(hasOwnRule);
    connect(forget, &QAction::triggered, this, [this, folder] {
        TabOptions options = m_options;
        options.setColorRule(folder, {});
        emit optionsChangeRequested(options);
    });
}

void FileDisplay::showTabMenu(const QPoint &pos) {
    const int index = m_tabBar->tabAt(pos);
    QMenu menu(this);
    connect(menu.addAction(tr("New Tab")), &QAction::triggered, this, [this, index] {
        if (index >= 0)
            setCurrentIndex(index);
        newTabFromCurrent();
    });
    if (index >= 0) {
        connect(menu.addAction(tr("Duplicate Tab")), &QAction::triggered, this,
                [this, index] { duplicateTab(index)->setFocus(); });
        QAction *move = menu.addAction(tr("Move Tab to Other Side"));
        move->setEnabled(m_canMoveTabs && tabCount() > 1);
        connect(move, &QAction::triggered, this, [this, index] { emit moveTabRequested(index); });
        // The first tab would take every tab with it, leaving none here.
        QMenu *split = menu.addMenu(tr("Split Tabs to the Right"));
        split->setEnabled(index > 0);
        connect(split->addAction(tr("To the Other Side")), &QAction::triggered, this,
                [this, index] { emit splitTabsRequested(index, false); });
        QAction *window = split->addAction(tr("To a New Window"));
        window->setEnabled(m_canOpenWindows);
        connect(window, &QAction::triggered, this, [this, index] { emit splitTabsRequested(index, true); });
        menu.addSeparator();
        FolderTab *target = tab(index);
        connect(menu.addAction(tr("Rename Tab…")), &QAction::triggered, this, [this, target] { renameTab(target); });

        fillLockMenu(menu.addMenu(tr("Lock Tab")), target);
        fillColorMenu(menu.addMenu(tr("Colour")), target);

        // Home folder (TAB-18) and linking (TAB-09).
        QAction *home = menu.addAction(tr("Make This Folder the Tab's Home"));
        home->setEnabled(target->homePath() != target->currentPath());
        connect(home, &QAction::triggered, this, [target] { target->setHomePath(target->currentPath()); });
        QAction *link = menu.addAction(target->linkedTab() ? tr("Unlink from Other Side")
                                                           : tr("Link with Other Side's Current Tab"));
        link->setEnabled(m_canMoveTabs || target->linkedTab());
        connect(link, &QAction::triggered, this, [this, index] { emit linkRequested(index); });

        menu.addSeparator();
        QAction *close = menu.addAction(tr("Close Tab"));
        close->setEnabled((tabCount() > 1 || m_lastTabClosable) && !target->isLocked());
        connect(close, &QAction::triggered, this, [this, index] { closeTab(index); });
    }
    menu.exec(m_tabBar->mapToGlobal(pos));
}

bool FileDisplay::eventFilter(QObject *watched, QEvent *event) {
    if (watched == m_tabBar || watched == m_header) {
        if (event->type() == QEvent::Resize || event->type() == QEvent::Show) {
            scheduleOverflowCheck();
        } else if (event->type() == QEvent::MouseButtonRelease) {
            // Middle-clicking a tab closes it, as in a web browser.
            auto *mouse = static_cast<QMouseEvent *>(event);
            const int index = watched == m_tabBar ? m_tabBar->tabAt(mouse->position().toPoint()) : -1;
            if (mouse->button() == Qt::MiddleButton && index >= 0) {
                closeTab(index);
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonDblClick) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            const int index = watched == m_tabBar ? m_tabBar->tabAt(mouse->position().toPoint()) : -1;
            if (mouse->button() == Qt::LeftButton) {
                // Double-clicking empty bar space opens a tab; double-clicking
                // a tab closes it if the user wants that.
                if (index < 0) {
                    newTabFromCurrent();
                    return true;
                }
                if (m_options.doubleClickCloses) {
                    closeTab(index);
                    return true;
                }
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void FileDisplay::renameTab(FolderTab *tab) {
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Rename Tab"),
                                               tr("Tab name (leave empty to show the folder's name):"),
                                               QLineEdit::Normal, tab->label(), &ok);
    if (ok)
        tab->setLabel(name);
}

QIcon FileDisplay::swatch(const QString &name) const {
    QPixmap pixmap(16, 16);
    pixmap.fill(hue(name));
    return QIcon(pixmap);
}

QColor FileDisplay::hue(const QString &name) const {
    // The program's theme knows whether it is showing built-in colours
    // (LST-29).
    if (const Theme *theme = Theme::app())
        return theme->color(name);
    if (m_hues.isEmpty()) {
        // Read once and again whenever the theme (and so the palette)
        // changes.
        auto *self = const_cast<FileDisplay *>(this);
        self->m_hues = Theme::fallbackColors();
        const auto current = Theme::readColors(Theme::defaultDirectory() + "/theme/colors.toml");
        for (auto it = current.begin(); it != current.end(); ++it)
            self->m_hues.insert(it.key(), it.value());
    }
    return m_hues.value(name, QColor("#808080"));
}

void FileDisplay::changeEvent(QEvent *event) {
    if (event->type() == QEvent::LanguageChange || event->type() == QEvent::PaletteChange)
        updateRoleIndicator();
    if (event->type() == QEvent::PaletteChange) {
        m_hues.clear();
        updateIcons();
        for (int i = 0; i < tabCount(); ++i)
            updateTabLabel(tab(i));
    }
    if (event->type() == QEvent::LanguageChange)
        retranslate();
    QWidget::changeEvent(event);
}

void FileDisplay::retranslate() {
    m_newTabButton->setToolTip(tr("New Tab (Ctrl+T)"));
    m_listButton->setToolTip(tr("All Tabs (Ctrl+Shift+A)"));
    for (QToolButton *button : m_tabBar->findChildren<QToolButton *>())
        if (button->property("closeButton").toBool())
            button->setToolTip(tr("Close Tab"));
}

void FileDisplay::setStatusLineShown(bool shown) {
    m_statusLine->setVisible(shown);
}

void FileDisplay::setStatusLine(const QString &text) {
    m_statusLine->setText(text);
}
