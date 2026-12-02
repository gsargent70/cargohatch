#include "collections.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

namespace {

QString s_root;

QString tr(const char *text) {
    return QCoreApplication::translate("Collections", text);
}

// A link's target, made absolute.
QString targetOf(const QFileInfo &link) {
    QString target = link.symLinkTarget();
    return target.isEmpty() ? QString() : QDir::cleanPath(target);
}

// Whether everything under `folder` is a link or a folder of links, so
// removing it can't take a real file with it.
bool onlyLinks(const QString &folder) {
    QDirIterator it(folder, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    while (it.hasNext()) {
        const QFileInfo info = it.nextFileInfo();
        if (info.isSymLink())
            continue;
        if (!info.isDir() || !onlyLinks(info.filePath()))
            return false;
    }
    return true;
}

} // namespace

QString Collections::root() {
    if (!s_root.isEmpty())
        return s_root;
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/cargohatch/collections";
}

void Collections::setRoot(const QString &folder) {
    s_root = folder.isEmpty() ? QString() : QDir::cleanPath(folder);
}

bool Collections::isInside(const QString &path) {
    const QString p = QDir::cleanPath(path);
    // Tabs show canonical paths, so the root's counts too, in case the
    // data folder is reached through a link.
    const QString r = root();
    const QString real = QFileInfo(r).canonicalFilePath();
    for (const QString &base : {r, real})
        if (!base.isEmpty() && (p == base || p.startsWith(base + '/')))
            return true;
    return false;
}

bool Collections::isMember(const QString &path) {
    const QFileInfo info(path);
    return info.isSymLink() && isInside(info.path());
}

QStringList Collections::names() {
    QStringList list = QDir(root()).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    std::sort(list.begin(), list.end(), [](const QString &a, const QString &b) {
        return QString::localeAwareCompare(a, b) < 0;
    });
    return list;
}

QString Collections::folderOf(const QString &name) {
    return QDir::cleanPath(root() + '/' + name);
}

bool Collections::create(const QString &name, QString *error) {
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty() || trimmed.startsWith('.') || trimmed.contains(QLatin1String(".."))) {
        if (error)
            *error = tr("A collection needs a name, which can't start with a dot.");
        return false;
    }
    const QString folder = folderOf(trimmed);
    if (!isInside(folder) || folder == root()) {
        if (error)
            *error = tr("That isn't a name a collection can have.");
        return false;
    }
    if (!QDir().mkpath(folder)) {
        if (error)
            *error = tr("Couldn't make the collection %1.").arg(trimmed);
        return false;
    }
    return true;
}

QStringList Collections::add(const QString &folder, const QStringList &paths, QString *error) {
    if (!isInside(folder) || !QDir().mkpath(folder)) {
        if (error)
            *error = tr("Couldn't open the collection.");
        return {};
    }
    // What's in it already, by what it stands for.
    QSet<QString> present;
    for (const QFileInfo &info : QDir(folder).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden |
                                                            QDir::System))
        if (info.isSymLink())
            present.insert(targetOf(info));
    QStringList made;
    QStringList failed;
    for (const QString &path : resolve(paths)) {
        const QString target = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
        if (present.contains(target) || isInside(target))
            continue;
        const QFileInfo info(target);
        QString name = info.fileName();
        // Another file of this name is in already: "name (2).ext".
        for (int n = 2; QFileInfo(folder + '/' + name).exists() || QFileInfo(folder + '/' + name).isSymLink(); ++n) {
            const QString base = info.isDir() ? info.fileName() : info.completeBaseName();
            const QString ext = info.isDir() || info.suffix().isEmpty() ? QString() : '.' + info.suffix();
            name = QStringLiteral("%1 (%2)%3").arg(base).arg(n).arg(ext);
        }
        const QString link = folder + '/' + name;
        if (QFile::link(target, link)) {
            made << link;
            present.insert(target);
        } else {
            failed << info.fileName();
        }
    }
    if (error)
        *error = failed.isEmpty() ? QString() : tr("Couldn't add %1.").arg(failed.join(QStringLiteral(", ")));
    return made;
}

QStringList Collections::fill(const QString &folder, const QStringList &paths, QString *error) {
    if (!isInside(folder) || folder == root()) {
        if (error)
            *error = tr("Couldn't open the collection.");
        return {};
    }
    // Resolved first, as the members are about to go.
    const QStringList targets = resolve(paths);
    QStringList members;
    for (const QFileInfo &info : QDir(folder).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden |
                                                            QDir::System))
        members << info.filePath();
    remove(members);
    return add(folder, targets, error);
}

int Collections::remove(const QStringList &paths, QString *error) {
    int count = 0;
    QStringList kept;
    for (const QString &path : paths) {
        const QFileInfo info(path);
        if (!isInside(info.path()) || QDir::cleanPath(path) == root()) {
            kept << info.fileName();
            continue;
        }
        if (info.isSymLink()) {
            if (QFile::remove(path))
                ++count;
            else
                kept << info.fileName();
        } else if (info.isDir() && onlyLinks(path)) {
            // A sub-collection, links and all; QDir doesn't follow links.
            if (QDir(path).removeRecursively())
                ++count;
            else
                kept << info.fileName();
        } else {
            kept << info.fileName();
        }
    }
    if (error)
        *error = kept.isEmpty() ? QString() : tr("Couldn't take %1 out.").arg(kept.join(QStringLiteral(", ")));
    return count;
}

QStringList Collections::resolve(const QStringList &paths) {
    QStringList out;
    for (const QString &path : paths) {
        const QFileInfo info(path);
        out << (info.isSymLink() && isInside(info.path()) ? targetOf(info) : path);
    }
    return out;
}

int Collections::prune(const QString &folder) {
    if (!isInside(folder))
        return 0;
    QStringList gone;
    for (const QFileInfo &info : QDir(folder).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden |
                                                            QDir::System))
        if (info.isSymLink() && !info.exists())
            gone << info.filePath();
    return remove(gone);
}

QString Collections::findResults() {
    // Not translated: the folder would change with the language.
    return folderOf(QStringLiteral("Find Results"));
}
