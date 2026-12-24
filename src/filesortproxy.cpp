#include "filesortproxy.h"

#include "filefilter.h"
#include "filemodel.h"

#include <limits>

FileSortProxy::FileSortProxy(FileModel *model, QObject *parent) :
    QSortFilterProxyModel(parent), m_model(model), m_matcher(m_filter) {
    setSourceModel(model);
    setDynamicSortFilter(true);
    const auto changed = [this] { m_spans.clear(); };
    connect(this, &QAbstractItemModel::rowsInserted, this, changed);
    connect(this, &QAbstractItemModel::rowsRemoved, this, changed);
    connect(this, &QAbstractItemModel::modelReset, this, changed);
    connect(this, &QAbstractItemModel::dataChanged, this,
            [this](const QModelIndex &, const QModelIndex &, const QList<int> &roles) {
                // Thumbnails arriving change no sizes.
                if (roles.isEmpty() || roles.contains(Qt::DisplayRole))
                    m_spans.clear();
            });
    // VIEW-15: the groups follow the items.
    m_collator.setNumericMode(true);
    m_collator.setCaseSensitivity(Qt::CaseInsensitive);
    m_headerTimer.setSingleShot(true);
    m_headerTimer.setInterval(0);
    connect(&m_headerTimer, &QTimer::timeout, this, [this] {
        const QSet<QString> before = m_alone;
        updateHeaders();
        if (m_grouped && m_onesTogether && (m_rowsChanged || m_alone != before))
            resort();
        m_rowsChanged = false;
    });
    for (auto signal : {&QAbstractItemModel::rowsInserted, &QAbstractItemModel::rowsRemoved})
        connect(model, signal, this, [this] {
            m_rowsChanged = true;
            sourceChanged();
        });
    connect(model, &QAbstractItemModel::modelReset, this, &FileSortProxy::sourceChanged);
    connect(model, &QAbstractItemModel::dataChanged, this,
            [this](const QModelIndex &, const QModelIndex &, const QList<int> &roles) {
                // A thumbnail changes no group; midnight changes Today.
                if (roles.isEmpty() || roles.contains(Qt::DisplayRole) || roles.contains(Qt::ToolTipRole))
                    sourceChanged();
            });
}

void FileSortProxy::sourceChanged() {
    m_keys.clear();
    m_countsDirty = true;
    m_ownSizesDirty = true;
    if (m_grouped || m_model->itemCount() < m_model->rowCount())
        m_headerTimer.start();
}

void FileSortProxy::setGrouping(bool on, Column column, bool reversed, bool foldersApart, bool onesTogether) {
    if (on == m_grouped && (!on || (column == m_groupBy && reversed == m_groupsReversed &&
                                    foldersApart == m_foldersApart && onesTogether == m_onesTogether)))
        return;
    // Folded groups are about one way of grouping.
    if (column != m_groupBy || !on)
        m_collapsed.clear();
    m_grouped = on;
    m_groupBy = column;
    m_groupsReversed = reversed;
    m_foldersApart = foldersApart;
    m_onesTogether = onesTogether;
    m_keys.clear();
    m_countsDirty = true;
    m_ownSizesDirty = true;
    updateHeaders();
    resort();
}

QString FileSortProxy::onesId() {
    return QStringLiteral("\x01ones");
}

GroupKey FileSortProxy::groupOf(int row) const {
    GroupKey key = ownGroupOf(row);
    // Folders in a group of their own stay there, however few.
    if (!m_onesTogether || key.order == -1000000 || m_model->entry(row).isGroup || ownGroupSize(key.id) != 1)
        return key;
    return {std::numeric_limits<qint64>::max(), onesId(), tr("Groups of One")};
}

int FileSortProxy::ownGroupSize(const QString &id) const {
    if (m_ownSizesDirty) {
        m_ownSizes.clear();
        for (int row = 0; row < m_model->itemCount(); ++row) {
            const FileEntry &e = m_model->entry(row);
            // What's in a folder open in place goes with the folder.
            if (e.isParent || isHidden(row) || (!m_model->isFlat() && e.name.contains('/')))
                continue;
            ++m_ownSizes[ownGroupOf(row).id];
        }
        m_ownSizesDirty = false;
    }
    return m_ownSizes.value(id);
}

void FileSortProxy::regroupOnes() {
    m_ownSizesDirty = true;
    // What's in a folder open in place has its folder's group, which may
    // change now.
    m_keys.clear();
    if (!m_grouped || !m_onesTogether)
        return;
    updateHeaders();
    resort();
}

GroupKey FileSortProxy::ownGroupOf(int row) const {
    const FileEntry &e = m_model->entry(row);
    if (e.isGroup)
        return e.group;
    // VIEW-13: inside a folder open in place, the folder's group.
    if (!m_model->isFlat()) {
        const qsizetype slash = e.name.indexOf('/');
        if (slash > 0) {
            const int top = m_model->rowOf(e.name.left(slash));
            if (top >= 0 && top != row)
                return groupOf(top);
        }
    }
    auto it = m_keys.constFind(row);
    if (it == m_keys.constEnd()) {
        if (m_keys.isEmpty())
            m_today = QDate::currentDate();
        it = m_keys.insert(row, Grouping::keyOf(m_model, row, m_groupBy, m_foldersApart, m_today));
    }
    return *it;
}

void FileSortProxy::updateHeaders() {
    QList<GroupKey> groups;
    if (m_grouped) {
        QSet<QString> seen;
        for (int row = 0; row < m_model->itemCount(); ++row) {
            if (m_model->entry(row).isParent)
                continue;
            const GroupKey key = groupOf(row);
            if (!seen.contains(key.id)) {
                seen.insert(key.id);
                groups << key;
            }
        }
    }
    m_alone.clear();
    if (m_grouped && m_onesTogether) {
        ownGroupSize({}); // counted again if need be
        for (auto it = m_ownSizes.cbegin(); it != m_ownSizes.cend(); ++it)
            if (it.value() == 1)
                m_alone.insert(it.key());
    }
    m_model->setGroupHeaders(groups);
    // Headings show by what's in their groups, which may have changed.
    if (m_grouped)
        invalidateRowsFilter();
}

int FileSortProxy::groupCount(const QString &id) const {
    if (m_countsDirty) {
        m_counts.clear();
        for (int row = 0; row < m_model->itemCount(); ++row)
            if (!m_model->entry(row).isParent && !isHidden(row) && !isFilteredOut(row))
                ++m_counts[groupOf(row).id];
        m_countsDirty = false;
    }
    return m_counts.value(id);
}

void FileSortProxy::setCollapsed(const QString &id, bool collapsed) {
    if (collapsed == m_collapsed.contains(id))
        return;
    beginFilterChange();
    m_countsDirty = true;
    if (collapsed)
        m_collapsed.insert(id);
    else
        m_collapsed.remove(id);
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
}

void FileSortProxy::setCollapsedGroups(const QSet<QString> &ids) {
    if (ids == m_collapsed)
        return;
    beginFilterChange();
    m_countsDirty = true;
    m_collapsed = ids;
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
}

QStringList FileSortProxy::groupIds() const {
    QStringList ids;
    for (int row = m_model->itemCount(); row < m_model->rowCount(); ++row)
        ids << m_model->entry(row).group.id;
    return ids;
}

int FileSortProxy::shownItems() const {
    if (!m_grouped)
        return rowCount() - (m_model->hasParentItem() ? 1 : 0);
    int items = 0;
    for (const QString &id : groupIds())
        items += groupCount(id);
    return items;
}

int FileSortProxy::compareGroups(const GroupKey &a, const GroupKey &b) const {
    if (a.id == b.id)
        return 0;
    // Folders in a group of their own stay first, and groups of one last.
    const bool fa = a.order == -1000000, fb = b.order == -1000000;
    if (fa != fb)
        return fa ? -1 : 1;
    const bool oa = a.id == onesId(), ob = b.id == onesId();
    if (oa != ob)
        return oa ? 1 : -1;
    int result = a.order < b.order ? -1 : a.order > b.order ? 1 : m_collator.compare(a.id, b.id);
    if (result == 0)
        result = a.id.compare(b.id);
    return m_groupsReversed ? -result : result;
}

namespace {

// Where the first of its labels is in the list of them.
int firstLabel(const FileEntry &e) {
    int first = INT_MAX;
    for (const QString &label : Labels::namesNow(e.notes.labels))
        first = qMin(first, Labels::place(label));
    return first;
}

// What a bar behind this column's text stands for; less than 0 for nothing.
double valueOf(const FileModel *model, const FileEntry &e, Column column) {
    const auto date = [](const QDateTime &when) { return when.isValid() ? double(when.toMSecsSinceEpoch()) : -1.0; };
    if (e.isParent)
        return -1;
    switch (column) {
    case Column::Size: return e.isDir ? double(model->folderSize(e.name)) : double(e.size);
    case Column::PackedSize: return e.isDir ? -1 : double(e.packedSize);
    case Column::Modified: return date(e.modified);
    case Column::Created: return date(e.created);
    case Column::Accessed: return date(e.accessed);
    case Column::Added: return date(e.added);
    default: return -1;
    }
}

} // namespace

double FileSortProxy::share(const QModelIndex &index) const {
    if (!index.isValid())
        return -1;
    const Column column = Column(index.column());
    const double mine = valueOf(m_model, m_model->entry(mapToSource(index).row()), column);
    if (mine < 0)
        return -1;
    auto it = m_spans.constFind(index.column());
    if (it == m_spans.constEnd()) {
        double least = -1, most = -1;
        for (int row = 0; row < rowCount(); ++row) {
            const double value = valueOf(m_model, m_model->entry(mapToSource(this->index(row, 0)).row()), column);
            if (value < 0)
                continue;
            least = least < 0 ? value : qMin(least, value);
            most = qMax(most, value);
        }
        it = m_spans.insert(index.column(), {least, most});
    }
    const auto [least, most] = *it;
    // Sizes are measured from nothing; dates from the oldest here, which
    // still gets a sliver.
    if (column == Column::Size || column == Column::PackedSize)
        return most > 0 ? mine / most : 0;
    return most > least ? qMax(0.02, (mine - least) / (most - least)) : 1;
}

void FileSortProxy::setFolderOrder(ViewFormat::FolderOrder order) {
    if (order == m_folderOrder)
        return;
    m_folderOrder = order;
    resort();
}

void FileSortProxy::setKeepFoldersAlphabetical(bool keep) {
    if (keep == m_foldersAlphabetical)
        return;
    m_foldersAlphabetical = keep;
    resort();
}

void FileSortProxy::setGlobalFilter(const GlobalFilter &filter) {
    if (filter == m_filter)
        return;
    beginFilterChange();
    m_countsDirty = true;
    m_filter = filter;
    m_matcher = GlobalFilter::Matcher(filter);
    endFilterChange();
    regroupOnes();
}

void FileSortProxy::setQuickFilter(const QuickFilter &filter) {
    if (filter == m_quick)
        return;
    beginFilterChange();
    m_countsDirty = true;
    m_quick = filter;
    m_quickMatcher = QuickFilter::Matcher(filter);
    endFilterChange();
}

void FileSortProxy::setShowEverything(bool on) {
    if (on == m_everything)
        return;
    beginFilterChange();
    m_countsDirty = true;
    m_everything = on;
    endFilterChange();
    regroupOnes();
}

void FileSortProxy::setHiddenNames(const QSet<QString> &names) {
    if (names == m_hiddenNames)
        return;
    beginFilterChange();
    m_countsDirty = true;
    m_hiddenNames = names;
    endFilterChange();
}

void FileSortProxy::setTypeFilter(const QStringList &types) {
    if (types == m_types)
        return;
    beginFilterChange();
    m_countsDirty = true;
    m_types = types;
    m_labels.clear();
    m_kinds.clear();
    for (const QString &type : types) {
        if (type.startsWith(QLatin1String("label:")))
            m_labels << type.mid(6);
        else
            m_kinds << type;
    }
    endFilterChange();
}

void FileSortProxy::setFormatFilter(const FormatFilter &filter) {
    if (filter == m_formatFilter)
        return;
    beginFilterChange();
    m_countsDirty = true;
    m_formatFilter = filter;
    m_formatMatcher = FormatFilter::Matcher(filter);
    endFilterChange();
}

bool FileSortProxy::isLeftOut(int row) const {
    return !m_everything && m_formatMatcher.hides(m_model->entry(row), m_model->isInArchive());
}

namespace {

// VIEW-14: the folders an item from a sub-folder is inside, in Flat View.
QList<QStringView> ancestors(const QString &name) {
    QList<QStringView> parts;
    const QStringView whole(name);
    for (const QStringView part : whole.split(u'/'))
        parts << part;
    if (!parts.isEmpty())
        parts.removeLast();
    return parts;
}

} // namespace

bool FileSortProxy::isNeverShown(int row) const {
    const FileEntry &e = m_model->entry(row);
    if (e.isParent || e.isGroup)
        return false;
    if (m_matcher.neverShows(e.leaf()))
        return true;
    for (const QStringView folder : ancestors(e.name))
        if (m_matcher.neverShows(folder.toString()))
            return true;
    return false;
}

bool FileSortProxy::isHidden(int row) const {
    const FileEntry &e = m_model->entry(row);
    if (e.isParent || e.isGroup)
        return false;
    if (m_everything)
        return isNeverShown(row);
    if (m_matcher.hides(e.leaf(), e.isDir, e.isListedHidden))
        return true;
    // Inside a folder that's hidden, or never shown.
    for (const QStringView folder : ancestors(e.name))
        if (m_matcher.hides(folder.toString(), true, false))
            return true;
    return false;
}

bool FileSortProxy::isFilteredOut(int row) const {
    const FileEntry &e = m_model->entry(row);
    if (e.isParent || e.isGroup)
        return false;
    if (!m_quickMatcher.matches(e.leaf(), e.isDir))
        return true;
    // VIEW-13: inside a folder open in place that the filter hides.
    if (!m_model->isFlat() && e.name.contains('/')) {
        const int parent = m_model->rowOf(e.name.section('/', 0, -2));
        if (parent >= 0 && parent != row && isFilteredOut(parent))
            return true;
    }
    if (m_everything)
        return false;
    if (m_hiddenNames.contains(e.name) || isLeftOut(row))
        return true;
    // FILT-09: folders have labels as well. One of the labels, and one of
    // the types, if there are both.
    if (!m_labels.isEmpty()) {
        const QStringList labels = Labels::namesNow(e.notes.labels);
        if (std::none_of(m_labels.cbegin(), m_labels.cend(), [&labels](const QString &label) {
                return label.isEmpty() ? !labels.isEmpty() : labels.contains(Labels::nameNow(label));
            }))
            return true;
    }
    if (m_kinds.isEmpty() || e.isDir)
        return false;
    return std::none_of(m_kinds.cbegin(), m_kinds.cend(), [&e](const QString &type) {
        return type.startsWith(QLatin1String("ext:"))
                   ? e.extension().compare(QStringView(type).mid(4), Qt::CaseInsensitive) == 0
                   : FileTypes::matches(type.mid(5), e.mimeName);
    });
}

bool FileSortProxy::filterAcceptsRow(int row, const QModelIndex &) const {
    const FileEntry &e = m_model->entry(row);
    // A heading shows while something in its group does, folded or not.
    if (e.isGroup)
        return m_grouped && groupCount(e.group.id) > 0;
    if (isHidden(row) || isFilteredOut(row))
        return false;
    return !m_grouped || e.isParent || !m_collapsed.contains(groupOf(row).id);
}

void FileSortProxy::resort() {
    invalidate();
    if (sortColumn() >= 0)
        sort(sortColumn(), sortOrder());
}

bool FileSortProxy::lessThan(const QModelIndex &left, const QModelIndex &right) const {
    const int a = left.row();
    const int b = right.row();
    const FileEntry &x = m_model->entry(a);
    const FileEntry &y = m_model->entry(b);
    // Qt sorts descending by asking lessThan(right, left), so anything that
    // must not flip with the order is answered the other way round then.
    const bool descending = sortOrder() == Qt::DescendingOrder;
    // NAV-09: ".." stays at the top whichever way the list is sorted.
    if (x.isParent != y.isParent)
        return descending ? y.isParent : x.isParent;
    // VIEW-15: by group first, each heading before its items, whichever
    // way the items are sorted.
    if (m_grouped) {
        const int byGroup = compareGroups(groupOf(a), groupOf(b));
        if (byGroup != 0)
            return descending ? byGroup > 0 : byGroup < 0;
        if (x.isGroup != y.isGroup)
            return descending ? y.isGroup : x.isGroup;
    }
    // VIEW-13: what's in a folder open in place comes right after it, in
    // the list's order among itself: two items are compared as the folders
    // (or items) they're in that sit side by side.
    if (!m_model->isFlat() && (x.name.contains('/') || y.name.contains('/')) && x.isItem() && y.isItem()) {
        const QString below = x.name + '/';
        if (y.name.startsWith(below))
            return !descending;
        if (x.name.startsWith(y.name + '/'))
            return descending;
        const QList<QStringView> px = QStringView(x.name).split(u'/'), py = QStringView(y.name).split(u'/');
        int depth = 0;
        while (depth < px.size() - 1 && depth < py.size() - 1 && px.at(depth) == py.at(depth))
            ++depth;
        const auto upTo = [](const QString &name, int parts) { return name.section('/', 0, parts); };
        const int ra = m_model->rowOf(upTo(x.name, depth)), rb = m_model->rowOf(upTo(y.name, depth));
        if (ra >= 0 && rb >= 0 && (ra != a || rb != b))
            return itemLess(ra, rb, left.column(), descending);
    }
    return itemLess(a, b, left.column(), descending);
}

void FileSortProxy::setOwnOrder(const QStringList &names) {
    m_ownRanks.clear();
    for (int i = 0; i < names.size(); ++i)
        m_ownRanks.insert(names.at(i), i);
    m_ownOn = !names.isEmpty();
    resort();
}

bool FileSortProxy::itemLess(int a, int b, int column, bool descending) const {
    const FileEntry &x = m_model->entry(a);
    const FileEntry &y = m_model->entry(b);
    // SORT-05: the order of one's own, first; what isn't in it goes after,
    // in the usual order. Unlike the checks above, this one isn't turned
    // round for Reverse on purpose: reversed, the whole list is mirrored,
    // so what isn't in the order comes first (ownOrderIsDraggedIntoPlaceAndKept).
    if (m_ownOn) {
        const int rx = m_ownRanks.value(x.name, INT_MAX), ry = m_ownRanks.value(y.name, INT_MAX);
        if (rx != ry)
            return rx < ry;
        if (rx != INT_MAX)
            return false;
    }
    // SORT-06: items that have just arrived go after the rest, in order.
    if (FileModel::newAtEnd()) {
        const int ax = m_model->arrival(a), ay = m_model->arrival(b);
        if (ax || ay) {
            const bool xFirst = ax && ay ? ax < ay : !ax;
            return descending ? !xFirst : xFirst;
        }
    }

    if (x.isDir != y.isDir && m_folderOrder != ViewFormat::FolderOrder::Mixed) {
        const bool xFirst = (m_folderOrder == ViewFormat::FolderOrder::FoldersFirst) == x.isDir;
        return descending ? !xFirst : xFirst;
    }
    if (x.isDir && y.isDir && m_foldersAlphabetical && m_folderOrder != ViewFormat::FolderOrder::Mixed) {
        const int byName = m_model->compareNames(a, b);
        return descending ? byName > 0 : byName < 0;
    }

    int result = 0;
    switch (Column(column)) {
    case Column::Name:
        return m_model->compareNames(a, b) < 0;
    case Column::Size:
        result = x.size < y.size ? -1 : x.size > y.size ? 1 : 0;
        break;
    case Column::Modified:
        result = x.modified < y.modified ? -1 : x.modified > y.modified ? 1 : 0;
        break;
    case Column::Created:
        result = x.created < y.created ? -1 : x.created > y.created ? 1 : 0;
        break;
    case Column::Accessed:
        result = x.accessed < y.accessed ? -1 : x.accessed > y.accessed ? 1 : 0;
        break;
    case Column::Added:
        result = x.added < y.added ? -1 : x.added > y.added ? 1 : 0;
        break;
    case Column::Permissions:
        result = int(x.permissions.toInt()) - int(y.permissions.toInt());
        break;
    case Column::Rating:
        result = m_model->rating(a) - m_model->rating(b);
        break;
    case Column::Labels:
    case Column::Comment: {
        // Those without are after the rest.
        const QString p = m_model->text(a, Column(column)), q = m_model->text(b, Column(column));
        if (p.isEmpty() != q.isEmpty())
            result = p.isEmpty() ? 1 : -1;
        else if (Column(column) == Column::Labels && !p.isEmpty())
            result = firstLabel(x) - firstLabel(y);
        if (result == 0)
            result = QString::localeAwareCompare(p, q);
        break;
    }
    case Column::PackedSize:
        result = x.packedSize < y.packedSize ? -1 : x.packedSize > y.packedSize ? 1 : 0;
        break;
    case Column::Ratio: {
        const double rx = x.size > 0 && x.packedSize >= 0 ? double(x.packedSize) / double(x.size) : -1;
        const double ry = y.size > 0 && y.packedSize >= 0 ? double(y.packedSize) / double(y.size) : -1;
        result = rx < ry ? -1 : rx > ry ? 1 : 0;
        break;
    }
    default:
        // Text columns compare the way names do.
        result = QString::localeAwareCompare(m_model->text(a, Column(column)),
                                             m_model->text(b, Column(column)));
        break;
    }
    // Equal values fall back to the name, A to Z either way.
    if (result == 0) {
        const int byName = m_model->compareNames(a, b);
        return descending ? byName > 0 : byName < 0;
    }
    return result < 0;
}
