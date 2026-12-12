#include "listlook.h"

#include "filefilter.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QRegularExpression>
#include <QSettings>

namespace {

ListLook s_current;

const char *const kFits[] = {"reduce", "enlarge", "pixels", "fill"};
const char *const kFolderPictures[] = {"off", "one", "four"};
const char *const kLines[] = {"none", "solid", "dots", "dashes"};
const char *const kSeconds[] = {"none", "whole", "thousandths"};
const char *const kHide[] = {"never", "all", "listed"};
const char *const kAligns[] = {"usual", "left", "centre", "right"};

// Choices are kept by name, so their order can change; one this version
// doesn't know leaves the default.
template <typename Enum, size_t N>
Enum choice(const QSettings &settings, const char *key, const char *const (&names)[N], Enum otherwise) {
    const QString name = settings.value(key).toString();
    for (size_t i = 0; i < N; ++i)
        if (name == QLatin1String(names[i]))
            return Enum(i);
    return otherwise;
}

QJsonObject fieldsToJson(const QMap<QString, QStringList> &fields) {
    QJsonObject json;
    for (auto it = fields.begin(); it != fields.end(); ++it)
        json.insert(it.key(), QJsonArray::fromStringList(it.value()));
    return json;
}

QMap<QString, QStringList> fieldsFromJson(const QJsonObject &json) {
    QMap<QString, QStringList> fields;
    for (auto it = json.begin(); it != json.end(); ++it) {
        if (!it.value().isArray() || !DetailFields::kinds().contains(it.key()))
            continue;
        QStringList known;
        for (const QJsonValue field : it.value().toArray())
            if (DetailFields::all().contains(field.toString()) && !known.contains(field.toString()))
                known << field.toString();
        fields.insert(it.key(), known);
    }
    return fields;
}

QJsonObject jsonAt(const QSettings &settings, const char *key) {
    return QJsonDocument::fromJson(settings.value(key).toString().toUtf8()).object();
}

QString jsonText(const QJsonObject &json) {
    return json.isEmpty() ? QString() : QString::fromUtf8(QJsonDocument(json).toJson(QJsonDocument::Compact));
}

QString tr(const char *text) {
    return QCoreApplication::translate("ListLook", text);
}

// Characters that change which way text runs, and show as nothing.
bool isDirectionMark(QChar c) {
    const ushort u = c.unicode();
    return u == 0x200E || u == 0x200F || u == 0x061C || (u >= 0x202A && u <= 0x202E) || (u >= 0x2066 && u <= 0x2069);
}

} // namespace

QString ListLook::usualFolderPictureNames() {
    return QStringLiteral("folder.*; cover.*; front.*; albumart*");
}

QString ListLook::columnTitle(Column column) const {
    const QString own = columns.value(column).title;
    return own.isEmpty() ? Columns::title(column) : own;
}

int ListLook::columnWidth(Column column) const {
    const int own = columns.value(column).width;
    return own > 0 ? own : Columns::defaultWidth(column);
}

bool ListLook::startsReversed(Column column) const {
    return Columns::sortsDescendingFirst(column) != columns.value(column).reverseFirst;
}

QString ListLook::dateText(const QDateTime &given, const QDate &today) const {
    if (!given.isValid())
        return {};
    const QDateTime date = given.toLocalTime();
    const QLocale locale;
    QString time = locale.toString(date.time(), QLocale::ShortFormat);
    if (seconds != Seconds::None) {
        // The language's short time with seconds put in after the minutes,
        // which its long one would follow with the time zone.
        QString format = locale.timeFormat(QLocale::ShortFormat);
        if (!format.contains('s')) {
            const int minutes = int(format.lastIndexOf('m'));
            const QString separator = format.contains('.') && !format.contains(':') ? "." : ":";
            if (minutes >= 0)
                format.insert(minutes + 1, separator + "ss");
        }
        if (seconds == Seconds::Thousandths)
            format.replace(QStringLiteral("ss"), QStringLiteral("ss.zzz"));
        time = locale.toString(date.time(), format);
    }
    if (friendlyDates) {
        const qint64 days = date.date().daysTo(today);
        if (days == 0)
            return tr("Today %1").arg(time);
        if (days == 1)
            return tr("Yesterday %1").arg(time);
        // Within the last week a day's name says which one it was.
        if (days > 1 && days < 7) {
            QString day = locale.standaloneDayName(date.date().dayOfWeek());
            if (!day.isEmpty())
                day[0] = day.at(0).toUpper();
            return QStringLiteral("%1 %2").arg(day, time);
        }
    }
    if (seconds == Seconds::None)
        return locale.toString(date, QLocale::ShortFormat);
    return locale.toString(date.date(), QLocale::ShortFormat) + ' ' + time;
}

QString ListLook::shownName(const QString &name, bool isDir, const QString &mimeName) const {
    QString shown = name;
    if (stripMarks)
        shown.removeIf(isDirectionMark);
    if (hideExtensions != HideExtensions::Never && !isDir) {
        const int dot = int(shown.lastIndexOf('.'));
        const QString extension = dot > 0 ? shown.mid(dot + 1) : QString();
        bool hide = !extension.isEmpty() && mimeName != QLatin1String("application/x-desktop") &&
                    !FileTypes::matches(QStringLiteral("program"), mimeName);
        if (hide && hideExtensions == HideExtensions::Listed) {
            static const QRegularExpression between(QStringLiteral("[;,\\s]+"));
            hide = false;
            for (QString listed : hiddenExtensions.split(between, Qt::SkipEmptyParts)) {
                while (listed.startsWith('*') || listed.startsWith('.'))
                    listed.remove(0, 1);
                hide = hide || listed.compare(extension, Qt::CaseInsensitive) == 0;
            }
        }
        if (hide)
            shown.truncate(dot);
    }
    if (tameCapitals && shown.size() > 1 && shown == shown.toUpper() && shown != shown.toLower()) {
        // READ ME.TXT as Read me.txt: the first letter keeps its capital.
        QString lower = shown.toLower();
        for (int i = 0; i < lower.size() && i < shown.size(); ++i)
            if (shown.at(i).isLetter()) {
                lower[i] = shown.at(i);
                break;
            }
        shown = lower;
    }
    return shown.isEmpty() ? name : shown;
}

bool ListLook::operator==(const ListLook &o) const {
    return thumbNames == o.thumbNames && thumbBorders == o.thumbBorders && thumbBadges == o.thumbBadges &&
           thumbDimensions == o.thumbDimensions && thumbFilm == o.thumbFilm && thumbFit == o.thumbFit &&
           folderPicture == o.folderPicture && folderPictureNames == o.folderPictureNames &&
           textThumbs == o.textThumbs && waveforms == o.waveforms && columns == o.columns && graphs == o.graphs &&
           friendlyDates == o.friendlyDates && seconds == o.seconds && rowLines == o.rowLines &&
           columnLines == o.columnLines && shadeRows == o.shadeRows && lineStrength == o.lineStrength &&
           fullRow == o.fullRow && tickBoxes == o.tickBoxes && folderArrows == o.folderArrows && hideExtensions == o.hideExtensions &&
           hiddenExtensions == o.hiddenExtensions && tameCapitals == o.tameCapitals && stripMarks == o.stripMarks &&
           tileFields == o.tileFields && tipFields == o.tipFields;
}

ListLook ListLook::load(QSettings &settings) {
    ListLook l;
    l.thumbNames = settings.value("thumbnails/names", l.thumbNames).toBool();
    l.thumbBorders = settings.value("thumbnails/borders", l.thumbBorders).toBool();
    l.thumbBadges = settings.value("thumbnails/badges", l.thumbBadges).toBool();
    l.thumbDimensions = settings.value("thumbnails/dimensions", l.thumbDimensions).toBool();
    l.thumbFilm = settings.value("thumbnails/film", l.thumbFilm).toBool();
    l.thumbFit = choice(settings, "thumbnails/fit", kFits, l.thumbFit);
    l.folderPicture = choice(settings, "thumbnails/folders", kFolderPictures, l.folderPicture);
    l.folderPictureNames = settings.value("thumbnails/folderNames", l.folderPictureNames).toString();
    l.textThumbs = settings.value("thumbnails/text", l.textThumbs).toBool();
    l.waveforms = settings.value("thumbnails/waveforms", l.waveforms).toBool();
    const QJsonObject columns = jsonAt(settings, "columns/looks");
    for (auto it = columns.begin(); it != columns.end(); ++it) {
        bool known = false;
        const Column column = Columns::fromId(it.key(), &known);
        if (!known)
            continue;
        const QJsonObject json = it.value().toObject();
        ColumnLook look;
        look.title = json["title"].toString();
        look.color = json["color"].toString();
        look.bold = json["bold"].toBool();
        look.italic = json["italic"].toBool();
        for (int i = 0; i < 4; ++i)
            if (json["align"].toString() == QLatin1String(kAligns[i]))
                look.align = ColumnLook::Align(i);
        look.middleElide = json["middle"].toBool();
        look.width = json["width"].toInt();
        if (look.width != 0)
            look.width = qBound(20, look.width, 2000);
        look.reverseFirst = json["reverse"].toBool();
        if (!look.isUsual())
            l.columns.insert(column, look);
    }
    l.graphs = settings.value("columns/graphs", l.graphs).toBool();
    l.friendlyDates = settings.value("dates/friendly", l.friendlyDates).toBool();
    l.seconds = choice(settings, "dates/seconds", kSeconds, l.seconds);
    l.rowLines = choice(settings, "list/rowLines", kLines, l.rowLines);
    l.columnLines = choice(settings, "list/columnLines", kLines, l.columnLines);
    l.shadeRows = settings.value("list/shadeRows", l.shadeRows).toBool();
    l.lineStrength = qBound(5, settings.value("list/lineStrength", l.lineStrength).toInt(), 100);
    l.fullRow = settings.value("list/fullRow", l.fullRow).toBool();
    l.tickBoxes = settings.value("list/tickBoxes", l.tickBoxes).toBool();
    l.folderArrows = settings.value("list/folderArrows", l.folderArrows).toBool();
    l.hideExtensions = choice(settings, "names/hideExtensions", kHide, l.hideExtensions);
    l.hiddenExtensions = settings.value("names/hiddenExtensions").toString();
    l.tameCapitals = settings.value("names/tameCapitals", l.tameCapitals).toBool();
    l.stripMarks = settings.value("names/stripMarks", l.stripMarks).toBool();
    l.tileFields = fieldsFromJson(jsonAt(settings, "details/tiles"));
    l.tipFields = fieldsFromJson(jsonAt(settings, "details/tips"));
    return l;
}

void ListLook::save(QSettings &settings) const {
    settings.setValue("thumbnails/names", thumbNames);
    settings.setValue("thumbnails/borders", thumbBorders);
    settings.setValue("thumbnails/badges", thumbBadges);
    settings.setValue("thumbnails/dimensions", thumbDimensions);
    settings.setValue("thumbnails/film", thumbFilm);
    settings.setValue("thumbnails/fit", QString::fromLatin1(kFits[int(thumbFit)]));
    settings.setValue("thumbnails/folders", QString::fromLatin1(kFolderPictures[int(folderPicture)]));
    settings.setValue("thumbnails/folderNames", folderPictureNames);
    settings.setValue("thumbnails/text", textThumbs);
    settings.setValue("thumbnails/waveforms", waveforms);
    QJsonObject looks;
    for (auto it = columns.begin(); it != columns.end(); ++it) {
        const ColumnLook &look = it.value();
        if (look.isUsual())
            continue;
        QJsonObject json;
        if (!look.title.isEmpty())
            json["title"] = look.title;
        if (!look.color.isEmpty())
            json["color"] = look.color;
        if (look.bold)
            json["bold"] = true;
        if (look.italic)
            json["italic"] = true;
        if (look.align != ColumnLook::Align::Usual)
            json["align"] = QString::fromLatin1(kAligns[int(look.align)]);
        if (look.middleElide)
            json["middle"] = true;
        if (look.width > 0)
            json["width"] = look.width;
        if (look.reverseFirst)
            json["reverse"] = true;
        looks.insert(Columns::id(it.key()), json);
    }
    settings.setValue("columns/looks", jsonText(looks));
    settings.setValue("columns/graphs", graphs);
    settings.setValue("dates/friendly", friendlyDates);
    settings.setValue("dates/seconds", QString::fromLatin1(kSeconds[int(seconds)]));
    settings.setValue("list/rowLines", QString::fromLatin1(kLines[int(rowLines)]));
    settings.setValue("list/columnLines", QString::fromLatin1(kLines[int(columnLines)]));
    settings.setValue("list/shadeRows", shadeRows);
    settings.setValue("list/lineStrength", lineStrength);
    settings.setValue("list/fullRow", fullRow);
    settings.setValue("list/tickBoxes", tickBoxes);
    settings.setValue("list/folderArrows", folderArrows);
    settings.setValue("names/hideExtensions", QString::fromLatin1(kHide[int(hideExtensions)]));
    settings.setValue("names/hiddenExtensions", hiddenExtensions);
    settings.setValue("names/tameCapitals", tameCapitals);
    settings.setValue("names/stripMarks", stripMarks);
    settings.setValue("details/tiles", jsonText(fieldsToJson(tileFields)));
    settings.setValue("details/tips", jsonText(fieldsToJson(tipFields)));
}

void ListLook::setCurrent(const ListLook &look) {
    s_current = look;
}

const ListLook &ListLook::current() {
    return s_current;
}

QStringList DetailFields::kinds() {
    return {"folder", "picture", "music", "video", "document", "other"};
}

QString DetailFields::kindTitle(const QString &kind) {
    if (kind == "folder")
        return tr("Folders");
    if (kind == "other")
        return tr("Everything else");
    return FileTypes::title(kind);
}

QString DetailFields::kindOf(bool isDir, const QString &mimeName) {
    if (isDir)
        return QStringLiteral("folder");
    for (const char *kind : {"picture", "music", "video", "document"})
        if (FileTypes::matches(QString::fromLatin1(kind), mimeName))
            return QString::fromLatin1(kind);
    return QStringLiteral("other");
}

QStringList DetailFields::all() {
    static const QStringList list = [] {
        QStringList ids;
        for (int c = 0; c < Columns::count(); ++c)
            if (Column(c) != Column::Name)
                ids << Columns::id(Column(c));
        return ids + QStringList{"dimensions", "length", "tagTitle", "artist", "album", "track", "genre"};
    }();
    return list;
}

bool DetailFields::isFact(const QString &field) {
    bool column = false;
    Columns::fromId(field, &column);
    return !column;
}

QString DetailFields::title(const QString &field) {
    bool known = false;
    const Column column = Columns::fromId(field, &known);
    if (known)
        return Columns::title(column);
    if (field == "dimensions")
        return tr("Dimensions");
    if (field == "length")
        return tr("Length");
    if (field == "tagTitle")
        return tr("Title");
    if (field == "artist")
        return tr("Artist");
    if (field == "album")
        return tr("Album");
    if (field == "track")
        return tr("Track");
    return tr("Genre");
}

QStringList DetailFields::usualTile(const QString &kind) {
    return kind == "folder" ? QStringList{"type", "modified"} : QStringList{"type", "size"};
}

QStringList DetailFields::usualTip(const QString &kind) {
    if (kind == "folder")
        return {"type", "size", "modified"};
    if (kind == "picture")
        return {"type", "dimensions", "size", "modified"};
    if (kind == "music")
        return {"type", "tagTitle", "artist", "album", "length", "size", "modified"};
    if (kind == "video")
        return {"type", "dimensions", "length", "size", "modified"};
    return {"type", "size", "modified"};
}

QStringList DetailFields::tile(const ListLook &look, const QString &kind) {
    return look.tileFields.contains(kind) ? look.tileFields.value(kind) : usualTile(kind);
}

QStringList DetailFields::tip(const ListLook &look, const QString &kind) {
    return look.tipFields.contains(kind) ? look.tipFields.value(kind) : usualTip(kind);
}
