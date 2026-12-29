// FolderTab: the views and their format, selecting, renaming, dragging and
// finding in the list.

#include "foldertab.h"
#include "frozentreeview.h"
#include "devices.h"
#include "applications.h"
#include "archives.h"
#include "imageviewer.h"
#include "soundplayer.h"
#include "listmouse.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <QDesktopServices>
#include <QDir>
#include <QEvent>
#include <QEventLoop>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListView>
#include <QMenu>
#include <QMouseEvent>
#include <QFrame>
#include <QProgressDialog>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QLabel>
#include <QStackedWidget>
#include <QStorageInfo>
#include <QThread>
#include <QTimer>
#include <QUuid>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrentRun>
#include <atomic>
#include <memory>

#include "breadcrumb.h"
#include "collections.h"
#include "fileclipboard.h"
#include "fileops.h"
#include "passwordprompt.h"
#include "filedrag.h"
#include "folderaliases.h"
#include "filefilter.h"
#include "filesortproxy.h"
#include "ownorder.h"
#include "icons.h"
#include "jobs.h"
#include "selectpattern.h"
#include "textsize.h"
#include "thumbdelegate.h"
#include "tiledelegate.h"
#include "listlook.h"

#include <QToolTip>

QAbstractItemView *FolderTab::fileView() const {
    return m_format.isDetailed() ? static_cast<QAbstractItemView *>(m_details) : m_icons;
}

ViewFormat FolderTab::format() const {
    ViewFormat format = m_format;
    // The header holds the latest column order and widths.
    const QHeaderView *header = m_details->header();
    format.columns.clear();
    for (int visual = 0; visual < header->count(); ++visual) {
        const int logical = header->logicalIndex(visual);
        if (header->isSectionHidden(logical))
            continue;
        const bool name = logical == int(Column::Name) && m_nameWidth >= 0;
        format.columns << ViewFormat::ColumnState{Column(logical), name ? m_nameWidth : header->sectionSize(logical)};
    }
    if (format.columns.isEmpty())
        format.columns = m_format.columns;
    // Flat View's own column comes and goes with it.
    if (m_autoLocation)
        format.columns.removeIf([](const ViewFormat::ColumnState &c) { return c.column == Column::Location; });
    format.wideName = m_wideName;
    return format;
}

void FolderTab::setFormat(const ViewFormat &format) {
    m_format = format.look();
    // FMT-01: the text's size first; the widths go with it.
    if (const QFont font = TextSize::font(textPercent()); font != m_details->font()) {
        m_details->setFont(font);
        m_icons->setFont(font);
        m_details->setIconSize(QSize(TextSize::iconSize(16, textPercent()), TextSize::iconSize(16, textPercent())));
    }
    QHeaderView *header = m_details->header();
    for (int c = 0; c < Columns::count(); ++c)
        header->setSectionHidden(c, !format.hasColumn(Column(c)));
    for (int i = 0; i < format.columns.size(); ++i) {
        const int logical = int(format.columns.at(i).column);
        header->moveSection(header->visualIndex(logical), i);
        header->resizeSection(logical, format.columns.at(i).width);
    }
    m_nameWidth = -1;
    for (const ViewFormat::ColumnState &c : format.columns)
        if (c.column == Column::Name)
            m_nameWidth = c.width;
    m_wideName = format.wideName;
    m_autoLocation = false;
    applyFlat();
    applyGrouping();
    fitNameColumn();
    m_proxy->setFolderOrder(format.folderOrder);
    m_format.sortColumn = format.sortColumn;
    m_format.reverse = format.reverse;
    m_format.ownOrder = format.ownOrder;
    applySort();
    applyMode();
    emit formatChanged();
}

ViewFormat FolderTab::formatToSave() const {
    ViewFormat format = this->format();
    if (!m_filterBar->isHidden())
        format.filter = m_proxy->quickFilter();
    format.types = m_proxy->typeFilter();
    format.names = m_proxy->formatFilter();
    format.tabColor = m_formatColor;
    return format;
}

ViewFormat FolderTab::formatToKeep() const {
    ViewFormat format = this->format();
    format.names = m_formatFilter;
    format.tabColor = m_formatColor;
    return format;
}

void FolderTab::useFormatFilter(const FormatFilter &filter) {
    m_formatFilter = filter;
    m_proxy->setFormatFilter(filter);
    countItems();
}

void FolderTab::setFormatFilter(const FormatFilter &filter) {
    if (filter == m_proxy->formatFilter() && filter == m_formatFilter)
        return;
    if (filter.isActive())
        m_proxy->setShowEverything(false);
    rememberSelection();
    useFormatFilter(filter);
    updateBanner();
    emit formatChanged();
    emit statusChanged();
}

void FolderTab::useFormatColor(const QString &name) {
    if (name == m_formatColor)
        return;
    m_formatColor = name;
    emit decorationChanged();
}

void FolderTab::setFormatColor(const QString &name) {
    if (name == m_formatColor)
        return;
    useFormatColor(name);
    emit formatChanged();
}

void FolderTab::applyFormat(const ViewFormat &format) {
    setFormat(format);
    dropFormatFilters();
    useFormatFilter({});
    showFormatFilters(format);
    updateBanner();
    emit statusChanged();
}

const FolderFormats::Entry *FolderTab::folderFormat() const {
    const FolderFormats::Entry *entry = m_folderFormats.find(m_path);
    return entry ? entry : m_folderFormats.findContent(m_content);
}

const FolderFormats::Entry *FolderTab::savedFormat() const {
    const FolderFormats::Entry *entry = m_folderFormats.findSaved(m_path);
    return entry ? entry : m_folderFormats.findContent(m_content);
}

FolderContent FolderTab::content() const {
    // Most files in a folder share a few types, so each is looked up once.
    QHash<QString, int> types;
    for (int row = 0; row < m_model->itemCount(); ++row) {
        const FileEntry &e = m_model->entry(row);
        // Not what's in folders open in place, or in Flat View.
        if (e.isItem() && !e.isDir && !e.isHidden && !e.isListedHidden && !e.name.contains('/'))
            ++types[e.mimeName];
    }
    FolderContent content;
    for (auto it = types.cbegin(); it != types.cend(); ++it)
        content.add(it.key(), it.value());
    return content;
}

void FolderTab::useContent() {
    if (!m_contentDue)
        return;
    if (m_folderFormats.contents.isEmpty()) {
        m_contentDue = false;
        return;
    }
    // A change made while it was being read counts.
    rememberFormat();
    m_content = content();
    const FolderFormats::Entry *entry = folderFormat();
    // Flat View reads the folder again, which has to wait until the model
    // is done with telling of this read.
    if (!isFormatLocked() && (entry ? entry->kind == FolderFormats::Kind::Content : m_ownFormat.has_value())) {
        const ViewFormat::Flat flat = entry ? ViewFormat::fromString(entry->format).flat : m_ownFormat->flat;
        if (flat != m_format.flat) {
            QTimer::singleShot(0, this, [this, path = m_path] {
                if (m_contentDue && path == m_path) {
                    m_contentDue = false;
                    updateFolderFormat(true);
                }
            });
            return;
        }
    }
    m_contentDue = false;
    updateFolderFormat(true);
}

std::optional<ViewFormat> FolderTab::nextFolderFormat(bool arriving) {
    if (isFormatLocked())
        return {};
    const FolderFormats::Entry *entry = folderFormat();
    const QString key = entry ? entry->key() : QString();
    if (key == m_formatKey)
        return {};
    // FMT-04: from one folder of pictures to the next, the look stays while
    // the next is read, rather than change twice.
    static const QString byContent = QString::number(int(FolderFormats::Kind::Content));
    if (!entry && arriving && m_contentDue && m_formatKey.startsWith(byContent))
        return {};
    m_formatKey = key;
    if (!entry) {
        const std::optional<ViewFormat> own = std::exchange(m_ownFormat, std::nullopt);
        return own ? *own : format();
    }
    const ViewFormat next = ViewFormat::fromString(entry->format).look();
    if (!m_ownFormat) {
        // Saved just now: the tab's own format is the one it came here
        // with, not the one that was made for this folder. If it came with
        // the same one, nothing says what it had before, so the default.
        m_ownFormat = arriving ? format() : m_arrivedFormat;
        if (!arriving && m_ownFormat->toString() == next.toString())
            m_ownFormat = m_fallbackFormat;
    }
    return next;
}

void FolderTab::noteFormat() {
    m_rememberTimer->stop();
    m_knownFormat = formatToKeep().toString();
}

void FolderTab::rememberFormat() {
    m_rememberTimer->stop();
    // A locked tab's format is the tab's, not the folder's.
    if (!m_folderFormats.remember || isFormatLocked() || m_path.isEmpty())
        return;
    ViewFormat now = formatToKeep();
    const QString text = now.toString();
    if (text == m_knownFormat)
        return;
    m_knownFormat = text;
    // What's typed in the filter bar isn't kept, but the filters saved for
    // the folder go on.
    const FolderFormats::Entry *saved = savedFormat();
    QString before;
    if (saved) {
        const ViewFormat format = ViewFormat::fromString(saved->format);
        now.filter = format.filter;
        now.types = format.types;
        before = format.toString();
    }
    const bool back = saved && now.toString() == before;
    if (!m_ownFormat) {
        // The tab's own is the one it came with, as when saving by hand.
        m_ownFormat = m_arrivedFormat;
        if (m_ownFormat->toString() == now.look().toString())
            m_ownFormat = m_fallbackFormat;
    }
    m_folderFormats.rememberFor(m_path, back ? QString() : now.toString());
    m_formatKey = folderFormat()->key();
    emit formatRemembered(m_path, back ? QString() : now.toString());
}

void FolderTab::updateFolderFormat(bool arriving) {
    if (m_path.isEmpty())
        return;
    const std::optional<ViewFormat> next = nextFolderFormat(arriving);
    const FolderFormats::Entry *entry = folderFormat();
    const bool byContent = arriving && entry && entry->kind == FolderFormats::Kind::Content && showsFolderFormat();
    const std::optional<ViewFormat> restored = std::exchange(m_restoredFormat, std::nullopt);
    if (!next) {
        // The look stayed from the folder before, but not its filters.
        if (byContent) {
            showFormatFilters(ViewFormat::fromString(entry->format));
            noteFormat();
        }
        return;
    }
    const auto noted = qScopeGuard([this] { noteFormat(); });
    const QString filters = formatToSave().toString();
    const ViewFormat saved = showsFolderFormat() ? ViewFormat::fromString(folderFormat()->format) : *next;
    if (filters != saved.toString()) {
        applyFormat(saved);
        if (byContent && restored)
            setFormat(*restored);
        return;
    }
    // Saved from this very tab: it looks right already, and only its
    // filters now go with the folder.
    m_formatFilters = saved.filter.isActive() || !saved.types.isEmpty();
    m_formatFilter = saved.names;
    emit formatChanged();
}

void FolderTab::setFolderFormats(const FolderFormats &formats, const ViewFormat &fallback) {
    m_fallbackFormat = fallback;
    if (formats == m_folderFormats)
        return;
    const bool remembering = m_folderFormats.remember;
    const bool contentsChanged = formats.contents != m_folderFormats.contents;
    m_folderFormats = formats;
    if (contentsChanged && !m_contentDue) {
        // Being read again (Flat View), it's known after that.
        m_contentDue = m_itemCount < 0;
        m_content = m_contentDue ? FolderContent() : content();
    }
    if (formats.remember && !remembering) {
        // What was changed before counts as the tab's own.
        if (!m_ownFormat)
            m_arrivedFormat = format();
        noteFormat();
    }
    // FMT-05: what's remembered from another tab is for the next time;
    // two tabs in one folder can differ.
    const FolderFormats::Entry *entry = folderFormat();
    if (remembering && entry && entry->kind == FolderFormats::Kind::Remembered)
        return;
    updateFolderFormat();
}

void FolderTab::returnToFolderFormat() {
    if (const FolderFormats::Entry *entry = folderFormat())
        applyFormat(ViewFormat::fromString(entry->format));
}

void FolderTab::restoreFormat(const ViewFormat &format, const std::optional<ViewFormat> &own, bool locked) {
    const auto noted = qScopeGuard([this] { noteFormat(); });
    dropFormatFilters();
    useFormatFilter({});
    useFormatColor({});
    m_formatLocked = locked;
    m_formatKey.clear();
    m_ownFormat.reset();
    m_arrivedFormat = own ? *own : format;
    setFormat(m_arrivedFormat);
    if (isFormatLocked()) {
        setFormat(format);
        m_arrivedFormat = format;
        return;
    }
    updateFolderFormat();
    if (!showsFolderFormat()) {
        // One for what's in the folder may be found yet.
        if (own)
            m_restoredFormat = format;
        return;
    }
    // Its own is known here, and so are the changes made to the saved one.
    m_ownFormat = m_arrivedFormat;
    if (own)
        setFormat(format);
}

void FolderTab::lockChanged(bool wasLocked) {
    if (isFormatLocked() != wasLocked) {
        if (isFormatLocked()) {
            // The look it has is its own now, to take along.
            m_formatKey.clear();
            m_ownFormat.reset();
            m_formatFilters = false;
            m_arrivedFormat = format();
        } else {
            updateFolderFormat();
        }
        // Changes made under the lock were the tab's.
        noteFormat();
        emit statusChanged();
    }
}

void FolderTab::setFormatLocked(bool locked) {
    const bool was = isFormatLocked();
    m_formatLocked = locked;
    lockChanged(was);
}

void FolderTab::setSideFormatLocked(bool locked) {
    const bool was = isFormatLocked();
    m_sideFormatLocked = locked;
    lockChanged(was);
}

void FolderTab::showFormatFilters(const ViewFormat &format) {
    // The selection and the cursor stay where they are, unlike when a
    // filter is typed.
    m_applyingFilters = true;
    if (format.filter.isActive()) {
        m_filterBar->showFilter(format.filter);
        m_formatFilters = true;
    }
    if (!format.types.isEmpty()) {
        setTypeFilter(format.types);
        m_formatFilters = true;
    }
    if (format.names.isActive())
        useFormatFilter(format.names);
    useFormatColor(format.tabColor);
    m_applyingFilters = false;
}

void FolderTab::dropFormatFilters() {
    if (!std::exchange(m_formatFilters, false))
        return;
    if (!m_filterBar->isHidden())
        closeFilterBar();
    if (!typeFilter().isEmpty())
        setTypeFilter({});
}

void FolderTab::closeFilterBar() {
    const bool hadFocus = isAncestorOf(QApplication::focusWidget());
    QWidget *focus = QApplication::focusWidget();
    m_filterBar->close();
    // Closing takes the keyboard to the list; if it was elsewhere in
    // another tab or side, it goes back there.
    if (!hadFocus && focus)
        focus->setFocus();
}

int FolderTab::textPercent() const {
    return m_format.textSize > 0 ? m_format.textSize : TextSize::percent();
}

void FolderTab::setOwnTextSize(int percent) {
    if (percent == m_format.textSize)
        return;
    m_format = format(); // keep any column changes made by hand
    m_format.textSize = percent;
    applyTextSize();
    m_format = format();
    emit formatChanged();
}

bool FolderTab::showsHidden() const {
    return m_proxy->globalFilter().showHidden || m_proxy->showsEverything();
}

void FolderTab::setFlat(ViewFormat::Flat flat) {
    if (flat == m_format.flat)
        return;
    m_format = format();
    m_format.flat = flat;
    rememberSelection();
    applyTree();
    applyFlat();
    applyGrouping();
    fitNameColumn();
    updateBanner();
    emit formatChanged();
    emit statusChanged();
}

void FolderTab::applyFlat() {
    const bool flat = m_format.flat != ViewFormat::Flat::Off;
    QHeaderView *header = m_details->header();
    const int location = int(Column::Location);
    if (flat && header->isSectionHidden(location)) {
        // Where each item is, next to its name.
        header->setSectionHidden(location, false);
        header->resizeSection(location, Columns::defaultWidth(Column::Location));
        header->moveSection(header->visualIndex(location), header->visualIndex(int(Column::Name)) + 1);
        m_autoLocation = true;
    } else if (!flat && m_autoLocation) {
        header->setSectionHidden(location, true);
        m_autoLocation = false;
    }
    // Not inside archives: they're listed a folder at a time.
    const ViewFormat::Flat wanted = m_inArchive ? ViewFormat::Flat::Off : m_format.flat;
    if (wanted != m_model->flat())
        m_itemCount = -1;
    m_model->setFlat(wanted, showsHidden());
}

void FolderTab::setViewMode(ViewFormat::Mode mode) {
    if (mode == m_format.mode)
        return;
    m_format = format(); // keep any column changes made by hand
    m_format.mode = mode;
    applyGrouping();
    applyMode();
    emit formatChanged();
}

void FolderTab::applyTextSize() {
    const QFont font = TextSize::font(textPercent());
    if (font == m_details->font())
        return;
    // FMT-05: new widths for a new size everywhere aren't a change made here.
    const bool unchanged = formatToKeep().toString() == m_knownFormat;
    const auto noted = qScopeGuard([this, unchanged] {
        if (unchanged)
            noteFormat();
    });
    // The columns keep their widths in proportion to the text.
    const double ratio = double(QFontMetrics(font).averageCharWidth()) / m_details->fontMetrics().averageCharWidth();
    m_details->setFont(font);
    m_icons->setFont(font);
    m_details->setIconSize(QSize(TextSize::iconSize(16, textPercent()), TextSize::iconSize(16, textPercent())));
    QHeaderView *header = m_details->header();
    const int nameWidth = m_nameWidth >= 0 ? qRound(m_nameWidth * ratio) : -1;
    const bool wideName = m_wideName;
    for (int c = 0; c < header->count(); ++c)
        if (!header->isSectionHidden(c))
            header->resizeSection(c, qRound(header->sectionSize(c) * ratio));
    if (nameWidth >= 0) {
        m_nameWidth = nameWidth;
        m_wideName = wideName;
        fitNameColumn();
    }
    applyMode();
}

void FolderTab::applyLook() {
    m_model->lookChanged();
    applyMode();
    fitNameColumn();
    m_details->viewport()->update();
    m_icons->viewport()->update();
}

void FolderTab::setThumbnailSize(int size) {
    size = qBound(ThumbDelegate::sizes().first(), size, ThumbDelegate::sizes().last());
    if (size == m_format.thumbnailSize)
        return;
    m_format = format(); // keep any column changes made by hand
    m_format.thumbnailSize = size;
    if (m_format.mode == ViewFormat::Mode::Thumbnails)
        applyMode();
    emit formatChanged();
}

QList<RenameDelegate *> FolderTab::delegates() const {
    return {m_plainDelegate, m_detailsDelegate, m_tileDelegate, m_thumbDelegate};
}

QRect FolderTab::tickRect(const QModelIndex &index) const {
    if (!index.isValid() || !RenameDelegate::hasTick(index))
        return {};
    const QAbstractItemView *view = fileView();
    QStyleOptionViewItem option = view == m_details
                                      ? static_cast<FileDragView<FrozenTreeView> *>(m_details)->itemOption()
                                      : static_cast<FileDragView<QListView> *>(m_icons)->itemOption();
    option.rect = view->visualRect(index);
    return static_cast<const RenameDelegate *>(view->itemDelegateForIndex(index))->tickRect(option, index);
}

bool FolderTab::tickAt(QAbstractItemView *view, const QPoint &pos, bool change) {
    if (!ListLook::current().tickBoxes)
        return false;
    const QModelIndex index = view->indexAt(pos).siblingAtColumn(int(Column::Name));
    // A little room round it, as it's small.
    const QRect box = tickRect(index);
    if (box.isEmpty() || !box.adjusted(-3, -4, 3, 4).contains(pos))
        return false;
    if (change) {
        view->setFocus();
        view->selectionModel()->setCurrentIndex(index, QItemSelectionModel::Toggle | QItemSelectionModel::Rows);
        m_ticked = true;
    }
    return true;
}

void FolderTab::updateTip(int row) {
    if (!m_tipIndex.isValid() || !QToolTip::isVisible() || QToolTip::text() != m_tipText ||
        m_proxy->mapToSource(m_tipIndex).row() != row)
        return;
    m_tipText = m_tipIndex.data(Qt::ToolTipRole).toString();
    QToolTip::showText(m_tipAt, m_tipText, fileView()->viewport(), fileView()->visualRect(m_tipIndex));
}

Listing FolderTab::listing(bool onlySelected, int only) const {
    QList<Column> columns;
    if (only >= 0)
        columns << Column(only);
    else
        for (const ViewFormat::ColumnState &c : format().columns)
            columns << c.column;
    Listing listing;
    listing.folder = currentPath();
    listing.when = QDateTime::currentDateTime();
    for (const Column c : std::as_const(columns)) {
        listing.headings << ListLook::current().columnTitle(c);
        listing.right << Columns::rightAligned(c);
    }
    const QItemSelectionModel *model = m_details->selectionModel();
    for (int row = 0; row < m_proxy->rowCount(); ++row) {
        const int at = m_proxy->mapToSource(m_proxy->index(row, 0)).row();
        // Names in full, whatever the list hides of them.
        if (!m_model->entry(at).isItem() || (onlySelected && !model->isRowSelected(row, QModelIndex())))
            continue;
        QStringList cells;
        for (const Column c : std::as_const(columns))
            cells << m_model->text(at, c);
        listing.rows << cells;
    }
    return listing;
}

QString FolderTab::columnsText(bool csv, bool headings, int only, bool noFormulas) const {
    QString text = listing(selectedCount() > 0, only)
                       .toText(csv ? Listing::Format::Csv : Listing::Format::Tabs, headings, false, noFormulas);
    text.chop(1); // the last line's end
    return text;
}

void FolderTab::applyGrouping() {
    // Only Details and Power have room for headings (the user's choice).
    m_proxy->setGrouping(m_format.groupsNow(), m_format.groupColumn(), m_format.groupsReversed, m_format.foldersApart,
                         m_format.onesTogether);
    countItems();
}

void FolderTab::setGrouping(bool on, Column column) {
    if (on && !Grouping::canGroupBy(column))
        return;
    m_format = format();
    m_format.grouped = on;
    if (on)
        m_format.groupBy = column;
    rememberSelection();
    applyGrouping();
    emit formatChanged();
}

void FolderTab::setGroupOptions(bool reversed, bool foldersApart, bool onesTogether) {
    m_format = format();
    m_format.groupsReversed = reversed;
    m_format.foldersApart = foldersApart;
    m_format.onesTogether = onesTogether;
    applyGrouping();
    emit formatChanged();
}

QString FolderTab::groupIdAt(const QModelIndex &index) const {
    if (!index.isValid() || index.model() != m_proxy)
        return {};
    const FileEntry &e = m_model->entry(m_proxy->mapToSource(index).row());
    return e.isGroup ? e.group.id : QString();
}

bool FolderTab::toggleGroupAt(const QModelIndex &index) {
    const QString id = groupIdAt(index);
    if (id.isEmpty())
        return false;
    const QPersistentModelIndex heading(index.siblingAtColumn(0));
    m_proxy->setCollapsed(id, !m_proxy->isCollapsed(id));
    // The cursor stays on the heading.
    if (heading.isValid()) {
        fileView()->selectionModel()->setCurrentIndex(heading, QItemSelectionModel::NoUpdate);
        fileView()->scrollTo(heading);
    }
    countItems();
    return true;
}

void FolderTab::collapseAllGroups(bool collapse) {
    const QStringList ids = collapse ? m_proxy->groupIds() : QStringList();
    m_proxy->setCollapsedGroups(QSet<QString>(ids.cbegin(), ids.cend()));
    countItems();
}

bool FolderTab::foldersOpenInPlace() const {
    return ListLook::current().folderArrows && m_format.isDetailed() && m_format.flat == ViewFormat::Flat::Off &&
           !m_model->isInArchive();
}

void FolderTab::applyTree() {
    if (!foldersOpenInPlace() && m_model->hasExpanded())
        m_model->collapseAll();
}

void FolderTab::openInPlace(const QString &name, bool allLevels) {
    if (foldersOpenInPlace())
        m_model->expand(name, allLevels);
}

void FolderTab::closeInPlace(const QString &name) {
    // The cursor, if it was inside, goes to the folder.
    const QModelIndex current = fileView()->currentIndex();
    const bool inside = current.isValid() && current.model() == m_proxy &&
                        m_model->entry(m_proxy->mapToSource(current).row()).name.startsWith(name + '/');
    m_model->collapse(name);
    if (inside) {
        const QModelIndex folder = m_proxy->mapFromSource(m_model->index(m_model->rowOf(name), 0));
        if (folder.isValid())
            fileView()->setCurrentIndex(folder);
    }
    countItems();
}

bool FolderTab::toggleArrowAt(const QPoint &point, Qt::KeyboardModifiers modifiers) {
    if (!foldersOpenInPlace())
        return false;
    const QModelIndex index = m_details->indexAt(point);
    if (!index.isValid() || index.column() != int(Column::Name))
        return false;
    QStyleOptionViewItem option;
    option.initFrom(m_details);
    option.widget = m_details;
    option.font = m_details->font();
    option.fontMetrics = QFontMetrics(option.font);
    option.rect = m_details->visualRect(index);
    if (!m_detailsDelegate->arrowRect(option, index).contains(point))
        return false;
    // A double-click on the arrow does nothing more.
    if (modifiers == Qt::KeyboardModifiers(-1))
        return true;
    const QString name = m_model->entry(m_proxy->mapToSource(index).row()).name;
    if (m_model->isExpanded(name) && !(modifiers & Qt::AltModifier))
        closeInPlace(name);
    else
        openInPlace(name, modifiers & Qt::AltModifier);
    return true;
}

void FolderTab::applyMode() {
    const bool hadFocus = m_views->isAncestorOf(QApplication::focusWidget());
    const QModelIndex current = fileView()->currentIndex();
    const QFontMetrics metrics = m_icons->fontMetrics();
    const int line = metrics.height();
    const int small = TextSize::iconSize(16, textPercent());
    const int thumb = m_format.thumbnailSize;
    const bool names = ListLook::current().thumbNames;
    m_model->setThumbnailSize(m_format.mode == ViewFormat::Mode::Thumbnails ? thumb : 0, devicePixelRatioF());
    m_thumbDelegate->setThumbnailSize(thumb);
    m_details->setAlternatingRowColors(ListLook::current().shadeRows);
    m_details->setAllColumnsShowFocus(ListLook::current().fullRow);
    m_icons->setItemDelegate(m_format.mode == ViewFormat::Mode::Tiles ? static_cast<QStyledItemDelegate *>(m_tileDelegate)
                             : m_format.mode == ViewFormat::Mode::Thumbnails ? m_thumbDelegate
                                                                             : m_plainDelegate);
    m_plainDelegate->setMaximumWidth(0);
    switch (m_format.mode) {
    case ViewFormat::Mode::Details:
    case ViewFormat::Mode::Power:
        // Power mode selects by clicking, without holding Ctrl.
        m_details->setSelectionMode(buildsSelection() ? QAbstractItemView::MultiSelection : QAbstractItemView::ExtendedSelection);
        m_views->setCurrentWidget(m_details);
        break;
    case ViewFormat::Mode::LargeIcons:
        m_icons->setViewMode(QListView::IconMode);
        // List mode's downward flow would otherwise stay.
        m_icons->setFlow(QListView::LeftToRight);
        m_icons->setWrapping(true);
        m_icons->setIconSize(QSize(48, 48));
        m_icons->setGridSize(QSize(qMax(104, metrics.averageCharWidth() * 17), 48 + line * 2 + 24));
        m_icons->setWordWrap(true);
        break;
    case ViewFormat::Mode::Thumbnails:
        m_icons->setViewMode(QListView::IconMode);
        // List mode's downward flow would otherwise stay.
        m_icons->setFlow(QListView::LeftToRight);
        m_icons->setWrapping(true);
        m_icons->setIconSize(QSize(thumb, thumb));
        m_icons->setGridSize(ThumbDelegate::cell(thumb, metrics, names));
        m_icons->setWordWrap(true);
        break;
    case ViewFormat::Mode::SmallIcons:
    case ViewFormat::Mode::List:
    case ViewFormat::Mode::Tiles: {
        const bool tiles = m_format.mode == ViewFormat::Mode::Tiles;
        m_icons->setViewMode(QListView::ListMode);
        // Small icons run across in rows; List runs down in columns.
        m_icons->setFlow(m_format.mode == ViewFormat::Mode::List ? QListView::TopToBottom : QListView::LeftToRight);
        m_icons->setWrapping(true);
        m_icons->setWordWrap(false);
        m_plainDelegate->setMaximumWidth(metrics.averageCharWidth() * 25);
        m_icons->setIconSize(tiles ? QSize(TileDelegate::kIconSize, TileDelegate::kIconSize) : QSize(small, small));
        m_icons->setGridSize(tiles ? TileDelegate::tileSize(metrics)
                                   : QSize(metrics.averageCharWidth() * 26, qMax(small + 4, line + 6)));
        break;
    }
    case ViewFormat::Mode::Count:
        break;
    }
    if (!m_format.isDetailed()) {
        // Each label needs its own size; with uniform sizes every name is cut
        // to the first one's width. Tiles really are all one size.
        m_icons->setUniformItemSizes(m_format.mode == ViewFormat::Mode::Tiles);
        m_icons->setSelectionMode(QAbstractItemView::ExtendedSelection);
        m_views->setCurrentWidget(m_icons);
        // Qt keeps its own grid until the layout is redone.
        m_icons->doItemsLayout();
    }
    updateMouse();
    setFocusProxy(fileView());
    updateMatches();
    if (current.isValid()) {
        // The selection stays as it is.
        fileView()->selectionModel()->setCurrentIndex(current, QItemSelectionModel::NoUpdate);
        fileView()->scrollTo(current);
    }
    if (hadFocus)
        fileView()->setFocus();
    applyTree();
}

void FolderTab::setColumnVisible(Column column, bool visible) {
    if (column == Column::Name)
        return;
    QHeaderView *header = m_details->header();
    if (visible && header->isSectionHidden(int(column)) && header->sectionSize(int(column)) < 20)
        header->resizeSection(int(column), ListLook::current().columnWidth(column));
    header->setSectionHidden(int(column), !visible);
    // Chosen by hand, it stays when Flat View goes.
    if (column == Column::Location)
        m_autoLocation = false;
    fitNameColumn();
    m_format = format();
    emit formatChanged();
}

void FolderTab::sortBy(Column column, bool reverse) {
    // SORT-06: sorting puts new items in their places.
    m_model->forgetArrivals();
    m_format.sortColumn = column;
    m_format.reverse = reverse;
    m_format.ownOrder = false;
    applySort();
    emit formatChanged();
}

void FolderTab::setReverse(bool reverse) {
    m_model->forgetArrivals();
    m_format.reverse = reverse;
    applySort();
    emit formatChanged();
}

void FolderTab::applySort() {
    const Qt::SortOrder order = m_format.reverse ? Qt::DescendingOrder : Qt::AscendingOrder;
    if (m_format.ownOrder) {
        QStringList names = OwnOrder::load(m_path);
        // None yet: the order the list is in now, so nothing moves.
        if (names.isEmpty()) {
            names = shownOrder();
            if (m_format.reverse)
                std::reverse(names.begin(), names.end());
        }
        m_proxy->setOwnOrder(names);
    } else if (m_proxy->hasOwnOrder()) {
        m_proxy->setOwnOrder({});
    }
    m_proxy->sort(int(m_format.sortColumn), order);
    m_details->header()->setSortIndicator(m_format.ownOrder ? -1 : int(m_format.sortColumn), order);
}

QStringList FolderTab::shownOrder() const {
    QStringList names;
    for (int row = 0; row < m_proxy->rowCount(); ++row) {
        const FileEntry &e = m_model->entry(m_proxy->mapToSource(m_proxy->index(row, 0)).row());
        if (e.isItem() && !e.isParent && (m_model->isFlat() || !e.name.contains('/')))
            names << e.name;
    }
    return names;
}

void FolderTab::setOwnOrder(bool on) {
    if (on == m_format.ownOrder)
        return;
    m_model->forgetArrivals();
    m_format.ownOrder = on;
    applySort();
    emit formatChanged();
}

void FolderTab::putInOrder(const QStringList &paths, const QString &target, bool after) {
    QStringList shown = shownOrder();
    QStringList moving;
    for (const QString &path : paths)
        if (const QString name = itemName(path); shown.contains(name))
            moving << name;
    if (moving.isEmpty())
        return;
    // In the order they're shown, whatever order they were picked in.
    std::sort(moving.begin(), moving.end(),
              [&shown](const QString &a, const QString &b) { return shown.indexOf(a) < shown.indexOf(b); });
    const QString targetName = target.isEmpty() ? QString() : itemName(target);
    // Every item, as shown top to bottom: the saved order first, so items
    // hidden by a filter keep their places.
    QStringList order;
    for (const QString &name : OwnOrder::load(m_path))
        if (m_model->rowOf(name) >= 0)
            order << name;
    if (m_format.reverse)
        std::reverse(order.begin(), order.end());
    for (const QString &name : std::as_const(shown))
        if (!order.contains(name))
            order << name;
    order = OwnOrder::moved(order, moving, QString());
    for (const QString &name : std::as_const(moving))
        order.removeAll(name);
    qsizetype at = targetName.isEmpty() || moving.contains(targetName) ? -1 : order.indexOf(targetName);
    if (at < 0)
        at = order.size();
    else if (after)
        ++at;
    for (const QString &name : std::as_const(moving))
        order.insert(at++, name);
    if (m_format.reverse)
        std::reverse(order.begin(), order.end());
    OwnOrder::save(m_path, order);
    m_format.ownOrder = true;
    rememberSelection();
    applySort();
    emit formatChanged();
}

void FolderTab::moveSelectedInOrder(int step) {
    const QStringList shown = shownOrder();
    QStringList selected;
    for (const auto &item : selectedItems())
        selected << item.first;
    QList<qsizetype> at;
    for (const QString &name : selected)
        if (const qsizetype i = shown.indexOf(name); i >= 0)
            at << i;
    if (at.isEmpty())
        return;
    std::sort(at.begin(), at.end());
    // Past the next item that isn't moving.
    qsizetype target = step < 0 ? at.first() - 1 : at.last() + 1;
    while (target >= 0 && target < shown.size() && selected.contains(shown.at(target)))
        target += step;
    if (target < 0 || target >= shown.size())
        return;
    const QString base = m_path.endsWith('/') ? m_path : m_path + '/';
    QStringList paths;
    for (const qsizetype i : std::as_const(at))
        paths << base + shown.at(i);
    putInOrder(paths, base + shown.at(target), step > 0);
}

void FolderTab::forgetOwnOrder() {
    OwnOrder::save(m_path, {});
    m_format.ownOrder = false;
    applySort();
    emit formatChanged();
}

void FolderTab::sortByHeading(Column column) {
    if (column == m_format.sortColumn)
        sortBy(column, !m_format.reverse);
    else
        sortBy(column, ListLook::current().startsReversed(column));
}

void FolderTab::setFolderOrder(ViewFormat::FolderOrder order) {
    m_format.folderOrder = order;
    m_proxy->setFolderOrder(order);
    emit formatChanged();
}

void FolderTab::sizeColumnsToFit() {
    for (int c = 0; c < Columns::count(); ++c)
        if (!m_details->header()->isSectionHidden(c))
            m_details->resizeColumnToContents(c);
}

void FolderTab::setSortOptions(const FileModel::SortOptions &options, bool foldersAlphabetical) {
    m_model->setSortOptions(options);
    m_proxy->setKeepFoldersAlphabetical(foldersAlphabetical);
    m_proxy->resort();
}

void FolderTab::fillColumnsMenu(QMenu *menu, int clicked) {
    QHeaderView *header = m_details->header();
    for (int c = 0; c < Columns::count(); ++c) {
        QAction *a = menu->addAction(Columns::title(Column(c)));
        a->setCheckable(true);
        a->setChecked(!header->isSectionHidden(c));
        a->setEnabled(Column(c) != Column::Name);
        connect(a, &QAction::triggered, this, [this, c](bool on) { setColumnVisible(Column(c), on); });
    }
    menu->addSeparator();
    if (clicked >= 0) {
        connect(menu->addAction(tr("Size Column to Fit")), &QAction::triggered, this,
                [this, clicked] { m_details->resizeColumnToContents(clicked); });
        connect(menu->addAction(tr("Copy This Column")), &QAction::triggered, this,
                [this, clicked] { emit copyColumnRequested(clicked); });
    }
    connect(menu->addAction(tr("Size All Columns to Fit")), &QAction::triggered, this, &FolderTab::sizeColumnsToFit);
    menu->addSeparator();
    connect(menu->addAction(tr("Column Appearance…")), &QAction::triggered, this,
            [this, clicked] { emit columnLooksRequested(clicked); });
    QAction *graphs = menu->addAction(tr("Graphs Behind Sizes and Dates"));
    graphs->setCheckable(true);
    graphs->setChecked(ListLook::current().graphs);
    connect(graphs, &QAction::triggered, this, &FolderTab::graphsRequested);
}

void FolderTab::showHeaderMenu(const QPoint &pos) {
    QHeaderView *header = m_details->header();
    // VIEW-25: over the frozen Name heading, it's that one.
    const auto *frozen = qobject_cast<const FrozenHeader *>(header);
    const int clicked = frozen && pos.x() < frozen->frozenWidth() ? header->logicalIndex(0) : header->logicalIndexAt(pos);
    QMenu menu(this);
    fillColumnsMenu(&menu, clicked);
    menu.exec(header->mapToGlobal(pos));
}

QStringList FolderTab::selectedPaths() const {
    QModelIndexList rows = m_details->selectionModel()->selectedRows(0);
    std::sort(rows.begin(), rows.end(), [](const QModelIndex &a, const QModelIndex &b) { return a.row() < b.row(); });
    QStringList paths;
    for (const QModelIndex &index : rows)
        paths << pathAt(index);
    return paths;
}

QStringList FolderTab::selectedNames() const {
    QStringList names;
    for (const QModelIndex &index : m_details->selectionModel()->selectedRows(0))
        names << index.data(FileModel::NameRole).toString();
    return names;
}

QStringList FolderTab::selectedFilePaths() const {
    QModelIndexList rows = m_details->selectionModel()->selectedRows(0);
    std::sort(rows.begin(), rows.end(), [](const QModelIndex &a, const QModelIndex &b) { return a.row() < b.row(); });
    QStringList paths;
    for (const QModelIndex &index : rows)
        if (!isFolderAt(index) && !m_model->entry(m_proxy->mapToSource(index).row()).isParent)
            paths << pathAt(index);
    return paths;
}

QStringList FolderTab::picturePaths(bool selectedOnly) const {
    const QItemSelectionModel *selection = m_details->selectionModel();
    QStringList paths;
    for (int row = 0; row < m_proxy->rowCount(); ++row) {
        if (selectedOnly && !selection->isRowSelected(row, QModelIndex()))
            continue;
        const QModelIndex index = m_proxy->index(row, 0);
        const FileEntry &entry = m_model->entry(m_proxy->mapToSource(index).row());
        const QString path = pathAt(index);
        if (!entry.isDir && ImageViewer::isPicture(path, entry.mimeName))
            paths << path;
    }
    return paths;
}

QStringList FolderTab::soundPaths(bool selectedOnly) const {
    const QItemSelectionModel *selection = m_details->selectionModel();
    QStringList paths;
    for (int row = 0; row < m_proxy->rowCount(); ++row) {
        if (selectedOnly && !selection->isRowSelected(row, QModelIndex()))
            continue;
        const QModelIndex index = m_proxy->index(row, 0);
        const FileEntry &entry = m_model->entry(m_proxy->mapToSource(index).row());
        const QString path = pathAt(index);
        if (!entry.isDir && SoundPlayer::isSound(entry.mimeName))
            paths << path;
    }
    return paths;
}

QString FolderTab::previewPath() const {
    const QItemSelectionModel *model = m_details->selectionModel();
    const QModelIndex current = model->currentIndex();
    if (current.isValid() && model->isRowSelected(current.row(), QModelIndex()))
        return pathAt(current);
    const QStringList selected = selectedPaths();
    return selected.isEmpty() ? QString() : selected.first();
}

bool FolderTab::stepSelection(int delta) {
    QAbstractItemView *view = fileView();
    const int rows = m_proxy->rowCount();
    if (rows == 0)
        return false;
    const QModelIndex current = view->currentIndex();
    const int row = current.isValid() ? current.row() + delta : (delta > 0 ? 0 : rows - 1);
    if (row < 0 || row >= rows)
        return false;
    const QModelIndex index = m_proxy->index(row, 0);
    view->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    view->scrollTo(index);
    return true;
}

int FolderTab::selectedCount() const {
    return int(m_details->selectionModel()->selectedRows(0).size());
}

void FolderTab::setSelection(const std::function<bool(int, bool)> &wanted) {
    QItemSelectionModel *model = m_details->selectionModel();
    const int rows = m_proxy->rowCount();
    const int lastColumn = m_proxy->columnCount() - 1;
    // Runs of neighbouring rows become one range, which keeps selecting
    // thousands of items quick.
    QItemSelection selection;
    int start = -1;
    for (int row = 0; row <= rows; ++row) {
        const bool want = row < rows && wanted(row, model->isRowSelected(row, QModelIndex()));
        if (want && start < 0)
            start = row;
        if (!want && start >= 0) {
            selection.select(m_proxy->index(start, 0), m_proxy->index(row - 1, lastColumn));
            start = -1;
        }
    }
    model->select(selection, QItemSelectionModel::ClearAndSelect);
    // Put the cursor on the first selected item, without moving the
    // selection, so the keyboard carries on from there.
    if (!selection.isEmpty())
        model->setCurrentIndex(selection.first().topLeft(), QItemSelectionModel::NoUpdate);
}

QString FolderTab::itemName(const QString &path) const {
    const QString base = m_path.endsWith('/') ? m_path : m_path + '/';
    return path.startsWith(base) ? path.mid(base.size()) : QFileInfo(path).fileName();
}

void FolderTab::rememberSelection() {
    const QStringList paths = selectedPaths();
    if (paths.isEmpty())
        return;
    m_previousFolder = m_path;
    m_previousSelection.clear();
    for (const QString &path : paths)
        m_previousSelection << itemName(path);
}

int FolderTab::selectPaths(const QSet<QString> &paths) {
    int found = 0;
    setSelection([this, &paths, &found](int row, bool) {
        const bool wanted = paths.contains(pathAt(m_proxy->index(row, 0)));
        found += wanted;
        return wanted;
    });
    return found;
}

void FolderTab::selectNames(const QStringList &names) {
    const QSet<QString> wanted(names.begin(), names.end());
    setSelection([this, &wanted](int row, bool) {
        return wanted.contains(m_model->entry(m_proxy->mapToSource(m_proxy->index(row, 0)).row()).name);
    });
}

void FolderTab::selectAll() {
    rememberSelection();
    setSelection([](int, bool) { return true; });
}

void FolderTab::selectFiles() {
    rememberSelection();
    setSelection([this](int row, bool) { return !isFolderAt(m_proxy->index(row, 0)); });
}

void FolderTab::selectFolders() {
    rememberSelection();
    setSelection([this](int row, bool) { return isFolderAt(m_proxy->index(row, 0)); });
}

void FolderTab::selectNone() {
    rememberSelection();
    m_details->selectionModel()->clearSelection();
}

void FolderTab::invertSelection() {
    rememberSelection();
    setSelection([](int, bool selected) { return !selected; });
}

bool FolderTab::reselectPrevious() {
    if (m_previousFolder != m_path || m_previousSelection.isEmpty())
        return false;
    const QStringList names = m_previousSelection;
    rememberSelection();
    selectNames(names);
    return true;
}

bool FolderTab::goToSelected(SelectedItem which) {
    QAbstractItemView *view = fileView();
    QItemSelectionModel *model = view->selectionModel();
    QList<int> rows;
    for (const QItemSelectionRange &range : model->selection())
        for (int row = range.top(); row <= range.bottom(); ++row)
            rows << row;
    if (rows.isEmpty())
        return false;
    // In the order of the list; ranges come in the order they were made,
    // one for each cell in some modes.
    std::sort(rows.begin(), rows.end());
    const int at = model->currentIndex().row(); // -1 without a cursor
    int row = rows.first();
    switch (which) {
    case SelectedItem::First: break;
    case SelectedItem::Last: row = rows.last(); break;
    case SelectedItem::Next: {
        const auto next = std::upper_bound(rows.cbegin(), rows.cend(), at);
        if (next != rows.cend())
            row = *next;
        break;
    }
    case SelectedItem::Previous: {
        const auto here = std::lower_bound(rows.cbegin(), rows.cend(), at);
        row = here == rows.cbegin() ? rows.last() : *std::prev(here);
        break;
    }
    }
    const QModelIndex index = m_proxy->index(row, 0);
    model->setCurrentIndex(index, QItemSelectionModel::NoUpdate);
    view->scrollTo(index);
    return true;
}

int FolderTab::selectMatching(const SelectPattern &pattern) {
    if (!pattern.error().isEmpty())
        return 0;
    rememberSelection();
    int matched = 0;
    setSelection([this, &pattern, &matched](int row, bool selected) {
        const FileEntry &entry = m_model->entry(m_proxy->mapToSource(m_proxy->index(row, 0)).row());
        const bool match = entry.isItem() && pattern.applies(entry.isDir) && pattern.matches(entry.leaf());
        matched += match;
        switch (pattern.action) {
        case SelectPattern::Action::Select: return selected || match;
        case SelectPattern::Action::Deselect: return selected && !match;
        case SelectPattern::Action::SelectOnly: return match;
        }
        return selected;
    });
    return matched;
}

int FolderTab::selectExtreme(Extreme which) {
    const bool bySize = which == Extreme::Largest || which == Extreme::Smallest;
    const bool most = which == Extreme::Newest || which == Extreme::Largest;
    const auto entryAt = [this](int row) -> const FileEntry & {
        return m_model->entry(m_proxy->mapToSource(m_proxy->index(row, 0)).row());
    };
    QSet<QString> best;
    for (const bool folders : {false, true}) {
        qint64 value = 0;
        for (int row = 0; row < m_proxy->rowCount(); ++row) {
            const FileEntry &e = entryAt(row);
            if (!e.isItem() || e.isDir != folders)
                continue;
            // A folder's size is known once it has been added up.
            const qint64 size = e.isDir ? m_model->folderSize(e.name) : e.size;
            if (bySize ? size < 0 : !e.modified.isValid())
                continue;
            const qint64 mine = bySize ? size : e.modified.toMSecsSinceEpoch();
            if (best.isEmpty() || (most ? mine > value : mine < value)) {
                best = {e.name};
                value = mine;
            } else if (mine == value) {
                best.insert(e.name);
            }
        }
        if (!best.isEmpty())
            break;
    }
    if (best.isEmpty())
        return 0;
    rememberSelection();
    setSelection([&](int row, bool) { return best.contains(entryAt(row).name) && entryAt(row).isItem(); });
    fileView()->scrollTo(fileView()->currentIndex());
    return int(best.size());
}

int FolderTab::selectSimilar(Similar how) {
    const Column column = m_format.sortColumn;
    const auto valueOf = [this, how, column](int row) -> QString {
        const int at = m_proxy->mapToSource(m_proxy->index(row, 0)).row();
        const FileEntry &e = m_model->entry(at);
        // Folders are only ever like folders.
        const QString kind = e.isDir ? QStringLiteral("/") : QStringLiteral(".");
        switch (how) {
        case Similar::Extension: return kind + e.extension().toLower();
        case Similar::Type: return kind + e.mimeName;
        case Similar::Sorted: break;
        }
        switch (column) {
        case Column::Name: return (e.isDir ? e.leaf() : e.baseName()).toLower();
        case Column::Modified: return e.modified.date().toString(Qt::ISODate);
        case Column::Created: return e.created.date().toString(Qt::ISODate);
        case Column::Accessed: return e.accessed.date().toString(Qt::ISODate);
        case Column::Added: return e.added.date().toString(Qt::ISODate);
        case Column::Size: return e.isDir ? "/" + m_model->text(at, column) : QString::number(e.size);
        default: return m_model->text(at, column);
        }
    };
    QSet<QString> wanted;
    const QItemSelectionModel *model = m_details->selectionModel();
    for (int row = 0; row < m_proxy->rowCount(); ++row)
        if (model->isRowSelected(row, QModelIndex()))
            wanted.insert(valueOf(row));
    if (wanted.isEmpty())
        return 0;
    rememberSelection();
    int matched = 0;
    setSelection([&](int row, bool selected) {
        const bool parent = !m_model->entry(m_proxy->mapToSource(m_proxy->index(row, 0)).row()).isItem();
        const bool match = !parent && (selected || wanted.contains(valueOf(row)));
        matched += match;
        return match;
    });
    return matched;
}

bool FolderTab::showsEverything() const {
    return m_proxy->showsEverything();
}

void FolderTab::setShowEverything(bool on) {
    if (on == showsEverything())
        return;
    // A filter being typed is one of the things set aside.
    if (on && !m_filterBar->isHidden())
        m_filterBar->close();
    m_proxy->setShowEverything(on);
    // Flat View looks into hidden folders now, or stops.
    applyFlat();
    countItems();
    updateBanner();
    emit statusChanged();
}

void FolderTab::hideSelected(bool selected) {
    QStringList names;
    const QItemSelectionModel *model = m_details->selectionModel();
    if (!model->hasSelection())
        return;
    for (int row = 0; row < m_proxy->rowCount(); ++row) {
        const FileEntry &e = m_model->entry(m_proxy->mapToSource(m_proxy->index(row, 0)).row());
        if (!e.isParent && model->isRowSelected(row, QModelIndex()) == selected)
            names << e.name;
    }
    hideNames(names);
}

void FolderTab::hideNames(const QStringList &names) {
    if (names.isEmpty())
        return;
    rememberSelection();
    // Hiding something more while everything shows would do nothing.
    m_proxy->setShowEverything(false);
    m_proxy->setHiddenNames(m_proxy->hiddenNames() + QSet<QString>(names.cbegin(), names.cend()));
    countItems();
    updateBanner();
    emit statusChanged();
}

QStringList FolderTab::typeFilter() const {
    return m_proxy->typeFilter();
}

void FolderTab::setTypeFilter(const QStringList &types) {
    if (!types.isEmpty())
        m_proxy->setShowEverything(false);
    m_proxy->setTypeFilter(types);
    countItems();
    updateBanner();
    emit statusChanged();
}

void FolderTab::unhide() {
    m_proxy->setHiddenNames({});
    // For now; the format still has them.
    m_proxy->setFormatFilter({});
    setTypeFilter({});
}

void FolderTab::updateBanner() {
    QStringList says;
    QString button;
    if (m_proxy->showsEverything()) {
        says << tr("Everything shows in this tab, hidden files too: its filters are off.");
        button = tr("Turn Filters On");
        m_bannerAction = BannerAction::FiltersOn;
    } else {
        const QStringList types = m_proxy->typeFilter();
        if (!types.isEmpty()) {
            QStringList titles, labels;
            for (const QString &type : types) {
                if (type.startsWith(QLatin1String("label:")))
                    labels << (type.size() > 6 ? Labels::nameNow(type.mid(6)) : tr("any label"));
                else if (!type.startsWith(QLatin1String("ext:")))
                    titles << FileTypes::title(type.mid(5));
                else
                    titles << (type.size() > 4 ? "." + type.mid(4) : tr("No extension"));
            }
            if (!labels.isEmpty())
                says << tr("Showing only items with these labels: %1.").arg(labels.join(", "));
            if (!titles.isEmpty())
                says << tr("Showing only these files: %1.").arg(titles.join(", "));
        }
        int hidden = 0;
        for (const QString &name : m_proxy->hiddenNames())
            hidden += m_model->rowOf(name) >= 0;
        if (hidden)
            says << tr("You've hidden %n items here.", "", hidden);
        if (m_leftOut)
            says << tr("This format's filters leave out %n items.", "", m_leftOut);
        button = tr("Show All");
        m_bannerAction = BannerAction::ShowAll;
    }
    // VIEW-14: so it's clear why the list is so long, and how to stop.
    if (m_model->isFlat()) {
        QStringList flat{tr("Flat View: what's in the sub-folders shows here too.")};
        if (m_model->flatStopped())
            flat << tr("It stopped at %L1 items, so not everything is listed.").arg(FileModel::flatLimit());
        if (m_model->unreadFolders() > 0)
            flat << tr("%n folders couldn't be read.", "", m_model->unreadFolders());
        if (says.isEmpty()) {
            button = tr("Turn Off Flat View");
            m_bannerAction = BannerAction::FlatOff;
        }
        says = flat + says;
    }
    m_bannerText->setText(says.join(' '));
    m_bannerButton->setText(button);
    m_banner->setVisible(!says.isEmpty());
}

QString FolderTab::bannerText() const {
    return m_banner->isHidden() ? QString() : m_bannerText->text();
}

QString FolderTab::nameAfterSelection() const {
    QItemSelectionModel *model = m_details->selectionModel();
    const int rows = m_proxy->rowCount();
    int last = -1, first = -1;
    for (int row = 0; row < rows; ++row)
        if (model->isRowSelected(row, QModelIndex())) {
            last = row;
            if (first < 0)
                first = row;
        }
    if (last < 0)
        return {};
    for (int row = last + 1; row < rows; ++row)
        if (!model->isRowSelected(row, QModelIndex()))
            return nameAt(row);
    for (int row = first - 1; row >= 0; --row)
        if (!model->isRowSelected(row, QModelIndex()))
            return nameAt(row);
    return {};
}

void FolderTab::showItem(const QString &path) {
    QModelIndex index;
    for (int row = 0; row < m_proxy->rowCount() && !index.isValid(); ++row)
        if (const QModelIndex at = m_proxy->index(row, 0); pathAt(at) == path)
            index = at;
    if (!index.isValid() || path == previewPath())
        return;
    QItemSelectionModel *selection = fileView()->selectionModel();
    selection->setCurrentIndex(index, selection->isRowSelected(index.row(), QModelIndex())
                                          ? QItemSelectionModel::NoUpdate
                                          : QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    fileView()->scrollTo(index);
}

void FolderTab::focusName(const QString &name) {
    const int row = m_model->rowOf(name);
    if (row < 0)
        return;
    const QModelIndex index = m_proxy->mapFromSource(m_model->index(row, 0));
    if (!index.isValid())
        return; // hidden
    fileView()->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    fileView()->scrollTo(index);
}

void FolderTab::startRename() {
    // Renaming it again later doesn't open it.
    m_openAfterRename.clear();
    if (refuseIfReadOnly())
        return;
    QModelIndex index = fileView()->currentIndex();
    if (!index.isValid()) {
        const QModelIndexList rows = m_details->selectionModel()->selectedRows(0);
        if (rows.isEmpty()) {
            setError(tr("Highlight an item to rename it."));
            return;
        }
        index = rows.first();
    }
    index = index.siblingAtColumn(int(Column::Name));
    fileView()->scrollTo(index);
    fileView()->setFocus();
    fileView()->edit(index);
}

void FolderTab::setRenameSelection(RenameDelegate::Selection selection) {
    for (RenameDelegate *delegate : delegates())
        delegate->setSelection(selection);
}

QString FolderTab::renameOnDisk(const QString &folder, const QString &oldName, const QString &newName) {
    if (newName.isEmpty())
        return tr("A name can't be empty.");
    if (newName.contains('/'))
        return tr("A name can't contain /.");
    if (newName == "." || newName == "..")
        return tr("%1 can't be used as a name.").arg(newName);
    if (newName == oldName)
        return {};
    const QByteArray from = QFile::encodeName(folder + '/' + oldName);
    const QByteArray to = QFile::encodeName(folder + '/' + newName);
    // Never over an existing item. renameat2 checks and renames in one
    // step; filesystems without it get a check first.
    if (::renameat2(AT_FDCWD, from.constData(), AT_FDCWD, to.constData(), RENAME_NOREPLACE) == 0)
        return {};
    int error = errno;
    if (error == EINVAL || error == ENOSYS || error == EEXIST) {
        struct stat a {}, b {};
        const bool taken = ::lstat(to.constData(), &b) == 0;
        // On a filesystem that ignores case, "Photo" and "photo" are the
        // same file, and changing the case is allowed. Two hard links to one
        // file can look like that too, and have two names.
        const bool same = taken && newName.compare(oldName, Qt::CaseInsensitive) == 0 && ::lstat(from.constData(), &a) == 0 &&
                          a.st_ino == b.st_ino && a.st_dev == b.st_dev && (S_ISDIR(a.st_mode) || a.st_nlink == 1);
        if (taken && !same)
            return tr("%1 already exists.").arg(newName);
        // Straight from one to the other, the system finds they're the same
        // and does nothing.
        const QByteArray aside = QFile::encodeName(folder + "/.cargohatch-rename-" + QUuid::createUuid().toString(QUuid::Id128).left(12));
        if (::rename(from.constData(), same ? aside.constData() : to.constData()) == 0) {
            if (!same || ::rename(aside.constData(), to.constData()) == 0)
                return {};
            error = errno;
            ::rename(aside.constData(), from.constData());
        } else {
            error = errno;
        }
    }
    if (error == EEXIST)
        return tr("%1 already exists.").arg(newName);
    return tr("Couldn't rename %1: %2").arg(oldName, QString::fromLocal8Bit(std::strerror(error)));
}

bool FolderTab::renameItem(const QString &oldName, const QString &rawNewName) {
    QString newName = rawNewName.trimmed();
    // FCMD-02: a new file opens once its name is confirmed. After the
    // editor has closed, so the program comes up over a settled list.
    const bool openIt = !m_openAfterRename.isEmpty() && oldName == m_openAfterRename;
    auto openNamed = [this](const QString &name) {
        QTimer::singleShot(0, this, [this, name] { openName(name); });
    };
    if (m_inArchive) {
        QString error;
        if (newName.isEmpty())
            error = tr("A name can't be empty.");
        else if (newName.contains('/'))
            error = tr("A name can't contain /.");
        else if (newName == "." || newName == "..")
            error = tr("%1 can't be used as a name.").arg(newName);
        else if (newName != oldName && m_model->rowOf(newName) >= 0)
            error = tr("%1 already exists.").arg(newName);
        if (!error.isEmpty()) {
            setError(error);
            return false;
        }
        if (openIt)
            m_openAfterRename.clear();
        if (newName != oldName) {
            emit archiveRenameRequested({qMakePair(oldName, newName)});
            if (openIt)
                m_openWhenListed = newName;
        } else if (openIt) {
            openNamed(oldName);
        }
        return true;
    }
    // VIEW-14: in Flat View, inside the item's own sub-folder.
    const int slash = int(oldName.lastIndexOf('/'));
    const QString sub = slash < 0 ? QString() : oldName.left(slash + 1);
    const QString newOwn = sub.isEmpty() || !newName.startsWith(sub) ? newName : newName.mid(sub.size());
    const QString in = sub.isEmpty() ? m_path : m_path + '/' + sub.chopped(1);
    QString error = renameOnDisk(in, oldName.mid(sub.size()), newOwn);
    if (!error.isEmpty() && FolderTab::renameNumbers() && !newOwn.isEmpty() && !newOwn.contains('/') && newOwn != "." && newOwn != "..") {
        // REN-14: the next number that's free. Only a taken name is tried
        // again, and each try is a rename that never goes over anything.
        const auto taken = [&in](const QString &name) { return QFileInfo::exists(in + '/' + name) || QFileInfo(in + '/' + name).isSymLink(); };
        const int row = m_model->rowOf(oldName);
        const int dot = row >= 0 && m_model->entry(row).isDir ? -1 : RenameDelegate::extensionStart(newOwn);
        const QString stem = dot >= 0 ? newOwn.left(dot) : newOwn, extension = dot >= 0 ? newOwn.mid(dot) : QString();
        QString candidate = newOwn;
        for (int n = 2; !error.isEmpty() && n < 10000 && taken(candidate); ++n) {
            candidate = QString("%1 (%2)%3").arg(stem).arg(n).arg(extension);
            // Its own name now is as good as any.
            error = candidate == oldName.mid(sub.size()) ? QString() : renameOnDisk(in, oldName.mid(sub.size()), candidate);
        }
        if (error.isEmpty())
            newName = sub + candidate;
    }
    if (!error.isEmpty()) {
        setError(error);
        return false;
    }
    if (openIt) {
        m_openAfterRename.clear();
        openNamed(newName);
    }
    if (newName == oldName)
        return true;
    emit renamed(m_path, {qMakePair(oldName, newName)});
    m_model->renameEntry(m_model->rowOf(oldName), newName);
    focusName(newName);
    const int row = m_model->rowOf(newName);
    if (row >= 0 && !isShowing(row)) {
        setError(whyNotShowing(row));
    } else {
        clearError();
    }
    return true;
}

QList<QPair<QString, bool>> FolderTab::selectedItems() const {
    QList<QPair<QString, bool>> items;
    for (const QString &path : selectedPaths()) {
        const QString name = itemName(path);
        const int row = m_model->rowOf(name);
        items.append({name, row >= 0 && m_model->entry(row).isDir});
    }
    return items;
}

QSet<QString> FolderTab::itemNames() const {
    QSet<QString> names;
    for (int row = 0; row < m_model->itemCount(); ++row)
        names.insert(m_model->entry(row).name);
    return names;
}

// REN-33: a few are done before anyone could look away. More of them, or
// ones on a network drive, are renamed on another thread while a window says
// how far it's got, so this window stays alive and it can be stopped.
QStringList FolderTab::performRename(const QList<BatchRename::Item> &items, QStringList *renamed,
                                     QList<QPair<QString, QString>> *moves, bool *stopped) {
    const int count = int(std::count_if(items.cbegin(), items.cend(), [](const BatchRename::Item &item) { return item.changes() && item.problem.isEmpty(); }));
    if (count <= s_renameAtOnce && !m_model->isOnNetwork())
        return BatchRename::perform(m_path, items, renamed, moves);
    // Kept by the work itself, whatever becomes of this tab.
    struct Work {
        std::atomic<int> done = 0;
        std::atomic<bool> stop = false;
        QStringList renamed, errors;
        QList<QPair<QString, QString>> moves;
    };
    const auto work = std::make_shared<Work>();
    const QPointer<FolderTab> self(this);
    QEventLoop loop;
    QFutureWatcher<void> watcher;
    connect(&watcher, &QFutureWatcherBase::finished, &loop, &QEventLoop::quit);
    Jobs::instance()->otherWorkStarted();
    watcher.setFuture(QtConcurrent::run([work, items, path = m_path, slowly = s_renameSlowlyMs] {
        work->errors = BatchRename::perform(path, items, &work->renamed, &work->moves, [work, slowly](int done) {
            work->done = done;
            if (slowly > 0)
                QThread::msleep(slowly);
            return !work->stop;
        });
    }));
    // Nothing typed or clicked gets in between, and it's often over by now.
    QTimer soon;
    soon.setSingleShot(true);
    connect(&soon, &QTimer::timeout, &loop, &QEventLoop::quit);
    soon.start(400);
    if (!watcher.isFinished())
        loop.exec(QEventLoop::ExcludeUserInputEvents);
    if (!watcher.isFinished() && self) {
        QProgressDialog progress(tr("%n items", "", count), tr("Stop"), 0, count, window());
        progress.setObjectName(QStringLiteral("renameProgress"));
        progress.setWindowTitle(tr("Rename Several"));
        progress.setWindowModality(Qt::WindowModal);
        progress.setAutoClose(false);
        progress.setAutoReset(false);
        progress.setMinimumDuration(0);
        connect(&progress, &QProgressDialog::canceled, &watcher, [work] { work->stop = true; });
        QTimer often;
        connect(&often, &QTimer::timeout, &progress, [&progress, work] {
            if (!work->stop)
                progress.setValue(work->done);
        });
        often.start(100);
        progress.show();
        loop.exec();
    }
    watcher.waitForFinished();
    Jobs::instance()->otherWorkFinished(!work->errors.isEmpty());
    *renamed = work->renamed;
    *moves = work->moves;
    *stopped = work->stop && work->renamed.size() + work->errors.size() < count;
    return work->errors;
}

bool FolderTab::renameItems(const QList<BatchRename::Item> &items) {
    rememberSelection();
    if (m_inArchive) {
        // All at once, so names can trade places; the plan has checked
        // them against each other and the rest of the folder.
        QList<QPair<QString, QString>> names;
        for (const BatchRename::Item &item : items)
            if (item.changes() && item.problem.isEmpty())
                names.append({item.oldName, item.newName});
        if (!names.isEmpty())
            emit archiveRenameRequested(names);
        return true;
    }
    QStringList renamed;
    QList<QPair<QString, QString>> moves;
    bool stopped = false;
    const QPointer<FolderTab> self(this);
    QStringList errors = performRename(items, &renamed, &moves, &stopped);
    if (!self)
        return false;
    if (stopped)
        errors << tr("Stopped. Renamed: %1").arg(renamed.size());
    if (!moves.isEmpty())
        emit this->renamed(m_path, moves);
    // Where they are now, if the folder they're in was renamed after them;
    // in sub-folders only Flat View lists them.
    QStringList now;
    QSet<QString> folders;
    for (const BatchRename::Item &item : items)
        if (item.isDir)
            folders.insert(item.oldName);
    QHash<QString, QString> movedFolders;
    for (const auto &move : std::as_const(moves))
        if (folders.contains(move.first))
            movedFolders.insert(move.first, move.second);
    for (QString name : std::as_const(renamed)) {
        // The folders it's in, from the inside out.
        for (qsizetype slash = name.lastIndexOf('/'); slash > 0; slash = name.lastIndexOf('/', slash - 1))
            if (const auto to = movedFolders.constFind(name.left(slash)); to != movedFolders.cend())
                name.replace(0, slash, *to);
        if (m_model->isFlat() || !name.contains('/'))
            now << name;
    }
    // The list is read again, which also picks up names that traded places.
    selectNew(now);
    if (errors.isEmpty()) {
        clearError();
        return true;
    }
    setError(errors.size() == 1 ? errors.first()
                                : tr("%1 (and %n more problems)", "", int(errors.size() - 1)).arg(errors.first()));
    return false;
}

void FolderTab::openName(const QString &name) {
    const int row = m_model->rowOf(name);
    if (isShowing(row))
        activate(m_proxy->mapFromSource(m_model->index(row, 0)));
}

bool FolderTab::buildsSelection() const {
    return m_format.mode == ViewFormat::Mode::Power &&
           ListMouse::options().left != ListMouseOptions::Action::Usual;
}

void FolderTab::updateMouse() {
    if (m_views->currentWidget() == m_details)
        m_details->setSelectionMode(buildsSelection() ? QAbstractItemView::MultiSelection
                                                      : QAbstractItemView::ExtendedSelection);
    const bool opens = singleClickOpens() && m_format.mode != ViewFormat::Mode::Power;
    const bool underline = opens && ListMouse::options().hoverUnderline;
    for (RenameDelegate *delegate : delegates())
        delegate->setHoverUnderline(underline);
    for (QAbstractItemView *view : {static_cast<QAbstractItemView *>(m_details), static_cast<QAbstractItemView *>(m_icons)}) {
        // Moves without a button held, which a view doesn't ask for.
        view->viewport()->setMouseTracking(opens && ListMouse::options().hoverSelect > 0);
        if (underline)
            view->viewport()->setAttribute(Qt::WA_Hover);
        view->viewport()->update();
    }
}

bool FolderTab::dragsFrom(QAbstractItemView *view, const QPoint &pos) const {
    const QModelIndex index = view->indexAt(pos);
    if (!index.isValid())
        return false;
    if (ListMouse::options().lassoNames)
        return m_details->selectionModel()->isRowSelected(index.row(), QModelIndex());
    // Dragging across unselected rows of Details, beside the names, goes on
    // selecting them.
    return view != m_details || m_details->selectionModel()->isRowSelected(index.row(), QModelIndex()) ||
           nameRect(index).contains(pos);
}

QRect FolderTab::nameRect(const QModelIndex &index) const {
    const QModelIndex name = index.siblingAtColumn(int(Column::Name));
    QRect rect = m_details->visualRect(name);
    const int width = qMin(rect.width(), m_details->sizeHintForIndex(name).width());
    if (isRightToLeft())
        rect.setLeft(rect.right() - width + 1);
    else
        rect.setWidth(width);
    return rect;
}

void FolderTab::startDrag() {
    QStringList paths = selectedPaths();
    if (paths.isEmpty())
        return;
    const QModelIndex first = m_proxy->mapFromSource(m_model->index(m_model->rowOf(itemName(paths.first())), 0));
    const QIcon icon = first.data(Qt::DecorationRole).value<QIcon>();
    if (m_inArchive) {
        // Whatever takes them needs real files: they're taken out first,
        // into a private folder, and only copied from there (ARC-10).
        QString error;
        QApplication::setOverrideCursor(Qt::WaitCursor);
        paths = FileOperation::extractForHandOff(paths, FileOperation::kHandOffLimit, &error);
        QApplication::restoreOverrideCursor();
        if (!error.isEmpty() || paths.isEmpty()) {
            setError(error.isEmpty() ? tr("Nothing could be taken out of the archive.") : error);
            return;
        }
    }
    // Copies taken out of an archive are only copied: they're tidied away.
    FileDrag::start(fileView(), paths, icon, m_readOnly, m_inArchive);
}

void FolderTab::acceptDrops(QAbstractItemView *view) {
    auto *target = new FileDropTarget(view->viewport(), [this, view](const QPoint &pos) { return dropPlace(view, pos); });
    target->setReorder([this](const QStringList &paths, const QString &item, bool after) {
        putInOrder(paths, item, after);
    });
    addDropTarget(target);
}

FileDropTarget::Place FolderTab::dropPlace(QAbstractItemView *view, const QPoint &pos) const {
    if (refusesChanges())
        return {};
    const QModelIndex index = view->indexAt(pos);
    FileDropTarget::Place place{m_path, view->viewport()->rect()};
    // SORT-05: in an order of one's own, the edges of an item are between it
    // and the next, and only the middle of a folder's name is the folder.
    if (m_format.ownOrder && !m_inArchive) {
        const FileDropTarget::Place between = placeBetween(view, index, pos);
        place.between = between.between;
        place.target = between.target;
        place.after = between.after;
        place.line = between.line;
    }
    // On a folder, into it; in Details, only on its name, so there is
    // somewhere left that means the folder being shown.
    if (place.between || !isFolderAt(index) || (view == m_details && index.column() != int(Column::Name)))
        return place;
    if (m_dropIntoFolders) {
        place.folder = pathAt(index);
        place.rect = view->visualRect(index);
    }
    place.opens = springsTo(index);
    return place;
}

void FolderTab::addDropTarget(FileDropTarget *target) {
    m_dropTargets << target;
    target->setHover([this, target](const QPoint &pos) { springTo(target, pos); });
    target->setPhases([this](FileDropTarget::Phase phase, const QString &) {
        switch (phase) {
        case FileDropTarget::Phase::Entered:
            m_springTimer.stop();
            break;
        case FileDropTarget::Phase::Left:
            if (isSprung())
                m_springTimer.start();
            break;
        case FileDropTarget::Phase::Dropped:
            springStays();
            break;
        }
    });
}

void FolderTab::setDropOptions(int openMs, bool intoFolders) {
    m_dropIntoFolders = intoFolders;
    for (FileDropTarget *target : std::as_const(m_dropTargets))
        target->setHoverDelay(openMs);
}

QString FolderTab::springsTo(const QModelIndex &index) const {
    if (m_model->entry(m_proxy->mapToSource(index).row()).isParent)
        return m_path.left(qMax(1, m_path.lastIndexOf('/')));
    return pathAt(index);
}

void FolderTab::springTo(FileDropTarget *target, const QPoint &pos) {
    const QString path = target->place().opens;
    // Not where the tab is kept from going, nor into what's being dragged.
    if (path.isEmpty() || m_lock == Lock::Locked || m_lock == Lock::Reuse || refusesChanges() ||
        target->carries(path) || !isInsideLimit(checkFolder(path, nullptr)))
        return;
    if (!isSprung()) {
        m_springView = {};
        for (const QString &selected : selectedPaths())
            m_springView.selected << itemName(selected);
        const QModelIndex current = fileView()->currentIndex();
        if (current.isValid())
            m_springView.current = m_model->entry(m_proxy->mapToSource(current).row()).name;
        m_springView.scroll = fileView()->verticalScrollBar()->value();
        m_springView.expanded = m_model->expandedNames();
        m_springView.hidden = m_proxy->hiddenNames();
        m_springView.types = m_proxy->typeFilter();
        m_springView.filter = m_proxy->quickFilter();
        m_springView.ghost = m_ghost;
    }
    const QString before = m_springFrom;
    if (before.isEmpty())
        m_springFrom = m_path;
    m_springMoving = true;
    // Not in the history until something is dropped there.
    const bool opened = navigate(path, false);
    m_springMoving = false;
    if (!opened) {
        m_springFrom = before;
        return;
    }
    // Whatever came up under the pointer wasn't aimed at.
    const QPoint at = static_cast<QWidget *>(target->parent())->mapToGlobal(pos);
    for (FileDropTarget *other : std::as_const(m_dropTargets)) {
        auto *area = static_cast<QWidget *>(other->parent());
        const bool list = area == m_details->viewport() || area == m_icons->viewport();
        other->hold({m_path, list ? area->rect() : QRect()}, at);
    }
}

void FolderTab::springStays() {
    m_springTimer.stop();
    for (FileDropTarget *target : std::as_const(m_dropTargets))
        target->release();
    const QString from = std::exchange(m_springFrom, {});
    if (from.isEmpty() || from == m_path)
        return;
    m_history.visit(m_path);
    updateButtons();
    // For those that don't follow while files are only held.
    emit pathChanged(m_path);
}

void FolderTab::springBack() {
    m_springTimer.stop();
    for (FileDropTarget *target : std::as_const(m_dropTargets))
        target->release();
    if (!isSprung())
        return;
    m_springMoving = true;
    const bool back = m_path != m_springFrom && navigate(m_springFrom, false);
    m_springMoving = false;
    if (!back) {
        // It's gone, or the tab is there already.
        springStays();
        return;
    }
    m_springFrom.clear();
    m_ghost = m_springView.ghost;
    m_breadcrumb->setPath(m_path, m_ghost);
    m_proxy->setHiddenNames(m_springView.hidden);
    if (m_springView.types != m_proxy->typeFilter())
        setTypeFilter(m_springView.types);
    if (m_springView.filter.isActive() && !(m_springView.filter == m_proxy->quickFilter()))
        m_filterBar->showFilter(m_springView.filter);
    updateBanner();
    m_springRestore = m_springView;
    emit statusChanged();
}

void FolderTab::restoreSpringView() {
    if (!m_springRestore)
        return;
    // Folders open in place, from the top down: each is read before what's
    // in it can open.
    QStringList &expanded = m_springRestore->expanded;
    QStringList ready;
    for (const QString &name : std::as_const(expanded))
        if (m_model->rowOf(name) >= 0)
            ready << name;
    if (!ready.isEmpty()) {
        for (const QString &name : std::as_const(ready))
            expanded.removeAll(name);
        for (const QString &name : std::as_const(ready))
            openInPlace(name);
        return; // round again as each is read
    }
    const SpringView view = *std::exchange(m_springRestore, std::nullopt);
    selectNames(view.selected);
    const int row = m_model->rowOf(view.current);
    const QModelIndex current = row < 0 ? QModelIndex() : m_proxy->mapFromSource(m_model->index(row, 0));
    if (current.isValid())
        fileView()->selectionModel()->setCurrentIndex(current, QItemSelectionModel::NoUpdate);
    fileView()->doItemsLayout();
    fileView()->verticalScrollBar()->setValue(view.scroll);
}

FileDropTarget::Place FolderTab::placeBetween(QAbstractItemView *view, const QModelIndex &index, const QPoint &pos) const {
    FileDropTarget::Place place;
    const QRect area = view->viewport()->rect();
    const auto entryAt = [this](const QModelIndex &i) -> const FileEntry * {
        if (!i.isValid() || i.model() != m_proxy)
            return nullptr;
        return &m_model->entry(m_proxy->mapToSource(i).row());
    };
    const FileEntry *e = entryAt(index);
    if (!index.isValid()) {
        // Past the last item: the end.
        place.between = true;
        const int last = m_proxy->rowCount() - 1;
        const QRect r = last >= 0 ? view->visualRect(m_proxy->index(last, 0)) : QRect();
        place.line = view == m_details ? QRect(area.left(), r.isValid() ? r.bottom() - 1 : 0, area.width(), 3)
                                       : QRect(r.isValid() ? r.right() - 1 : 0, r.top(), 3, r.height());
        return place;
    }
    // Not on a heading, "..", or an item inside a folder open in place.
    if (!e || e->isGroup || e->isParent || (!m_model->isFlat() && e->name.contains('/')))
        return place;
    QRect r = view->visualRect(index);
    const bool down = view == m_details || (view == m_icons && m_icons->flow() == QListView::TopToBottom);
    double part = down ? double(pos.y() - r.top()) / qMax(1, r.height())
                       : double(pos.x() - r.left()) / qMax(1, r.width());
    if (!down && isRightToLeft())
        part = 1 - part;
    // The middle of a folder's name is the folder.
    if (e->isDir && part > 0.25 && part < 0.75 && (view != m_details || index.column() == int(Column::Name)))
        return place;
    place.between = true;
    place.target = pathAt(index);
    place.after = part >= 0.5;
    if (down) {
        const int y = place.after ? r.bottom() : r.top();
        place.line = view == m_details ? QRect(area.left(), y - 1, area.width(), 3) : QRect(r.left(), y - 1, r.width(), 3);
    } else {
        const int x = place.after != isRightToLeft() ? r.right() : r.left();
        place.line = QRect(x - 1, r.top(), 3, r.height());
    }
    return place;
}

bool FolderTab::showContextMenu(QAbstractItemView *view, QContextMenuEvent *event) {
    QItemSelectionModel *model = view->selectionModel();
    if (event->reason() != QContextMenuEvent::Mouse) {
        // Beside the cursor's item if it is selected, else for the folder.
        QModelIndex current = view->currentIndex().siblingAtColumn(0);
        const QModelIndexList selected = model->selectedRows(0);
        const bool onItems = !selected.isEmpty();
        // Rename and Open in New Tab act on the cursor's item, which has to
        // be one of those the menu is about.
        if (onItems && !model->isRowSelected(current.row(), QModelIndex())) {
            current = selected.first();
            model->setCurrentIndex(current, QItemSelectionModel::NoUpdate);
        }
        QPoint at(8, 8);
        if (onItems && current.isValid()) {
            view->scrollTo(current);
            const QRect r = view->visualRect(current);
            at = QPoint(qMin(r.center().x(), r.left() + 80), r.bottom());
        }
        emit contextMenuRequested(view->viewport()->mapToGlobal(at), onItems);
        return true;
    }
    // For a click on an item the menu is about the selection it is part of,
    // or else about that item alone.
    const QModelIndex index = view->indexAt(view->viewport()->mapFromGlobal(event->globalPos())).siblingAtColumn(0);
    if (index.isValid()) {
        if (!model->isRowSelected(index.row(), QModelIndex())) {
            rememberSelection();
            model->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        } else {
            model->setCurrentIndex(index, QItemSelectionModel::NoUpdate);
        }
    }
    emit contextMenuRequested(event->globalPos(), index.isValid());
    return true;
}

void FolderTab::setFindOptions(const FindOptions &options) {
    if (options == m_findOptions)
        return;
    m_findOptions = options;
    if (!m_findBar->isHidden())
        find(m_findBar->text());
    else if (!options.keepHighlights)
        clearHighlights();
}

QList<int> FolderTab::matchingRows(const FindMatcher &matcher, bool *anyStarts) const {
    QList<int> rows;
    *anyStarts = false;
    for (int row = 0; row < m_proxy->rowCount(); ++row) {
        const FileEntry &e = m_model->entry(m_proxy->mapToSource(m_proxy->index(row, 0)).row());
        const int at = e.isGroup ? -1 : matcher.match(e.leaf(), e.isDir).first;
        if (at < 0)
            continue;
        rows << row;
        *anyStarts |= at == 0;
    }
    return rows;
}

void FolderTab::find(const QString &text) {
    // SEL-12: a quick key typed first, once the field was emptied.
    if (text.size() == 1 && m_findOptions.quickKeys && QStringLiteral("/\\?").contains(text.at(0))) {
        m_findBar->editor()->clear();
        closeFind(false);
        quickKey(text.at(0));
        return;
    }
    if (text.isEmpty()) {
        m_matches.clear();
        m_find.reset();
        clearHighlights();
        m_findBar->setResult(0, 0);
        return;
    }
    const int rows = m_proxy->rowCount();
    auto matcher = std::make_shared<const FindMatcher>(text, m_findOptions);
    bool anyStarts = false;
    QList<int> matches = matchingRows(*matcher, &anyStarts);
    int from = qBound(0, m_findFrom, qMax(0, rows - 1));
    bool startsOnly = anyStarts;
    bool repeating = false;

    // "ddd" with no name starting that way: the third name starting with d.
    if (m_findOptions.repeatFirst && text.size() > 1 && !anyStarts &&
        text.count(text.at(0), Qt::CaseInsensitive) == text.size()) {
        FindOptions first = m_findOptions;
        first.anywhere = false;
        auto letter = std::make_shared<const FindMatcher>(text.left(1), first);
        bool starts = false;
        const QList<int> repeated = matchingRows(*letter, &starts);
        if (!repeated.isEmpty()) {
            matcher = letter;
            matches = repeated;
            startsOnly = true;
            repeating = true;
            from = (fileView()->currentIndex().row() + 1) % qMax(1, rows);
        }
    }

    m_find = matcher;
    m_matches = matches;
    setHighlights(matcher);
    // Names starting with the text come first; then, if asked, the shortest;
    // then the next one down from where the cursor was, and round again.
    int best = -1;
    auto better = [&](int a, int b) {
        if (m_findOptions.preferShorter && !repeating && nameAt(a).size() != nameAt(b).size())
            return nameAt(a).size() < nameAt(b).size();
        return (a - from + rows) % rows < (b - from + rows) % rows;
    };
    for (const int row : std::as_const(matches)) {
        if (startsOnly) {
            const FileEntry &e = m_model->entry(m_proxy->mapToSource(m_proxy->index(row, 0)).row());
            if (matcher->match(e.leaf(), e.isDir).first != 0)
                continue;
        }
        if (best < 0 || better(row, best))
            best = row;
    }
    if (best >= 0)
        goToMatch(best);
    else
        m_findBar->setResult(0, 0);
}

void FolderTab::goToMatch(int row) {
    QAbstractItemView *view = fileView();
    const QModelIndex index = m_proxy->index(row, 0);
    // In Power mode the selection is built up by clicking, so only the
    // cursor moves.
    view->selectionModel()->setCurrentIndex(index, buildsSelection()
                                                       ? QItemSelectionModel::NoUpdate
                                                       : QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    // The bar may have only just taken its room from the list.
    layout()->activate();
    view->scrollTo(index);
    m_findBar->setResult(int(m_matches.indexOf(row)) + 1, int(m_matches.size()));
}

bool FolderTab::findStep(int step) {
    if (!m_find) {
        setError(tr("Type part of a name to find it."));
        return false;
    }
    bool anyStarts = false;
    m_matches = matchingRows(*m_find, &anyStarts);
    if (m_matches.isEmpty()) {
        setError(tr("Nothing else here matches."));
        return false;
    }
    const int current = fileView()->currentIndex().row();
    int next = step > 0 ? m_matches.first() : m_matches.last();
    if (step > 0) {
        for (const int row : std::as_const(m_matches))
            if (row > current) {
                next = row;
                break;
            }
    } else {
        for (const int row : std::as_const(m_matches))
            if (row < current)
                next = row;
            else
                break;
    }
    goToMatch(next);
    return true;
}

void FolderTab::updateMatches() {
    if (!m_highlighting || !m_find)
        return;
    bool anyStarts = false;
    m_matches = matchingRows(*m_find, &anyStarts);
    setHighlights(m_find);
    if (!m_findBar->isHidden())
        m_findBar->setResult(int(m_matches.indexOf(fileView()->currentIndex().row())) + 1, int(m_matches.size()));
}

void FolderTab::setHighlights(const std::shared_ptr<const FindMatcher> &matcher) {
    m_highlighting = bool(matcher);
    for (RenameDelegate *delegate : delegates())
        delegate->setFindMatcher(m_findOptions.highlight ? matcher : nullptr);
    QList<double> marks;
    const int rows = m_proxy->rowCount();
    if (matcher && m_findOptions.scrollMarks)
        for (const int row : std::as_const(m_matches))
            marks << double(row) / rows;
    for (QAbstractItemView *view : {static_cast<QAbstractItemView *>(m_details), static_cast<QAbstractItemView *>(m_icons)}) {
        // In the list that runs down in columns, the way along is sideways;
        // everywhere else it is down.
        const bool sideways = view == m_icons && m_format.mode == ViewFormat::Mode::List;
        static_cast<MatchScrollBar *>(view->verticalScrollBar())->setMarks(sideways ? QList<double>() : marks);
        static_cast<MatchScrollBar *>(view->horizontalScrollBar())->setMarks(sideways ? marks : QList<double>());
        view->viewport()->update();
    }
}

void FolderTab::clearHighlights() {
    if (m_highlighting)
        setHighlights(nullptr);
}

void FolderTab::closeFind(bool refocus) {
    if (m_findBar->isHidden())
        return;
    // Moving the keyboard closes it again; it is already on its way.
    m_findBar->hide();
    if (refocus)
        fileView()->setFocus();
    if (!m_findOptions.keepHighlights)
        clearHighlights();
}

void FolderTab::setFilterOptions(const QuickFilter::Mode &mode, const FilterBehaviour &behaviour) {
    m_filterBehaviour = behaviour;
    m_filterBar->setDefaultMode(mode);
    m_filterBar->setRealTime(behaviour.realTime);
}

void FolderTab::openFilterBar() {
    m_filterBar->open();
}

void FolderTab::applyQuickFilter(const QuickFilter &filter) {
    // The selection from before filtering can be brought back afterwards.
    if (!m_proxy->quickFilter().isActive() && filter.isActive())
        rememberSelection();
    m_proxy->setQuickFilter(filter);
    countItems();
    if (filter.isActive() && m_filterBehaviour.selectFirst && !m_applyingFilters && m_proxy->rowCount() > 0)
        focusName(nameAt(0));
    else if (fileView()->currentIndex().isValid())
        fileView()->scrollTo(fileView()->currentIndex());
}

int FolderTab::roomForName() const {
    const QHeaderView *header = m_details->header();
    int others = 0;
    for (int c = 0; c < header->count(); ++c)
        if (c != int(Column::Name) && !header->isSectionHidden(c))
            others += header->sectionSize(c);
    const int floor = m_details->fontMetrics().averageCharWidth() * 12 + m_details->iconSize().width() + 12;
    return qMax(m_details->viewport()->width() - others, floor);
}

void FolderTab::fitNameColumn() {
    QHeaderView *header = m_details->header();
    const int name = int(Column::Name);
    if (m_nameWidth < 0 || header->isSectionHidden(name) || m_details->viewport()->width() <= 0)
        return;
    const int width = m_wideName ? m_nameWidth : qMin(m_nameWidth, roomForName());
    if (header->sectionSize(name) == width)
        return;
    m_fittingName = true;
    header->resizeSection(name, width);
    m_fittingName = false;
}
