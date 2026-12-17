#include "copynames.h"

#include <QFile>

namespace {

// The longest name Linux's file systems take, in bytes.
constexpr int kLongest = 255;

} // namespace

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
    // The original's name gives way when the whole would be too long.
    auto build = [&](const QString &with, int n) {
        for (QString part = stem;;) {
            const QString filled = fill(with, part, when, n);
            if (filled.isEmpty())
                return filled;
            const QString name = filled + extension;
            if (part.isEmpty() || QFile::encodeName(name).size() <= kLongest)
                return name;
            part.chop(part.size() > 1 && part.back().isLowSurrogate() ? 2 : 1);
        }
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
    for (int n = 2;; ++n)
        if (const QString name = build(with, n); !taken(name))
            return name;
}
