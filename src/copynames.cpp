#include "copynames.h"

#include <QFile>

#include <utility>

namespace {

// The longest name Linux's file systems take, in bytes.
constexpr int kLongest = 255;

} // namespace

bool CopyNames::fits(const QString &name) {
    return QFile::encodeName(name).size() <= kLongest;
}

QString CopyNames::usualDuplicate() {
    return QStringLiteral("{name} ({n})");
}

QString CopyNames::datedDuplicate() {
    return QStringLiteral("{name} {date} {time}");
}

QString CopyNames::usualDatedFolder() {
    return QStringLiteral("{date} {time}");
}

QString CopyNames::fill(const QString &pattern, const QString &name, const QDateTime &when, int n) {
    // In one go, so a file called "{date}" keeps its name.
    QString out;
    for (qsizetype i = 0; i < pattern.size();) {
        const QStringView rest = QStringView(pattern).mid(i);
        auto code = [&](QLatin1String text, const QString &value) {
            if (!rest.startsWith(text))
                return false;
            out += value;
            i += text.size();
            return true;
        };
        if (code(QLatin1String("{name}"), name) || code(QLatin1String("{n}"), QString::number(n)) ||
            code(QLatin1String("{date}"), when.toString(QStringLiteral("yyyy-MM-dd"))) ||
            // Not with colons, which Windows' drives don't take.
            code(QLatin1String("{time}"), when.toString(QStringLiteral("HH.mm.ss"))))
            continue;
        out += pattern.at(i++);
    }
    out.replace('/', '-');
    out.remove(QChar(0));
    out = out.trimmed();
    return out == QLatin1String(".") || out == QLatin1String("..") ? QString() : out;
}

QString CopyNames::duplicate(const QString &pattern, const QString &original, bool isFolder, const QDateTime &when,
                             const std::function<bool(const QString &)> &taken) {
    // "archive.tar.gz" becomes "archive.tar (2).gz"; ".bashrc" has no
    // extension, nor has a folder, such as "v1.2".
    const qsizetype dot = isFolder ? -1 : original.lastIndexOf('.');
    const QString stem = dot > 0 ? original.left(dot) : original;
    const QString extension = dot > 0 ? original.mid(dot) : QString();
    // The original's name gives way when the whole would be too long. Empty
    // when the pattern's own text leaves no room, so the usual takes over;
    // only the usual cuts into an extension too long on its own.
    const std::pair<QString, QString> splits[] = {{stem, extension}, {original, QString()}};
    auto build = [&](const QString &with, int n) {
        const int tries = with == usualDuplicate() ? 2 : 1;
        for (int t = 0; t < tries; ++t)
            for (QString part = splits[t].first;;) {
                const QString filled = fill(with, part, when, n);
                if (filled.isEmpty())
                    break;
                if (const QString name = filled + splits[t].second; fits(name))
                    return name;
                if (part.isEmpty())
                    break;
                part.chop(part.size() > 1 && part.back().isLowSurrogate() ? 2 : 1);
            }
        return QString();
    };
    QString with = pattern.trimmed();
    if (with.isEmpty() || build(with, 2).isEmpty())
        with = usualDuplicate();
    if (!with.contains(QLatin1String("{n}"))) {
        const QString first = build(with, 0);
        if (!taken(first))
            return first;
        with += QStringLiteral(" ({n})");
    }
    for (int n = 2;; ++n) {
        const QString name = build(with, n);
        if (name.isEmpty()) {
            if (with == usualDuplicate())
                return name; // can't happen: "(n)" alone always fits
            with = usualDuplicate(); // the pattern's own text outgrew it
            --n;
        } else if (!taken(name)) {
            return name;
        }
    }
}
