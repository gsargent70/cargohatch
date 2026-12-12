#pragma once

#include <QDate>
#include <QString>

#include "viewformat.h"

class FileModel;

// VIEW-15: which group an item goes in, when a list is grouped by a column.
struct GroupKey {
    // Groups come in this order, then by `id` for groups of equal order
    // (one per type, say).
    qint64 order = 0;
    // The same for every item in the group, and never a file's name.
    QString id;
    // The heading, translated.
    QString title;
    bool operator==(const GroupKey &o) const { return order == o.order && id == o.id; }
};

namespace Grouping {

// Whether a list can be grouped by `column`: not by a checksum or full path,
// which are different for nearly every item.
bool canGroupBy(Column column);

// The group of the item in the model's `row`. Folders go in a group of their
// own, before the rest, with `foldersApart`. `today` is for dates: Today,
// Yesterday and so on.
GroupKey keyOf(const FileModel *model, int row, Column column, bool foldersApart, const QDate &today);

// The size groups, smallest first: Empty, Tiny (under 16 KB), Small (under
// 1 MB), Medium (under 128 MB), Large (under 1 GB), Huge (under 4 GB) and
// Gigantic.
GroupKey sizeGroup(qint64 bytes);
// Today, Yesterday, Earlier This Week, Last Week, Earlier This Month, Last
// Month, Earlier This Year, Last Year, then a group for each year before;
// newest first.
GroupKey dateGroup(const QDateTime &when, const QDate &today);

} // namespace Grouping
