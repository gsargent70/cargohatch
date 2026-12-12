#include "filesortproxy.h"

#include "filefilter.h"
#include "filemodel.h"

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
}

namespace {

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
    m_filter = filter;
    m_matcher = GlobalFilter::Matcher(filter);
    endFilterChange();
}

void FileSortProxy::setQuickFilter(const QuickFilter &filter) {
    if (filter == m_quick)
        return;
    beginFilterChange();
    m_quick = filter;
    m_quickMatcher = QuickFilter::Matcher(filter);
    endFilterChange();
}

void FileSortProxy::setShowEverything(bool on) {
    if (on == m_everything)
        return;
    beginFilterChange();
    m_everything = on;
    endFilterChange();
}

void FileSortProxy::setHiddenNames(const QSet<QString> &names) {
    if (names == m_hiddenNames)
        return;
    beginFilterChange();
    m_hiddenNames = names;
    endFilterChange();
}

void FileSortProxy::setTypeFilter(const QStringList &types) {
    if (types == m_types)
        return;
    beginFilterChange();
    m_types = types;
    endFilterChange();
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
    if (e.isParent)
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
    if (e.isParent)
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
    if (e.isParent)
        return false;
    if (!m_quickMatcher.matches(e.leaf(), e.isDir))
        return true;
    if (m_everything)
        return false;
    if (m_hiddenNames.contains(e.name))
        return true;
    if (m_types.isEmpty() || e.isDir)
        return false;
    return std::none_of(m_types.cbegin(), m_types.cend(), [&e](const QString &type) {
        return type.startsWith(QLatin1String("ext:"))
                   ? e.extension().compare(QStringView(type).mid(4), Qt::CaseInsensitive) == 0
                   : FileTypes::matches(type.mid(5), e.mimeName);
    });
}

bool FileSortProxy::filterAcceptsRow(int row, const QModelIndex &) const {
    return !isHidden(row) && !isFilteredOut(row);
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
    switch (Column(left.column())) {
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
        result = QString::localeAwareCompare(m_model->text(a, Column(left.column())),
                                             m_model->text(b, Column(left.column())));
        break;
    }
    // Equal values fall back to the name, A to Z either way.
    if (result == 0) {
        const int byName = m_model->compareNames(a, b);
        return descending ? byName > 0 : byName < 0;
    }
    return result < 0;
}
