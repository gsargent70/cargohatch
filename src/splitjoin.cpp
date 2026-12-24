#include "splitjoin.h"

#include <QCollator>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QMap>
#include <QRegularExpression>

#include <algorithm>

namespace SplitJoin {

namespace {

// Three figures or more: "notes.12" is likelier something else.
bool read(const QString &name, QString *stem, int *number) {
    static const QRegularExpression part(QStringLiteral("^(.+)\\.(\\d{3,5})$"));
    const QRegularExpressionMatch match = part.match(name);
    if (!match.hasMatch())
        return false;
    *stem = match.captured(1);
    *number = match.captured(2).toInt();
    return true;
}

} // namespace

QString partName(const QString &name, int number) {
    return name + '.' + QStringLiteral("%1").arg(number, 3, 10, QChar('0'));
}

qint64 partsFor(qint64 size, qint64 partBytes) {
    return partBytes <= 0 ? 0 : (size + partBytes - 1) / partBytes;
}

qint64 bytesFor(qint64 size, int parts) {
    return parts <= 0 ? 0 : (size + parts - 1) / parts;
}

bool isPart(const QString &path) {
    QString stem;
    int number = 0;
    return read(QFileInfo(path).fileName(), &stem, &number);
}

QStringList partsOf(const QString &path, QString *error) {
    const QFileInfo info(path);
    QString stem;
    int number = 0;
    if (!read(info.fileName(), &stem, &number)) {
        *error = QCoreApplication::translate("SplitJoin", "%1 isn't a numbered part of a file.").arg(info.fileName());
        return {};
    }
    QMap<int, QString> found;
    const QDir folder(info.path());
    for (const QString &name : folder.entryList(QDir::Files | QDir::Hidden)) {
        QString other;
        int at = 0;
        if (read(name, &other, &at) && other == stem)
            found.insert(at, folder.filePath(name));
    }
    // Some programs count from 0.
    int expected = found.contains(0) ? 0 : 1;
    QStringList parts;
    for (auto it = found.cbegin(); it != found.cend(); ++it, ++expected) {
        if (it.key() != expected) {
            *error = QCoreApplication::translate("SplitJoin", "%1 is missing.").arg(partName(stem, expected));
            return {};
        }
        parts << it.value();
    }
    return parts;
}

QString missingFrom(const QStringList &files) {
    QString first;
    int expected = 1;
    for (const QString &file : files) {
        QString stem;
        int number = 0;
        if (!read(QFileInfo(file).fileName(), &stem, &number) || (!first.isEmpty() && stem != first))
            return {};
        if (first.isEmpty() && number == 0)
            expected = 0;
        first = stem;
        if (number > expected)
            return partName(stem, expected);
        // Two with one number are from two folders: whoever chose them knows.
        if (number < expected)
            return {};
        ++expected;
    }
    return {};
}

QString joinedName(const QStringList &files) {
    if (files.isEmpty())
        return {};
    const QFileInfo first(files.first());
    QString stem;
    int number = 0;
    if (read(first.fileName(), &stem, &number))
        return stem;
    const QString extension = first.suffix().isEmpty() || first.completeBaseName().isEmpty() ? QString() : '.' + first.suffix();
    return QCoreApplication::translate("SplitJoin", "%1 joined").arg(first.fileName().chopped(extension.size())) + extension;
}

QStringList inOrder(QStringList files) {
    QCollator collator;
    collator.setNumericMode(true);
    std::stable_sort(files.begin(), files.end(), [&collator](const QString &a, const QString &b) {
        QString stemA, stemB;
        int atA = 0, atB = 0;
        const QString nameA = QFileInfo(a).fileName(), nameB = QFileInfo(b).fileName();
        // ".999" comes before ".1000".
        if (read(nameA, &stemA, &atA) && read(nameB, &stemB, &atB) && stemA == stemB)
            return atA < atB;
        return collator.compare(nameA, nameB) < 0;
    });
    return files;
}

} // namespace SplitJoin
