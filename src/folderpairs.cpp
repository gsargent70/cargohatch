#include "folderpairs.h"

#include <QCoreApplication>
#include <QDir>
#include <QRegularExpression>
#include <QSettings>

#include "folderaliases.h"

namespace FolderPairs {

namespace {

QString clean(const QString &path) {
    return QDir::cleanPath(FolderAliases::expand(path));
}

// `path` moved from under `from` to under `to`, or empty if it isn't there.
QString moved(const QString &path, const QString &from, const QString &to) {
    if (from.isEmpty() || to.isEmpty())
        return {};
    if (path == from)
        return to;
    const QString prefix = from == QLatin1String("/") ? from : from + '/';
    if (!path.startsWith(prefix))
        return {};
    const QString rest = path.mid(prefix.size());
    return to == QLatin1String("/") ? to + rest : to + '/' + rest;
}

// `partner` with \0 to \9 filled in from `match`; \\ is a backslash.
QString fill(const QString &partner, const QRegularExpressionMatch &match) {
    QString out;
    for (int i = 0; i < partner.size(); ++i) {
        const QChar c = partner.at(i);
        if (c == '\\' && i + 1 < partner.size()) {
            const QChar next = partner.at(i + 1);
            if (next.isDigit()) {
                out += match.captured(next.digitValue());
                ++i;
                continue;
            }
            if (next == '\\') {
                out += next;
                ++i;
                continue;
            }
        }
        out += c;
    }
    return out;
}

} // namespace

QList<Pair> load(QSettings &settings) {
    QList<Pair> pairs;
    const int count = settings.beginReadArray("folderPairs");
    for (int i = 0; i < count; ++i) {
        settings.setArrayIndex(i);
        Pair p;
        p.folder = settings.value("folder").toString();
        p.partner = settings.value("partner").toString();
        p.pattern = settings.value("pattern", false).toBool();
        p.automatic = settings.value("automatic", false).toBool();
        p.turnsOnDual = settings.value("turnsOnDual", true).toBool();
        p.locks = settings.value("locks", false).toBool();
        if (error(p).isEmpty())
            pairs << p;
    }
    settings.endArray();
    return pairs;
}

void save(QSettings &settings, const QList<Pair> &pairs) {
    settings.remove("folderPairs");
    settings.beginWriteArray("folderPairs", int(pairs.size()));
    for (int i = 0; i < pairs.size(); ++i) {
        settings.setArrayIndex(i);
        const Pair &p = pairs.at(i);
        settings.setValue("folder", p.folder);
        settings.setValue("partner", p.partner);
        settings.setValue("pattern", p.pattern);
        settings.setValue("automatic", p.automatic);
        settings.setValue("turnsOnDual", p.turnsOnDual);
        settings.setValue("locks", p.locks);
    }
    settings.endArray();
}

QString error(const Pair &pair) {
    auto tr = [](const char *text) { return QCoreApplication::translate("FolderPairs", text); };
    if (pair.folder.trimmed().isEmpty())
        return tr("Type the folder.");
    if (pair.partner.trimmed().isEmpty())
        return tr("Type the folder it pairs with.");
    if (pair.pattern) {
        const QRegularExpression re(pair.folder);
        if (!re.isValid())
            return tr("The pattern doesn't work: %1.").arg(re.errorString());
        return {};
    }
    const QString a = clean(pair.folder), b = clean(pair.partner);
    if (!QDir::isAbsolutePath(a) || !QDir::isAbsolutePath(b))
        return tr("Both folders need a full path, or one starting with ~.");
    if (a == b)
        return tr("A folder can't pair with itself.");
    if (!moved(a, b, b).isEmpty() || !moved(b, a, a).isEmpty())
        return tr("One folder can't be inside the other.");
    return {};
}

QString partnerOf(const QList<Pair> &pairs, const QString &rawPath, int *which) {
    const QString path = QDir::cleanPath(rawPath);
    for (int i = 0; i < pairs.size(); ++i) {
        const Pair &p = pairs.at(i);
        QString result;
        if (p.pattern) {
            const QRegularExpression re(QRegularExpression::anchoredPattern(p.folder));
            const QRegularExpressionMatch match = re.match(path);
            if (match.hasMatch())
                result = QDir::cleanPath(FolderAliases::expand(fill(p.partner, match)));
        } else {
            const QString a = clean(p.folder), b = clean(p.partner);
            result = moved(path, a, b);
            if (result.isEmpty())
                result = moved(path, b, a);
        }
        if (!result.isEmpty() && result != path) {
            if (which)
                *which = i;
            return result;
        }
    }
    return {};
}

} // namespace FolderPairs
