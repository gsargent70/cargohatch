#include "filesortproxy.h"

#include "filemodel.h"

FileSortProxy::FileSortProxy(FileModel *model, QObject *parent) :
    QSortFilterProxyModel(parent), m_model(model), m_matcher(m_filter) {
    setSourceModel(model);
    setDynamicSortFilter(true);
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

bool FileSortProxy::isHidden(int row) const {
    const FileEntry &e = m_model->entry(row);
    if (e.isParent)
        return false;
    return m_matcher.hides(e.name, e.isDir, e.isListedHidden);
}

bool FileSortProxy::isFilteredOut(int row) const {
    const FileEntry &e = m_model->entry(row);
    if (e.isParent)
        return false;
    return !m_quickMatcher.matches(e.name, e.isDir);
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
