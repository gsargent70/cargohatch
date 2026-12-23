#include "filetags.h"

#include "fileops_p.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryFile>

#include <taglib/apetag.h>
#include <taglib/fileref.h>
#include <taglib/id3v2header.h>
#include <taglib/id3v2tag.h>
#include <taglib/mpegfile.h>
#include <taglib/tpropertymap.h>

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

const Field *fieldOf(const QString &id) {
    for (const Field &field : kMusic)
        if (id == QLatin1String(field.id))
            return &field;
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
        const Field *field = fieldOf(it.key());
        if (!field)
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

} // namespace

QStringList FileTags::musicFields() {
    QStringList fields;
    for (const Field &field : kMusic)
        fields << field.id;
    return fields;
}

QString FileTags::title(const QString &field) {
    const Field *found = fieldOf(field);
    return found ? tr(found->title) : field;
}

bool FileTags::canEdit(const QString &mimeName) {
    static const QStringList known{"audio/mpeg",  "audio/flac",       "audio/x-vorbis+ogg", "audio/x-opus+ogg", "audio/ogg",
                                   "audio/mp4",   "audio/x-m4b",      "audio/x-wav",        "audio/vnd.wave",   "audio/x-aiff",
                                   "audio/x-ape", "audio/x-musepack", "audio/x-wavpack",    "audio/x-ms-wma",   "audio/x-speex+ogg",
                                   "audio/x-flac+ogg"};
    return known.contains(mimeName);
}

FileTags::Values FileTags::read(const QString &path, QString *error) {
    // Not a pipe or a device, which could hang this for good.
    const TagLib::FileRef file = QFileInfo(path).isFile() ? open(path) : TagLib::FileRef();
    if (file.isNull() || !file.file()->isValid()) {
        if (error)
            *error = tr("The tags in %1 couldn't be read.").arg(QFileInfo(path).fileName());
        return {};
    }
    return valuesOf(file.properties());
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

    QString why;
    const Values old = read(target, &why);
    if (!why.isEmpty())
        return fail(why);
    const FileOpsDetail::Stat was = FileOpsDetail::statOf(target);
    const int length = lengthOf(open(target));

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

    {
        TagLib::FileRef file = open(copy.fileName());
        bool saved = false;
        if (!file.isNull()) {
            if (auto *mpeg = dynamic_cast<TagLib::MPEG::File *>(file.file())) {
                saved = saveMpeg(mpeg, changes);
            } else {
                file.setProperties(changed(file.properties(), changes));
                saved = file.save();
            }
        }
        if (!saved)
            return fail(tr("The tags in %1 couldn't be changed.").arg(name));
    }

    // What's there now has to be what was asked for, with the same sound.
    Values wanted = old;
    for (auto it = changes.cbegin(); it != changes.cend(); ++it) {
        if (const QStringList values = filled(it.value()); values.isEmpty())
            wanted.remove(it.key());
        else
            wanted.insert(it.key(), values);
    }
    if (const TagLib::FileRef check = open(copy.fileName());
        check.isNull() || valuesOf(check.properties()) != wanted || lengthOf(check) != length)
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
    if (::fsync(copy.handle()) != 0 ||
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
