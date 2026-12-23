#include "grouping.h"

#include <QCoreApplication>
#include <QLocale>

#include "filemodel.h"

namespace Grouping {
namespace {

QString tr(const char *text) {
    return QCoreApplication::translate("Grouping", text);
}

// The letter a name is filed under: its first, without accents, so "É"
// goes with E.
QChar firstLetter(const QString &name) {
    for (const QChar c : name) {
        if (!c.isLetterOrNumber())
            continue;
        const QString plain = QString(c).normalized(QString::NormalizationForm_D);
        return plain.isEmpty() ? c.toUpper() : plain.at(0).toUpper();
    }
    return {};
}

GroupKey byLetter(const QString &name) {
    const QChar c = firstLetter(name);
    if (c.isNull())
        return {5, "other", tr("Other")};
    if (c.isDigit())
        return {0, "0-9", tr("0–9")};
    if (c >= 'A' && c <= 'H')
        return {1, "a-h", tr("A–H")};
    if (c >= 'I' && c <= 'P')
        return {2, "i-p", tr("I–P")};
    if (c >= 'Q' && c <= 'Z')
        return {3, "q-z", tr("Q–Z")};
    // Other alphabets get a group for each letter.
    return {4, QString(c), QString(c)};
}

// Groups that are just the text in the column; `none` for items with none.
GroupKey byText(const QString &text, const QString &none) {
    // An id of its own, as an empty one would be taken for no group.
    if (text.isEmpty())
        return {1, QStringLiteral("\x01" "none"), none};
    return {0, text, text};
}

} // namespace

bool canGroupBy(Column column) {
    return column != Column::Checksum && column != Column::FullPath && column != Column::Count;
}

GroupKey sizeGroup(qint64 bytes) {
    if (bytes <= 0)
        return {0, "empty", tr("Empty")};
    if (bytes < 16 * 1024)
        return {1, "tiny", tr("Tiny (under 16 KB)")};
    if (bytes < 1024 * 1024)
        return {2, "small", tr("Small (16 KB to 1 MB)")};
    if (bytes < 128LL * 1024 * 1024)
        return {3, "medium", tr("Medium (1 to 128 MB)")};
    if (bytes < 1024LL * 1024 * 1024)
        return {4, "large", tr("Large (128 MB to 1 GB)")};
    if (bytes < 4LL * 1024 * 1024 * 1024)
        return {5, "huge", tr("Huge (1 to 4 GB)")};
    return {6, "gigantic", tr("Gigantic (over 4 GB)")};
}

GroupKey dateGroup(const QDateTime &when, const QDate &today) {
    if (!when.isValid())
        return {1000000, "none", tr("No Date")};
    const QDate day = when.toLocalTime().date();
    if (day > today)
        return {0, "later", tr("Later")};
    if (day == today)
        return {1, "today", tr("Today")};
    if (day == today.addDays(-1))
        return {2, "yesterday", tr("Yesterday")};
    // Weeks start on the day the language says.
    const int first = int(QLocale().firstDayOfWeek());
    const QDate weekStart = today.addDays(-((today.dayOfWeek() - first + 7) % 7));
    if (day >= weekStart)
        return {3, "this-week", tr("Earlier This Week")};
    if (day >= weekStart.addDays(-7))
        return {4, "last-week", tr("Last Week")};
    const QDate monthStart(today.year(), today.month(), 1);
    if (day >= monthStart)
        return {5, "this-month", tr("Earlier This Month")};
    if (day >= monthStart.addMonths(-1))
        return {6, "last-month", tr("Last Month")};
    if (day.year() == today.year())
        return {7, "this-year", tr("Earlier This Year")};
    if (day.year() == today.year() - 1)
        return {8, "last-year", tr("Last Year")};
    // Older ones by year, newest first.
    return {9 + (today.year() - 2 - day.year()), QString::number(day.year()), QString::number(day.year())};
}

GroupKey keyOf(const FileModel *model, int row, Column column, bool foldersApart, const QDate &today) {
    const FileEntry &e = model->entry(row);
    if (foldersApart && e.isDir)
        return {-1000000, QStringLiteral("\x01" "folders"), tr("Folders")};
    switch (column) {
    case Column::Name: return byLetter(model->shownName(row));
    case Column::Extension: return byText(e.extension().toLower(), tr("No Extension"));
    case Column::Size:
        if (e.isDir) {
            const qint64 size = model->folderSize(e.name);
            return size < 0 ? GroupKey{-1, "folders", tr("Folders")} : sizeGroup(size);
        }
        return sizeGroup(e.size);
    case Column::PackedSize:
        if (e.isDir || e.packedSize < 0)
            return {100, "unknown", tr("Unknown")};
        return sizeGroup(e.packedSize);
    case Column::Ratio: {
        if (e.isDir || e.packedSize < 0 || e.size <= 0)
            return {100, "unknown", tr("Unknown")};
        const int percent = qRound(100.0 * double(e.packedSize) / double(e.size));
        if (percent < 25)
            return {0, "25", tr("Under 25%")};
        if (percent < 50)
            return {1, "50", tr("25% to 50%")};
        if (percent < 75)
            return {2, "75", tr("50% to 75%")};
        if (percent <= 100)
            return {3, "100", tr("75% to 100%")};
        return {4, "more", tr("Bigger Than the File")};
    }
    case Column::Modified: return dateGroup(e.modified, today);
    case Column::Created: return dateGroup(e.created, today);
    case Column::Accessed: return dateGroup(e.accessed, today);
    case Column::Added: return dateGroup(e.added, today);
    case Column::Location: return byText(e.folderPart(), tr("This Folder"));
    case Column::LinkTarget: return byText(e.linkTarget, tr("Not a Link"));
    case Column::Method: return byText(e.method, tr("None"));
    case Column::Rating: {
        const int stars = model->rating(row);
        // Most first, as sorting by it does.
        if (stars > 0)
            return {5 - stars, QString::number(stars), QString(stars, QChar(0x2605))};
        return {5, "none", tr("None")};
    }
    case Column::Labels: {
        // Under the first of its labels, in the order of the list of them.
        QString first;
        for (const QString &label : Labels::namesNow(e.notes.labels))
            if (first.isEmpty() || Labels::place(label) < Labels::place(first))
                first = label;
        if (first.isEmpty())
            return {1000, "none", tr("No Label")};
        return {Labels::place(first), "label:" + first, first};
    }
    case Column::Comment: return byText(e.notes.comment.section('\n', 0, 0), tr("No Comment"));
    case Column::Type:
    case Column::Permissions:
    case Column::Owner:
    case Column::Group:
    case Column::FullPath:
    case Column::Checksum: return byText(model->text(row, column), tr("None"));
    case Column::Count: break;
    }
    return {};
}

} // namespace Grouping
