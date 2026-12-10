#include "textmatch.h"

#include <QFile>
#include <QStringList>

QRegularExpression TextMatch::pattern() const {
    if (text.isEmpty())
        return {};
    QStringList parts;
    if (regex) {
        parts << text;
    } else if (anyWord) {
        static const QRegularExpression space(QStringLiteral("\\s+"));
        for (const QString &word : text.split(space, Qt::SkipEmptyParts))
            parts << QRegularExpression::escape(word);
    } else {
        parts << QRegularExpression::escape(text);
    }
    QString pattern = parts.size() == 1 ? parts.first() : "(?:" + parts.join('|') + ')';
    if (wholeWords)
        pattern = "\\b(?:" + pattern + ")\\b";
    return QRegularExpression(pattern, (matchCase ? QRegularExpression::NoPatternOption
                                                  : QRegularExpression::CaseInsensitiveOption) |
                                           QRegularExpression::UseUnicodePropertiesOption);
}

bool TextMatch::in(const QRegularExpression &pattern, const QByteArray &data) {
    return pattern.match(QString::fromUtf8(data)).hasMatch();
}

std::optional<bool> TextMatch::inFile(const QRegularExpression &pattern, const QString &path,
                                      const std::atomic<bool> *stop) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    constexpr qint64 piece = 1 << 20;
    constexpr qint64 overlap = 4096;
    QByteArray carried;
    while (!stop || !*stop) {
        const QByteArray data = file.read(piece);
        if (data.isEmpty()) {
            if (file.error() != QFile::NoError)
                return {};
            return false;
        }
        if (in(pattern, carried + data))
            return true;
        carried = data.right(overlap);
    }
    return {};
}
