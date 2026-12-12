#include "filterscan.h"

#include "filemodel.h"
#include "selectpattern.h"

#include <QCollator>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QSet>

FilterScan FilterScan::of(const QStringList &items, const FileFilter::Matcher &matcher, const Options &options,
                          const std::atomic<bool> *stop) {
    FilterScan scan;
    const QMimeDatabase mimes;
    SelectPattern pattern;
    pattern.text = options.exclude;
    const QList<QRegularExpression> excluded = pattern.expressions();
    QSet<QString> seen;
    QCollator collator;
    collator.setNumericMode(true);

    const std::function<void(const QFileInfo &, const QString &)> look = [&](const QFileInfo &info,
                                                                            const QString &folder) {
        if (stop && *stop)
            return;
        const QString path = info.filePath();
        // An item can be selected beside a folder it's in, in a collection.
        if (seen.contains(path))
            return;
        seen.insert(path);
        if (info.isDir() && !info.isSymLink()) {
            const QString name = info.fileName();
            if (!options.subfolders || std::any_of(excluded.cbegin(), excluded.cend(), [&name](const auto &re) {
                    return re.match(name).hasMatch();
                }))
                return;
            if (!info.isReadable() || !info.isExecutable()) {
                scan.unread << path;
                return;
            }
            const QString below = options.flatten ? QString() : folder.isEmpty() ? name : folder + '/' + name;
            QDirIterator it(path, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
            // In name order, which is the order they're listed and
            // numbered in.
            QList<QFileInfo> inside;
            while (it.hasNext())
                inside << it.nextFileInfo();
            std::sort(inside.begin(), inside.end(), [&collator](const QFileInfo &a, const QFileInfo &b) {
                return collator.compare(a.fileName(), b.fileName()) < 0;
            });
            for (const QFileInfo &one : std::as_const(inside))
                look(one, below);
            return;
        }
        if (!info.exists() && !info.isSymLink())
            return;
        const FileEntry entry = FileModel::readEntry(info, mimes);
        if (!matcher.matches(entry, path, stop))
            return;
        scan.files << File{path, folder, {}, info.isSymLink() ? 0 : entry.size};
        scan.bytes += scan.files.last().size;
    };
    // Where an item starts: the sub-folders between the root and it, so
    // it's the same whether it's met on its own or inside its folder.
    const auto startOf = [&options](const QFileInfo &info) {
        if (options.flatten || options.root.isEmpty())
            return QString();
        const QString between = QDir(options.root).relativeFilePath(info.path());
        if (between == QLatin1String(".") || between.startsWith(QLatin1String("..")) || QDir::isAbsolutePath(between))
            return QString();
        return between;
    };
    for (const QString &item : items) {
        const QFileInfo info(item);
        look(info, startOf(info));
    }

    // Names are compared without case, as the drive they're going to may.
    QSet<QString> taken;
    for (const File &file : std::as_const(scan.files))
        taken.insert((file.folder + '/' + QFileInfo(file.path).fileName()).toCaseFolded());
    QSet<QString> used;
    for (File &file : scan.files) {
        const QFileInfo info(file.path);
        const QString name = info.fileName();
        QString mine = name;
        const int dot = name.lastIndexOf('.');
        const QString base = dot > 0 ? name.left(dot) : name;
        const QString extension = dot > 0 ? name.mid(dot) : QString();
        const auto key = [&file](const QString &n) { return (file.folder + '/' + n).toCaseFolded(); };
        for (int n = 2; used.contains(key(mine)) || (n > 2 && taken.contains(key(mine))); ++n)
            mine = QStringLiteral("%1 (%2)%3").arg(base).arg(n).arg(extension);
        used.insert(key(mine));
        if (mine != name)
            file.newName = mine;
    }
    return scan;
}
