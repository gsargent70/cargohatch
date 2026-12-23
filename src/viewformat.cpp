#include "viewformat.h"

#include <QCoreApplication>
#include <QRegularExpression>
#include <QUrl>

#include "grouping.h"
#include "textsize.h"
#include "theme.h"

namespace Columns {
namespace {

const char *const kIds[] = {"name",     "ext",         "size",  "type",  "modified", "created",
                            "accessed", "permissions", "owner", "group", "target",   "path",
                            "packed",   "ratio",       "crc",   "method",   "added",
                            "location", "rating",      "labels",   "comment"};

} // namespace

QString id(Column column) {
    return kIds[int(column)];
}

Column fromId(const QString &id, bool *ok) {
    for (int i = 0; i < count(); ++i)
        if (id == kIds[i]) {
            if (ok)
                *ok = true;
            return Column(i);
        }
    if (ok)
        *ok = false;
    return Column::Name;
}

QString title(Column column) {
    switch (column) {
    case Column::Name: return QCoreApplication::translate("Columns", "Name");
    case Column::Extension: return QCoreApplication::translate("Columns", "Extension");
    case Column::Size: return QCoreApplication::translate("Columns", "Size");
    case Column::Type: return QCoreApplication::translate("Columns", "Type");
    case Column::Modified: return QCoreApplication::translate("Columns", "Modified");
    case Column::Created: return QCoreApplication::translate("Columns", "Created");
    case Column::Accessed: return QCoreApplication::translate("Columns", "Accessed");
    case Column::Permissions: return QCoreApplication::translate("Columns", "Permissions");
    case Column::Owner: return QCoreApplication::translate("Columns", "Owner");
    case Column::Group: return QCoreApplication::translate("Columns", "Group");
    case Column::LinkTarget: return QCoreApplication::translate("Columns", "Link Target");
    case Column::FullPath: return QCoreApplication::translate("Columns", "Full Path");
    case Column::PackedSize: return QCoreApplication::translate("Columns", "Packed Size");
    case Column::Ratio: return QCoreApplication::translate("Columns", "Ratio");
    case Column::Checksum: return QCoreApplication::translate("Columns", "CRC");
    case Column::Method: return QCoreApplication::translate("Columns", "Method");
    case Column::Added: return QCoreApplication::translate("Columns", "Date Added");
    case Column::Location: return QCoreApplication::translate("Columns", "Location");
    case Column::Rating: return QCoreApplication::translate("Columns", "Rating");
    case Column::Labels: return QCoreApplication::translate("Columns", "Labels");
    case Column::Comment: return QCoreApplication::translate("Columns", "Comment");
    case Column::Count: break;
    }
    return {};
}

int defaultWidth(Column column) {
    switch (column) {
    case Column::Name: return 320;
    case Column::Extension: return 80;
    case Column::Size: return 90;
    case Column::Type: return 160;
    case Column::Permissions: return 100;
    case Column::Owner:
    case Column::Group: return 90;
    case Column::LinkTarget:
    case Column::FullPath: return 300;
    case Column::Location: return 200;
    case Column::Labels: return 120;
    case Column::Comment: return 250;
    case Column::PackedSize: return 90;
    case Column::Ratio: return 60;
    case Column::Rating: return 100;
    case Column::Checksum: return 90;
    case Column::Method: return 130;
    default: return 150; // dates
    }
}

bool rightAligned(Column column) {
    return column == Column::Size || column == Column::PackedSize || column == Column::Ratio;
}

bool sortsDescendingFirst(Column column) {
    return column == Column::Size || column == Column::Modified || column == Column::Created ||
           column == Column::Accessed || column == Column::PackedSize || column == Column::Ratio ||
           column == Column::Added || column == Column::Rating;
}

} // namespace Columns

namespace {

const char *const kModes[] = {"large-icons", "small-icons", "list", "details", "power", "thumbnails", "tiles"};
const char *const kOrders[] = {"folders-first", "files-first", "mixed"};
const char *const kFlats[] = {"off", "mixed", "files", "grouped"};

} // namespace

bool ViewFormat::hasColumn(Column column) const {
    return std::any_of(columns.begin(), columns.end(), [column](const ColumnState &c) { return c.column == column; });
}

void ViewFormat::setColumnVisible(Column column, bool visible) {
    if (column == Column::Name || visible == hasColumn(column))
        return;
    if (visible)
        columns << ColumnState{column, Columns::defaultWidth(column)};
    else
        columns.removeIf([column](const ColumnState &c) { return c.column == column; });
}

QString ViewFormat::modeId(Mode mode) {
    return kModes[int(mode)];
}

QString ViewFormat::modeTitle(Mode mode) {
    switch (mode) {
    case Mode::LargeIcons: return QCoreApplication::translate("ViewFormat", "Large Icons");
    case Mode::SmallIcons: return QCoreApplication::translate("ViewFormat", "Small Icons");
    case Mode::List: return QCoreApplication::translate("ViewFormat", "List");
    case Mode::Details: return QCoreApplication::translate("ViewFormat", "Details");
    case Mode::Power: return QCoreApplication::translate("ViewFormat", "Power");
    case Mode::Thumbnails: return QCoreApplication::translate("ViewFormat", "Thumbnails");
    case Mode::Tiles: return QCoreApplication::translate("ViewFormat", "Tiles");
    case Mode::Count: break;
    }
    return {};
}

QString ViewFormat::flatTitle(Flat flat) {
    switch (flat) {
    case Flat::Off: return QCoreApplication::translate("ViewFormat", "Off");
    case Flat::Mixed: return QCoreApplication::translate("ViewFormat", "Files and Folders");
    case Flat::FilesOnly: return QCoreApplication::translate("ViewFormat", "Files Only");
    case Flat::Grouped: return QCoreApplication::translate("ViewFormat", "Grouped by Folder");
    case Flat::Count: break;
    }
    return {};
}

ViewFormat ViewFormat::look() const {
    ViewFormat format = *this;
    format.filter = {};
    format.types.clear();
    format.names = {};
    format.tabColor.clear();
    return format;
}

QString ViewFormat::toString() const {
    QStringList cols;
    for (const ColumnState &c : columns)
        cols << QString("%1:%2").arg(Columns::id(c.column)).arg(c.width);
    // What's typed in a filter can have any of the signs used here in it.
    const auto encoded = [](const QString &text) { return QString::fromLatin1(QUrl::toPercentEncoding(text)); };
    QString filterText;
    if (filter.isActive()) {
        filterText = ";filter=" + encoded(filter.text) + ";filterMode=";
        const QuickFilter::Mode &m = filter.mode;
        for (const auto &[on, letter] : {std::pair(m.ignoreAccents, 'a'), std::pair(m.ignoreExtensions, 'e'),
                                         std::pair(m.anyWord, 'w'), std::pair(m.partial, 'p'), std::pair(m.regex, 'r')})
            if (on)
                filterText += QLatin1Char(letter);
    }
    if (!types.isEmpty()) {
        QStringList list;
        for (const QString &type : types)
            list << encoded(type);
        filterText += ";types=" + list.join(',');
    }
    filterText += names.toString();
    return
        QString("mode=%1;columns=%2;sort=%3;reverse=%4;folders=%5")
        .arg(modeId(mode), cols.join(','), Columns::id(sortColumn))
        .arg(reverse ? 1 : 0)
        .arg(kOrders[int(folderOrder)]) +
        (wideName ? QStringLiteral(";wideName=1") : QString()) +
        (thumbnailSize != 128 ? QStringLiteral(";thumbnails=%1").arg(thumbnailSize) : QString()) +
        (flat != Flat::Off ? QStringLiteral(";flat=%1").arg(kFlats[int(flat)]) : QString()) +
        (ownOrder ? QStringLiteral(";own=1") : QString()) +
        (grouped ? QStringLiteral(";group=%1").arg(Columns::id(groupBy)) : QString()) +
        (groupsReversed ? QStringLiteral(";groupReverse=1") : QString()) +
        (foldersApart ? QStringLiteral(";foldersApart=1") : QString()) +
        (onesTogether ? QStringLiteral(";onesTogether=1") : QString()) +
        (textSize > 0 ? QStringLiteral(";text=%1").arg(textSize) : QString()) +
        (!tabColor.isEmpty() ? QStringLiteral(";tabColor=%1").arg(tabColor) : QString()) + filterText;
}

std::optional<ViewFormat> ViewFormat::findIn(const QString &text) {
    // toString() has no spaces in it, and always starts with these two.
    static const QRegularExpression format(QStringLiteral("\\bmode=([a-z-]+);columns=[^\\s\"'<>]+"));
    const QRegularExpressionMatch match = format.match(text.left(1 << 20));
    if (!match.hasMatch() || std::none_of(std::begin(kModes), std::end(kModes), [&match](const char *mode) {
            return match.captured(1) == QLatin1String(mode);
        }))
        return {};
    return fromString(match.captured());
}

ViewFormat ViewFormat::fromString(const QString &text) {
    ViewFormat format;
    for (const QString &part : text.split(';', Qt::SkipEmptyParts)) {
        const QString key = part.section('=', 0, 0).trimmed();
        const QString value = part.section('=', 1).trimmed();
        if (format.names.read(key, value))
            continue;
        if (key == "mode") {
            for (int i = 0; i < int(Mode::Count); ++i)
                if (value == kModes[i])
                    format.mode = Mode(i);
        } else if (key == "columns") {
            QList<ColumnState> cols;
            for (const QString &entry : value.split(',', Qt::SkipEmptyParts)) {
                bool ok = false;
                const Column column = Columns::fromId(entry.section(':', 0, 0), &ok);
                if (!ok || std::any_of(cols.begin(), cols.end(), [column](auto &c) { return c.column == column; }))
                    continue;
                bool widthOk = false;
                const int width = entry.section(':', 1).toInt(&widthOk);
                cols << ColumnState{column, widthOk && width > 10 ? qMin(width, 10000) : Columns::defaultWidth(column)};
            }
            if (!cols.isEmpty()) {
                if (!std::any_of(cols.begin(), cols.end(), [](auto &c) { return c.column == Column::Name; }))
                    cols.prepend({Column::Name, Columns::defaultWidth(Column::Name)});
                format.columns = cols;
            }
        } else if (key == "sort") {
            bool ok = false;
            const Column column = Columns::fromId(value, &ok);
            if (ok)
                format.sortColumn = column;
        } else if (key == "reverse") {
            format.reverse = value == "1";
        } else if (key == "wideName") {
            format.wideName = value == "1";
        } else if (key == "thumbnails") {
            bool ok = false;
            const int size = value.toInt(&ok);
            if (ok)
                format.thumbnailSize = qBound(32, size, 512);
        } else if (key == "text") {
            bool ok = false;
            const int size = value.toInt(&ok);
            if (ok && size > 0)
                format.textSize = qBound(TextSize::steps().first(), size, TextSize::steps().last());
        } else if (key == "tabColor") {
            if (Theme::hueNames().contains(value))
                format.tabColor = value;
        } else if (key == "filter") {
            format.filter.text = QUrl::fromPercentEncoding(value.toLatin1());
        } else if (key == "filterMode") {
            QuickFilter::Mode &m = format.filter.mode;
            m.ignoreAccents = value.contains('a');
            m.ignoreExtensions = value.contains('e');
            m.anyWord = value.contains('w');
            m.partial = value.contains('p');
            m.regex = value.contains('r');
        } else if (key == "types") {
            for (const QString &type : value.split(',', Qt::SkipEmptyParts))
                format.types << QUrl::fromPercentEncoding(type.toLatin1());
        } else if (key == "group") {
            bool ok = false;
            const Column column = Columns::fromId(value, &ok);
            if (ok && Grouping::canGroupBy(column)) {
                format.grouped = true;
                format.groupBy = column;
            }
        } else if (key == "own") {
            format.ownOrder = value == "1";
        } else if (key == "groupReverse") {
            format.groupsReversed = value == "1";
        } else if (key == "foldersApart") {
            format.foldersApart = value == "1";
        } else if (key == "onesTogether") {
            format.onesTogether = value == "1";
        } else if (key == "flat") {
            for (int i = 0; i < int(Flat::Count); ++i)
                if (value == kFlats[i])
                    format.flat = Flat(i);
        } else if (key == "folders") {
            for (int i = 0; i < 3; ++i)
                if (value == kOrders[i])
                    format.folderOrder = FolderOrder(i);
        }
    }
    return format;
}
