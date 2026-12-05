#include "thumbnails.h"

#include "imageformats.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImageReader>
#include <QImageWriter>
#include <QMimeDatabase>
#include <QMutex>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <atomic>

namespace {

QMutex s_lock;
QString s_cacheFolder;
QStringList s_thumbnailerFolders;
bool s_loaded = false;
// Type to the thumbnailer's command line.
QHash<QString, QString> s_thumbnailers;
std::atomic<bool> s_saving{true};
std::atomic<bool> s_useThumbnailers{true};

// The spec's sizes, by folder.
const std::pair<const char *, int> kBuckets[] = {{"normal", 128}, {"large", 256}, {"x-large", 512}, {"xx-large", 1024}};

// The file's address as GLib writes it, which the cache's names are made
// from: every byte escaped but letters, digits and -_.!~*'()/:@&=+$,
QByteArray uriOf(const QString &path) {
    const QByteArray bytes = QFile::encodeName(QFileInfo(path).absoluteFilePath());
    static const QByteArray kept = "-_.!~*'()/:@&=+$,";
    QByteArray out = "file://";
    for (const char c : bytes) {
        const uchar u = uchar(c);
        if ((u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9') || kept.contains(c))
            out += c;
        else
            out += '%' + QByteArray::number(u, 16).toUpper().rightJustified(2, '0');
    }
    return out;
}

QString cacheRoot() {
    if (!s_cacheFolder.isEmpty())
        return s_cacheFolder;
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/thumbnails";
}

int bucketFor(int size) {
    for (int i = 0; i < 4; ++i)
        if (kBuckets[i].second >= size)
            return i;
    return 3;
}

QString pathIn(int bucket, const QString &name) {
    return cacheRoot() + '/' + kBuckets[bucket].first + '/' + name;
}

QString failedPath(const QString &name) {
    return cacheRoot() + "/fail/cargohatch/" + name;
}

// A thumbnail in the cache that's for this file as it is now.
QImage fromCache(const QString &file, const QByteArray &uri, qint64 mtime) {
    // Read whole first: a PNG's text can come after its pixels.
    QImage image(file);
    if (image.isNull() || image.text("Thumb::URI").toUtf8() != uri ||
        image.text("Thumb::MTime").toLongLong() != mtime)
        return {};
    return image;
}

void store(const QImage &image, const QString &file, const QByteArray &uri, qint64 mtime, qint64 size,
           const QString &mimeName) {
    QDir().mkpath(QFileInfo(file).path());
    QFile::setPermissions(cacheRoot(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    QImage copy = image.convertToFormat(QImage::Format_ARGB32);
    copy.setText("Thumb::URI", QString::fromUtf8(uri));
    copy.setText("Thumb::MTime", QString::number(mtime));
    copy.setText("Thumb::Size", QString::number(size));
    copy.setText("Thumb::Mimetype", mimeName);
    copy.setText("Software", QStringLiteral("CargoHatch"));
    // Written beside it and renamed, so no program reads half of one.
    const QString part = file + QStringLiteral(".cargohatch-%1").arg(quintptr(&copy), 0, 16);
    QImageWriter writer(part, "png");
    if (!writer.write(copy)) {
        QFile::remove(part);
        return;
    }
    QFile::setPermissions(part, QFile::ReadOwner | QFile::WriteOwner);
    if (!QFile::rename(part, file)) {
        QFile::remove(file);
        if (!QFile::rename(part, file))
            QFile::remove(part);
    }
}

QStringList thumbnailerFolders() {
    if (!s_thumbnailerFolders.isEmpty())
        return s_thumbnailerFolders;
    QStringList folders;
    for (const QString &data : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
        folders << data + "/thumbnailers";
    return folders;
}

// The keys and values in one group of a desktop-entry file.
QHash<QString, QString> readEntry(const QString &path, const QString &group) {
    QHash<QString, QString> values;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return values;
    bool inGroup = false;
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.isEmpty() || line.startsWith('#'))
            continue;
        if (line.startsWith('[')) {
            inGroup = line == '[' + group + ']';
            continue;
        }
        const int equals = int(line.indexOf('='));
        if (inGroup && equals > 0)
            values.insert(line.left(equals).trimmed(), line.mid(equals + 1).trimmed());
    }
    return values;
}

// Reads the thumbnailers once; the first one for a type wins.
void loadThumbnailers() {
    if (s_loaded)
        return;
    s_loaded = true;
    for (const QString &folder : thumbnailerFolders()) {
        QDirIterator it(folder, {QStringLiteral("*.thumbnailer")}, QDir::Files);
        while (it.hasNext()) {
            // A desktop entry, not an INI file: QSettings takes ; for the
            // start of a comment, which left only the first of the types.
            const QHash<QString, QString> entry = readEntry(it.next(), QStringLiteral("Thumbnailer Entry"));
            const QString tryExec = entry.value(QStringLiteral("TryExec"));
            const QString exec = entry.value(QStringLiteral("Exec"));
            const QStringList types = entry.value(QStringLiteral("MimeType")).split(';');
            if (exec.isEmpty() || (!tryExec.isEmpty() && QStandardPaths::findExecutable(tryExec).isEmpty() &&
                                   !QFileInfo(tryExec).isExecutable()))
                continue;
            for (const QString &type : std::as_const(types))
                if (!type.trimmed().isEmpty() && !s_thumbnailers.contains(type.trimmed()))
                    s_thumbnailers.insert(type.trimmed(), exec);
        }
    }
}

QString thumbnailerFor(const QString &mimeName) {
    QMutexLocker lock(&s_lock);
    loadThumbnailers();
    if (s_thumbnailers.contains(mimeName))
        return s_thumbnailers.value(mimeName);
    const QMimeDatabase mimes;
    for (const QString &parent : mimes.mimeTypeForName(mimeName).allAncestors())
        if (s_thumbnailers.contains(parent))
            return s_thumbnailers.value(parent);
    return {};
}

QImage runThumbnailer(const QString &exec, const QString &path, const QByteArray &uri, int size) {
    QTemporaryDir scratch;
    if (!scratch.isValid())
        return {};
    const QString out = scratch.filePath(QStringLiteral("thumbnail.png"));
    QStringList args = QProcess::splitCommand(exec);
    for (QString &arg : args) {
        QString filled;
        for (int i = 0; i < arg.size(); ++i) {
            if (arg.at(i) != '%' || i + 1 == arg.size()) {
                filled += arg.at(i);
                continue;
            }
            const QChar code = arg.at(++i);
            if (code == 'i')
                filled += path;
            else if (code == 'u')
                filled += QString::fromUtf8(uri);
            else if (code == 'o')
                filled += out;
            else if (code == 's')
                filled += QString::number(size);
            else if (code == '%')
                filled += '%';
        }
        arg = filled;
    }
    if (args.isEmpty())
        return {};
    QProcess process;
    process.start(args.takeFirst(), args);
    // A thumbnailer stuck on one file mustn't hold the others up for long.
    if (!process.waitForFinished(15000)) {
        process.kill();
        process.waitForFinished(1000);
        return {};
    }
    QImageReader reader(out);
    reader.setAutoTransform(true);
    return reader.read();
}

QImage fitted(const QImage &image, int size) {
    if (image.width() <= size && image.height() <= size)
        return image;
    return image.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

} // namespace

void Thumbnails::setSaving(bool on) {
    s_saving = on;
}

void Thumbnails::setThumbnailers(bool on) {
    s_useThumbnailers = on;
}

void Thumbnails::setCacheFolder(const QString &folder) {
    QMutexLocker lock(&s_lock);
    s_cacheFolder = folder;
}

QString Thumbnails::cacheFolder() {
    return cacheRoot();
}

void Thumbnails::setThumbnailerFolders(const QStringList &folders) {
    QMutexLocker lock(&s_lock);
    s_thumbnailerFolders = folders;
    s_thumbnailers.clear();
    s_loaded = false;
}

QString Thumbnails::cacheName(const QString &path) {
    return QString::fromLatin1(QCryptographicHash::hash(uriOf(path), QCryptographicHash::Md5).toHex()) + ".png";
}

bool Thumbnails::canMake(const QString &mimeName) {
    if (mimeName.startsWith(QLatin1String("image/")))
        return true;
    return s_useThumbnailers && !thumbnailerFor(mimeName).isEmpty();
}

QImage Thumbnails::thumbnail(const QString &path, const QString &mimeName, int size) {
    const QFileInfo info(path);
    if (!info.isFile())
        return {};
    const QByteArray uri = uriOf(path);
    const QString name = cacheName(path);
    const qint64 mtime = info.lastModified().toSecsSinceEpoch();
    const int bucket = bucketFor(size);
    // The cache's own files aren't kept in it.
    const bool cacheable = !info.absoluteFilePath().startsWith(cacheRoot() + '/');
    if (cacheable) {
        // This size or a bigger one will do.
        for (int b = bucket; b < 4; ++b) {
            const QImage cached = fromCache(pathIn(b, name), uri, mtime);
            if (!cached.isNull())
                return fitted(cached, size);
        }
        // A thumbnailer failed on it before, and it hasn't changed since.
        if (!fromCache(failedPath(name), uri, mtime).isNull())
            return {};
    }
    const int made = kBuckets[bucket].second;
    QImage image;
    bool triedThumbnailer = false;
    if (mimeName.startsWith(QLatin1String("image/")) || ImageFormats::hasConverter(info.fileName()))
        image = ImageFormats::read(path, mimeName, made).image;
    if (image.isNull() && s_useThumbnailers) {
        const QString exec = thumbnailerFor(mimeName);
        if (!exec.isEmpty()) {
            triedThumbnailer = true;
            image = runThumbnailer(exec, path, uri, made);
        }
    }
    if (!cacheable || !s_saving)
        return image.isNull() ? image : fitted(image, size);
    if (image.isNull()) {
        // Noted, so a thumbnailer isn't run on it again until it changes.
        if (triedThumbnailer) {
            QImage empty(1, 1, QImage::Format_ARGB32);
            empty.fill(Qt::transparent);
            store(empty, failedPath(name), uri, mtime, info.size(), mimeName);
        }
        return image;
    }
    image = fitted(image, made);
    store(image, pathIn(bucket, name), uri, mtime, info.size(), mimeName);
    return fitted(image, size);
}

qint64 Thumbnails::cacheSize() {
    qint64 total = 0;
    QDirIterator it(cacheRoot(), QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        total += it.fileInfo().size();
    }
    return total;
}

bool Thumbnails::clearCache(QString *error) {
    bool ok = true;
    for (const char *folder : {"normal", "large", "x-large", "xx-large", "fail"}) {
        QDir dir(cacheRoot() + '/' + folder);
        if (dir.exists() && !dir.removeRecursively())
            ok = false;
    }
    if (!ok && error)
        *error = QCoreApplication::translate("Thumbnails", "Some thumbnails couldn't be deleted.");
    return ok;
}
