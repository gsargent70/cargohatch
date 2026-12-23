#include "filetags.h"

#include "fileops_p.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QCryptographicHash>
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

#include <taglib/aifffile.h>
#include <taglib/apefile.h>
#include <taglib/apetag.h>
#include <taglib/asftag.h>
#include <taglib/commentsframe.h>
#include <taglib/fileref.h>
#include <taglib/flacfile.h>
#include <taglib/id3v1tag.h>
#include <taglib/id3v2header.h>
#include <taglib/id3v2tag.h>
#include <taglib/infotag.h>
#include <taglib/mpcfile.h>
#include <taglib/mpegfile.h>
#include <taglib/textidentificationframe.h>
#include <taglib/tpropertymap.h>
#include <taglib/unsynchronizedlyricsframe.h>
#include <taglib/wavfile.h>
#include <taglib/wavpackfile.h>
#include <taglib/xiphcomment.h>

#include <algorithm>
#include <typeinfo>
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
    // One text, as it's stored: commas in it mean what whoever wrote it meant.
    {"pdfKeywords", "PDF:Keywords", QT_TRANSLATE_NOOP("FileTags", "Keywords")},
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

// The frame a field is in an ID3v2 tag.
const char *frameOf(const QString &field) {
    static const QHash<QString, const char *> frames{{"title", "TIT2"}, {"artist", "TPE1"}, {"album", "TALB"}, {"albumArtist", "TPE2"},
                                                     {"track", "TRCK"}, {"disc", "TPOS"},   {"year", "TDRC"},  {"genre", "TCON"},
                                                     {"composer", "TCOM"}, {"comment", "COMM"}};
    return frames.value(field, "");
}

// Where a year was before ID3v2.4.
const QStringList kOldYears{"TYER", "TDAT", "TIME", "TRDA"};
// Frames of old that say nothing worth keeping a song from being changed for:
// how many bytes it has, when its tag was made, and its volume.
const QStringList kDead{"TSIZ", "TSI", "TDA", "RVAD", "RVA", "EQUA", "EQU"};
// Ones only ID3v2.4 has, which some programs put in older tags too.
const QStringList kOnlyNew{"ASPI", "EQU2", "RVA2", "SEEK", "SIGN", "TDEN", "TDRL", "TDTG", "TMOO", "TPRO", "TSOA", "TSOP", "TSOT", "TSST"};

QString idOf(const TagLib::ID3v2::Frame *frame) {
    return QString::fromLatin1(frame->frameID().data(), frame->frameID().size());
}

// ID3 keeps years only as 2026, 2026-12 and so on.
bool isYear(const QString &text) {
    static const QRegularExpression form("^\\d{4}(-\\d{2}(-\\d{2}([T ]\\d{2}(:\\d{2}(:\\d{2})?)?)?)?)?$");
    return form.match(text).hasMatch();
}

// The comment people see: the first with no name of its own. There can be
// others, in other languages or kept by a program for itself.
TagLib::ID3v2::CommentsFrame *commentOf(TagLib::ID3v2::Tag *tag) {
    for (TagLib::ID3v2::Frame *frame : tag->frameList("COMM"))
        if (auto *comment = dynamic_cast<TagLib::ID3v2::CommentsFrame *>(frame); comment && comment->description().isEmpty())
            return comment;
    return nullptr;
}

FileTags::Values valuesOf(TagLib::Tag *tag) {
    FileTags::Values values;
    const TagLib::PropertyMap map = tag->properties();
    for (const Field &field : kMusic)
        if (const auto it = map.find(field.key); it != map.end())
            if (const QStringList found = filled(fromTagLib(it->second)); !found.isEmpty())
                values.insert(field.id, found);
    if (auto *id3 = dynamic_cast<TagLib::ID3v2::Tag *>(tag)) {
        // The year 0 is how some say there's none.
        if (values.value("year").value(0).toInt() == 0 && !isYear(values.value("year").value(0)))
            values.remove("year");
        values.remove("comment");
        if (const auto *comment = commentOf(id3))
            if (const QStringList text = filled(fromTagLib(comment->text())); !text.isEmpty())
                values.insert("comment", text);
    }
    return values;
}

// Every tag in the file, the one programs look at first first. Many songs
// have two or three, which needn't say the same.
QList<TagLib::Tag *> tagsIn(TagLib::File *file) {
    QList<TagLib::Tag *> tags;
    const auto apeAndOld = [&tags](auto *f) {
        if (f->hasAPETag())
            tags << f->APETag();
        if (f->hasID3v1Tag())
            tags << f->ID3v1Tag();
    };
    if (auto *mpeg = dynamic_cast<TagLib::MPEG::File *>(file)) {
        if (mpeg->hasID3v2Tag())
            tags << mpeg->ID3v2Tag();
        apeAndOld(mpeg);
    } else if (auto *wav = dynamic_cast<TagLib::RIFF::WAV::File *>(file)) {
        if (wav->hasID3v2Tag())
            tags << wav->ID3v2Tag();
        if (wav->hasInfoTag())
            tags << wav->InfoTag();
    } else if (auto *aiff = dynamic_cast<TagLib::RIFF::AIFF::File *>(file)) {
        if (aiff->hasID3v2Tag())
            tags << aiff->tag();
    } else if (auto *flac = dynamic_cast<TagLib::FLAC::File *>(file)) {
        // Its tag() is all of them joined, which knows one artist at most.
        if (flac->hasXiphComment())
            tags << flac->xiphComment();
        if (flac->hasID3v2Tag())
            tags << flac->ID3v2Tag();
        if (flac->hasID3v1Tag())
            tags << flac->ID3v1Tag();
    } else if (auto *ape = dynamic_cast<TagLib::APE::File *>(file)) {
        apeAndOld(ape);
    } else if (auto *mpc = dynamic_cast<TagLib::MPC::File *>(file)) {
        apeAndOld(mpc);
    } else if (auto *wavPack = dynamic_cast<TagLib::WavPack::File *>(file)) {
        apeAndOld(wavPack);
    } else if (file->tag()) {
        tags << file->tag();
    }
    return tags;
}

// Each field from the first tag that has it.
FileTags::Values valuesOf(TagLib::File *file) {
    FileTags::Values values;
    for (TagLib::Tag *tag : tagsIn(file)) {
        const FileTags::Values mine = valuesOf(tag);
        for (auto it = mine.cbegin(); it != mine.cend(); ++it)
            if (!values.contains(it.key()))
                values.insert(it.key(), it.value());
    }
    return values;
}

// WMA files can say the title and artist a second time, as attributes that
// would go on saying the old ones.
TagLib::StringList secondCopies(TagLib::ASF::Tag *tag, const FileTags::Values &changes) {
    TagLib::StringList names;
    for (const auto &[name, values] : tag->attributeListMap()) {
        const TagLib::String upper = name.upper();
        if ((changes.contains("title") && upper == "TITLE") ||
            (changes.contains("artist") && (upper == "AUTHOR" || upper == "ARTIST")))
            names.append(name);
    }
    return names;
}

// Changes only the fields asked for. An ID3v2 tag is changed frame by frame,
// as going through TagLib's property map would turn comments and lyrics in
// several languages into something few programs read.
void changeTag(TagLib::Tag *tag, const FileTags::Values &changes) {
    auto *id3 = dynamic_cast<TagLib::ID3v2::Tag *>(tag);
    if (!id3) {
        FileTags::Values mine = changes;
        // ID3v1 has room for the number, not for of how many.
        if (dynamic_cast<TagLib::ID3v1::Tag *>(tag) && mine.contains("track"))
            for (QString &track : mine["track"])
                track = track.section('/', 0, 0);
        tag->setProperties(changed(tag->properties(), mine));
        // As it's written, not only the year in it.
        if (auto *riff = dynamic_cast<TagLib::RIFF::Info::Tag *>(tag); riff && changes.contains("year"))
            riff->setFieldText("ICRD", toTagLib(filled(changes.value("year")).value(0)));
        if (auto *asf = dynamic_cast<TagLib::ASF::Tag *>(tag))
            for (const TagLib::String &name : secondCopies(asf, changes))
                asf->removeItem(name);
        return;
    }
    for (auto it = changes.cbegin(); it != changes.cend(); ++it) {
        TagLib::StringList list;
        for (const QString &value : filled(it.value()))
            list.append(toTagLib(value));
        if (it.key() == QLatin1String("comment")) {
            TagLib::ID3v2::CommentsFrame *comment = commentOf(id3);
            if (!comment) {
                if (list.isEmpty())
                    continue;
                comment = new TagLib::ID3v2::CommentsFrame(TagLib::String::UTF8);
                id3->addFrame(comment);
            }
            // Emptied, it stays, so Undo has its language.
            comment->setTextEncoding(TagLib::String::UTF8);
            comment->setText(list.toString("\n"));
            continue;
        }
        const TagLib::ByteVector id(frameOf(it.key()));
        if (id.isEmpty())
            continue;
        id3->removeFrames(id);
        if (it.key() == QLatin1String("year")) {
            for (const QString &old : kOldYears)
                id3->removeFrames(TagLib::ByteVector(old.toLatin1().constData()));
            if (!list.isEmpty() && !isYear(filled(it.value()).first()))
                continue;
        }
        if (!list.isEmpty()) {
            auto *frame = new TagLib::ID3v2::TextIdentificationFrame(id, TagLib::String::UTF8);
            frame->setText(list);
            id3->addFrame(frame);
        }
    }
}

// All the file's tags say except the fields in `changes`, to see that a
// change left it alone.
QStringList othersIn(TagLib::File *file, const FileTags::Values &changes) {
    QStringList others;
    const auto text = [](const TagLib::String &one) { return QString::fromUtf8(one.toCString(true)); };
    for (TagLib::Tag *tag : tagsIn(file)) {
        // By its kind, as a new one can come before it.
        const TagLib::Tag &kind = *tag;
        const QString start = QString::fromLatin1(typeid(kind).name()) + ' ';
        if (auto *id3 = dynamic_cast<TagLib::ID3v2::Tag *>(tag)) {
            const TagLib::ID3v2::Frame *comment = commentOf(id3);
            for (const TagLib::ID3v2::Frame *frame : id3->frameList()) {
                const QString id = idOf(frame);
                if (kDead.contains(id) || (kOldYears.contains(id) && changes.contains("year")) ||
                    ((id == QLatin1String("TDRC") || kOldYears.contains(id)) && frame->toString().toInt() == 0))
                    continue;
                if (std::any_of(changes.keyBegin(), changes.keyEnd(), [&](const QString &field) {
                        return id == QLatin1String(frameOf(field)) && (id != QLatin1String("COMM") || frame == comment);
                    }))
                    continue;
                QString language;
                if (const auto *c = dynamic_cast<const TagLib::ID3v2::CommentsFrame *>(frame))
                    language = QString::fromLatin1(c->language().data(), c->language().size());
                else if (const auto *w = dynamic_cast<const TagLib::ID3v2::UnsynchronizedLyricsFrame *>(frame))
                    language = QString::fromLatin1(w->language().data(), w->language().size());
                others << start + id + ' ' + language + ' ' + text(frame->toString());
            }
        } else {
            const TagLib::PropertyMap map = tag->properties();
            for (const auto &[key, values] : map)
                if (std::none_of(std::begin(kMusic), std::end(kMusic), [&](const Field &field) {
                        return key == field.key && changes.contains(QLatin1String(field.id));
                    }))
                    others << start + text(key) + '=' + fromTagLib(values).join('\n');
            auto *asf = dynamic_cast<TagLib::ASF::Tag *>(tag);
            const TagLib::StringList second = asf ? secondCopies(asf, changes) : TagLib::StringList();
            for (const TagLib::String &key : map.unsupportedData())
                if (!second.contains(key))
                    others << start + text(key);
        }
    }
    for (const auto &picture : file->complexProperties("PICTURE"))
        if (const auto data = picture.find("data"); data != picture.end()) {
            const TagLib::ByteVector bytes = data->second.toByteVector();
            others << "picture " + QCryptographicHash::hash(QByteArrayView(bytes.data(), bytes.size()), QCryptographicHash::Md5).toHex();
        }
    others.sort();
    return others;
}

TagLib::FileRef open(const QString &path) {
    return TagLib::FileRef(QFile::encodeName(path).constData());
}

int lengthOf(const TagLib::FileRef &file) {
    return !file.isNull() && file.audioProperties() ? file.audioProperties()->lengthInMilliseconds() : 0;
}

// Whether it's the kind of music its name says: TagLib believes the name, and
// would write an MP3's tag in front of anything called .mp3.
bool isWhatItSays(const QString &path, const TagLib::FileRef &file) {
    static const QList<QStringList> families{
        {"audio/mpeg"},
        {"audio/flac"},
        {"audio/ogg", "application/ogg", "video/ogg", "audio/x-vorbis+ogg", "audio/x-opus+ogg", "audio/x-speex+ogg", "audio/x-flac+ogg"},
        {"audio/mp4", "audio/x-m4b", "video/mp4", "video/quicktime", "video/3gpp", "video/3gpp2", "video/x-m4v", "audio/x-m4r"},
        {"audio/x-wav", "audio/vnd.wave"},
        {"audio/x-aiff", "audio/x-aifc"},
        {"audio/x-ape"},
        {"audio/x-musepack"},
        {"audio/x-wavpack"},
        {"audio/x-ms-wma", "video/x-ms-asf", "application/vnd.ms-asf", "video/x-ms-wmv", "audio/x-ms-asf"}};
    const QMimeDatabase mimes;
    const QString named = mimes.mimeTypeForFile(path, QMimeDatabase::MatchExtension).name();
    const QString found = mimes.mimeTypeForFile(path, QMimeDatabase::MatchContent).name();
    if (found == QLatin1String("application/octet-stream") || found == named)
        return true;
    // An ID3 tag looks like an MP3 in front of the kinds that can have one.
    if (found == QLatin1String("audio/mpeg"))
        if ((named == QLatin1String("audio/flac") && dynamic_cast<TagLib::FLAC::File *>(file.file())) ||
            (named == QLatin1String("audio/x-ape") && dynamic_cast<TagLib::APE::File *>(file.file())))
            return true;
    return std::any_of(families.cbegin(), families.cend(),
                       [&](const QStringList &family) { return family.contains(named) && family.contains(found); });
}

// Stays the same as long as the sound does.
QString soundMark(const QString &path, const TagLib::FileRef &file) {
    const auto *audio = file.audioProperties();
    QString mark = QStringLiteral("%1 %2 %3").arg(lengthOf(file)).arg(audio ? audio->sampleRate() : 0).arg(audio ? audio->channels() : 0);
    if (auto *mpeg = dynamic_cast<TagLib::MPEG::File *>(file.file())) {
        const qint64 from = mpeg->firstFrameOffset(), to = mpeg->lastFrameOffset();
        QCryptographicHash hash(QCryptographicHash::Md5);
        QFile f(path);
        if (f.open(QIODevice::ReadOnly) && f.seek(from))
            for (qint64 left = to - from; left > 0;) {
                const QByteArray part = f.read(qMin<qint64>(left, FileOpsDetail::kChunk));
                if (part.isEmpty())
                    break;
                hash.addData(part);
                left -= part.size();
            }
        mark += ' ' + hash.result().toHex();
    }
    return mark;
}

bool saveMusic(const QString &path, const FileTags::Values &changes) {
    const TagLib::FileRef ref = open(path);
    if (ref.isNull())
        return false;
    TagLib::File *file = ref.file();
    auto *mpeg = dynamic_cast<TagLib::MPEG::File *>(file);
    auto *wav = dynamic_cast<TagLib::RIFF::WAV::File *>(file);
    // One that only has an older kind of tag gets the usual one too, saying
    // the same, as the old one can't hold every field.
    if (mpeg && !mpeg->hasID3v2Tag()) {
        const FileTags::Values all = valuesOf(file);
        changeTag(mpeg->ID3v2Tag(true), all);
        changeTag(mpeg->ID3v2Tag(), changes);
    } else if (wav && !wav->hasID3v2Tag()) {
        const FileTags::Values all = valuesOf(file);
        changeTag(wav->ID3v2Tag(), all);
        changeTag(wav->ID3v2Tag(), changes);
    }
    if (auto *flac = dynamic_cast<TagLib::FLAC::File *>(file); flac && !flac->hasXiphComment())
        changeTag(flac->xiphComment(true), valuesOf(file));
    const auto withApe = [file](auto *f) {
        if (f && !f->hasAPETag())
            changeTag(f->APETag(true), valuesOf(file));
    };
    withApe(dynamic_cast<TagLib::APE::File *>(file));
    withApe(dynamic_cast<TagLib::MPC::File *>(file));
    withApe(dynamic_cast<TagLib::WavPack::File *>(file));
    // One with nothing in it yet may not count as there.
    QList<TagLib::Tag *> tags = tagsIn(file);
    if (auto *flac = dynamic_cast<TagLib::FLAC::File *>(file); flac && !tags.contains(flac->xiphComment(true)))
        tags << flac->xiphComment();
    const auto alsoApe = [&tags](auto *f) {
        if (f && !tags.contains(f->APETag(true)))
            tags << f->APETag();
    };
    alsoApe(dynamic_cast<TagLib::APE::File *>(file));
    alsoApe(dynamic_cast<TagLib::MPC::File *>(file));
    alsoApe(dynamic_cast<TagLib::WavPack::File *>(file));
    if (auto *aiff = dynamic_cast<TagLib::RIFF::AIFF::File *>(file); aiff && tags.isEmpty())
        tags << aiff->tag();
    for (TagLib::Tag *tag : std::as_const(tags))
        changeTag(tag, changes);
    // An ID3v2 tag keeps its version, as some players read only the older.
    // Unless it holds something only the newer can.
    const auto versionOf = [](const TagLib::ID3v2::Tag *tag) {
        const auto frames = tag ? tag->frameList() : TagLib::ID3v2::FrameList();
        const bool newer = std::any_of(frames.begin(), frames.end(), [](const TagLib::ID3v2::Frame *frame) {
            const QString id = idOf(frame);
            return kOnlyNew.contains(id) || (id == QLatin1String("TDOR") && frame->toString().size() > 4);
        });
        return tag && tag->header()->majorVersion() < 4 && !newer ? TagLib::ID3v2::v3 : TagLib::ID3v2::v4;
    };
    if (mpeg) {
        int kinds = TagLib::MPEG::File::ID3v2;
        if (mpeg->hasAPETag())
            kinds |= TagLib::MPEG::File::APE;
        if (mpeg->hasID3v1Tag())
            kinds |= TagLib::MPEG::File::ID3v1;
        return mpeg->save(kinds, TagLib::File::StripNone, mpeg->hasID3v2Tag() ? versionOf(mpeg->ID3v2Tag()) : TagLib::ID3v2::v4,
                          TagLib::File::DoNotDuplicate);
    }
    if (wav)
        return wav->save(wav->hasInfoTag() ? TagLib::RIFF::WAV::File::AllTags : TagLib::RIFF::WAV::File::ID3v2, TagLib::File::StripNone,
                         wav->hasID3v2Tag() ? versionOf(wav->ID3v2Tag()) : TagLib::ID3v2::v4);
    if (auto *aiff = dynamic_cast<TagLib::RIFF::AIFF::File *>(file))
        return aiff->save(aiff->hasID3v2Tag() ? versionOf(aiff->tag()) : TagLib::ID3v2::v4);
    return file->save();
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
    return s_exifTool == QLatin1String("-") ? QString() : s_exifTool;
}

// Paths have to be absolute, so none looks like an option.
bool runExifTool(const QStringList &arguments, QByteArray *out, QString *error) {
    QProcess process;
    // Without the user's own settings for it, which can change the names.
    // What it writes on the way is for nobody else to read.
    process.setChildProcessModifier([] { ::umask(077); });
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

constexpr int kMostAtOnce = 200;

// What ExifTool says about each file, by path.
QHash<QString, QJsonObject> askExif(const QStringList &paths, const QStringList &arguments) {
    QHash<QString, QJsonObject> found;
    for (qsizetype at = 0; at < paths.size(); at += kMostAtOnce) {
        QByteArray out;
        QString error;
        // One that can't be read fails the lot, but the others still come.
        // JSONQ: else the title "1.10" comes as the number 1.1.
        runExifTool(QStringList{"-json", "-n", "-q", "-q", "-m", "-G1", "-api", "StructFormat=JSONQ", "-api", "NoPDFList=1"} + arguments +
                        paths.mid(at, kMostAtOnce),
                    &out, &error);
        for (const QJsonValue &one : QJsonDocument::fromJson(out).array())
            found.insert(one["SourceFile"].toString(), one.toObject());
    }
    return found;
}

// Letters that weren't what they were taken for become question marks.
qsizetype questionMarks(const QJsonObject &said) {
    const QString text = QString::fromUtf8(QJsonDocument(said).toJson());
    return text.count('?') + text.count(QChar(0xfffd));
}

// How ExifTool is to read a picture's text where the picture doesn't say:
// old programs wrote Latin letters, newer ones UTF-8.
struct Letters {
    QString exif = "UTF8";
    QString iptc = "UTF8";
    bool hasIptc = false;
    bool iptcMarked = false;
    QStringList arguments() const { return {"-charset", "exif=" + exif, "-charset", "iptc=" + iptc}; }
};

Letters lettersOf(const QString &path) {
    Letters letters;
    // Once as UTF-8, and only when that leaves question marks once more.
    const auto asked = [&] {
        const QJsonObject said = askExif({path}, letters.arguments() + QStringList{"-EXIF:all", "-IPTC:all"}).value(path);
        QJsonObject exif, iptc;
        for (auto it = said.begin(); it != said.end(); ++it)
            (it.key().startsWith("IPTC") ? iptc : exif).insert(it.key(), it.value());
        exif.remove("SourceFile");
        return std::pair(exif, iptc);
    };
    const auto [exif, iptc] = asked();
    letters.hasIptc = !iptc.isEmpty();
    letters.iptcMarked = iptc.value("IPTC:CodedCharacterSet").toString() == QLatin1String("\x1b%G");
    const qsizetype exifMarks = questionMarks(exif), iptcMarks = letters.iptcMarked ? 0 : questionMarks(iptc);
    if (exifMarks == 0 && iptcMarks == 0)
        return letters;
    letters.exif = letters.iptc = "Latin";
    const auto [latinExif, latinIptc] = asked();
    if (questionMarks(latinExif) >= exifMarks)
        letters.exif = "UTF8";
    if (letters.iptcMarked || questionMarks(latinIptc) >= iptcMarks)
        letters.iptc = "UTF8";
    return letters;
}

const QStringList kPositions{"-Composite:GPSLatitude", "-Composite:GPSLongitude", "-XMP-exif:GPSLatitude", "-XMP-exif:GPSLongitude",
                             "-GPS:GPSLatitude"};

FileTags::Values exifValues(const QJsonObject &said, FileTags::Kind kind) {
    FileTags::Values values;
    for (const Field *field : fieldsOf(kind)) {
        if (!*field->key)
            continue;
        QStringList found = filled(textsOf(said.value(QLatin1String(field->key))));
        if (field->id == QLatin1String("taken") && !found.isEmpty() && found.first().size() >= 10)
            // "2026:12:23 10:11:12", shown as dates usually are.
            found.first()[4] = found.first()[7] = '-';
        if (!found.isEmpty())
            values.insert(field->id, found);
    }
    for (const QString group : {"Composite", "XMP-exif"}) {
        const QJsonValue latitude = said.value(group + ":GPSLatitude"), longitude = said.value(group + ":GPSLongitude");
        if (values.contains("position") || latitude.isUndefined() || longitude.isUndefined())
            continue;
        values.insert("position", {positionText(latitude.toVariant().toDouble(), longitude.toVariant().toDouble())});
    }
    return values;
}

QList<FileTags::Result> readExif(const QStringList &paths, FileTags::Kind kind, const Letters *known = nullptr) {
    QStringList arguments{"-use", "MWG"};
    if (known)
        arguments << known->arguments();
    for (const Field *field : fieldsOf(kind))
        if (*field->key)
            arguments << '-' + QLatin1String(field->key);
    if (kind == FileTags::Kind::Picture)
        arguments << kPositions << "-IPTC:CodedCharacterSet" << "-CurrentIPTCDigest";
    const QHash<QString, QJsonObject> found = askExif(paths, arguments);
    QList<FileTags::Result> results;
    for (const QString &path : paths) {
        FileTags::Result result;
        QJsonObject said = found.value(path);
        if (said.isEmpty()) {
            result.error = tr("The tags in %1 couldn't be read.").arg(QFileInfo(path).fileName());
        } else {
            // Text that could be in other letters is read as what it is.
            if (kind == FileTags::Kind::Picture && !known &&
                (questionMarks(said) > 0 || (said.contains("File:CurrentIPTCDigest") &&
                                             said.value("IPTC:CodedCharacterSet").toString() != QLatin1String("\x1b%G"))))
                said = askExif({path}, lettersOf(path).arguments() + arguments).value(path);
            result.values = exifValues(said, kind);
        }
        results << result;
    }
    return results;
}

// The tags each field is kept in.
QStringList exifTagsOf(const QString &field) {
    static const QHash<QString, QStringList> tags{
        {"title", {"Title"}},
        {"description", {"ImageDescription", "Caption-Abstract", "Description"}},
        {"keywords", {"Keywords", "Subject"}},
        {"creator", {"Artist", "By-line", "Creator"}},
        {"copyright", {"Copyright", "CopyrightNotice", "Rights"}},
        {"taken", {"DateTimeOriginal", "SubSecTimeOriginal", "OffsetTimeOriginal", "DateCreated", "TimeCreated"}},
        {"rating", {"Rating", "RatingPercent"}},
        {"position", {"GPSLatitude", "GPSLatitudeRef", "GPSLongitude", "GPSLongitudeRef"}},
        {"author", {"Author", "Creator"}},
        {"subject", {"Subject", "Description"}},
        {"pdfKeywords", {"Keywords"}}};
    return tags.value(field);
}

// All a file says except the fields in `changes`. Where things are in the
// file changes with its size, so of those only that they're there counts.
QMap<QString, QString> othersInExif(const QString &path, const FileTags::Values &changes, const Letters &letters, QString *mark) {
    static const QRegularExpression left("^(SourceFile|File|System|ExifTool|Composite)\\b|Digest$|XMPToolkit$|CodedCharacterSet$|RecordVersion$|"
                                         // How a WebP, long XMP or a PDF for the web is put together.
                                         "^RIFF:.*(WebP_Flags|ImageWidth|ImageHeight)$|HasExtendedXMP$|Linearized$");
    static const QRegularExpression plain("^(IFD0|IFD1|ExifIFD|GPS|InteropIFD|IPTC|XMP-[^:]*|PDF|PNG)\\d*:");
    static const QRegularExpression place("(Offsets?|Start|Length|ByteCounts?|Pointer|Size)$");
    // Goes with the last tag beside it, and says nothing by itself.
    static const QRegularExpression filler(":(XResolution|YResolution|ResolutionUnit|YCbCrPositioning|ExifVersion|ComponentsConfiguration|"
                                           "FlashpixVersion|ColorSpace|GPSVersionID|InteropVersion|ExifImageWidth|ExifImageHeight)$");
    QStringList changing;
    for (auto it = changes.cbegin(); it != changes.cend(); ++it)
        changing << exifTagsOf(it.key());
    QMap<QString, QString> others;
    const QJsonObject said = askExif({path}, letters.arguments() + QStringList{"-a", "-G1:4", "-all:all", "-ImageDataHash"}).value(path);
    // The picture's own bytes, or how many pages.
    *mark = said.value("File:ImageDataHash").toString() + ' ' + said.value("PDF:PageCount").toVariant().toString();
    for (auto it = said.begin(); it != said.end(); ++it) {
        const QString tag = it.key().section(':', -1);
        if (it.key().contains(left) || it.key().contains(filler) || changing.contains(tag))
            continue;
        others.insert(it.key(), it.key().contains(plain) && !tag.contains(place) ? textsOf(it.value()).join('\n') : QString());
    }
    return others;
}

bool saveExif(const QString &path, FileTags::Kind kind, const FileTags::Values &changes, const Letters &letters, QString *error) {
    // No -m here: what ExifTool calls a minor error can lose something.
    QStringList arguments = QStringList{"-use", "MWG", "-n", "-q", "-overwrite_original", "-api", "NoPDFList=1"};
    if (kind == FileTags::Kind::Picture) {
        bool othersNeeded = false;
        for (const char *field : {"description", "keywords", "creator", "copyright"})
            for (const QString &value : changes.value(field))
                othersNeeded = othersNeeded || std::any_of(value.cbegin(), value.cend(), [](QChar c) { return c.unicode() > 0x7e; });
        // Old IPTC tags in Latin letters can't hold others, which would
        // become question marks: only then are they turned into UTF-8. They
        // may get longer than IPTC allows, which -m lets pass uncut.
        if (letters.hasIptc && !letters.iptcMarked && letters.iptc == QLatin1String("Latin") && othersNeeded) {
            QByteArray out;
            if (!runExifTool(QStringList{"-q", "-m", "-overwrite_original"} + letters.arguments() +
                                 QStringList{"-tagsFromFile", "@", "-IPTC:all", "-IPTC:CodedCharacterSet=UTF8", path},
                             &out, error))
                return false;
        }
        arguments << letters.arguments();
        // EXIF texts are all in the same letters: the old ones while those
        // do, or else all of them are written again in UTF-8.
        if (letters.exif == QLatin1String("Latin")) {
            bool fits = true;
            for (const char *field : {"description", "creator", "copyright"})
                for (const QString &value : changes.value(field))
                    fits = fits && std::all_of(value.cbegin(), value.cend(),
                                               [](QChar c) { return c.unicode() < 0x7f || (c.unicode() > 0x9f && c.unicode() < 0x100); });
            if (!fits) {
                arguments.replaceInStrings("exif=Latin", "exif=UTF8");
                const QJsonObject said = askExif({path}, letters.arguments() + QStringList{"-EXIF:all"}).value(path);
                for (auto it = said.begin(); it != said.end(); ++it) {
                    const QString text = it.value().toString(), tag = it.key().section(':', -1);
                    // These say themselves which letters they're in.
                    if (tag == QLatin1String("UserComment") || tag.startsWith("XP") || tag == QLatin1String("SourceFile"))
                        continue;
                    if (std::any_of(text.cbegin(), text.cend(), [](QChar c) { return c.unicode() > 0x7e; }))
                        arguments << '-' + it.key() + '=' + text;
                }
            }
        }
    }
    const bool xmp = kind == FileTags::Kind::Document && askExif({path}, {"-XMP:all"}).value(path).size() > 1;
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
        QStringList options{'-' + QLatin1String(field->key) + '='};
        // A PDF can say it a second time, for newer programs.
        static const QHash<QString, QString> second{{"title", "-XMP-dc:Title="}, {"author", "-XMP-dc:Creator="},
                                                    {"subject", "-XMP-dc:Description="}, {"pdfKeywords", "-XMP-pdf:Keywords="}};
        if (xmp)
            options << second.value(field->id);
        for (const QString &option : std::as_const(options)) {
            if (values.isEmpty())
                arguments << option;
            for (QString value : values) {
                // Only the day's: a time zone has one too.
                if (field->id == QLatin1String("taken") && value.size() >= 10)
                    value[4] = value[7] = ':';
                arguments << option + value;
            }
        }
        // A day on its own: the time there was isn't its.
        if (field->id == QLatin1String("taken") && values.value(0).size() <= 10)
            arguments << "-IPTC:TimeCreated=" << "-EXIF:SubSecTimeOriginal=" << "-EXIF:OffsetTimeOriginal=";
        // The same rating as a percentage, which would now be wrong.
        if (field->id == QLatin1String("rating"))
            arguments << "-XMP-microsoft:RatingPercent=" << "-IFD0:RatingPercent=";
    }
    QByteArray out;
    return runExifTool(arguments << path, &out, error);
}

// Whether `path` has any of these in it.
bool holds(const QString &path, const QByteArray &what) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    QByteArray part;
    while (!f.atEnd()) {
        // The end of the last part again, for one across the join.
        part = part.right(what.size()) + f.read(FileOpsDetail::kChunk);
        if (part.contains(what))
            return true;
    }
    return false;
}

FileTags::Kind kindOfFile(const QString &path) {
    return FileTags::kindOf(QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchExtension).name());
}

FileTags::Result readMusic(const QString &path) {
    FileTags::Result result;
    const QString name = QFileInfo(path).fileName();
    // Not a pipe or a device, which could hang this for good.
    const TagLib::FileRef file = QFileInfo(path).isFile() ? open(path) : TagLib::FileRef();
    if (file.isNull() || !file.file()->isValid())
        result.error = tr("The tags in %1 couldn't be read.").arg(name);
    else if (!isWhatItSays(path, file) || (lengthOf(file) <= 0 && dynamic_cast<TagLib::MPEG::File *>(file.file())))
        result.error = tr("%1 isn't the kind of music its name says.").arg(name);
    else if (lengthOf(file) <= 0) // such as FLAC in an Ogg file
        result.error = tr("The tags in %1 couldn't be read.").arg(name);
    else
        result.values = valuesOf(file.file());
    return result;
}

// A file before a change and after it: what it says in the fields that can
// be changed, everything else it says, and a mark that stays the same as long
// as the sound or picture does (or a PDF's number of pages).
struct Seen {
    FileTags::Result result;
    QMap<QString, QString> others;
    QString mark;
    Letters letters;
};

Seen look(const QString &path, FileTags::Kind kind, const FileTags::Values &changes) {
    Seen seen;
    if (kind == FileTags::Kind::Music) {
        seen.result = readMusic(path);
        if (!seen.result.error.isEmpty())
            return seen;
        const TagLib::FileRef file = open(path);
        const QStringList others = othersIn(file.file(), changes);
        for (int i = 0; i < others.size(); ++i)
            seen.others.insert(others.at(i) + '\n' + QString::number(others.lastIndexOf(others.at(i)) - i), QString());
        seen.mark = soundMark(path, file);
        return seen;
    }
    if (kind == FileTags::Kind::Picture)
        seen.letters = lettersOf(path);
    seen.result = readExif({path}, kind, &seen.letters).first();
    seen.others = othersInExif(path, changes, seen.letters, &seen.mark);
    return seen;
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
    // One at a time: two at once could each start from the same old file, and
    // the second would undo the first.
    static QMutex writing;
    const QMutexLocker locker(&writing);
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
    // The new file would be its owner's no longer.
    if (was.st.st_uid != ::geteuid() && ::geteuid() != 0)
        return fail(tr("%1 belongs to someone else.").arg(name));
    if (kind == Kind::Document && holds(target, "/ByteRange"))
        return fail(tr("%1 is signed, and a change would break the signature.").arg(name));
    if (kind == Kind::Document && holds(target, "/Encrypt"))
        return fail(tr("%1 is protected against changes.").arg(name));
    const Seen seen = look(target, kind, changes);
    if (!seen.result.error.isEmpty())
        return fail(QString(seen.result.error).replace(info.fileName(), name));
    const Values old = seen.result.values;
    if (changes.contains("position") && !old.contains("position") &&
        !askExif({target}, {"-GPS:GPSLatitude"}).value(target).value("GPS:GPSLatitude").isUndefined())
        return fail(tr("%1 has a position that can't be read, so it was left as it was.").arg(name));
    if (before)
        before->clear();
    if (std::all_of(changes.keyValueBegin(), changes.keyValueEnd(),
                    [&](const auto &one) { return old.value(one.first) == filled(one.second); }))
        return true;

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
    const bool saved = kind == Kind::Music ? saveMusic(copy.fileName(), changes) : saveExif(copy.fileName(), kind, changes, seen.letters, &why);
    if (!saved)
        return fail(why.isEmpty() ? tr("The tags in %1 couldn't be changed.").arg(name)
                                  : tr("%1 couldn't be changed: %2").arg(name, why));

    // What's there now has to be what was asked for, with the same sound or
    // picture, and everything else the file said.
    Values wanted = old;
    for (auto it = changes.cbegin(); it != changes.cend(); ++it) {
        if (const QStringList values = filled(it.value()); values.isEmpty())
            wanted.remove(it.key());
        else
            wanted.insert(it.key(), values);
    }
    const Seen now = look(copy.fileName(), kind, changes);
    bool same = now.result.error.isEmpty() && now.result.values == wanted && now.mark == seen.mark;
    // New ones can come along, such as the version of a block that's new.
    for (auto it = seen.others.cbegin(); same && it != seen.others.cend(); ++it)
        same = now.others.contains(it.key()) && now.others.value(it.key()) == it.value();
    if (!same)
        return fail(tr("%1 can't hold those tags, so it was left as it was.").arg(name));

    FileOperation::Keep keep;
    keep.owner = true;
    keep.notes = true;
    FileOpsDetail::keepAttributes(target, was, copy.fileName(), keep);
    if (const FileOpsDetail::Stat mine = FileOpsDetail::statOf(copy.fileName());
        !mine.ok || mine.st.st_uid != was.st.st_uid || mine.st.st_gid != was.st.st_gid || mine.st.st_mode != was.st.st_mode)
        return fail(tr("%1 couldn't keep its owner and access, so it was left as it was.").arg(name));
    // Everything but the date: the file has changed.
    ::utimensat(AT_FDCWD, QFile::encodeName(copy.fileName()).constData(), nullptr, 0);
    QFile written(copy.fileName());
    if (!written.open(QIODevice::ReadOnly) || ::fsync(written.handle()) != 0)
        return fail(tr("%1 couldn't be changed: %2").arg(name, FileOpsDetail::systemError()));

    // Not over a change another program made in the meantime.
    const FileOpsDetail::Stat still = FileOpsDetail::statOf(target);
    if (!still.ok || still.st.st_ino != was.st.st_ino || still.st.st_size != was.st.st_size ||
        still.st.st_mtim.tv_sec != was.st.st_mtim.tv_sec || still.st.st_mtim.tv_nsec != was.st.st_mtim.tv_nsec)
        return fail(tr("%1 was changed by another program, so it was left alone.").arg(name));
    if (::rename(QFile::encodeName(copy.fileName()).constData(), QFile::encodeName(target).constData()) != 0)
        return fail(tr("%1 couldn't be changed: %2").arg(name, FileOpsDetail::systemError()));
    copy.setAutoRemove(false);
    if (before) {
        before->clear();
        for (auto it = changes.cbegin(); it != changes.cend(); ++it)
            before->insert(it.key(), old.value(it.key()));
    }
    return true;
}

QList<QPair<QString, QString>> FileTags::shotFacts(const QString &path) {
    if (!canRead(Kind::Picture))
        return {};
    QByteArray out;
    QString error;
    // ExifTool's own words for the values: "1/250", "35.0 mm".
    if (!runExifTool({"-json", "-m", "-q", "-Make", "-Model", "-LensModel", "-LensID", "-ExposureTime", "-FNumber", "-ISO",
                      "-FocalLength", "-ExposureCompensation", "-Flash", path},
                     &out, &error))
        return {};
    const QJsonObject said = QJsonDocument::fromJson(out).array().first().toObject();
    const auto text = [&said](const char *name) { return said.value(QLatin1String(name)).toVariant().toString().simplified(); };
    QList<QPair<QString, QString>> facts;
    const auto add = [&facts](const QString &title, const QString &value) {
        if (!value.isEmpty())
            facts << qMakePair(title, value);
    };
    // "Canon" and "Canon EOS R6" are said once.
    const QString make = text("Make"), model = text("Model");
    add(tr("Camera"), model.startsWith(make.section(' ', 0, 0), Qt::CaseInsensitive) ? model : QString(make + ' ' + model).trimmed());
    add(tr("Lens"), text("LensModel").isEmpty() ? text("LensID") : text("LensModel"));
    if (const QString time = text("ExposureTime"); !time.isEmpty())
        add(tr("Exposure"), tr("%1 s").arg(time));
    if (const QString stop = text("FNumber"); !stop.isEmpty())
        add(tr("Aperture"), QStringLiteral("f/") + stop);
    add(tr("ISO"), text("ISO"));
    add(tr("Focal length"), text("FocalLength"));
    if (const QString by = text("ExposureCompensation"); !by.isEmpty() && by != QLatin1String("0"))
        add(tr("Exposure correction"), tr("%1 EV").arg(by));
    add(tr("Flash"), text("Flash"));
    return facts;
}

bool FileTags::copyDetails(const QString &from, const QString &to, QString *error) {
    QByteArray out;
    // Nothing to copy, or only a warning, is no failure: no "Error:" then.
    return runExifTool({"-m", "-q", "-overwrite_original", "-TagsFromFile", from, "-all:all", "--Orientation",
                        "--ThumbnailImage", "--PreviewImage", "--JpgFromRaw", "--IFD1:all", "--SubIFD:all",
                        "--ExifImageWidth", "--ExifImageHeight", "--ImageWidth", "--ImageHeight", to},
                       &out, error) ||
           error->isEmpty();
}

bool FileTags::tidyTurned(const QString &path, QString *error) {
    QByteArray out;
    return runExifTool({"-m", "-q", "-overwrite_original", "-Orientation=", "-IFD1:all=", "-ExifImageWidth=",
                        "-ExifImageHeight=", path},
                       &out, error) ||
           error->isEmpty();
}
