#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

#include "formatfilter.h"
#include "quickfilter.h"

// The columns a file list can show (VIEW-02). The order here is the model's
// column order; what the user sees is set by the format.
enum class Column {
    Name,
    Extension,
    Size,
    Type,
    Modified,
    Created,
    Accessed,
    Permissions,
    Owner,
    Group,
    LinkTarget,
    FullPath,
    // ARC-07: inside archives.
    PackedSize,
    Ratio,
    Checksum,
    Method,
    // COLL-01: when a link was made, which for a collection's member is
    // when it was added.
    Added,
    // VIEW-14: in Flat View, the sub-folder an item is in.
    Location,
    // VIEW-24: the stars a picture says it has, set by clicking them.
    Rating,
    // FCMD-05, FCMD-04.
    Labels,
    Comment,
    Count
};

namespace Columns {

constexpr int count() { return int(Column::Count); }
// Stable names, used in the settings file.
QString id(Column column);
Column fromId(const QString &id, bool *ok = nullptr);
// The heading, translated.
QString title(Column column);
int defaultWidth(Column column);
bool rightAligned(Column column);
// Sizes and dates sort biggest and newest first the first time their
// heading is clicked; names sort A to Z (SORT-01).
bool sortsDescendingFirst(Column column);

} // namespace Columns

// How one tab shows its folder: the view mode (VIEW-01), the columns in
// Details and Power modes, and the sort (SORT-01, SORT-02). Each tab has its
// own; new tabs start from the default format.
struct ViewFormat {
    enum class Mode { LargeIcons, SmallIcons, List, Details, Power, Thumbnails, Tiles, Count };
    enum class FolderOrder { FoldersFirst, FilesFirst, Mixed };
    // VIEW-14: Flat View lists what's in every sub-folder too: with the
    // folders among the files, without them, or grouped by folder.
    enum class Flat { Off, Mixed, FilesOnly, Grouped, Count };

    struct ColumnState {
        Column column;
        int width;
    };

    Mode mode = Mode::Details;
    // Visible columns, left to right. Name is always among them.
    QList<ColumnState> columns = {{Column::Name, 320}, {Column::Size, 90}, {Column::Type, 160}, {Column::Modified, 150}};
    // VIEW-26: Name was dragged wider than the list has room for, so it
    // keeps its width instead of giving way to the other columns.
    bool wideName = false;
    Column sortColumn = Column::Name;
    // SORT-05: in the order dragged into place, kept for each folder
    // (OwnOrder), instead of by sortColumn.
    bool ownOrder = false;
    bool reverse = false;
    // VIEW-08: how many pixels across the pictures are in Thumbnails.
    int thumbnailSize = 128;
    FolderOrder folderOrder = FolderOrder::FoldersFirst;
    Flat flat = Flat::Off;
    // VIEW-15: grouped by a column in Details and Power, the groups in
    // reverse order, folders in a group of their own. VIEW-28: groups with
    // only one item in them together, under one heading at the end.
    bool grouped = false;
    Column groupBy = Column::Name;
    bool groupsReversed = false;
    bool foldersApart = false;
    bool onesTogether = false;
    // FMT-01: the text's size in percent (TextSize), or 0 for the size it
    // has everywhere.
    int textSize = 0;
    // FMT-01: what the filter bar and View → Show Only leave in the list.
    // Only formats saved for a folder or by name have them
    // (FolderTab::formatToSave); a tab's own format never does.
    QuickFilter filter;
    QStringList types;
    // FILT-02: the same goes for these, the format's own.
    FormatFilter names;
    // FMT-08: and for the colour the format gives its tab, one of
    // Theme::hueNames(), or empty.
    QString tabColor;
    bool isFiltered() const { return filter.isActive() || !types.isEmpty() || names.isActive(); }
    // Without the filters and the tab's colour.
    ViewFormat look() const;
    // The column the list is grouped by now, if any: Location in Flat View's
    // grouped mode.
    bool groupsNow() const { return isDetailed() && (grouped || flat == Flat::Grouped); }
    Column groupColumn() const { return flat == Flat::Grouped ? Column::Location : groupBy; }

    bool hasColumn(Column column) const;
    void setColumnVisible(Column column, bool visible);

    // A short text form for the settings file, e.g.
    // "mode=details;columns=name:320,size:90;sort=size;reverse=1".
    QString toString() const;
    // Unknown or broken parts keep their defaults.
    static ViewFormat fromString(const QString &text);
    // FMT-07: the first format in a text from anywhere, such as a message
    // it was pasted into; none if there isn't one.
    static std::optional<ViewFormat> findIn(const QString &text);

    static QString modeId(Mode mode);
    static QString modeTitle(Mode mode);
    static QString flatTitle(Flat flat);
    bool isDetailed() const { return mode == Mode::Details || mode == Mode::Power; }
};
