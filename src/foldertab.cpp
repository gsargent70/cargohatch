#include "foldertab.h"

#include "fileicons.h"
#include "listmouse.h"
#include "taboptions.h"
#include "devices.h"
#include "frozentreeview.h"
#include "applications.h"
#include "archives.h"
#include "imageviewer.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <QDesktopServices>
#include <QMimeDatabase>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListView>
#include <QMenu>
#include <QMouseEvent>
#include <QFrame>
#include <QPushButton>
#include <QLabel>
#include <QStackedWidget>
#include <QStorageInfo>
#include <QTimer>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>

#include "breadcrumb.h"
#include "collections.h"
#include "fileclipboard.h"
#include "fileops.h"
#include "passwordprompt.h"
#include "filedrag.h"
#include "folderaliases.h"
#include "filesortproxy.h"
#include "icons.h"
#include "selectpattern.h"
#include "textsize.h"
#include "thumbdelegate.h"
#include "tiledelegate.h"
#include "listlook.h"
#include "networkplaces.h"

namespace {
// REN-12 and SEL-15, from the settings.
bool clickToRename = false;
bool numbersWhenTaken = false;
bool selectFirst = false;
// CFG-13: one click opens an item, as on some desktops; Ctrl and Shift
// still select.
bool singleClick = false;
} // namespace

namespace {

// Whether opening an archive goes into it (ARC-01).
bool browseArchives = true;

// How many folders the back and forward drop-downs list.
constexpr int kHistoryMenuEntries = 25;

bool isBelow(const QString &child, const QString &parent) {
    const QString prefix = parent.endsWith('/') ? parent : parent + '/';
    return child.startsWith(prefix) && child.size() > prefix.size();
}

QToolButton *navButton(QWidget *parent) {
    auto *button = new QToolButton(parent);
    button->setIconSize(QSize(16, 16));
    button->setAutoRaise(true);
    button->setFocusPolicy(Qt::NoFocus);
    return button;
}

} // namespace

FolderTab::FolderTab(const QString &path, QWidget *parent)
    : QWidget(parent),
      m_model(new FileModel(this)),
      m_proxy(new FileSortProxy(m_model, this)),
      m_views(new QStackedWidget(this)),
      m_details(new FileDragView<FrozenTreeView>([this] { startDrag(); }, this)),
      m_icons(new FileDragView<QListView>([this] { startDrag(); }, this)),
      m_tileDelegate(new TileDelegate(m_proxy, this)),
      m_thumbDelegate(new ThumbDelegate(m_proxy, this)),
      m_plainDelegate(new RenameDelegate(this)),
      m_detailsDelegate(new RenameDelegate(this)),
      m_breadcrumb(new Breadcrumb(this)),
      m_back(navButton(this)),
      m_forward(navButton(this)),
      m_up(navButton(this)),
      m_toOtherSide(navButton(this)),
      m_swap(navButton(this)),
      m_dualButton(navButton(this)),
      m_closeTab(navButton(this)),
      m_findBar(new FindBar(this)),
      m_filterBar(new FilterBar(this)) {
    // FMT-05: dragging a column makes many changes, remembered as one.
    m_rememberTimer = new QTimer(this);
    m_rememberTimer->setSingleShot(true);
    m_rememberTimer->setInterval(400);
    connect(m_rememberTimer, &QTimer::timeout, this, &FolderTab::rememberFormat);
    connect(this, &FolderTab::formatChanged, this, [this] {
        if (m_folderFormats.remember)
            m_rememberTimer->start();
    });
    // Details and Power: a flat list with movable columns, and no tree
    // expansion (that is the separate expandable-folders feature). Sorting
    // is done here rather than by the view, so a heading click can pick the
    // column's natural direction.
    // Names for scripts and the test-control channel.
    m_details->setObjectName(QStringLiteral("fileDetails"));
    m_icons->setObjectName(QStringLiteral("fileIcons"));
    m_breadcrumb->setObjectName(QStringLiteral("location"));
    m_details->setModel(m_proxy);
    m_detailsDelegate->setDetailed([this](const QModelIndex &index) { return m_proxy->share(index); });
    m_detailsDelegate->setTree([this](const QModelIndex &index) {
        RenameDelegate::Tree tree;
        if (!foldersOpenInPlace() || index.model() != m_proxy)
            return tree;
        const FileEntry &e = m_model->entry(m_proxy->mapToSource(index).row());
        if (e.isGroup)
            return tree;
        tree.depth = int(e.name.count('/'));
        tree.folder = e.isDir && !e.isParent;
        tree.open = tree.folder && m_model->isExpanded(e.name);
        return tree;
    });
    m_detailsDelegate->setGroups([this](const QModelIndex &index) {
        const QString id = index.data(FileModel::GroupRole).toString();
        return std::pair<bool, int>(m_proxy->isCollapsed(id), m_proxy->groupCount(id));
    });
    m_details->setItemDelegate(m_detailsDelegate);
    static_cast<FrozenTreeView *>(m_details)->setBeside([this](const QPoint &pos) {
        const QModelIndex index = m_details->indexAt(pos);
        return !ListLook::current().fullRow && m_format.mode == ViewFormat::Mode::Details && index.isValid() &&
               !nameRect(index).contains(pos);
    });
    m_details->setRootIsDecorated(false);
    m_details->setItemsExpandable(false);
    m_details->setUniformRowHeights(true);
    m_details->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_details->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_details->setFrameShape(QFrame::NoFrame);
    QHeaderView *header = m_details->header();
    header->setSectionsMovable(true);
    header->setStretchLastSection(false);
    header->setSectionResizeMode(QHeaderView::Interactive);
    header->setSectionsClickable(true);
    header->setSortIndicatorShown(true);
    header->setFirstSectionMovable(false);
    header->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(header, &QHeaderView::sectionClicked, this, [this](int section) { sortByHeading(Column(section)); });
    connect(header, &QWidget::customContextMenuRequested, this, &FolderTab::showHeaderMenu);
    connect(header, &QHeaderView::sectionMoved, this, &FolderTab::formatChanged);
    connect(header, &QHeaderView::sectionResized, this, [this](int section, int, int size) {
        if (m_fittingName)
            return; // only the shown width changed, not the one set
        if (section == int(Column::Name)) {
            m_nameWidth = size;
            // Only a drag can say it should go past the edge; sizing it to
            // its contents still leaves the others in view.
            m_wideName = static_cast<FrozenHeader *>(m_details->header())->isDragging() && size > roomForName();
        }
        fitNameColumn();
        emit formatChanged();
    });

    // The icon, list, thumbnail and tile modes share the items and the
    // selection, so switching keeps what is selected.
    m_icons->setModel(m_proxy);
    QItemSelectionModel *unused = m_icons->selectionModel();
    m_icons->setSelectionModel(m_details->selectionModel());
    delete unused;
    m_icons->setSelectionMode(QAbstractItemView::ExtendedSelection);
    // Whole rows, though only names show: the selection is shared with
    // Details, where an item is selected when its whole row is.
    m_icons->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_icons->setFrameShape(QFrame::NoFrame);
    m_icons->setResizeMode(QListView::Adjust);
    m_icons->setMovement(QListView::Static);
    m_icons->setUniformItemSizes(true);
    m_icons->setSelectionRectVisible(true);
    m_icons->setTextElideMode(Qt::ElideMiddle);

    m_views->addWidget(m_details);
    m_views->addWidget(m_icons);
    m_details->setFont(TextSize::font());
    m_icons->setFont(TextSize::font());
    m_details->setIconSize(QSize(TextSize::iconSize(), TextSize::iconSize()));
    for (QAbstractItemView *view : {static_cast<QAbstractItemView *>(m_details), static_cast<QAbstractItemView *>(m_icons)}) {
        view->viewport()->installEventFilter(this);
        view->installEventFilter(this);
        acceptDrops(view);
        // Renaming starts only from F2 or the menu, never from a click
        // that was meant to open or select.
        view->setEditTriggers(QAbstractItemView::NoEditTriggers);
        view->setVerticalScrollBar(new MatchScrollBar(Qt::Vertical, view));
        view->setHorizontalScrollBar(new MatchScrollBar(Qt::Horizontal, view));
        connect(view, &QAbstractItemView::activated, this, [this](const QModelIndex &index) { activate(index); });
    }
    for (RenameDelegate *delegate : delegates()) {
        delegate->setRenamer([this](const QModelIndex &index, const QString &name) {
            return renameTyped(index.data(FileModel::NameRole).toString(), name);
        });
        delegate->setFolder([this](const QModelIndex &index) {
            // Nothing goes from an archive to a folder this way.
            const QString name = index.data(FileModel::NameRole).toString();
            const int slash = int(name.lastIndexOf('/'));
            return m_inArchive ? QString() : slash < 0 ? m_path : m_path + '/' + name.left(slash);
        });
        // REN-02: on to the next name. In an archive each rename rewrites it,
        // so renaming stops after one there.
        connect(delegate, &RenameDelegate::stepRequested, this, [this, delegate](const QString &next, int start, int length) {
            if (m_inArchive)
                return;
            const int row = m_model->rowOf(next);
            const QModelIndex index = row >= 0 ? m_proxy->mapFromSource(m_model->index(row, int(Column::Name))) : QModelIndex();
            if (!index.isValid())
                return;
            QTimer::singleShot(0, this, [this, delegate, index = QPersistentModelIndex(index), start, length] {
                if (!index.isValid())
                    return;
                selectNames({index.data(FileModel::NameRole).toString()});
                fileView()->setCurrentIndex(index);
                delegate->setNextRange(start, length);
                fileView()->scrollTo(index);
                fileView()->edit(index);
            });
        });
    }
    // VIEW-24: ratings are read only while something shows them.
    connect(this, &FolderTab::formatChanged, this, [this] {
        const ViewFormat now = format();
        m_model->setWantsRatings(now.hasColumn(Column::Rating) || now.sortColumn == Column::Rating ||
                                 now.groupColumn() == Column::Rating);
    });
    connect(m_detailsDelegate, &RenameDelegate::starClicked, this, [this](const QModelIndex &index, int star) {
        if (refuseIfReadOnly())
            return;
        const int row = m_proxy->mapToSource(index).row();
        // The star it has already takes the rating away.
        m_model->rate(row, star == m_model->rating(row) ? 0 : star);
    });
    connect(m_model, &FileModel::ratingFailed, this, &FolderTab::showError);
    setFormat(ViewFormat());
    connect(m_details->selectionModel(), &QItemSelectionModel::selectionChanged, this, &FolderTab::statusChanged);
    connect(m_details->selectionModel(), &QItemSelectionModel::selectionChanged, this, &FolderTab::previewChanged);
    connect(m_details->selectionModel(), &QItemSelectionModel::currentChanged, this, &FolderTab::previewChanged);

    // The back and forward buttons go one step on a click and list the
    // history when held or when their arrow is clicked.
    for (QToolButton *button : {m_back, m_forward}) {
        button->setPopupMode(QToolButton::MenuButtonPopup);
        auto *menu = new QMenu(button);
        const bool back = button == m_back;
        connect(menu, &QMenu::aboutToShow, this, [this, button, back] { fillHistoryMenu(button, back); });
        button->setMenu(menu);
    }
    connect(m_back, &QToolButton::clicked, this, [this] { goBack(); });
    connect(m_forward, &QToolButton::clicked, this, [this] { goForward(); });
    connect(m_up, &QToolButton::clicked, this, &FolderTab::goUp);

    auto *nav = new QHBoxLayout;
    nav->setContentsMargins(2, 2, 2, 2);
    nav->setSpacing(0);
    nav->addWidget(m_back);
    nav->addWidget(m_forward);
    nav->addWidget(m_up);
    nav->addSpacing(4);
    nav->addWidget(m_breadcrumb, 1);
    for (QToolButton *button : {m_toOtherSide, m_swap, m_dualButton, m_closeTab})
        nav->addWidget(button);
    const std::pair<QToolButton *, const char *> windowButtons[] = {
        {m_toOtherSide, "other"}, {m_swap, "swap"}, {m_dualButton, "dual"}, {m_closeTab, "close"}};
    for (const auto &[button, id] : windowButtons) {
        const QString name = QString::fromLatin1(id);
        connect(button, &QToolButton::clicked, this, [this, name] { emit locationButtonClicked(name); });
    }
    setLocationButtons(TabOptions().locationButtons);

    m_mouse = new ListMouse(this);
    connect(m_mouse, &ListMouse::activated, this, [this](const QModelIndex &index) { activate(index, true); });
    connect(m_mouse, &ListMouse::dragStarted, this, &FolderTab::startDrag);
    m_clickRename = new QTimer(this);
    m_clickRename->setSingleShot(true);
    connect(m_clickRename, &QTimer::timeout, this, [this] {
        // Still the one selected item, and the window still in front.
        if (m_clickedSelected.isValid() && selectedCount() == 1 && fileView()->hasFocus() &&
            m_details->selectionModel()->isRowSelected(m_clickedSelected.row(), QModelIndex())) {
            fileView()->setCurrentIndex(m_clickedSelected);
            startRename();
        }
        m_clickedSelected = QPersistentModelIndex();
    });
    // NAV-10: over the list when the folder can't be read, saying why.
    m_readError = new QFrame(m_views);
    m_readError->setFrameShape(QFrame::StyledPanel);
    m_readError->setAutoFillBackground(true);
    m_readErrorText = new QLabel(m_readError);
    m_readErrorText->setWordWrap(true);
    m_readErrorText->setAlignment(Qt::AlignCenter);
    m_readErrorText->setTextFormat(Qt::PlainText);
    auto *retry = new QPushButton(tr("Try Again"), m_readError);
    auto *goUpButton = new QPushButton(tr("Go Up"), m_readError);
    connect(retry, &QPushButton::clicked, this, &FolderTab::retryRead);
    connect(goUpButton, &QPushButton::clicked, this, &FolderTab::goUp);
    auto *errorButtons = new QHBoxLayout;
    errorButtons->addStretch(1);
    errorButtons->addWidget(retry);
    errorButtons->addWidget(goUpButton);
    errorButtons->addStretch(1);
    auto *errorLayout = new QVBoxLayout(m_readError);
    errorLayout->setContentsMargins(18, 14, 18, 14);
    errorLayout->addWidget(m_readErrorText);
    errorLayout->addLayout(errorButtons);
    m_readError->hide();
    m_emptyNote = new QLabel(m_views);
    m_emptyNote->setObjectName(QStringLiteral("emptyNote"));
    m_emptyNote->setAlignment(Qt::AlignCenter);
    m_emptyNote->setWordWrap(true);
    m_emptyNote->setTextFormat(Qt::RichText);
    m_emptyNote->setForegroundRole(QPalette::PlaceholderText);
    // Clicks reach the list beneath, for its menu and for dropping files.
    m_emptyNote->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_emptyNote->hide();
    m_views->installEventFilter(this);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(nav);
    m_banner = new QFrame(this);
    m_banner->setObjectName(QStringLiteral("listBanner"));
    m_banner->setAutoFillBackground(true);
    m_banner->setBackgroundRole(QPalette::AlternateBase);
    m_bannerText = new QLabel(m_banner);
    m_bannerText->setTextFormat(Qt::PlainText);
    m_bannerText->setWordWrap(true);
    m_bannerButton = new QPushButton(m_banner);
    m_bannerButton->setFocusPolicy(Qt::TabFocus);
    auto *bannerLayout = new QHBoxLayout(m_banner);
    bannerLayout->setContentsMargins(8, 3, 6, 3);
    bannerLayout->addWidget(m_bannerText, 1);
    bannerLayout->addWidget(m_bannerButton);
    m_banner->hide();
    connect(m_bannerButton, &QPushButton::clicked, this, [this] {
        if (m_bannerAction == BannerAction::FlatOff)
            setFlat(ViewFormat::Flat::Off);
        else if (showsEverything())
            setShowEverything(false);
        else
            unhide();
        fileView()->setFocus();
    });
    layout->addWidget(m_banner);
    layout->addWidget(m_views, 1);
    layout->addWidget(m_filterBar);
    layout->addWidget(m_findBar);

    connect(m_findBar, &FindBar::textChanged, this, &FolderTab::find);
    connect(m_findBar, &FindBar::stepRequested, this, &FolderTab::findStep);
    connect(m_findBar, &FindBar::closeRequested, this, &FolderTab::closeFind);
    connect(m_findBar, &FindBar::accepted, this, [this] {
        const QModelIndex current = fileView()->currentIndex();
        const bool found = !m_matches.isEmpty();
        closeFind(true);
        // Enter on text that matches nothing opens nothing.
        if (found && m_findOptions.enterOpens)
            activate(current);
    });
    connect(m_filterBar, &FilterBar::filterChanged, this, &FolderTab::applyQuickFilter);
    connect(m_filterBar, &FilterBar::leaveRequested, this, [this] { fileView()->setFocus(); });
    connect(m_filterBar, &FilterBar::closed, this, [this] { fileView()->setFocus(); });
    connect(m_filterBar, &FilterBar::defaultsRequested, this, &FolderTab::filterDefaultsRequested);
    // While finding, the matches follow the list. Filtering a big folder
    // changes it in many small steps, which are gathered into one update.
    m_matchTimer.setSingleShot(true);
    m_matchTimer.setInterval(0);
    connect(&m_matchTimer, &QTimer::timeout, this, &FolderTab::updateMatches);
    auto changed = [this] { m_matchTimer.start(); };
    connect(m_proxy, &QAbstractItemModel::rowsInserted, this, changed);
    connect(m_proxy, &QAbstractItemModel::rowsRemoved, this, changed);
    connect(m_proxy, &QAbstractItemModel::layoutChanged, this, changed);
    connect(m_proxy, &QAbstractItemModel::modelReset, this, changed);

    connect(m_breadcrumb, &Breadcrumb::pathRequested, this, &FolderTab::openPath);
    connect(m_model, &FileModel::loaded, this, [this] {
        // FMT-04: first, so the list is never seen the other way.
        useContent();
        m_itemCount = 0;
        countItems();
        if (!m_selectWhenLoaded.isEmpty()) {
            const int row = m_model->rowOf(QFileInfo(m_selectWhenLoaded).fileName());
            const QModelIndex index = row < 0 ? QModelIndex() : m_proxy->mapFromSource(m_model->index(row, 0));
            // The cursor's frame marks it, without selecting it: a key
            // pressed next shouldn't copy or delete it by surprise.
            if (index.isValid()) {
                fileView()->selectionModel()->setCurrentIndex(index, QItemSelectionModel::NoUpdate);
                fileView()->scrollTo(index);
            }
            m_selectWhenLoaded.clear();
        } else if (selectFirst && m_pendingSelection.isEmpty()) {
            // SEL-15: the first item, past the ".." one (NAV-09).
            for (int row = 0; row < m_proxy->rowCount(); ++row) {
                const QModelIndex index = m_proxy->index(row, 0);
                if (index.flags() & Qt::ItemIsSelectable) {
                    fileView()->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect |
                                                                             QItemSelectionModel::Rows);
                    fileView()->scrollTo(index);
                    break;
                }
            }
        }
        updateEmptyNote();
        emit statusChanged();
        emit folderLoaded(m_itemCount);
    });
    // Files coming and going later keep the count up to date.
    for (auto signal : {&QAbstractItemModel::rowsInserted, &QAbstractItemModel::rowsRemoved})
        connect(m_model, signal, this, &FolderTab::countItems);
    // A rename can hide or show an item. Thumbnails arriving come through
    // here too, and change only the picture.
    connect(m_model, &QAbstractItemModel::dataChanged, this,
            [this](const QModelIndex &, const QModelIndex &, const QList<int> &roles) {
                if (roles.isEmpty() || roles.contains(Qt::DisplayRole))
                    countItems();
            });
    connect(m_model, &FileModel::settled, this, &FolderTab::selectPending);
    connect(m_model, &FileModel::settled, this, &FolderTab::restoreSpringView);
    // COPY-20: files going from the list to the location bar leave one
    // before they come to the other.
    m_springTimer.setSingleShot(true);
    m_springTimer.setInterval(400);
    connect(&m_springTimer, &QTimer::timeout, this, &FolderTab::springBack);
    addDropTarget(m_breadcrumb->dropTarget());
    // Between those, so that only leaving the tab is leaving.
    addDropTarget(new FileDropTarget(this, [](const QPoint &) { return FileDropTarget::Place(); }));
    connect(m_model, &FileModel::factsRead, this, &FolderTab::updateTip);
    // After every read, the panel shows whether the folder could be read.
    connect(m_model, &FileModel::settled, this, [this] {
        updateBanner();
        if (m_model->error().isEmpty())
            m_readError->hide();
        else
            showReadError(m_model->error());
        updateEmptyNote();
    });
    connect(m_model, &FileModel::readFailed, this, &FolderTab::askForPassword);
    connect(m_model, &FileModel::loaded, this, &FolderTab::askForPassword);
    // Cut items are dimmed, here and in any other tab showing them.
    connect(FileClipboard::instance(), &FileClipboard::cutChanged, this, [this] {
        m_details->viewport()->update();
        m_icons->viewport()->update();
    });

    updateIcons();
    retranslate();
    if (!openPath(path)) {
        const QString error = m_error;
        openPath(QDir::homePath());
        // Keep the reason the requested folder didn't open in view.
        setError(error);
        m_errorLasts = true;
    }
}

QString FolderTab::checkFolder(const QString &rawPath, QString *error) {
    // Only ~ is filled in: anything else is a real path as it stands, spaces
    // and all. Where the user types one, more is understood.
    const QString path = rawPath.startsWith('~') ? FolderAliases::expand(rawPath) : rawPath;
    if (!NetworkPlaces::answers(path, NetworkPlaces::kVisitMs)) {
        if (error)
            *error = QCoreApplication::translate(
                "FileModel", "This folder can't be reached: the share or drive it's on may have gone away.");
        return {};
    }
    const QFileInfo info(path);
    QString message;
    // ARC-01: an archive, or a folder inside one. Whether that folder is
    // there is found as the archive is read, away from the window.
    QString archive, inner;
    if (!info.isDir() && Archives::split(path, &archive, &inner)) {
        const QFileInfo file(archive);
        if (!file.isReadable()) {
            if (error)
                *error = tr("You don't have permission to open %1.").arg(archive);
            return {};
        }
        if (error)
            error->clear();
        return inner.isEmpty() ? file.canonicalFilePath() : file.canonicalFilePath() + '/' + inner;
    }
    if (!path.isEmpty() && !info.exists()) {
        // Missing, or only out of reach: a share that's dropped (an
        // input/output error) or a folder inside one that can't be opened.
        // Those are gone into, and the list says why, with Try Again
        // (NAV-10).
        struct stat st;
        if (::stat(QFile::encodeName(path).constData(), &st) != 0 && errno != ENOENT && errno != ENOTDIR) {
            if (error)
                error->clear();
            return QDir::cleanPath(path);
        }
    }
    if (path.isEmpty() || !info.exists())
        message = tr("%1 does not exist.").arg(path);
    else if (!info.isDir())
        message = tr("%1 is not a folder.").arg(path);
    // A folder that can't be read is still gone into (NAV-10): the list
    // says why, with a way to try again once that's sorted out.
    if (error)
        *error = message;
    return message.isEmpty() ? info.canonicalFilePath() : QString();
}

QString FolderTab::nextGhost(const QString &oldPath, const QString &oldGhost, const QString &newPath) {
    // The deepest folder the user has been down this branch.
    const QString deepest = !oldGhost.isEmpty() && (oldGhost == oldPath || isBelow(oldGhost, oldPath))
                                ? oldGhost : oldPath;
    if (isBelow(deepest, newPath))
        return deepest;
    return {};
}

bool FolderTab::openPath(const QString &path) {
    // NET-14: smb://, sftp:// and the like are mounted first, by the window.
    if (Devices::isRemoteAddress(path)) {
        emit remoteRequested(path.trimmed());
        return true;
    }
    // IDEA-12: a file's path opens its folder with the file selected.
    const QFileInfo file(path.startsWith('~') ? FolderAliases::expand(path) : path);
    if (NetworkPlaces::answers(file.filePath(), NetworkPlaces::kVisitMs) && file.exists() && !file.isDir() && !(browseArchives && Archives::isArchive(file.absoluteFilePath()))) {
        const QString folder = file.absolutePath();
        if (redirectIfLocked(folder, path))
            return false;
        if (!navigate(folder, true))
            return false;
        m_selectWhenLoaded.clear();
        m_pendingSelection = {file.fileName()};
        return true;
    }
    if (redirectIfLocked(path))
        return false;
    return navigate(path, true);
}

bool FolderTab::reveal(const QString &path) {
    const QFileInfo item(path);
    const QString folder = item.absolutePath();
    if (redirectIfLocked(folder, folder))
        return false;
    if (!navigate(folder, true))
        return false;
    m_selectWhenLoaded.clear();
    m_pendingSelection = {item.fileName()};
    return true;
}

bool FolderTab::redirectIfLocked(const QString &rawPath, const QString &sent) {
    if (m_lock != Lock::Locked && m_lock != Lock::Reuse)
        return false;
    QString error;
    const QString path = checkFolder(rawPath, &error);
    if (path.isEmpty() || path == m_path)
        return false;
    emit redirectRequested(sent.isEmpty() ? path : sent);
    return true;
}

bool FolderTab::navigate(const QString &rawPath, bool record) {
    m_openAfterRename.clear();
    m_openWhenListed.clear();
    QString error;
    const QString path = checkFolder(rawPath, &error);
    if (path.isEmpty()) {
        setError(error);
        return false;
    }
    if (!isInsideLimit(path)) {
        setError(tr("This tab is kept inside %1. Turn that off under Tabs → Lock Tab.")
                     .arg(QDir::toNativeSeparators(m_limit)));
        return false;
    }

    // COPY-20: gone somewhere by any other way, there's no going back.
    if (!m_springMoving)
        m_springFrom.clear();
    m_springRestore.reset();
    // FMT-05: before it's another folder's.
    rememberFormat();
    if (m_home.isEmpty())
        m_home = path;
    m_ghost = m_path.isEmpty() ? QString() : nextGhost(m_path, m_ghost, path);
    // NAV-08: going up, by any way, lands on the folder that was left.
    m_selectWhenLoaded.clear();
    if (!m_path.isEmpty() && isBelow(m_path, path))
        m_selectWhenLoaded = m_path.left(m_path.indexOf('/', path == "/" ? 1 : path.size() + 1));
    m_path = path;
    QString archive;
    m_inArchive = Archives::split(path, &archive);
    m_archiveFixed = m_inArchive && !Archives::canChange(archive);
    if (archive != m_heldArchive) {
        if (!m_heldArchive.isEmpty())
            Archives::release(m_heldArchive);
        m_heldArchive = archive;
        m_askedArchive.clear();
        if (!archive.isEmpty())
            Archives::hold(archive);
    }
    m_error.clear();
    m_readError->hide();
    m_emptyNote->hide();
    m_itemCount = -1;
    m_hidden = 0;
    m_filteredOut = 0;
    m_pendingSelection.clear();
    m_proxy->setHiddenNames({});
    if (m_filterBehaviour.clearOnNavigate)
        m_proxy->setTypeFilter({});
    updateBanner();
    // Looking for something, or filtering, is about one folder.
    closeFind(m_findBar->editor()->hasFocus());
    clearHighlights();
    if (m_filterBehaviour.clearOnNavigate && !m_filterBar->isHidden())
        closeFilterBar();
    dropFormatFilters();
    m_leftOut = 0;
    useFormatFilter({});
    m_content = {};
    m_contentDue = true;
    m_restoredFormat.reset();
    // FMT-02: the format saved for this folder, or the tab's own again.
    const std::optional<ViewFormat> next = nextFolderFormat(true);
    // FMT-08: where the look stays until the next folder is read, so does
    // the colour.
    if (next || folderFormat() || m_formatKey.isEmpty())
        useFormatColor({});
    if (next) {
        // Known before the folder is read, so it's only read once.
        m_format = format();
        m_format.flat = next->flat;
    }
    if (record)
        m_history.visit(path);
    // VIEW-14: Flat View goes along, but not into archives.
    m_model->setFlat(m_inArchive ? ViewFormat::Flat::Off : m_format.flat,
                     m_proxy->globalFilter().showHidden || m_proxy->showsEverything(), false);
    m_model->setFolder(path);
    // SORT-05: this folder's own order, if it has one.
    if (next)
        setFormat(*next);
    else if (m_format.ownOrder)
        applySort();
    m_arrivedFormat = m_ownFormat ? *m_ownFormat : format();
    if (const FolderFormats::Entry *entry = folderFormat(); entry && showsFolderFormat())
        showFormatFilters(ViewFormat::fromString(entry->format));
    noteFormat();
    m_breadcrumb->setPath(path, m_ghost);
    updateButtons();
    emit pathChanged(path);
    emit statusChanged();
    return true;
}

bool FolderTab::goSteps(int steps) {
    const QString target = m_history.peek(steps);
    if (target.isEmpty() || redirectIfLocked(target))
        return false;
    const QString from = m_path;
    if (!navigate(target, false))
        return false;
    m_history.go(steps);
    updateButtons();
    return true;
}

bool FolderTab::goBack(int steps) {
    return goSteps(-steps);
}

bool FolderTab::goForward(int steps) {
    return goSteps(steps);
}

void FolderTab::goUp() {
    // From the path alone: a folder inside an archive isn't on the disk.
    if (m_path.isEmpty() || m_path == QLatin1String("/") || m_path == m_limit)
        return;
    const int slash = int(m_path.lastIndexOf('/'));
    openPath(slash <= 0 ? QStringLiteral("/") : m_path.left(slash));
}

void FolderTab::goRoot() {
    QString root = QStorageInfo(m_path).rootPath();
    if (root.isEmpty() || root == m_path)
        root = QStringLiteral("/");
    // NAV-12: the top of a tab kept inside a folder is that folder.
    if (!isInsideLimit(root))
        root = m_limit;
    if (root != m_path)
        openPath(root);
}

void FolderTab::editPath() {
    m_breadcrumb->startEditing();
}

void FolderTab::setHistory(const History &history) {
    m_history = history;
    updateButtons();
}

void FolderTab::setLabel(const QString &label) {
    const QString trimmed = label.trimmed();
    if (trimmed == m_label)
        return;
    m_label = trimmed;
    emit decorationChanged();
}

QString FolderTab::displayName() const {
    return m_label.isEmpty() ? title() : m_label;
}

void FolderTab::setLock(Lock lock, const QString &lockedPath) {
    m_lock = lock;
    m_lockedPath = lock == Lock::None ? QString() : lockedPath.isEmpty() ? m_path : lockedPath;
    if (lock != Lock::Reuse)
        m_reuseTarget = nullptr;
    emit decorationChanged();
}

void FolderTab::setLimit(const QString &folder) {
    const QString limit = folder.isEmpty() ? QString() : QDir::cleanPath(folder);
    if (limit == m_limit)
        return;
    m_limit = limit;
    updateButtons();
    emit decorationChanged();
}

bool FolderTab::isInsideLimit(const QString &path) const {
    return m_limit.isEmpty() || path == m_limit || isBelow(path, m_limit);
}

bool FolderTab::quickKey(QChar c) {
    if (!m_findOptions.quickKeys)
        return false;
    if (c == '/') {
        // "~" lists the aliases, to pick one or type on.
        m_breadcrumb->startEditing(QStringLiteral("~"));
        return true;
    }
    if (c == '\\') {
        m_filterBar->open();
        return true;
    }
    if (c == '?') {
        emit findFilesRequested();
        return true;
    }
    return false;
}

void FolderTab::setReadOnly(bool readOnly) {
    if (readOnly == m_readOnly)
        return;
    m_readOnly = readOnly;
    emit decorationChanged();
    emit statusChanged();
}

QString FolderTab::whyRefused() const {
    if (m_readOnly)
        return tr("This tab is read-only. Turn that off under Tabs → Lock Tab to change files here.");
    QString archive;
    QString why;
    if (m_inArchive && Archives::split(m_path, &archive) && !Archives::canChange(archive, &why))
        return why + ' ' + tr("Its files can be copied out.");
    return {};
}

bool FolderTab::refuseIfReadOnly() {
    const QString why = whyRefused();
    if (why.isEmpty())
        return false;
    setError(why);
    return true;
}

FolderTab::~FolderTab() {
    if (!m_heldArchive.isEmpty())
        Archives::release(m_heldArchive);
}

void FolderTab::askForPassword() {
    // Once a visit, when the tab is in front, and after the event that
    // got here has finished.
    if (!m_inArchive || m_askedArchive == m_heldArchive || !isVisible())
        return;
    m_askedArchive = m_heldArchive;
    const QString archive = m_heldArchive;
    QTimer::singleShot(0, this, [this, archive] {
        if (m_heldArchive != archive || !Archives::needsPassword(archive))
            return;
        if (PasswordPrompt::obtain(archive, this)) {
            clearError();
            m_model->refresh();
        }
    });
}

bool FolderTab::renameTyped(const QString &oldName, const QString &rawTyped) {
    const QString typed = rawTyped.trimmed();
    const int slash = int(oldName.lastIndexOf('/'));
    // In Flat View the new name stays in the item's sub-folder.
    const auto rename = [&](const QString &name) { return renameItem(oldName, slash < 0 || name.isEmpty() ? name : oldName.left(slash + 1) + name); };
    if (m_inArchive || !typed.contains('/'))
        return rename(typed);
    const QString own = oldName.mid(slash + 1), here = slash < 0 ? m_path : m_path + '/' + oldName.left(slash);
    const QString path = FolderAliases::expand(typed, here);
    // Into a folder under its own name, or to a new name in one.
    const bool into = typed.endsWith('/') || QFileInfo(path).isDir();
    const QString folder = QDir::cleanPath(into ? path : QFileInfo(path).path());
    const QString name = into ? own : QFileInfo(path).fileName();
    if (!QFileInfo(folder).isDir()) {
        setError(tr("There's no folder %1.").arg(FolderAliases::shorten(folder)));
        return false;
    }
    if (QFileInfo(folder).canonicalFilePath() == QFileInfo(here).canonicalFilePath())
        return rename(name);
    if (name == QLatin1String(".") || name == QLatin1String("..")) {
        setError(tr("%1 can't be used as a name.").arg(name));
        return false;
    }
    m_openAfterRename.clear();
    clearError();
    emit moveAsRequested(here + '/' + own, folder, name);
    return true;
}

void FolderTab::setSelectFirst(bool on) {
    selectFirst = on;
}

void FolderTab::setRenameNumbers(bool on) {
    numbersWhenTaken = on;
}

bool FolderTab::renameNumbers() {
    return numbersWhenTaken;
}

void FolderTab::setClickToRename(bool on) {
    clickToRename = on;
}

void FolderTab::setSingleClickOpens(bool on) {
    singleClick = on;
}

bool FolderTab::singleClickOpens() {
    return singleClick;
}

void FolderTab::setBrowseArchives(bool browse) {
    browseArchives = browse;
}

bool FolderTab::browsesArchives() {
    return browseArchives;
}

void FolderTab::returnToLockedFolder() {
    if (!m_lockedPath.isEmpty() && m_lockedPath != m_path)
        navigate(m_lockedPath, true);
}

void FolderTab::setHomePath(const QString &path) {
    m_home = path;
}

void FolderTab::goHome() {
    if (!m_home.isEmpty())
        openPath(m_home);
}

void FolderTab::setColorName(const QString &name) {
    if (name == m_color)
        return;
    m_color = name;
    emit decorationChanged();
}

void FolderTab::setLinkedTab(FolderTab *tab) {
    if (tab == m_linked)
        return;
    FolderTab *old = m_linked;
    m_linked = tab;
    if (old && old->m_linked == this) {
        old->m_linked = nullptr;
        emit old->decorationChanged();
    }
    if (tab) {
        if (tab->m_linked && tab->m_linked != this)
            tab->m_linked->setLinkedTab(nullptr);
        tab->m_linked = this;
        emit tab->decorationChanged();
    }
    emit decorationChanged();
}

QString FolderTab::title() const {
    // NET-15: a share's own folder by the share's name, not gvfs's.
    const QString root = Devices::rootOf(m_path);
    if (!root.isEmpty() && QDir::cleanPath(m_path) == root)
        return Devices::nameOf(root);
    const QString name = QFileInfo(m_path).fileName();
    return name.isEmpty() ? m_path : name;
}

QString FolderTab::statusText() const {
    if (!m_error.isEmpty())
        return m_error;
    if (m_itemCount < 0)
        return tr("Reading folder…");
    const int selected = selectedCount();
    QString text = selected ? tr("%n items, %1 selected", "", m_itemCount).arg(selected) : tr("%n items", "", m_itemCount);
    if (m_filteredOut)
        text += QStringLiteral("  ·  ") + tr("%n filtered out", "", m_filteredOut);
    if (m_hidden)
        text += QStringLiteral("  ·  ") + tr("%n hidden", "", m_hidden);
    if (m_archiveFixed)
        text += QStringLiteral("  ·  ") + tr("In an archive, read only");
    else if (m_inArchive)
        text += QStringLiteral("  ·  ") + tr("In an archive");
    else if (m_readOnly)
        text += QStringLiteral("  ·  ") + tr("Read only");
    if (isFormatLocked())
        text += QStringLiteral("  ·  ") + tr("Format locked");
    return text;
}

void FolderTab::countItems() {
    if (m_itemCount < 0)
        return;
    // The ".." item (NAV-09) isn't one of the folder's items.
    // Nor are groups' headings (VIEW-15), and folded groups still count.
    const int items = m_proxy->shownItems();
    int hidden = 0, filteredOut = 0;
    m_leftOut = 0;
    if (m_proxy->rowCount() < m_model->rowCount()) {
        for (int row = 0; row < m_model->itemCount(); ++row) {
            // FILT-04: what's never shown isn't mentioned either.
            if (m_proxy->isNeverShown(row))
                continue;
            if (m_proxy->isHidden(row))
                ++hidden;
            else if (m_proxy->isFilteredOut(row)) {
                ++filteredOut;
                m_leftOut += m_proxy->isLeftOut(row);
            }
        }
    }
    updateBanner();
    if (items == m_itemCount && hidden == m_hidden && filteredOut == m_filteredOut)
        return;
    m_itemCount = items;
    m_hidden = hidden;
    m_filteredOut = filteredOut;
    updateEmptyNote();
    emit statusChanged();
}

bool FolderTab::isShowing(int row) const {
    return row >= 0 && m_proxy->mapFromSource(m_model->index(row, 0)).isValid();
}

QString FolderTab::whyNotShowing(int row) const {
    const QString name = m_model->entry(row).name;
    if (m_proxy->isNeverShown(row))
        return tr("%1 is hidden by the global filters.").arg(name);
    if (m_proxy->isHidden(row))
        return name.startsWith('.') || m_model->entry(row).isListedHidden
                   ? tr("%1 is hidden here. Ctrl+H shows hidden files.").arg(name)
                   : tr("%1 is hidden by the global filters.").arg(name);
    if (m_proxy->isLeftOut(row))
        return tr("%1 is left out by the filters of this folder's format.").arg(name);
    return tr("%1 doesn't match the filter, so it isn't showing.").arg(name);
}

QString FolderTab::nameAt(int proxyRow) const {
    return m_model->entry(m_proxy->mapToSource(m_proxy->index(proxyRow, 0)).row()).name;
}

void FolderTab::setGlobalFilter(const GlobalFilter &filter) {
    if (filter == m_proxy->globalFilter())
        return;
    m_proxy->setGlobalFilter(filter);
    applyFlat();
    m_breadcrumb->setGlobalFilter(filter);
    countItems();
}

void FolderTab::selectNew(const QStringList &names, bool rename, bool openAfterNaming) {
    m_pendingSelection = names;
    m_renamePending = rename;
    m_openPending = openAfterNaming;
    m_model->refresh();
}

void FolderTab::selectPending() {
    if (!m_openWhenListed.isEmpty() && m_model->rowOf(m_openWhenListed) >= 0) {
        const QString name = m_openWhenListed;
        m_openWhenListed.clear();
        openName(name);
    }
    const QStringList names = m_pendingSelection;
    const bool rename = m_renamePending;
    const bool open = m_openPending;
    m_pendingSelection.clear();
    m_renamePending = false;
    m_openPending = false;
    if (names.isEmpty())
        return;
    // Something finishing in the background doesn't close a name that's
    // being typed.
    const auto editors = fileView()->viewport()->findChildren<QLineEdit *>();
    if (!rename && std::any_of(editors.cbegin(), editors.cend(), [](const QLineEdit *editor) { return editor->isVisible(); }))
        return;
    QStringList showing;
    QString why;
    int hidden = 0;
    for (const QString &name : names) {
        const int row = m_model->rowOf(name);
        if (isShowing(row)) {
            showing << name;
        } else if (row >= 0) {
            ++hidden;
            why = whyNotShowing(row);
        }
    }
    if (!showing.isEmpty()) {
        selectNames(showing);
        fileView()->scrollTo(fileView()->currentIndex());
        if (rename && showing.size() == 1) {
            startRename();
            if (open)
                m_openAfterRename = showing.first();
        }
    } else if (hidden > 0) {
        setError(hidden == 1 ? why : tr("The new items are hidden or filtered out here."));
    }
}

QString FolderTab::highlightedFolder() const {
    const QModelIndex index = fileView()->currentIndex();
    return isFolderAt(index) ? pathAt(index) : QString();
}

namespace {
FolderTab::Opener opener;
FolderTab::Opener desktopOpener;
} // namespace

void FolderTab::setOpener(Opener o) {
    opener = std::move(o);
}

void FolderTab::setDesktopOpener(Opener o) {
    desktopOpener = std::move(o);
}

bool FolderTab::openFile(const QString &path) {
    // A collection's member is a link: the photo itself opens, so an
    // editor that saves by replacing the file changes the photo rather than
    // the link.
    const QString real = Collections::resolve({path}).value(0, path);
    if (opener)
        return opener(real);
    // An empty file, such as a new one from File → New File, is typed here
    // by its name; the desktop's own tools call it "empty" and so offer no
    // program, or a web browser, for it.
    const QFileInfo info(real);
    if (info.isFile() && info.size() == 0) {
        const Applications::App app = Applications::defaultFor(QMimeDatabase().mimeTypeForFile(info).name());
        if (app.isValid())
            return Applications::launch(app, {real});
    }
    return desktopOpener ? desktopOpener(real) : QDesktopServices::openUrl(QUrl::fromLocalFile(real));
}

void FolderTab::openFiles(const QStringList &linksOrFiles, QStringList *failed) {
    const QStringList files = Collections::resolve(linksOrFiles);
    if (opener || files.size() < 2) {
        for (const QString &file : files)
            if (!openFile(file))
                *failed << QFileInfo(file).fileName();
        return;
    }
    for (const auto &[app, group] : Applications::byDefaultApp(files)) {
        if (app.isValid() && app.takesMany() && group.size() > 1) {
            if (Applications::launch(app, group))
                continue;
        }
        for (const QString &file : group)
            if (!openFile(file))
                *failed << QFileInfo(file).fileName();
    }
}

void FolderTab::activate(const QModelIndex &index, bool alone) {
    if (!index.isValid())
        return;
    // On one of several selected items, all of them. A double-click has
    // selected the one clicked by now.
    if (!alone && selectedCount() > 1 && m_details->selectionModel()->isRowSelected(index.row(), QModelIndex())) {
        emit openSelectionRequested();
        return;
    }
    if (m_model->entry(m_proxy->mapToSource(index).row()).isParent) {
        goUp();
        return;
    }
    // VIEW-15: a group's heading folds it away, or opens it.
    if (toggleGroupAt(index))
        return;
    const QString path = pathAt(index);
    const QString mimeName = m_model->entry(m_proxy->mapToSource(index).row()).mimeName;
    // An archive opens as a folder (ARC-01).
    if (isFolderAt(index) || (browseArchives && !m_inArchive && Archives::isArchiveType(mimeName))) {
        openPath(path);
        return;
    }
    if (m_fileHandler && m_fileHandler(path, mimeName))
        return;
    if (m_inArchive) {
        emit openFromArchiveRequested({path});
        return;
    }
    openInApplication(path);
}

void FolderTab::openInApplication(const QString &path) {
    if (!openFile(path))
        setError(tr("No application is set up to open %1.").arg(QFileInfo(path).fileName()));
}

void FolderTab::setError(const QString &message) {
    static quint64 lastId = 0;
    m_error = message;
    m_errorId = ++lastId;
    m_errorLasts = false;
    emit statusChanged();
}

void FolderTab::clearError() {
    if (m_error.isEmpty())
        return;
    m_error.clear();
    emit statusChanged();
}

void FolderTab::updateButtons() {
    m_back->setEnabled(m_history.canGoBack());
    m_forward->setEnabled(m_history.canGoForward());
    m_up->setEnabled(m_path != "/" && m_path != m_limit);
}

void FolderTab::fillHistoryMenu(QToolButton *button, bool back) {
    QMenu *menu = button->menu();
    menu->clear();
    const QStringList entries = back ? m_history.backList() : m_history.forwardList();
    const QIcon icon = FileIcons::folder();
    for (int i = 0; i < entries.size() && i < kHistoryMenuEntries; ++i) {
        const int steps = back ? -(i + 1) : i + 1;
        QAction *action = menu->addAction(icon, QString(entries.at(i)).replace('&', "&&"));
        connect(action, &QAction::triggered, this, [this, steps] { goSteps(steps); });
    }
}

void FolderTab::showReadError(const QString &message) {
    m_readErrorText->setText(message);
    m_readError->show();
    m_readError->raise();
    placeReadError();
}

void FolderTab::placeReadError() {
    const int width = qMin(m_views->width() - 24, fontMetrics().averageCharWidth() * 56);
    m_readError->setFixedWidth(qMax(width, 120));
    m_readError->adjustSize();
    m_readError->move((m_views->width() - m_readError->width()) / 2, qMin(m_views->height() / 4, 80));
}

void FolderTab::updateEmptyNote() {
    if (m_itemCount != 0 || !m_readError->isHidden() || m_model->isLoading()) {
        m_emptyNote->hide();
        return;
    }
    QString title, hint;
    if (m_filteredOut) {
        title = tr("Nothing here matches the filter");
        hint = tr("%n items are filtered out.", "", m_filteredOut);
    } else if (m_hidden) {
        title = tr("Only hidden items are here");
        hint = tr("View → Show Hidden Files shows them.");
    } else if (Collections::isInside(m_path)) {
        title = tr("This collection is empty");
        hint = tr("Right-click files anywhere and choose Add to Collection.");
    } else {
        title = tr("This folder is empty");
        if (!m_inArchive && !m_readOnly)
            hint = tr("Drag files here or paste them, or press F7 to make a folder.");
    }
    const auto escaped = [](const QString &text) { return text.toHtmlEscaped(); };
    QString html = QStringLiteral("<p style=\"font-size:large\">%1</p>").arg(escaped(title));
    if (!hint.isEmpty())
        html += QStringLiteral("<p>%1</p>").arg(escaped(hint));
    m_emptyNote->setText(html);
    m_emptyNoteText = hint.isEmpty() ? title : title + '\n' + hint;
    m_emptyNote->show();
    m_emptyNote->raise();
    placeEmptyNote();
}

void FolderTab::placeEmptyNote() {
    const int width = qMin(m_views->width() - 24, fontMetrics().averageCharWidth() * 56);
    m_emptyNote->setFixedWidth(qMax(width, 120));
    m_emptyNote->adjustSize();
    m_emptyNote->move((m_views->width() - m_emptyNote->width()) / 2, qMin(m_views->height() / 4, 80));
}

QString FolderTab::emptyNote() const {
    return m_emptyNote->isHidden() ? QString() : m_emptyNoteText;
}

QString FolderTab::readError() const {
    return !m_readError->isHidden() ? m_readErrorText->text() : QString();
}

void FolderTab::retryRead() {
    m_readError->hide();
    // An archive that wants its password asks for it again.
    if (m_inArchive && Archives::needsPassword(m_heldArchive)) {
        m_askedArchive.clear();
        askForPassword();
        return;
    }
    m_model->refresh();
}

bool FolderTab::eventFilter(QObject *watched, QEvent *event) {
    if (watched == m_details->viewport() && event->type() == QEvent::Resize)
        fitNameColumn();
    if (watched == m_views && event->type() == QEvent::Resize) {
        if (!m_readError->isHidden())
            placeReadError();
        if (!m_emptyNote->isHidden())
            placeEmptyNote();
    }
    // Escape in the file list clears the selection (SEL-01). It is handled
    // here rather than as a window shortcut, so it still closes menus and
    // cancels typing in the path field.
    if ((watched == m_details || watched == m_icons) && event->type() == QEvent::KeyPress) {
        auto *key = static_cast<QKeyEvent *>(event);
        // VIEW-13: Right opens a folder in place, Left closes it or goes to
        // the folder an item is in; Alt+Right opens every level.
        if (foldersOpenInPlace() && fileView() == m_details &&
            (key->modifiers() & ~(Qt::KeypadModifier | Qt::AltModifier)) == Qt::NoModifier) {
            const QModelIndex current = m_details->currentIndex();
            const bool left = key->key() == (isRightToLeft() ? Qt::Key_Right : Qt::Key_Left);
            const bool right = key->key() == (isRightToLeft() ? Qt::Key_Left : Qt::Key_Right);
            if (current.isValid() && (left || right) && groupIdAt(current).isEmpty()) {
                const FileEntry &e = m_model->entry(m_proxy->mapToSource(current).row());
                const bool folder = e.isDir && !e.isParent;
                if (right && folder && (!m_model->isExpanded(e.name) || key->modifiers() & Qt::AltModifier)) {
                    openInPlace(e.name, key->modifiers() & Qt::AltModifier);
                    return true;
                }
                if (left && folder && m_model->isExpanded(e.name)) {
                    closeInPlace(e.name);
                    return true;
                }
                if (left && e.name.contains('/')) {
                    const int parent = m_model->rowOf(e.name.section('/', 0, -2));
                    const QModelIndex up = m_proxy->mapFromSource(m_model->index(parent, current.column()));
                    if (up.isValid()) {
                        m_details->setCurrentIndex(up);
                        return true;
                    }
                }
            }
        }
        // VIEW-15: on a group's heading, Left folds it, Right opens it, and
        // Space does either.
        const QString group = groupIdAt(fileView()->currentIndex());
        if (!group.isEmpty() && (key->modifiers() & ~Qt::KeypadModifier) == Qt::NoModifier) {
            const bool left = key->key() == (isRightToLeft() ? Qt::Key_Right : Qt::Key_Left);
            const bool right = key->key() == (isRightToLeft() ? Qt::Key_Left : Qt::Key_Right);
            if ((left && !m_proxy->isCollapsed(group)) || (right && m_proxy->isCollapsed(group)) ||
                key->key() == Qt::Key_Space) {
                toggleGroupAt(fileView()->currentIndex());
                return true;
            }
            if (left || right)
                return true;
        }
        if (key->key() == Qt::Key_Escape && key->modifiers() == Qt::NoModifier) {
            // One thing at a time: kept highlights, the selection, the filter.
            if (m_highlighting)
                clearHighlights();
            else if (selectedCount() > 0)
                selectNone();
            else if (!m_filterBar->isHidden())
                m_filterBar->close();
            else
                return QWidget::eventFilter(watched, event);
            return true;
        }
        // Typing a name finds it (SEL-11). Not a space first: that selects
        // items.
        const QString text = key->text();
        const Qt::KeyboardModifiers held = key->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
        if (!text.isEmpty() && text.at(0).isPrint() && !text.at(0).isSpace() && held == Qt::NoModifier) {
            if (text.size() == 1 && quickKey(text.at(0)))
                return true;
            rememberSelection();
            m_findFrom = fileView()->currentIndex().row();
            m_findBar->open(text);
            return true;
        }
    }
    // The right mouse button's event goes to the viewport, the menu key's to
    // the view itself.
    if (event->type() == QEvent::ContextMenu) {
        auto *view = fileView();
        // The right button selects in Power mode, if it's set to.
        if (watched == view->viewport() && m_format.mode == ViewFormat::Mode::Power && m_mouse->menuHeld() &&
            static_cast<QContextMenuEvent *>(event)->reason() == QContextMenuEvent::Mouse)
            return true;
        if (watched == view || watched == view->viewport())
            return showContextMenu(view, static_cast<QContextMenuEvent *>(event));
    }
    // VIEW-15: a click on a group's heading folds it or opens it, and
    // selects nothing.
    if ((event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick) &&
        watched == m_details->viewport() && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        // VIEW-13: a folder's arrow.
        if (toggleArrowAt(mouse->position().toPoint(), event->type() == QEvent::MouseButtonPress ? mouse->modifiers()
                                                                                                  : Qt::KeyboardModifiers(-1)))
            return true;
        const QModelIndex index = m_details->indexAt(mouse->position().toPoint());
        if (!groupIdAt(index).isEmpty()) {
            if (event->type() == QEvent::MouseButtonPress)
                toggleGroupAt(index);
            return true;
        }
    }
    // VIEW-07: a box to tick, before anything else the press could mean.
    if ((event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick) &&
        watched == fileView()->viewport() && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton &&
        tickAt(fileView(), static_cast<QMouseEvent *>(event)->position().toPoint(), true))
        return true;
    if (event->type() == QEvent::MouseButtonRelease && watched == fileView()->viewport() && m_ticked) {
        m_ticked = false;
        return true;
    }
    // Where the tip is about to show, in case more is found out (VIEW-20).
    if (event->type() == QEvent::ToolTip && watched == fileView()->viewport()) {
        auto *help = static_cast<QHelpEvent *>(event);
        m_tipIndex = fileView()->indexAt(help->pos());
        m_tipAt = help->globalPos();
        m_tipText = m_tipIndex.isValid() ? m_tipIndex.data(Qt::ToolTipRole).toString() : QString();
    }
    const bool power = m_format.mode == ViewFormat::Mode::Power;
    if (power && watched == m_details->viewport() && m_mouse->power(m_details, event))
        return true;
    // A click selects in Power mode, whatever it does elsewhere.
    const bool clickOpens = singleClick && !power;
    if (clickOpens && ListMouse::options().hoverSelect > 0 &&
        (watched == m_details->viewport() || watched == m_icons->viewport()))
        m_mouse->hover(watched == m_icons->viewport() ? static_cast<QAbstractItemView *>(m_icons) : m_details, event);
    // CFG-13: a click opens what it's on, once the view has selected it; a
    // double-click would open it again, so it's dropped.
    if ((watched == m_details->viewport() || watched == m_icons->viewport()) && clickOpens) {
        const auto type = event->type();
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (type == QEvent::MouseButtonDblClick && mouse->button() == Qt::LeftButton)
            return true;
        if (type == QEvent::MouseButtonPress) {
            const QModelIndex index = fileView()->indexAt(mouse->position().toPoint());
            m_singleClicked = mouse->button() == Qt::LeftButton && mouse->modifiers() == Qt::NoModifier
                                  ? QPersistentModelIndex(index) : QPersistentModelIndex();
            m_singleClickAt = mouse->position().toPoint();
        } else if (type == QEvent::MouseButtonRelease && m_singleClicked.isValid()) {
            const QPersistentModelIndex index = m_singleClicked;
            m_singleClicked = QPersistentModelIndex();
            const bool still = (mouse->position().toPoint() - m_singleClickAt).manhattanLength() <
                               QApplication::startDragDistance();
            if (still && fileView()->indexAt(mouse->position().toPoint()) == QModelIndex(index))
                QTimer::singleShot(0, this, [this, index] {
                    if (index.isValid())
                        activate(index);
                });
        }
    }
    // REN-12: a slow second click on the one selected item's name.
    if ((watched == m_details->viewport() || watched == m_icons->viewport()) && clickToRename && !clickOpens) {
        const auto type = event->type();
        if (type == QEvent::MouseButtonDblClick || type == QEvent::Wheel || type == QEvent::KeyPress) {
            m_clickRename->stop();
            m_clickedSelected = QPersistentModelIndex();
        } else if (type == QEvent::MouseButtonPress) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            const QModelIndex index = fileView()->indexAt(mouse->position().toPoint());
            m_clickRename->stop();
            const bool onName = fileView() != m_details || index.column() == int(Column::Name);
            // The click that brings the window or the list forward isn't one.
            const bool alone = selectedCount() == 1 && index.isValid() && fileView()->hasFocus() &&
                               isActiveWindow() &&
                               m_details->selectionModel()->isRowSelected(index.row(), QModelIndex());
            m_clickedSelected = mouse->button() == Qt::LeftButton && mouse->modifiers() == Qt::NoModifier && onName && alone
                                    ? QPersistentModelIndex(index) : QPersistentModelIndex();
        } else if (type == QEvent::MouseButtonRelease && m_clickedSelected.isValid()) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            if (fileView()->indexAt(mouse->position().toPoint()) == QModelIndex(m_clickedSelected))
                m_clickRename->start(QApplication::doubleClickInterval() + 50);
            else
                m_clickedSelected = QPersistentModelIndex();
        }
    }
    // The mouse's back and forward side buttons move through the history.
    if ((watched == m_details->viewport() || watched == m_icons->viewport()) &&
        event->type() == QEvent::MouseButtonPress) {
        auto *mouse = static_cast<QMouseEvent *>(event);
        const auto button = mouse->button();
        fileView()->setDragEnabled(button == Qt::LeftButton && dragsFrom(fileView(), mouse->position().toPoint()));
        // Middle-clicking a folder opens it in a new tab.
        if (button == Qt::MiddleButton) {
            const QModelIndex index = fileView()->indexAt(mouse->position().toPoint());
            if (isFolderAt(index)) {
                emit newTabRequested(pathAt(index));
                return true;
            }
        }
        if (button == Qt::BackButton) {
            goBack();
            return true;
        }
        if (button == Qt::ForwardButton) {
            goForward();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void FolderTab::updateIcons() {
    // Back points the way the language reads from: right, in Arabic.
    const bool rtl = isRightToLeft();
    m_back->setIcon(Icons::arrow(rtl ? Qt::RightArrow : Qt::LeftArrow, palette()));
    m_forward->setIcon(Icons::arrow(rtl ? Qt::LeftArrow : Qt::RightArrow, palette()));
    m_up->setIcon(Icons::arrow(Qt::UpArrow, palette()));
    m_toOtherSide->setIcon(Icons::toOtherSide(palette()));
    m_swap->setIcon(Icons::swap(palette()));
    m_dualButton->setIcon(Icons::panes(palette()));
    m_closeTab->setIcon(Icons::close(palette()));
}

QToolButton *FolderTab::locationButton(const QString &id) const {
    if (id == QLatin1String("back"))
        return m_back;
    if (id == QLatin1String("forward"))
        return m_forward;
    if (id == QLatin1String("up"))
        return m_up;
    if (id == QLatin1String("other"))
        return m_toOtherSide;
    if (id == QLatin1String("swap"))
        return m_swap;
    if (id == QLatin1String("dual"))
        return m_dualButton;
    if (id == QLatin1String("close"))
        return m_closeTab;
    return nullptr;
}

void FolderTab::setLocationButtons(const QStringList &ids) {
    for (const QString &id : TabOptions::locationButtonIds())
        locationButton(id)->setVisible(ids.contains(id));
}

void FolderTab::changeEvent(QEvent *event) {
    if (event->type() == QEvent::LanguageChange)
        retranslate();
    else if (event->type() == QEvent::PaletteChange || event->type() == QEvent::LayoutDirectionChange)
        updateIcons();
    else if (event->type() == QEvent::DevicePixelRatioChange)
        applyMode();
    QWidget::changeEvent(event);
}

void FolderTab::retranslate() {
    m_back->setToolTip(tr("Back (Alt+Left)"));
    m_forward->setToolTip(tr("Forward (Alt+Right)"));
    m_up->setToolTip(tr("Up (Alt+Up)"));
    m_toOtherSide->setToolTip(tr("Show This Folder on the Other Side (Ctrl+Shift+O)"));
    m_swap->setToolTip(tr("Swap Folders with the Other Side (Ctrl+U)"));
    m_dualButton->setToolTip(tr("Dual Display (Ctrl+Shift+D)"));
    m_closeTab->setToolTip(tr("Close Tab (Ctrl+W)"));
    m_model->retranslate();
    updateBanner();
    emit statusChanged();
}

QString FolderTab::pathAt(const QModelIndex &proxyIndex) const {
    return proxyIndex.isValid() ? m_model->filePath(m_proxy->mapToSource(proxyIndex).row()) : QString();
}

bool FolderTab::isFolderAt(const QModelIndex &proxyIndex) const {
    return proxyIndex.isValid() && m_model->entry(m_proxy->mapToSource(proxyIndex).row()).isDir;
}
