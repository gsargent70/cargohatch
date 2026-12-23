#include "filetags.h"

#include "fileops_p.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeDatabase>
#include <QMutex>
#include <QProcess>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTemporaryFile>

#include <taglib/apetag.h>
#include <taglib/fileref.h>
#include <taglib/id3v2header.h>
#include <taglib/id3v2tag.h>
#include <taglib/mpegfile.h>
#include <taglib/tpropertymap.h>

#include <algorithm>
#include <sys/stat.h>
#include <unistd.h>

namespace {

struct Field {
    const char *id;
    const char *key; // TagLib's name for it, in every format
    const char *title;
};

constexpr Field kMusic[] = {
    {"title", "TITLE", QT_TRANSLATE_NOOP("FileTags", "Title")},
    {"artist", "ARTIST", QT_TRANSLATE_NOOP("FileTags", "Artist")},
    {"album", "ALBUM", QT_TRANSLATE_NOOP("FileTags", "Album")},
    {"albumArtist", "ALBUMARTIST", QT_TRANSLATE_NOOP("FileTags", "Album artist")},
    {"track", "TRACKNUMBER", QT_TRANSLATE_NOOP("FileTags", "Track")},
    {"disc", "DISCNUMBER", QT_TRANSLATE_NOOP("FileTags", "Disc")},
    {"year", "DATE", QT_TRANSLATE_NOOP("FileTags", "Year")},
    {"genre", "GENRE", QT_TRANSLATE_NOOP("FileTags", "Genre")},
    {"composer", "COMPOSER", QT_TRANSLATE_NOOP("FileTags", "Composer")},
    {"comment", "COMMENT", QT_TRANSLATE_NOOP("FileTags", "Comment")},
};

// ExifTool's MWG names stand for every place in a picture that says the
// same thing (EXIF, IPTC and XMP), and keep them in step.
constexpr Field kPicture[] = {
    {"title", "XMP-dc:Title", QT_TRANSLATE_NOOP("FileTags", "Title")},
    {"description", "MWG:Description", QT_TRANSLATE_NOOP("FileTags", "Description")},
    {"keywords", "MWG:Keywords", QT_TRANSLATE_NOOP("FileTags", "Keywords")},
    {"creator", "MWG:Creator", QT_TRANSLATE_NOOP("FileTags", "Creator")},
    {"copyright", "MWG:Copyright", QT_TRANSLATE_NOOP("FileTags", "Copyright")},
    {"taken", "MWG:DateTimeOriginal", QT_TRANSLATE_NOOP("FileTags", "Date taken")},
    {"rating", "MWG:Rating", QT_TRANSLATE_NOOP("FileTags", "Rating")},
    {"position", "", QT_TRANSLATE_NOOP("FileTags", "Position")},
};

constexpr Field kDocument[] = {
    {"title", "PDF:Title", QT_TRANSLATE_NOOP("FileTags", "Title")},
    {"author", "PDF:Author", QT_TRANSLATE_NOOP("FileTags", "Author")},
    {"subject", "PDF:Subject", QT_TRANSLATE_NOOP("FileTags", "Subject")},
    {"keywords", "PDF:Keywords", QT_TRANSLATE_NOOP("FileTags", "Keywords")},
};

QList<const Field *> fieldsOf(FileTags::Kind kind) {
    QList<const Field *> list;
    const auto add = [&list](const auto &fields) {
        for (const Field &field : fields)
            list << &field;
    };
    if (kind == FileTags::Kind::Music)
        add(kMusic);
    else if (kind == FileTags::Kind::Picture)
        add(kPicture);
    else if (kind == FileTags::Kind::Document)
        add(kDocument);
    return list;
}

const Field *fieldOf(const QString &id) {
    for (const auto kind : {FileTags::Kind::Music, FileTags::Kind::Picture, FileTags::Kind::Document})
        for (const Field *field : fieldsOf(kind))
            if (id == QLatin1String(field->id))
                return field;
    return nullptr;
}

QString tr(const char *text) {
    return QCoreApplication::translate("FileTags", text);
}

TagLib::String toTagLib(const QString &text) {
    return TagLib::String(text.toUtf8().constData(), TagLib::String::UTF8);
}

QStringList fromTagLib(const TagLib::StringList &list) {
    QStringList values;
    for (const TagLib::String &value : list)
        values << QString::fromUtf8(value.toCString(true));
    return values;
}

// A tag can be there with nothing in it, which shows as not there.
QStringList filled(const QStringList &values) {
    QStringList kept;
    for (const QString &value : values)
        if (!value.trimmed().isEmpty())
            kept << value;
    return kept;
}

FileTags::Values valuesOf(const TagLib::PropertyMap &map) {
    FileTags::Values values;
    for (const Field &field : kMusic)
        if (const auto it = map.find(field.key); it != map.end())
            if (const QStringList found = filled(fromTagLib(it->second)); !found.isEmpty())
                values.insert(field.id, found);
    return values;
}

TagLib::PropertyMap changed(TagLib::PropertyMap map, const FileTags::Values &changes) {
    for (auto it = changes.cbegin(); it != changes.cend(); ++it) {
        const auto field = std::find_if(std::begin(kMusic), std::end(kMusic), [&](const Field &f) { return it.key() == QLatin1String(f.id); });
        if (field == std::end(kMusic))
            continue;
        map.erase(field->key);
        TagLib::StringList list;
        for (const QString &value : filled(it.value()))
            list.append(toTagLib(value));
        if (!list.isEmpty())
            map.insert(field->key, list);
    }
    return map;
}

// MP3 files can hold three kinds of tag at once. The ones there are kept in
// step, none is added besides the usual one, and that keeps its version, as
// some players read only the older.
bool saveMpeg(TagLib::MPEG::File *file, const FileTags::Values &changes) {
    int kinds = TagLib::MPEG::File::ID3v2;
    auto version = TagLib::ID3v2::v4;
    if (file->hasID3v2Tag() && file->ID3v2Tag()->header()->majorVersion() < 4)
        version = TagLib::ID3v2::v3;
    const TagLib::PropertyMap map = changed(file->properties(), changes);
    if (file->hasAPETag()) {
        kinds |= TagLib::MPEG::File::APE;
        file->APETag()->setProperties(changed(file->APETag()->properties(), changes));
    }
    if (file->hasID3v1Tag())
        kinds |= TagLib::MPEG::File::ID3v1;
    file->setProperties(map);
    return file->save(kinds, TagLib::File::StripNone, version, TagLib::File::DoNotDuplicate);
}

int lengthOf(const TagLib::FileRef &file) {
    return file.audioProperties() ? file.audioProperties()->lengthInMilliseconds() : -1;
}

TagLib::FileRef open(const QString &path) {
    return TagLib::FileRef(QFile::encodeName(path).constData());
}

// --- ExifTool --------------------------------------------------------------

QMutex s_exifLock;
QString s_exifTool;

QString exifTool() {
    const QMutexLocker locker(&s_exifLock);
    if (s_exifTool.isEmpty()) {
        s_exifTool = QStandardPaths::findExecutable("exiftool");
        // Where Arch has it, which only login shells look in.
        if (s_exifTool.isEmpty())
            s_exifTool = QStandardPaths::findExecutable("exiftool", {"/usr/bin/vendor_perl"});
    }
    return s_exifTool;
}

// Paths have to be absolute, so none looks like an option.
bool runExifTool(const QStringList &arguments, QByteArray *out, QString *error) {
    QProcess process;
    // Without the user's own settings for it, which can change the names.
    process.start(exifTool(), QStringList{"-config", ""} + arguments);
    process.closeWriteChannel();
    if (!process.waitForStarted() || !process.waitForFinished(120000)) {
        process.kill();
        process.waitForFinished();
        *error = tr("ExifTool didn't answer.");
        return false;
    }
    *out = process.readAllStandardOutput();
    if (process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0)
        return true;
    for (const QString &line : QString::fromUtf8(process.readAllStandardError()).split('\n'))
        if (line.startsWith("Error: ")) {
            // "Error: what's wrong - /path"
            *error = line.mid(7).section(" - /", 0, 0);
            break;
        }
    return false;
}

QStringList textsOf(const QJsonValue &value) {
    QStringList texts;
    for (const QJsonValue &one : value.isArray() ? value.toArray() : QJsonArray{value})
        if (!one.isUndefined() && !one.isNull())
            texts << one.toVariant().toString();
    return texts;
}

QString positionText(double latitude, double longitude) {
    return QStringLiteral("%1, %2").arg(latitude, 0, 'f', 6).arg(longitude, 0, 'f', 6);
}

// The files' tags, and a mark that stays the same as long as the picture
// itself does (or a PDF's number of pages).
QList<FileTags::Result> readExif(const QStringList &paths, FileTags::Kind kind, QStringList *marks = nullptr) {
    QStringList arguments{"-use", "MWG", "-json", "-n", "-q", "-q", "-m",
                          // Else the title "1.10" comes as the number 1.1.
                          "-api", "StructFormat=JSONQ"};
    for (const Field *field : fieldsOf(kind))
        if (*field->key)
            arguments << '-' + QLatin1String(field->key);
    if (kind == FileTags::Kind::Picture)
        arguments << "-Composite:GPSLatitude" << "-Composite:GPSLongitude";
    if (marks)
        arguments << (kind == FileTags::Kind::Picture ? "-ImageDataHash" : "-PDF:PageCount");
    QHash<QString, QJsonObject> found;
    QString error;
    for (qsizetype at = 0; at < paths.size(); at += 200) {
        QByteArray out;
        // One that can't be read fails the lot, but the others still come.
        runExifTool(arguments + paths.mid(at, 200), &out, &error);
        for (const QJsonValue &one : QJsonDocument::fromJson(out).array())
            found.insert(one["SourceFile"].toString(), one.toObject());
    }
    QList<FileTags::Result> results;
    for (const QString &path : paths) {
        FileTags::Result result;
        const auto it = found.constFind(path);
        if (it == found.constEnd()) {
            result.error = tr("The tags in %1 couldn't be read.").arg(QFileInfo(path).fileName());
        } else {
            for (const Field *field : fieldsOf(kind)) {
                if (!*field->key)
                    continue;
                QStringList values = filled(textsOf(it->value(QString(field->key).section(':', -1))));
                if (field->id == QLatin1String("taken") && !values.isEmpty()) {
                    // "2026:12:23 10:11:12", shown as dates usually are.
                    QString date = values.first();
                    if (date.size() >= 10)
                        date[4] = date[7] = '-';
                    values = {date};
                }
                if (!values.isEmpty())
                    result.values.insert(field->id, values);
            }
            if (it->contains("GPSLatitude") && it->contains("GPSLongitude"))
                result.values.insert("position", {positionText((*it)["GPSLatitude"].toVariant().toDouble(), (*it)["GPSLongitude"].toVariant().toDouble())});
        }
        if (marks)
            *marks << (it == found.constEnd() ? QString()
                                              : it->value(kind == FileTags::Kind::Picture ? "ImageDataHash" : "PageCount").toVariant().toString());
        results << result;
    }
    return results;
}

bool saveExif(const QString &path, FileTags::Kind kind, const FileTags::Values &changes, QString *error) {
    // No -m here: what ExifTool calls a minor error can lose something.
    QStringList arguments{"-use", "MWG", "-n", "-q", "-overwrite_original"};
    if (kind == FileTags::Kind::Picture) {
        // Old IPTC tags are often in Latin letters only, where others would
        // become question marks: those are turned into UTF-8 first.
        QByteArray out;
        QString ignored;
        runExifTool({"-json", "-q", "-q", "-m", "-CurrentIPTCDigest", "-IPTC:CodedCharacterSet", path}, &out, &ignored);
        const QJsonValue iptc = QJsonDocument::fromJson(out).array().first();
        if (!iptc["CurrentIPTCDigest"].isUndefined() && iptc["CodedCharacterSet"].toString() != QLatin1String("UTF8"))
            if (!runExifTool({"-q", "-overwrite_original", "-tagsFromFile", "@", "-IPTC:all", "-IPTC:CodedCharacterSet=UTF8", path},
                             &out, error))
                return false;
    }
    for (const Field *field : fieldsOf(kind)) {
        const auto it = changes.constFind(field->id);
        if (it == changes.cend())
            continue;
        const QStringList values = filled(*it);
        if (!*field->key) {
            const QStringList parts = values.value(0).split(", ");
            const bool set = parts.size() == 2;
            const double latitude = set ? parts.at(0).toDouble() : 0;
            const double longitude = set ? parts.at(1).toDouble() : 0;
            // XMP can say it too, and would go on saying the old one.
            arguments << "-XMP-exif:GPSLatitude=" << "-XMP-exif:GPSLongitude="
                      << "-EXIF:GPSLatitude=" + (set ? QString::number(qAbs(latitude), 'f', 6) : QString())
                      << "-EXIF:GPSLatitudeRef=" + QString(!set ? "" : latitude < 0 ? "S" : "N")
                      << "-EXIF:GPSLongitude=" + (set ? QString::number(qAbs(longitude), 'f', 6) : QString())
                      << "-EXIF:GPSLongitudeRef=" + QString(!set ? "" : longitude < 0 ? "W" : "E");
            continue;
        }
        const QString option = '-' + QLatin1String(field->key) + '=';
        if (values.isEmpty())
            arguments << option;
        for (QString value : values) {
            // Only the day's: a time zone has one too.
            if (field->id == QLatin1String("taken") && value.size() >= 10)
                value[4] = value[7] = ':';
            arguments << option + value;
        }
    }
    QByteArray out;
    return runExifTool(arguments << path, &out, error);
}

FileTags::Kind kindOfFile(const QString &path) {
    return FileTags::kindOf(QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchExtension).name());
}

FileTags::Result readMusic(const QString &path) {
    FileTags::Result result;
    // Not a pipe or a device, which could hang this for good.
    const TagLib::FileRef file = QFileInfo(path).isFile() ? open(path) : TagLib::FileRef();
    if (file.isNull() || !file.file()->isValid())
        result.error = tr("The tags in %1 couldn't be read.").arg(QFileInfo(path).fileName());
    else
        result.values = valuesOf(file.properties());
    return result;
}

// What the file says and the mark of what's in it, together.
FileTags::Result readMarked(const QString &path, FileTags::Kind kind, QString *mark) {
    if (kind == FileTags::Kind::Music) {
        *mark = QString::number(lengthOf(open(path)));
        return readMusic(path);
    }
    QStringList marks;
    const FileTags::Result result = readExif({path}, kind, &marks).first();
    *mark = marks.first();
    return result;
}

bool saveMusic(const QString &path, const FileTags::Values &changes) {
    TagLib::FileRef file = open(path);
    if (file.isNull())
        return false;
    if (auto *mpeg = dynamic_cast<TagLib::MPEG::File *>(file.file()))
        return saveMpeg(mpeg, changes);
    file.setProperties(changed(file.properties(), changes));
    return file.save();
}

} // namespace

FileTags::Kind FileTags::kindOf(const QString &mimeName) {
    static const QStringList music{"audio/mpeg",  "audio/flac",       "audio/x-vorbis+ogg", "audio/x-opus+ogg", "audio/ogg",
                                   "audio/mp4",   "audio/x-m4b",      "audio/x-wav",        "audio/vnd.wave",   "audio/x-aiff",
                                   "audio/x-ape", "audio/x-musepack", "audio/x-wavpack",    "audio/x-ms-wma",   "audio/x-speex+ogg",
                                   "audio/x-flac+ogg"};
    // Not camera RAW: those are negatives, best left as the camera made them.
    static const QStringList pictures{"image/jpeg", "image/png", "image/tiff", "image/webp", "image/heif", "image/heic", "image/avif"};
    if (music.contains(mimeName))
        return Kind::Music;
    if (pictures.contains(mimeName))
        return Kind::Picture;
    return mimeName == QLatin1String("application/pdf") ? Kind::Document : Kind::None;
}

QStringList FileTags::fields(Kind kind) {
    QStringList ids;
    for (const Field *field : fieldsOf(kind))
        ids << field->id;
    return ids;
}

QString FileTags::title(const QString &field) {
    const Field *found = fieldOf(field);
    return found ? tr(found->title) : field;
}

bool FileTags::isList(const QString &field) {
    static const QStringList lists{"artist", "albumArtist", "genre", "composer", "keywords", "creator"};
    return lists.contains(field);
}

QString FileTags::hint(const QString &field) {
    if (field == QLatin1String("taken"))
        return QStringLiteral("2026-12-31 18:30:00");
    if (field == QLatin1String("rating"))
        return QStringLiteral("0–5");
    if (field == QLatin1String("position"))
        return QStringLiteral("40.689250, -74.044500");
    return {};
}

bool FileTags::canRead(Kind kind) {
    return kind == Kind::Music || (kind != Kind::None && !exifTool().isEmpty());
}

void FileTags::setExifTool(const QString &program) {
    const QMutexLocker locker(&s_exifLock);
    s_exifTool = program;
}

QList<FileTags::Result> FileTags::readAll(const QStringList &paths, Kind kind) {
    if (kind == Kind::Picture || kind == Kind::Document)
        return readExif(paths, kind);
    QList<Result> results;
    for (const QString &path : paths)
        results << readMusic(path);
    return results;
}

QList<QDateTime> FileTags::datesTaken(const QStringList &paths) {
    QStringList files;
    for (const QString &path : paths)
        if (QFileInfo(path).isFile())
            files << path;
    QHash<QString, QDateTime> found;
    if (!files.isEmpty() && canRead(Kind::Picture)) {
        const QList<Result> results = readExif(files, Kind::Picture);
        for (int i = 0; i < files.size(); ++i) {
            QString text = results.at(i).values.value("taken").value(0);
            if (text.size() > 10)
                text[10] = 'T';
            if (const QDateTime date = QDateTime::fromString(text, Qt::ISODateWithMs); date.isValid())
                found.insert(files.at(i), date);
        }
    }
    QList<QDateTime> dates;
    for (const QString &path : paths)
        dates << found.value(path);
    return dates;
}

FileTags::Values FileTags::read(const QString &path, QString *error) {
    const QString absolute = QFileInfo(path).absoluteFilePath();
    const Result result = readAll({absolute}, kindOfFile(path)).first();
    if (error)
        *error = result.error;
    return result.values;
}

QStringList FileTags::checked(const QString &field, const QStringList &values, QString *error) {
    const QStringList kept = filled(values);
    if (kept.isEmpty())
        return {};
    const QString text = kept.first().trimmed();
    if (field == QLatin1String("rating")) {
        bool ok = false;
        const int stars = text.toInt(&ok);
        if (ok && stars >= 0 && stars <= 5)
            return {QString::number(stars)};
        *error = tr("A rating is a whole number from 0 to 5.");
        return {};
    }
    if (field == QLatin1String("taken")) {
        static const QRegularExpression form("^(\\d{4})[-:/](\\d{2})[-:/](\\d{2})(?:[ T](\\d{2}):(\\d{2})(?::(\\d{2})(\\.\\d+)?)?([-+]\\d{2}:\\d{2}|Z)?)?$");
        const auto m = form.match(text);
        const QDate day(m.captured(1).toInt(), m.captured(2).toInt(), m.captured(3).toInt());
        const QTime time(m.captured(4).toInt(), m.captured(5).toInt(), m.captured(6).toInt());
        if (m.hasMatch() && day.isValid() && time.isValid())
            return {day.toString("yyyy-MM-dd") + ' ' + time.toString("HH:mm:ss") + m.captured(7) + m.captured(8)};
        *error = tr("A date is written like %1.").arg(hint(field));
        return {};
    }
    if (field == QLatin1String("position")) {
        static const QRegularExpression form("^([-+]?[0-9.]+)\\s*[, ]\\s*([-+]?[0-9.]+)$");
        const auto m = form.match(text);
        bool first = false, second = false;
        const double latitude = m.captured(1).toDouble(&first), longitude = m.captured(2).toDouble(&second);
        if (first && second && qAbs(latitude) <= 90 && qAbs(longitude) <= 180)
            return {positionText(latitude, longitude)};
        *error = tr("A position is a latitude and a longitude, like %1.").arg(hint(field));
        return {};
    }
    return kept;
}

bool FileTags::write(const QString &path, const Values &changes, QString *error, Values *before) {
    const auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    // The file a link leads to, not the link, is changed.
    const QString target = QFileInfo(path).canonicalFilePath();
    const QFileInfo info(target);
    const QString name = QFileInfo(path).fileName();
    if (target.isEmpty() || !info.isFile())
        return fail(tr("%1 isn't there any more.").arg(name));
    // It would be replaced even so, as only its folder has to be writable.
    if (!info.isWritable())
        return fail(tr("%1 is read only.").arg(name));

    const Kind kind = kindOfFile(path);
    if (!canRead(kind))
        return fail(tr("The tags in %1 couldn't be changed.").arg(name));
    const FileOpsDetail::Stat was = FileOpsDetail::statOf(target);
    QString mark;
    const Result found = readMarked(target, kind, &mark);
    if (!found.error.isEmpty())
        return fail(found.error);
    const Values old = found.values;

    // TagLib goes by the extension, so the copy keeps it.
    QTemporaryFile copy(info.path() + "/.cargohatch-XXXXXX" + (info.suffix().isEmpty() ? QString() : '.' + info.suffix()));
    QFile original(target);
    if (!original.open(QIODevice::ReadOnly))
        return fail(tr("%1 couldn't be read: %2").arg(name, original.errorString()));
    if (!copy.open())
        return fail(tr("%1 couldn't be changed: %2").arg(name, FileOpsDetail::writeError(copy)));
    while (!original.atEnd()) {
        const QByteArray part = original.read(FileOpsDetail::kChunk);
        if (part.isEmpty() || copy.write(part) != part.size())
            return fail(tr("%1 couldn't be changed: %2").arg(name, FileOpsDetail::writeError(part.isEmpty() ? original : copy)));
    }
    if (!copy.flush())
        return fail(tr("%1 couldn't be changed: %2").arg(name, FileOpsDetail::writeError(copy)));

    // ExifTool puts a new file in the copy's place, so it's named, not held.
    QString why;
    // What ExifTool leaves when it's stopped half-way.
    const auto tidy = qScopeGuard([&copy] { QFile::remove(copy.fileName() + "_exiftool_tmp"); });
    const bool saved = kind == Kind::Music ? saveMusic(copy.fileName(), changes) : saveExif(copy.fileName(), kind, changes, &why);
    if (!saved)
        return fail(why.isEmpty() ? tr("The tags in %1 couldn't be changed.").arg(name)
                                  : tr("%1 couldn't be changed: %2").arg(name, why));

    // What's there now has to be what was asked for, with the same sound or
    // picture.
    Values wanted = old;
    for (auto it = changes.cbegin(); it != changes.cend(); ++it) {
        if (const QStringList values = filled(it.value()); values.isEmpty())
            wanted.remove(it.key());
        else
            wanted.insert(it.key(), values);
    }
    QString markNow;
    const Result check = readMarked(copy.fileName(), kind, &markNow);
    if (!check.error.isEmpty() || check.values != wanted || markNow != mark)
        return fail(tr("%1 can't hold those tags, so it was left as it was.").arg(name));

    // Not over a change another program made in the meantime.
    const FileOpsDetail::Stat now = FileOpsDetail::statOf(target);
    if (!now.ok || now.st.st_ino != was.st.st_ino || now.st.st_size != was.st.st_size ||
        now.st.st_mtim.tv_sec != was.st.st_mtim.tv_sec || now.st.st_mtim.tv_nsec != was.st.st_mtim.tv_nsec)
        return fail(tr("%1 was changed by another program, so it was left alone.").arg(name));

    FileOperation::Keep keep;
    keep.owner = true;
    keep.notes = true;
    FileOpsDetail::keepAttributes(target, was, copy.fileName(), keep);
    // Everything but the date: the file has changed.
    ::utimensat(AT_FDCWD, QFile::encodeName(copy.fileName()).constData(), nullptr, 0);
    QFile written(copy.fileName());
    if (!written.open(QIODevice::ReadOnly) || ::fsync(written.handle()) != 0 ||
        ::rename(QFile::encodeName(copy.fileName()).constData(), QFile::encodeName(target).constData()) != 0)
        return fail(tr("%1 couldn't be changed: %2").arg(name, FileOpsDetail::systemError()));
    copy.setAutoRemove(false);
    if (before) {
        before->clear();
        for (auto it = changes.cbegin(); it != changes.cend(); ++it)
            before->insert(it.key(), old.value(it.key()));
    }
    return true;
}
