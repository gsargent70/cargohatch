#pragma once

#include <QDateTime>
#include <QMap>
#include <QString>
#include <QStringList>

#include "viewformat.h"

class QSettings;

// How one column looks in Details and Power, in every tab (VIEW-03).
struct ColumnLook {
    enum class Align { Usual, Left, Centre, Right };

    // A heading of the user's own; empty for the usual one.
    QString title;
    // One of Theme::hueNames(), or empty for the usual text colour.
    QString color;
    bool bold = false;
    bool italic = false;
    Align align = Align::Usual;
    // Text too long for the column loses its middle rather than its end.
    bool middleElide = false;
    // The width it starts with when it's turned on; 0 for the usual one.
    int width = 0;
    // The first click on its heading sorts the other way round.
    bool reverseFirst = false;

    bool operator==(const ColumnLook &o) const {
        return title == o.title && color == o.color && bold == o.bold && italic == o.italic && align == o.align &&
               middleElide == o.middleElide && width == o.width && reverseFirst == o.reverseFirst;
    }
    bool isUsual() const { return *this == ColumnLook(); }
};

// How the file lists look, the same in every tab: what's drawn on thumbnails
// and which files get them, the columns' colours, lines and graphs, dates and
// names as they're written, and which details tiles and tips show.
//
// Like ListMouseOptions, the options in use are the program's; the lists read
// them as they draw. Only for the main thread: work handed to another thread
// takes a copy of what it needs.
struct ListLook {
    // VIEW-09: how a picture goes into its square. Reduce never enlarges;
    // Enlarge and Pixels fill the square with small ones too, smoothly or
    // with square pixels; Fill cuts off what doesn't fit.
    enum class Fit { Reduce, Enlarge, Pixels, Fill };
    // VIEW-11.
    enum class FolderPicture { Off, One, Four };
    // VIEW-06.
    enum class Line { None, Solid, Dots, Dashes };
    // VIEW-05.
    enum class Seconds { None, Whole, Thousandths };
    // VIEW-18.
    enum class HideExtensions { Never, All, Listed };

    // VIEW-08: what goes with the picture.
    bool thumbNames = true;
    bool thumbBorders = false;
    bool thumbBadges = false;
    bool thumbDimensions = false;
    bool thumbFilm = false;
    Fit thumbFit = Fit::Reduce;
    FolderPicture folderPicture = FolderPicture::Four;
    // Files that stand for their folder, as patterns, before its pictures.
    static QString usualFolderPictureNames();
    QString folderPictureNames = usualFolderPictureNames();
    // VWR-11, VWR-09.
    bool textThumbs = true;
    bool waveforms = true;

    QMap<Column, ColumnLook> columns;
    ColumnLook column(Column column) const { return columns.value(column); }
    QString columnTitle(Column column) const;
    int columnWidth(Column column) const;
    bool startsReversed(Column column) const;

    // VIEW-04: bars behind sizes and dates.
    bool graphs = false;

    bool friendlyDates = false;
    Seconds seconds = Seconds::None;
    // `date` as the lists write it; `today` decides which days are Today,
    // Yesterday and named.
    QString dateText(const QDateTime &date, const QDate &today = QDate::currentDate()) const;

    Line rowLines = Line::None;
    Line columnLines = Line::None;
    bool shadeRows = false;
    // How much the lines stand out, in percent.
    int lineStrength = 25;

    // VIEW-07.
    bool fullRow = true;
    bool tickBoxes = false;
    // VIEW-13: arrows on folders in Details and Power that open them in
    // place, under them.
    bool folderArrows = false;

    HideExtensions hideExtensions = HideExtensions::Never;
    // Without dots, separated by ; , or spaces.
    QString hiddenExtensions;
    bool tameCapitals = false;
    bool stripMarks = false;
    // A file's name as the lists show it. The file's own name is what
    // everything else uses: renaming, finding, copying. The extension of a
    // program always shows, so one can't pass for a picture.
    QString shownName(const QString &name, bool isDir, const QString &mimeName) const;

    // VIEW-12, VIEW-20: the details tiles and tips show, by kind of item
    // (DetailFields); a kind that isn't here has the usual ones.
    QMap<QString, QStringList> tileFields;
    QMap<QString, QStringList> tipFields;

    bool operator==(const ListLook &o) const;
    bool operator!=(const ListLook &o) const { return !(*this == o); }

    static ListLook load(QSettings &settings);
    void save(QSettings &settings) const;

    static void setCurrent(const ListLook &look);
    static const ListLook &current();
};

// The details an item can show under its name in Tiles, and in the tip over
// it (VIEW-12, VIEW-20).
namespace DetailFields {

// The kinds of item with details of their own: "folder", "picture",
// "music", "video", "document" and "other", for the rest.
QStringList kinds();
QString kindTitle(const QString &kind);
QString kindOf(bool isDir, const QString &mimeName);

// Every detail, by id: a column's id, or one read from inside the file.
QStringList all();
QString title(const QString &field);
// Whether it's read from inside the file (FileFacts), not listed already.
bool isFact(const QString &field);

// What tiles and tips show until they're changed.
QStringList usualTile(const QString &kind);
QStringList usualTip(const QString &kind);
QStringList tile(const ListLook &look, const QString &kind);
QStringList tip(const ListLook &look, const QString &kind);

} // namespace DetailFields
