#include "namecodes.h"

#include "filefacts.h"
#include "filetags.h"
#include "renamedelegate.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QLocale>
#include <QMimeDatabase>
#include <QRegularExpression>

namespace {

// What tags are called in the three kinds of files, where that differs.
const QStringList kTags{"title", "artist", "album", "albumArtist", "track", "disc", "year", "genre", "composer", "creator", "author", "subject", "rating"};

bool isDate(const QString &name) {
    return name == QLatin1String("taken") || name == QLatin1String("modified");
}

QString written(const QDateTime &date) {
    return date.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}

} // namespace

QStringList NameCodes::all() {
    static const QStringList codes = QStringList{"name", "folder", "modified", "taken", "width", "height"} + kTags;
    return codes;
}

QString NameCodes::title(const QString &name) {
    if (name == QLatin1String("name"))
        return QCoreApplication::translate("NameCodes", "The name now");
    if (name == QLatin1String("folder"))
        return QCoreApplication::translate("NameCodes", "The folder's name");
    if (name == QLatin1String("modified"))
        return QCoreApplication::translate("NameCodes", "Date modified");
    if (name == QLatin1String("width"))
        return QCoreApplication::translate("NameCodes", "Width of a picture");
    if (name == QLatin1String("height"))
        return QCoreApplication::translate("NameCodes", "Height of a picture");
    return FileTags::title(name);
}

QList<NameCodes::Code> NameCodes::inText(const QString &text) {
    static const QRegularExpression form(QStringLiteral("\\{([A-Za-z]+)(?::([^{}|]*))?(\\|([^{}]*))?\\}"));
    QList<Code> codes;
    for (auto it = form.globalMatch(text); it.hasNext();) {
        const QRegularExpressionMatch m = it.next();
        const QStringList known = all();
        const auto name = std::find_if(known.cbegin(), known.cend(),
                                       [&](const QString &one) { return one.compare(m.captured(1), Qt::CaseInsensitive) == 0; });
        if (name == known.cend())
            continue;
        codes << Code{*name, m.captured(2), m.captured(4), m.capturedStart(3) >= 0, m.capturedStart(), m.capturedLength()};
    }
    return codes;
}

QHash<QString, NameCodes::Values> NameCodes::read(const QStringList &paths, const QStringList &codes) {
    QHash<QString, Values> found;
    QMap<FileTags::Kind, QStringList> byKind;
    QStringList pictures;
    const bool tags = std::any_of(codes.cbegin(), codes.cend(), [](const QString &code) { return kTags.contains(code); });
    const bool size = codes.contains("width") || codes.contains("height");
    const QMimeDatabase types;
    for (const QString &path : paths) {
        const QFileInfo info(path);
        Values &values = found[path];
        const int dot = info.isDir() ? -1 : RenameDelegate::extensionStart(info.fileName());
        values["name"] = dot >= 0 ? info.fileName().left(dot) : info.fileName();
        values["folder"] = QFileInfo(info.absolutePath()).fileName();
        if (info.lastModified().isValid())
            values["modified"] = written(info.lastModified());
        // Not a pipe or a device, which could hang this for good.
        if (!info.isFile())
            continue;
        const QString type = types.mimeTypeForFile(info, QMimeDatabase::MatchExtension).name();
        if (tags && FileTags::kindOf(type) != FileTags::Kind::None)
            byKind[FileTags::kindOf(type)] << path;
        if (type.startsWith(QLatin1String("image/"))) {
            pictures << path;
            if (const QSize shown = size ? FileFacts::read(path, type).dimensions : QSize(); shown.isValid()) {
                values["width"] = QString::number(shown.width());
                values["height"] = QString::number(shown.height());
            }
        }
    }
    for (auto it = byKind.cbegin(); it != byKind.cend(); ++it) {
        const QList<FileTags::Result> results = FileTags::readAll(it.value(), it.key());
        for (int i = 0; i < it.value().size(); ++i)
            for (const QString &tag : kTags)
                if (const QStringList said = results.at(i).values.value(tag); !said.isEmpty())
                    found[it.value().at(i)][tag] = said.join(QStringLiteral(", "));
    }
    if (codes.contains("taken") && !pictures.isEmpty()) {
        const QList<QDateTime> dates = FileTags::datesTaken(pictures);
        for (int i = 0; i < pictures.size(); ++i)
            // The camera's own clock, wherever it was.
            if (dates.at(i).isValid())
                found[pictures.at(i)]["taken"] = written(dates.at(i));
    }
    return found;
}

QString NameCodes::filled(const Code &code, const Values &values) {
    QString text = values.value(code.name);
    if (isDate(code.name) && !text.isEmpty()) {
        const QDateTime date = QDateTime::fromString(text, QStringLiteral("yyyy-MM-dd HH:mm:ss"));
        text = QLocale().toString(date, code.format.isEmpty() ? QStringLiteral("yyyy-MM-dd") : code.format);
    } else if (code.name == QLatin1String("track") || code.name == QLatin1String("disc")) {
        // "5/12" is number 5; a track gets two digits, so names sort.
        text = text.section('/', 0, 0).trimmed();
        if (code.name == QLatin1String("track") && !text.isEmpty())
            text = text.rightJustified(2, '0');
    } else if (code.name == QLatin1String("year")) {
        text = text.left(4);
    }
    if (text.trimmed().isEmpty())
        text = code.otherwise;
    for (QChar &c : text)
        if (c == '/')
            c = '-';
        else if (c.category() == QChar::Other_Control)
            c = ' ';
    return text.trimmed();
}
