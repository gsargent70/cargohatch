#pragma once

#include <QCollator>
#include <QDate>
#include <QSet>
#include <QTimer>
#include <QSortFilterProxyModel>
#include <QStringList>

#include "globalfilter.h"
#include "grouping.h"
#include "quickfilter.h"
#include "viewformat.h"

class FileModel;

// Sorts a folder's items (SORT-01 to SORT-03): by any column, either way,
// with folders before files, after them or mixed in. Folders stay in their
// place when the order is reversed, as people expect. Items hidden by the
// global filters or the filter bar are left out (FILT-03, FILT-01).
class FileSortProxy : public QSortFilterProxyModel {
    Q_OBJECT

public:
    explicit FileSortProxy(FileModel *model, QObject *parent = nullptr);

    FileModel *fileModel() const { return m_model; }

    ViewFormat::FolderOrder folderOrder() const { return m_folderOrder; }
    void setFolderOrder(ViewFormat::FolderOrder order);
    // Folders sort by name A to Z whatever the column (SORT-02).
    bool keepsFoldersAlphabetical() const { return m_foldersAlphabetical; }
    void setKeepFoldersAlphabetical(bool keep);

    const GlobalFilter &globalFilter() const { return m_filter; }
    void setGlobalFilter(const GlobalFilter &filter);

    const QuickFilter &quickFilter() const { return m_quick; }
    void setQuickFilter(const QuickFilter &filter);

    // FILT-05: the global filters, the type filter and items hidden by hand
    // are all set aside; only names that are never shown stay hidden.
    bool showsEverything() const { return m_everything; }
    void setShowEverything(bool on);
    // SEL-07: names hidden by hand, for now.
    const QSet<QString> &hiddenNames() const { return m_hiddenNames; }
    void setHiddenNames(const QSet<QString> &names);
    // FILT-08: only files of these sorts, and every folder: "type:picture"
    // for one of FileTypes::ids(), "ext:jpg" for an extension, "ext:" for
    // none. Empty shows all.
    const QStringList &typeFilter() const { return m_types; }
    void setTypeFilter(const QStringList &types);
    // FILT-02: what the tab's format leaves out.
    const FormatFilter &formatFilter() const { return m_formatFilter; }
    void setFormatFilter(const FormatFilter &filter);
    // Whether that's why the item in the model's `row` isn't showing.
    bool isLeftOut(int row) const;

    // Why the item in the model's `row` isn't showing. Never shown is also
    // hidden (FILT-04).
    bool isNeverShown(int row) const;
    bool isHidden(int row) const;
    bool isFilteredOut(int row) const;

    // VIEW-04: how big or how new the item is among those shown, from 0 to
    // 1, for the bar behind its size or date; -1 where there's none.
    double share(const QModelIndex &index) const;

    // Re-sorts after the name comparison rules change.
    void resort();

    // VIEW-15: items in groups by a column, each under a heading row that
    // can be folded away. Folders get a group of their own, first, with
    // `foldersApart`. VIEW-28: with `onesTogether`, items alone in their
    // group share one, last, called Groups of One.
    void setGrouping(bool on, Column column = Column::Name, bool reversed = false, bool foldersApart = false,
                     bool onesTogether = false);
    // The id of that group.
    static QString onesId();
    // SORT-05: sorts by place in `names` (an item's name as the model has
    // it), items not in it after, by the sort column; off when empty.
    void setOwnOrder(const QStringList &names);
    bool hasOwnOrder() const { return m_ownOn; }
    bool isGrouped() const { return m_grouped; }
    Column groupColumn() const { return m_groupBy; }
    // The group of the item in the model's `row`.
    GroupKey groupOf(int row) const;
    // How many of a group's items pass the filters, folded away or not.
    int groupCount(const QString &id) const;
    bool isCollapsed(const QString &id) const { return m_collapsed.contains(id); }
    void setCollapsed(const QString &id, bool collapsed);
    const QSet<QString> &collapsedGroups() const { return m_collapsed; }
    void setCollapsedGroups(const QSet<QString> &ids);
    // The ids of every group there is.
    QStringList groupIds() const;
    // How many items pass the filters, in folded groups too.
    int shownItems() const;

protected:
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override;

private:
    FileModel *m_model;
    ViewFormat::FolderOrder m_folderOrder = ViewFormat::FolderOrder::FoldersFirst;
    bool m_foldersAlphabetical = false;
    GlobalFilter m_filter;
    GlobalFilter::Matcher m_matcher;
    QuickFilter m_quick;
    QuickFilter::Matcher m_quickMatcher;
    bool m_everything = false;
    QSet<QString> m_hiddenNames;
    QStringList m_types;
    // The two sorts of it.
    QStringList m_kinds, m_labels;
    FormatFilter m_formatFilter;
    FormatFilter::Matcher m_formatMatcher;
    // The least and the most in each column, until the list changes.
    mutable QHash<int, QPair<double, double>> m_spans;

    // The usual comparison of two items side by side.
    bool itemLess(int a, int b, int column, bool descending) const;
    void sourceChanged();
    bool m_ownOn = false;
    QHash<QString, int> m_ownRanks;
    void updateHeaders();
    int compareGroups(const GroupKey &a, const GroupKey &b) const;
    bool m_grouped = false;
    Column m_groupBy = Column::Name;
    bool m_groupsReversed = false;
    bool m_foldersApart = false;
    bool m_onesTogether = false;
    // The group the item in the model's `row` would have on its own.
    GroupKey ownGroupOf(int row) const;
    // VIEW-28: how many items there are in each group of their own, not
    // counting hidden ones; filters on the list don't move items between
    // groups.
    int ownGroupSize(const QString &id) const;
    // After what's hidden changes: who is alone in a group may have too.
    void regroupOnes();
    mutable QHash<QString, int> m_ownSizes;
    mutable bool m_ownSizesDirty = true;
    // The groups that had one item when the rows were last sorted, and
    // whether rows have come or gone since: both can move others.
    QSet<QString> m_alone;
    bool m_rowsChanged = false;
    QSet<QString> m_collapsed;
    mutable QDate m_today;
    mutable QHash<int, GroupKey> m_keys;
    mutable QHash<QString, int> m_counts;
    mutable bool m_countsDirty = true;
    QTimer m_headerTimer;
    QCollator m_collator;
};
