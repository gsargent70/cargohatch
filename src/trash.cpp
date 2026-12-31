#include "trash.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QUrl>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace Trash {

namespace {

QStringList s_folders;

QString homeTrash() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Trash");
}

bool isRealFolder(const QString &path) {
    struct stat st;
    return lstat(QFile::encodeName(path).constData(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool isTrash(const QString &folder) {
    if (!QFileInfo(folder + QStringLiteral("/files")).isDir())
        return false;
    // The home trash is the user's own, and may be a link to a bigger drive.
    // On a drive that's plugged in, whoever made it could have linked any of
    // these to a folder of the user's, which emptying would then empty.
    if (folder == homeTrash())
        return true;
    const QString above = QFileInfo(folder).path();
    if (QFileInfo(above).fileName() == QLatin1String(".Trash") && !isRealFolder(above))
        return false;
    const QString info = folder + QStringLiteral("/info");
    struct stat st;
    const bool noInfo = lstat(QFile::encodeName(info).constData(), &st) != 0;
    return isRealFolder(folder) && isRealFolder(folder + QStringLiteral("/files")) && (noInfo || isRealFolder(info));
}

QString errorText(int error) {
    return QString::fromLocal8Bit(strerror(error));
}

// Deletes a file or a whole folder, opening up read-only folders on the
// way, as anything in the trash is the user's to remove.
bool removeAll(const QString &path, QString *error) {
    const QByteArray name = QFile::encodeName(path);
    struct stat st;
    if (lstat(name.constData(), &st) != 0)
        return true;
    if (S_ISDIR(st.st_mode)) {
        if ((st.st_mode & S_IRWXU) != S_IRWXU)
            chmod(name.constData(), (st.st_mode & 07777) | S_IRWXU);
        if (DIR *dir = opendir(name.constData())) {
            QStringList children;
            while (dirent *d = readdir(dir))
                if (strcmp(d->d_name, ".") && strcmp(d->d_name, ".."))
                    children << path + '/' + QFile::decodeName(d->d_name);
            closedir(dir);
            for (const QString &child : std::as_const(children))
                if (!removeAll(child, error))
                    return false;
        }
        if (rmdir(name.constData()) != 0) {
            if (error)
                *error = QStringLiteral("%1: %2").arg(path, errorText(errno));
            return false;
        }
        return true;
    }
    if (unlink(name.constData()) != 0) {
        if (error)
            *error = QStringLiteral("%1: %2").arg(path, errorText(errno));
        return false;
    }
    return true;
}

// The trash keeps a list of folder sizes; a line for an item that's gone
// is dropped so other file managers don't count it.
void forgetSize(const QString &trash, const QString &name) {
    const QString path = trash + QStringLiteral("/directorysizes");
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QList<QByteArray> lines = file.readAll().split('\n');
    file.close();
    const QByteArray encoded = QUrl::toPercentEncoding(name, "/");
    QByteArray kept;
    bool changed = false;
    for (const QByteArray &line : lines) {
        if (line.isEmpty())
            continue;
        // "size mtime name", the name percent-encoded.
        const QList<QByteArray> parts = line.split(' ');
        if (parts.size() >= 3 && parts.at(2) == encoded) {
            changed = true;
            continue;
        }
        kept += line + '\n';
    }
    if (!changed)
        return;
    QSaveFile out(path);
    if (out.open(QIODevice::WriteOnly)) {
        out.write(kept);
        out.commit();
    }
}

// The folder a trash on another drive belongs to: its paths are relative
// to it. The home trash's paths are absolute.
QString topOf(const QString &trash) {
    if (trash == homeTrash())
        return {};
    QString top = QFileInfo(trash).path();
    // .Trash/<uid> is one level further down than .Trash-<uid>.
    if (QFileInfo(top).fileName() == QLatin1String(".Trash"))
        top = QFileInfo(top).path();
    return top;
}

} // namespace

QString Item::name() const {
    return QFileInfo(originalPath).fileName();
}

QStringList folders() {
    QStringList found;
    if (!s_folders.isEmpty()) {
        for (const QString &folder : std::as_const(s_folders))
            if (isTrash(folder))
                found << folder;
        return found;
    }
    if (isTrash(homeTrash()))
        found << homeTrash();
    const QString uid = QString::number(getuid());
    for (const QStorageInfo &volume : QStorageInfo::mountedVolumes()) {
        if (!volume.isValid() || !volume.isReady())
            continue;
        const QString root = volume.rootPath();
        for (const QString &candidate : {root + QStringLiteral("/.Trash/") + uid, root + QStringLiteral("/.Trash-") + uid}) {
            const QString clean = QDir::cleanPath(candidate);
            if (!found.contains(clean) && isTrash(clean))
                found << clean;
        }
    }
    return found;
}

QList<Item> items() {
    QList<Item> list;
    for (const QString &trash : folders()) {
        const QString top = topOf(trash);
        const QDir infos(trash + QStringLiteral("/info"));
        for (const QString &entry : infos.entryList({QStringLiteral("*.trashinfo")}, QDir::Files | QDir::Hidden)) {
            Item item;
            item.info = infos.filePath(entry);
            item.file = trash + QStringLiteral("/files/") + entry.chopped(10);
            struct stat st;
            if (lstat(QFile::encodeName(item.file).constData(), &st) != 0)
                continue;
            item.isDir = S_ISDIR(st.st_mode);
            item.size = item.isDir ? -1 : qint64(st.st_size);
            QFile file(item.info);
            if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
                continue;
            for (const QByteArray &raw : file.readAll().split('\n')) {
                const QString line = QString::fromUtf8(raw).trimmed();
                if (line.startsWith(QLatin1String("Path=")))
                    item.originalPath = QUrl::fromPercentEncoding(line.mid(5).toUtf8());
                else if (line.startsWith(QLatin1String("DeletionDate=")))
                    item.deleted = QDateTime::fromString(line.mid(13), Qt::ISODate);
            }
            if (item.originalPath.isEmpty())
                item.originalPath = '/' + entry.chopped(10);
            if (!QDir::isAbsolutePath(item.originalPath))
                item.originalPath = QDir::cleanPath(top + '/' + item.originalPath);
            list << item;
        }
    }
    std::sort(list.begin(), list.end(), [](const Item &a, const Item &b) { return a.deleted > b.deleted; });
    return list;
}

int count() {
    int n = 0;
    for (const QString &trash : folders())
        n += int(QDir(trash + QStringLiteral("/info")).entryList({QStringLiteral("*.trashinfo")}, QDir::Files | QDir::Hidden).size());
    return n;
}

bool restore(const Item &item, QString *restoredTo, QString *error) {
    const QString folder = QFileInfo(item.originalPath).path();
    if (!QDir().mkpath(folder)) {
        if (error)
            *error = QCoreApplication::translate("Trash", "%1: the folder couldn't be made again").arg(folder);
        return false;
    }
    QString target = item.originalPath;
    struct stat st;
    if (lstat(QFile::encodeName(target).constData(), &st) == 0) {
        const QString name = item.name();
        const int dot = item.isDir ? -1 : name.lastIndexOf('.');
        for (int n = 2;; ++n) {
            const QString candidate = dot > 0 ? QStringLiteral("%1 (%2)%3").arg(name.left(dot)).arg(n).arg(name.mid(dot))
                                              : QStringLiteral("%1 (%2)").arg(name).arg(n);
            target = folder + '/' + candidate;
            if (lstat(QFile::encodeName(target).constData(), &st) != 0)
                break;
        }
    }
    if (::rename(QFile::encodeName(item.file).constData(), QFile::encodeName(target).constData()) != 0) {
        if (error)
            *error = QStringLiteral("%1: %2").arg(item.name(),
                                                   errno == EXDEV ? QCoreApplication::translate("Trash", "it belongs on another drive")
                                                                  : errorText(errno));
        return false;
    }
    QFile::remove(item.info);
    forgetSize(QFileInfo(QFileInfo(item.file).path()).path(), QFileInfo(item.file).fileName());
    if (restoredTo)
        *restoredTo = target;
    return true;
}

bool remove(const Item &item, QString *error) {
    if (!removeAll(item.file, error))
        return false;
    QFile::remove(item.info);
    forgetSize(QFileInfo(QFileInfo(item.file).path()).path(), QFileInfo(item.file).fileName());
    return true;
}

QStringList empty() {
    QStringList errors;
    for (const QString &trash : folders()) {
        // Everything in files and info, including leftovers with no partner.
        for (const QString &sub : {QStringLiteral("/files"), QStringLiteral("/info")}) {
            const QDir dir(trash + sub);
            for (const QString &name : dir.entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot)) {
                QString error;
                if (!removeAll(dir.filePath(name), &error))
                    errors << error;
            }
        }
        QFile::remove(trash + QStringLiteral("/directorysizes"));
    }
    return errors;
}

void setFolders(const QStringList &list) {
    s_folders = list;
}

} // namespace Trash
