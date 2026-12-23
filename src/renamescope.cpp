#include "renamescope.h"

#include "renamedelegate.h"

#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>

#include <sys/stat.h>

namespace {

QString folderOf(const QString &name) {
    return name.left(name.lastIndexOf('/') + 1);
}

bool sameDrive(const QString &path, dev_t drive) {
    struct stat st {};
    return ::lstat(QFile::encodeName(path).constData(), &st) == 0 && st.st_dev == drive;
}

} // namespace

QString RenameScope::group(const QString &name, bool isDir) {
    if (isDir)
        return {};
    const QString folder = folderOf(name), own = name.mid(folder.size());
    const int dot = RenameDelegate::extensionStart(own);
    return folder + (dot >= 0 ? own.left(dot) : own);
}

RenameScope RenameScope::gather(const QString &folder, const Items &selected, bool inside, bool together, bool hidden) {
    RenameScope scope;
    QHash<QString, Items> listed;
    // Every name in a folder, hidden ones too, as they can clash.
    const auto list = [&](const QString &in) -> const Items & {
        if (const auto it = listed.constFind(in); it != listed.cend())
            return *it;
        Items &found = listed[in];
        const QString path = folder + '/' + in;
        if (!QFileInfo(path).isReadable() && scope.unread.isEmpty())
            scope.unread = in.isEmpty() ? folder : in.chopped(1);
        QDirIterator it(path, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        while (it.hasNext()) {
            it.next();
            found.append({in + it.fileName(), it.fileInfo().isDir()});
        }
        std::sort(found.begin(), found.end());
        return found;
    };
    QSet<QString> taken;
    const auto take = [&](const QPair<QString, bool> &item) {
        if (taken.contains(item.first))
            return;
        taken.insert(item.first);
        scope.items << item;
    };
    for (const auto &item : selected)
        take(item);
    if (inside) {
        for (int i = 0; i < scope.items.size() && scope.items.size() <= kMost; ++i) {
            const auto item = scope.items.at(i);
            const QFileInfo info(folder + '/' + item.first);
            struct stat top {};
            if (!item.second || info.isSymLink() || ::stat(QFile::encodeName(info.absolutePath()).constData(), &top) != 0 ||
                !sameDrive(info.absoluteFilePath(), top.st_dev))
                continue;
            for (const auto &one : Items(list(item.first + '/')))
                if (hidden || !one.first.mid(item.first.size() + 1).startsWith('.'))
                    take(one);
        }
    }
    if (together) {
        QSet<QString> groups, whole;
        for (const auto &[name, isDir] : std::as_const(scope.items))
            if (!isDir) {
                groups.insert(group(name, isDir));
                whole.insert(name);
            }
        const Items now = scope.items;
        QSet<QString> seen;
        for (const auto &item : now) {
            const QString in = folderOf(item.first);
            if (item.second || seen.contains(in))
                continue;
            seen.insert(in);
            for (const auto &one : Items(list(in)))
                // "a.jpg.xmp" goes with a.jpg too.
                if (!one.second && (groups.contains(group(one.first, false)) || whole.contains(group(one.first, false))))
                    take(one);
        }
    }
    if (scope.items.size() > kMost) {
        scope.items.clear();
        scope.tooMany = true;
        return scope;
    }
    QSet<QString> folders;
    for (const auto &item : std::as_const(scope.items))
        folders.insert(folderOf(item.first));
    for (const QString &in : std::as_const(folders))
        for (const auto &one : list(in))
            if (!taken.contains(one.first))
                scope.others.insert(one.first);
    return scope;
}
