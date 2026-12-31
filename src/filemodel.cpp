#include "filemodel.h"
#include "fileicons.h"
#include "thumbnails.h"
#include "listlook.h"
#include "operationlog.h"
#include "thumbmakers.h"
#include "waveform.h"

#include <sys/stat.h>

#include <QBuffer>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QImageReader>
#include <QLocale>
#include <QMimeDatabase>
#include <QPainter>
#include <QPointer>
#include <QSocketNotifier>
#include <QThread>
#include <QThreadPool>

#include <climits>
#include <QtConcurrent/QtConcurrentRun>
#include <QtConcurrent/QtConcurrentTask>

#include "archives.h"
#include "fileclipboard.h"
#include "foldersize.h"
#include "imageformats.h"
#include "model3d.h"
#include "slicedfile.h"

#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <grp.h>
#include <pwd.h>
#include <sys/inotify.h>
#include <unistd.h>

namespace {

QString permissionText(const FileEntry &entry) {
    const QFile::Permissions p = entry.permissions;
    QString text = entry.isLink ? "l" : entry.isDir ? "d" : "-";
    const std::pair<QFile::Permission, char> bits[] = {
        {QFile::ReadOwner, 'r'}, {QFile::WriteOwner, 'w'}, {QFile::ExeOwner, 'x'},
        {QFile::ReadGroup, 'r'}, {QFile::WriteGroup, 'w'}, {QFile::ExeGroup, 'x'},
        {QFile::ReadOther, 'r'}, {QFile::WriteOther, 'w'}, {QFile::ExeOther, 'x'},
    };
    for (const auto &[bit, letter] : bits)
        text += p.testFlag(bit) ? QChar(letter) : QChar('-');
    return text;
}

QString dateText(const QDateTime &date) {
    return ListLook::current().dateText(date);
}

} // namespace

QString FileEntry::extension() const {
    if (isDir)
        return {};
    const QString own = leaf();
    const int dot = own.lastIndexOf('.');
    return dot > 0 ? own.mid(dot + 1) : QString();
}

QString FileEntry::baseName() const {
    const QString own = leaf();
    const QString ext = extension();
    return ext.isEmpty() ? own : own.left(own.size() - ext.size() - 1);
}

bool FileEntry::sameAs(const FileEntry &o) const {
    return name == o.name && isDir == o.isDir && isLink == o.isLink &&
           isListedHidden == o.isListedHidden && size == o.size && modified == o.modified &&
           created == o.created && accessed == o.accessed && added == o.added && permissions == o.permissions &&
           ownerId == o.ownerId && groupId == o.groupId && mimeName == o.mimeName && linkTarget == o.linkTarget && notes == o.notes;
}

namespace {

// Folders are added up two at a time, so a list of big ones doesn't swamp
// the drive, and previews and thumbnails still get a turn.
// VIEW-10: thumbnails are made a few at a time, as a thumbnailer is a
// program of its own and a folder of videos would start dozens.
QThreadPool *thumbnailPool() {
    static QThreadPool *pool = [] {
        auto *p = new QThreadPool;
        p->setMaxThreadCount(qBound(2, QThread::idealThreadCount() / 2, 4));
        // Files being read as the program ends are left, before what reads
        // them goes.
        qAddPostRoutine([] {
            MediaWork::stopping = true;
            thumbnailPool()->clear();
            thumbnailPool()->waitForDone(2000);
        });
        return p;
    }();
    return pool;
}

QThreadPool *sizePool() {
    static QThreadPool *pool = [] {
        auto *p = new QThreadPool;
        p->setMaxThreadCount(2);
        return p;
    }();
    return pool;
}

bool s_autoFolderSizes = false;
bool s_showParent = false;
bool s_newAtEnd = false;
bool s_detailTips = false;
int s_flatLimit = 100000;

QSet<FileModel *> &liveModels() {
    static QSet<FileModel *> models;
    return models;
}

} // namespace

FileModel::FileModel(QObject *parent) : QAbstractTableModel(parent) {
    liveModels().insert(this);
    m_collator.setCaseSensitivity(Qt::CaseInsensitive);
    m_collator.setNumericMode(true);
    // Changes on disk often come in bursts (a copy, an unpack), so they are
    // gathered before the folder is read again.
    m_refreshTimer.setSingleShot(true);
    m_refreshTimer.setInterval(250);
    connect(&m_refreshTimer, &QTimer::timeout, this, &FileModel::refresh);
    connect(&m_networkTimer, &QTimer::timeout, this, &FileModel::checkNetworkFolder);
    auto changed = [this] {
        if (!s_deafForTests)
            changedOnDisk();
    };
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, changed);
    m_inotify = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (m_inotify >= 0) {
        m_inotifyNotifier = new QSocketNotifier(m_inotify, QSocketNotifier::Read, this);
        connect(m_inotifyNotifier, &QSocketNotifier::activated, this, [this, changed] {
            char buffer[4096];
            bool any = false;
            while (::read(m_inotify, buffer, sizeof buffer) > 0)
                any = true;
            if (any)
                changed();
        });
    }
    // An archive being shown: saving it again often replaces the file, so
    // it's watched again each time.
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this, changed](const QString &path) {
        if (!m_watcher.files().contains(path) && QFileInfo::exists(path))
            m_watcher.addPath(path);
        changed();
    });
}

void FileModel::changedOnDisk() {
    if (m_paused)
        m_stale = true;
    else
        m_refreshTimer.start();
}

namespace {

// A summary of a folder's names, -1 if it can't be read: shares give
// folder dates in whole seconds and by the server's clock, so a date can
// miss a change; the names don't. Without looking at each file, so cheap
// over a network.
qint64 folderSignature(const QString &folder) {
    DIR *dir = opendir(QFile::encodeName(folder).constData());
    if (!dir)
        return -1;
    quint64 sum = 0, mix = 0, count = 0;
    while (const dirent *d = readdir(dir)) {
        const QByteArrayView name(d->d_name);
        // In any order: the server may list them differently each time.
        const quint64 h = qHash(name, 0x9e3779b97f4a7c15ULL);
        sum += h;
        mix ^= h * 0xff51afd7ed558ccdULL;
        ++count;
    }
    closedir(dir);
    return qint64((sum ^ (mix << 1) ^ (count << 48)) & 0x7fffffffffffffffULL);
}

} // namespace

int FileModel::s_networkCheckMs = 3000;
bool FileModel::s_deafForTests = false;

void FileModel::setDeafForTests(bool on) {
    s_deafForTests = on;
}

void FileModel::setNetworkCheckInterval(int ms) {
    s_networkCheckMs = ms;
    for (FileModel *model : std::as_const(liveModels()))
        model->startNetworkChecks();
}

void FileModel::pretendNetwork(bool on) {
    m_network = on;
    startNetworkChecks();
}

void FileModel::startNetworkChecks() {
    // Flat View and archives are left to Ctrl+R: a folder's date says
    // nothing about its sub-folders, and an archive's file is watched.
    const bool wanted =
        s_networkCheckMs > 0 && !m_folder.isEmpty() && !m_inArchive && !isFlat() && isOnNetwork();
    if (!wanted) {
        m_networkTimer.stop();
        return;
    }
    m_networkTimer.setInterval(s_networkCheckMs);
    if (!m_networkTimer.isActive())
        m_networkTimer.start();
}

void FileModel::checkNetworkFolder() {
    // Out of sight, the tab catches up when shown (TAB-16), so nothing is
    // asked of the share meanwhile.
    if (m_paused || m_loading || m_checking || m_folderStamp < 0)
        return;
    m_checking = true;
    const int generation = m_generation;
    auto *watcher = new QFutureWatcher<QPair<qint64, qint64>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, generation] {
        watcher->deleteLater();
        m_checking = false;
        const auto [stamp, took] = watcher->result();
        // A huge folder on a slow share is looked at less often, so the
        // checks never keep the share busy.
        m_networkTimer.setInterval(int(qMax<qint64>(s_networkCheckMs, took * 20)));
        if (generation != m_generation || m_loading || stamp < 0 || stamp == m_folderStamp)
            return;
        // A read already waiting isn't put off again.
        if (!m_refreshTimer.isActive())
            changedOnDisk();
    });
    // A slow share mustn't hold up the window.
    watcher->setFuture(QtConcurrent::run([folder = m_folder] {
        QElapsedTimer clock;
        clock.start();
        return qMakePair(folderSignature(folder), clock.elapsed());
    }));
}

void FileModel::noteTouched(const QStringList &paths) {
    if (m_folder.isEmpty() || m_inArchive)
        return;
    const QString folder = m_folder.endsWith('/') ? m_folder.chopped(1) : m_folder;
    const bool deeper = isFlat() || !m_expanded.isEmpty();
    for (const QString &path : paths) {
        const QString parent = path.section('/', 0, -2);
        if (parent == folder || (deeper && parent.startsWith(folder + '/'))) {
            changedOnDisk();
            break;
        }
    }
    // Labels and comments there are asked for again.
    if (isOnNetwork())
        for (const QString &path : paths)
            if (path.startsWith(folder + '/'))
                if (const int row = rowOf(path.mid(folder.size() + 1)); row >= 0) {
                    m_entries[row].notesRead = false;
                    m_notesPending.remove(m_entries.at(row).name);
                }
}

void FileModel::setPaused(bool paused) {
    if (paused == m_paused)
        return;
    m_paused = paused;
    if (paused) {
        if (m_refreshTimer.isActive()) {
            m_refreshTimer.stop();
            m_stale = true;
        }
    } else if (m_stale) {
        m_stale = false;
        refresh();
    }
}

// NAV-10: why a folder can't be read, said in the list; empty if it can.
QString FileModel::folderError(const QString &path) {
    QString message;
    const QByteArray name = QFile::encodeName(path);
    DIR *dir = opendir(name.constData());
    if (!dir) {
        const int why = errno;
        message = why == ENOENT || why == ENOTDIR ? tr("This folder isn't there any more.")
                  : why == EACCES                ? tr("You don't have permission to see what's in this folder.")
                 // A share or drive that's gone away answers like this.
                 : why == EIO || why == ENOTCONN || why == EHOSTDOWN || why == EHOSTUNREACH || why == ETIMEDOUT
                     ? tr("This folder can't be reached: the share or drive it's on may have gone away.")
                     : tr("This folder couldn't be read: %1").arg(QString::fromLocal8Bit(strerror(why)));
        return message;
    }
    closedir(dir);
    if (access(name.constData(), X_OK) != 0)
        message = tr("You don't have permission to open what's in this folder.");
    return message;
}

QList<FileEntry> FileModel::readFolder(const QString &path, QString *error, bool notes) {
    QString archive, inner;
    if (Archives::split(path, &archive, &inner)) {
        Archives::Listing listing = Archives::list(archive, inner);
        if (error)
            *error = listing.error;
        return listing.entries;
    }
    if (error) {
        *error = folderError(path);
        if (!error->isEmpty())
            return {};
    }
    QList<FileEntry> entries;
    QMimeDatabase mimes;
    const QFileInfoList infos =
        QDir(path).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDir::NoSort);
    entries.reserve(infos.size());
    const QSet<QString> listed = hiddenNames(path);
    for (const QFileInfo &info : infos) {
        entries << readEntry(info, mimes, notes);
        entries.last().isListedHidden = listed.contains(entries.last().name);
    }
    return entries;
}

int FileModel::flatLimit() {
    return s_flatLimit;
}

void FileModel::setFlatLimit(int limit) {
    s_flatLimit = limit;
}

QList<FileEntry> FileModel::readTree(const QString &root, TreeRead &how,
                                     const std::function<void(const QList<FileEntry> &)> &batch,
                                     const std::atomic<int> *wanted, int generation) {
    QList<FileEntry> all, pending;
    struct stat top;
    const bool haveTop = ::stat(QFile::encodeName(root).constData(), &top) == 0;
    QMimeDatabase mimes;
    // Folder by folder, the ones nearest the top first, so what's close by
    // shows first.
    QStringList queue{QString()};
    QElapsedTimer sent;
    sent.start();
    const QString base = root.endsWith('/') ? root : root + '/';
    while (!queue.isEmpty()) {
        if (wanted && *wanted != generation)
            return {};
        const QString rel = queue.takeFirst();
        const QString path = rel.isEmpty() ? root : base + rel;
        QDir dir(path);
        if (!rel.isEmpty() && !dir.isReadable()) {
            ++how.unread;
            continue;
        }
        const QFileInfoList infos =
            dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDir::NoSort);
        const QSet<QString> listed = hiddenNames(path);
        for (const QFileInfo &info : infos) {
            FileEntry e = readEntry(info, mimes, how.notes);
            e.isListedHidden = listed.contains(e.name);
            const bool hidden = e.isHidden || e.isListedHidden;
            const QString name = rel.isEmpty() ? e.name : rel + '/' + e.name;
            if (e.isDir && !e.isLink && (how.hidden || !hidden)) {
                // Not onto another drive: a share or a stick mounted inside.
                struct stat st;
                if (!haveTop || (::stat(QFile::encodeName(info.filePath()).constData(), &st) == 0 &&
                                 st.st_dev == top.st_dev)) {
                    queue << name;
                    how.folders << name;
                }
            }
            if (e.isDir && how.filesOnly)
                continue;
            e.name = name;
            pending << e;
            if (all.size() + pending.size() >= how.limit) {
                how.stopped = true;
                queue.clear();
                break;
            }
        }
        if (batch && !pending.isEmpty() && (sent.elapsed() > 150 || pending.size() >= 5000)) {
            batch(pending);
            all << pending;
            pending.clear();
            sent.restart();
        }
    }
    if (batch && !pending.isEmpty())
        batch(pending);
    all << pending;
    return all;
}

QSet<QString> FileModel::hiddenNames(const QString &folder) {
    QSet<QString> names;
    const QString path = folder + "/.hidden";
    // Only a plain file, so a pipe or device by that name can't hang this.
    if (!QFileInfo(path).isFile())
        return names;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return names;
    // Nobody writes a list this long; something else has the name.
    for (const QByteArray &line : file.read(1 << 20).split('\n')) {
        const QString name = QString::fromUtf8(line).trimmed();
        if (!name.isEmpty())
            names.insert(name);
    }
    return names;
}

FileEntry FileModel::readEntry(const QFileInfo &info, const QMimeDatabase &mimes, bool notes) {
    {
        FileEntry e;
        e.name = info.fileName();
        e.isLink = info.isSymLink();
        // A link to a folder is shown as a folder.
        e.isDir = info.isDir();
        e.isHidden = e.name.startsWith('.');
        e.size = e.isDir ? 0 : info.size();
        e.modified = info.lastModified();
        e.created = info.birthTime();
        e.accessed = info.lastRead();
        e.permissions = info.permissions();
        e.ownerId = info.ownerId();
        e.groupId = info.groupId();
        e.linkTarget = e.isLink ? info.symLinkTarget() : QString();
        if (e.isLink) {
            struct stat st;
            if (::lstat(QFile::encodeName(info.filePath()).constData(), &st) == 0)
                e.added = QDateTime::fromSecsSinceEpoch(st.st_mtim.tv_sec).addMSecs(st.st_mtim.tv_nsec / 1000000);
        }
        e.mimeName = e.isDir ? QStringLiteral("inode/directory")
                             : mimes.mimeTypeForFile(info, QMimeDatabase::MatchExtension).name();
        if (notes) {
            e.notes = FileNotes::read(info.filePath());
            e.notesRead = true;
        }
        return e;
    }
}

void FileModel::renameEntry(int row, const QString &newName) {
    if (row < 0 || row >= m_entries.size())
        return;
    forget(m_entries.at(row).name);
    m_rows.remove(m_entries.at(row).name);
    // They go with it.
    const FileNotes notes = m_entries.at(row).notes;
    const bool notesRead = m_entries.at(row).notesRead;
    m_entries[row] = readEntry(QFileInfo(m_folder + '/' + newName), QMimeDatabase());
    m_entries[row].notes = notes;
    m_entries[row].notesRead = notesRead;
    // In Flat View the new name keeps its sub-folder.
    m_entries[row].name = newName;
    m_entries[row].isListedHidden =
        hiddenNames(m_folder + '/' + m_entries.at(row).folderPart()).contains(m_entries.at(row).leaf());
    m_rows.insert(newName, row);
    emit dataChanged(index(row, 0), index(row, columnCount() - 1));
}

void FileModel::setGroupHeaders(const QList<GroupKey> &groups) {
    QHash<QString, int> wanted;
    for (int i = 0; i < groups.size(); ++i)
        wanted.insert(groups.at(i).id, i);
    const int first = int(m_entries.size());
    // Gone, from the end.
    for (int i = int(m_headers.size()) - 1; i >= 0; --i) {
        if (wanted.contains(m_headers.at(i).group.id))
            continue;
        beginRemoveRows({}, first + i, first + i);
        m_headers.removeAt(i);
        endRemoveRows();
    }
    // Changed: a new title, as when the language changes.
    QSet<QString> have;
    for (int i = 0; i < m_headers.size(); ++i) {
        const GroupKey &now = groups.at(wanted.value(m_headers.at(i).group.id));
        have.insert(now.id);
        if (m_headers.at(i).group.title != now.title || m_headers.at(i).group.order != now.order) {
            m_headers[i].group = now;
            emit dataChanged(index(first + i, 0), index(first + i, columnCount() - 1));
        }
    }
    QList<FileEntry> added;
    for (const GroupKey &group : groups) {
        if (have.contains(group.id))
            continue;
        FileEntry e;
        e.name = QStringLiteral("\x01") + group.id;
        e.isGroup = true;
        e.group = group;
        added << e;
    }
    if (added.isEmpty())
        return;
    const int at = first + int(m_headers.size());
    beginInsertRows({}, at, at + int(added.size()) - 1);
    m_headers << added;
    endInsertRows();
}

Qt::ItemFlags FileModel::flags(const QModelIndex &index) const {
    if (index.isValid() && index.row() >= m_entries.size())
        return Qt::ItemIsEnabled;
    if (index.isValid() && m_entries.at(index.row()).isParent)
        return Qt::ItemIsEnabled;
    Qt::ItemFlags f = QAbstractTableModel::flags(index);
    if (index.isValid())
        f |= Qt::ItemIsDragEnabled;
    if (index.isValid() && index.column() == int(Column::Name))
        f |= Qt::ItemIsEditable;
    return f;
}

void FileModel::setFlat(ViewFormat::Flat flat, bool hidden, bool reread) {
    if (flat == m_flat && (flat == ViewFormat::Flat::Off || hidden == m_flatHidden)) {
        m_flatHidden = hidden;
        return;
    }
    m_flat = flat;
    m_flatHidden = hidden;
    if (reread && !m_folder.isEmpty())
        setFolder(m_folder);
}

void FileModel::watchFolders(const QStringList &folders) {
    if (!m_watchedFolders.isEmpty())
        m_watcher.removePaths(m_watchedFolders);
    m_watchedFolders.clear();
    // Each takes one of the system's watches, which are shared with every
    // other program: enough for a project, not for a whole disk, which Ctrl+R
    // reads again.
    const QString base = m_folder.endsWith('/') ? m_folder : m_folder + '/';
    for (const QString &folder : folders.mid(0, 500))
        m_watchedFolders << base + folder;
    if (!m_watchedFolders.isEmpty())
        m_watcher.addPaths(m_watchedFolders);
}

void FileModel::setFolder(const QString &path) {
    if (!m_watched.isEmpty())
        m_watcher.removePath(m_watched);
    m_watched.clear();
    if (!m_watchedFolders.isEmpty())
        m_watcher.removePaths(m_watchedFolders);
    m_watchedFolders.clear();
    m_expanded.clear();
    m_flatStopped = false;
    m_unreadFolders = 0;
    ++*m_readWanted;
    m_error.clear();
    beginResetModel();
    m_folder = path;
    m_entries.clear();
    m_headers.clear();
    m_rows.clear();
    m_thumbnails.clear();
    m_thumbnailsPending.clear();
    m_facts.clear();
    m_factsPending.clear();
    m_network.reset();
    *m_thumbnailWanted = ++m_thumbnailGeneration;
    *m_sizeCancel = true;
    m_sizeCancel = std::make_shared<std::atomic<bool>>(false);
    m_folderSizes.clear();
    m_sizing.clear();
    m_ratings.clear();
    m_ratingsPending.clear();
    m_notesPending.clear();
    m_arrivals.clear();
    endResetModel();
    ++m_generation;
    m_stale = false;
    QString archive;
    m_watched = Archives::split(path, &archive) ? archive : path;
    m_inArchive = !archive.isEmpty();
    m_noThumbnails = m_inArchive && QMimeDatabase().mimeTypeForFile(archive).name().contains("tar");
    if (!m_watched.isEmpty())
        m_watcher.addPath(m_watched);
    if (m_inotify >= 0) {
        if (m_writeWatch >= 0)
            inotify_rm_watch(m_inotify, m_writeWatch);
        m_writeWatch = -1;
        // A folder on the disk, not inside an archive (whose file the
        // watcher above already follows).
        if (archive.isEmpty() && !path.isEmpty())
            m_writeWatch = inotify_add_watch(m_inotify, QFile::encodeName(path).constData(), IN_CLOSE_WRITE);
    }
    m_folderStamp = -1;
    startRead(false);
    startNetworkChecks();
}

void FileModel::refresh() {
    if (m_loading) {
        m_rereadWanted = true;
        return;
    }
    startRead(true);
}

void FileModel::startRead(bool merge) {
    m_loading = true;
    m_rereadWanted = false;
    const int generation = m_generation;
    QString archive;
    if (isFlat() && !Archives::split(m_folder, &archive)) {
        // VIEW-14: the first read shows its items as they come.
        struct Result {
            QList<FileEntry> entries;
            TreeRead how;
            QString error;
        };
        TreeRead how;
        how.filesOnly = m_flat != ViewFormat::Flat::Mixed;
        how.hidden = m_flatHidden;
        how.limit = s_flatLimit;
        how.notes = !isOnNetwork();
        const int wantedNow = *m_readWanted;
        QPointer<FileModel> self = this;
        auto *watcher = new QFutureWatcher<Result>(this);
        connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, generation, merge] {
            watcher->deleteLater();
            if (generation != m_generation)
                return;
            m_loading = false;
            const Result result = watcher->result();
            const bool newError = result.error != m_error;
            m_error = result.error;
            if (newError && !m_error.isEmpty())
                emit readFailed(m_error);
            m_flatStopped = result.how.stopped;
            m_unreadFolders = result.how.unread;
            if (merge || m_entries.isEmpty())
                apply(result.entries, merge || !m_entries.isEmpty());
            watchFolders(result.how.folders);
            if (m_rereadWanted)
                refresh();
            else
                emit settled();
        });
        auto batch = [self, generation, merge](const QList<FileEntry> &entries) {
            if (merge)
                return;
            QMetaObject::invokeMethod(qApp, [self, generation, entries] {
                if (self && self->m_generation == generation)
                    self->append(entries);
            }, Qt::QueuedConnection);
        };
        watcher->setFuture(QtConcurrent::run([folder = m_folder, how, batch, wanted = m_readWanted, wantedNow]() mutable {
            Result result;
            // The folder itself can't be read: why, as for any folder.
            result.error = folderError(folder);
            if (!result.error.isEmpty())
                return result;
            result.entries = readTree(folder, how, batch, wanted.get(), wantedNow);
            result.how = how;
            return result;
        }));
        return;
    }
    using Result = QPair<QList<FileEntry>, QString>;
    auto *watcher = new QFutureWatcher<Result>(this);
    // The folder's names before reading it, for the network checks: a change
    // during the read is seen by the next check and read again.
    auto stamp = std::make_shared<qint64>(-1);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, generation, merge, stamp] {
        watcher->deleteLater();
        // A newer folder has been asked for in the meantime.
        if (generation != m_generation)
            return;
        m_loading = false;
        m_folderStamp = *stamp;
        const Result result = watcher->result();
        const bool newError = result.second != m_error;
        m_error = result.second;
        apply(result.first, merge);
        if (newError && !m_error.isEmpty())
            emit readFailed(m_error);
        if (m_rereadWanted)
            refresh();
        else
            emit settled();
    });
    // VIEW-13: and every folder open in place, parents first.
    QStringList open(m_expanded.cbegin(), m_expanded.cend());
    std::sort(open.begin(), open.end());
    const bool stamped = !m_inArchive && isOnNetwork();
    watcher->setFuture(QtConcurrent::run([folder = m_folder, open, stamp, stamped, notes = !isOnNetwork()] {
        if (stamped)
            *stamp = folderSignature(folder);
        QString error;
        QList<FileEntry> entries = readFolder(folder, &error, notes);
        if (!error.isEmpty())
            return Result(entries, error);
        QSet<QString> folders;
        for (const FileEntry &e : std::as_const(entries))
            if (e.isDir && !e.isLink)
                folders.insert(e.name);
        const QString base = folder.endsWith('/') ? folder : folder + '/';
        for (const QString &name : open) {
            // Not under a folder that has gone.
            if (!folders.contains(name))
                continue;
            for (FileEntry e : readFolder(base + name, nullptr, notes)) {
                e.name = name + '/' + e.name;
                if (e.isDir && !e.isLink)
                    folders.insert(e.name);
                entries << e;
            }
        }
        return Result(entries, error);
    }));
}

void FileModel::expand(const QString &name, bool allLevels) {
    const int row = rowOf(name);
    if (row < 0 || !m_entries.at(row).isDir || m_entries.at(row).isParent || isFlat() || m_inArchive)
        return;
    if (m_expanded.contains(name) && !allLevels)
        return;
    m_expanded.insert(name);
    // A read under way began without it, and would take its items out again.
    if (m_loading)
        m_rereadWanted = true;
    emit dataChanged(index(row, 0), index(row, 0));
    struct Result {
        QList<FileEntry> entries;
        QStringList folders;
    };
    const int generation = m_generation;
    auto *watcher = new QFutureWatcher<Result>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, generation, name] {
        watcher->deleteLater();
        // Another folder, or closed again in the meantime.
        if (generation != m_generation || !m_expanded.contains(name))
            return;
        const Result result = watcher->result();
        for (const QString &folder : result.folders)
            m_expanded.insert(folder);
        addUnder(result.entries);
        watchExpanded();
        // Each folder that opened shows it.
        for (const QString &folder : result.folders) {
            const int at = rowOf(folder);
            if (at >= 0)
                emit dataChanged(index(at, 0), index(at, 0));
        }
        emit settled();
    });
    const QString path = (m_folder.endsWith('/') ? m_folder : m_folder + '/') + name;
    watcher->setFuture(QtConcurrent::run([path, name, allLevels, hidden = m_flatHidden, notes = !isOnNetwork()] {
        Result result;
        if (allLevels) {
            TreeRead how;
            how.hidden = hidden;
            how.limit = s_flatLimit;
            how.notes = notes;
            for (FileEntry e : readTree(path, how)) {
                e.name = name + '/' + e.name;
                result.entries << e;
            }
            for (const QString &folder : std::as_const(how.folders))
                result.folders << name + '/' + folder;
        } else {
            for (FileEntry e : readFolder(path, nullptr, notes)) {
                e.name = name + '/' + e.name;
                result.entries << e;
            }
        }
        return result;
    }));
}

void FileModel::addUnder(const QList<FileEntry> &entries) {
    QList<FileEntry> added;
    for (const FileEntry &e : entries)
        if (!m_rows.contains(e.name))
            added << e;
    if (added.isEmpty())
        return;
    const int first = int(m_entries.size());
    beginInsertRows({}, first, first + int(added.size()) - 1);
    m_entries << added;
    for (int i = first; i < m_entries.size(); ++i)
        m_rows.insert(m_entries.at(i).name, i);
    endInsertRows();
    readNotes();
}

void FileModel::collapse(const QString &name) {
    if (!m_expanded.contains(name))
        return;
    const QString below = name + '/';
    m_expanded.removeIf([&below, &name](const QString &open) { return open == name || open.startsWith(below); });
    // What's inside goes, a run of neighbours at a time.
    for (int row = int(m_entries.size()) - 1; row >= 0;) {
        if (!m_entries.at(row).name.startsWith(below)) {
            --row;
            continue;
        }
        int first = row;
        while (first > 0 && m_entries.at(first - 1).name.startsWith(below))
            --first;
        beginRemoveRows({}, first, row);
        for (int r = first; r <= row; ++r)
            forget(m_entries.at(r).name);
        m_entries.remove(first, row - first + 1);
        m_rows.clear();
        for (int i = 0; i < m_entries.size(); ++i)
            m_rows.insert(m_entries.at(i).name, i);
        endRemoveRows();
        row = first - 1;
    }
    watchExpanded();
    const int at = rowOf(name);
    if (at >= 0)
        emit dataChanged(index(at, 0), index(at, 0));
}

void FileModel::collapseAll() {
    QStringList top;
    for (const QString &name : std::as_const(m_expanded))
        if (!name.contains('/'))
            top << name;
    for (const QString &name : std::as_const(top))
        collapse(name);
}

void FileModel::watchExpanded() {
    if (isFlat())
        return;
    QStringList open(m_expanded.cbegin(), m_expanded.cend());
    std::sort(open.begin(), open.end());
    watchFolders(open);
}

void FileModel::append(const QList<FileEntry> &entries) {
    if (entries.isEmpty())
        return;
    if (m_entries.isEmpty()) {
        apply(entries, false);
        return;
    }
    const int first = int(m_entries.size());
    beginInsertRows({}, first, first + int(entries.size()) - 1);
    m_entries << entries;
    for (int i = first; i < m_entries.size(); ++i)
        m_rows.insert(m_entries.at(i).name, i);
    endInsertRows();
    readNotes();
}

void FileModel::apply(const QList<FileEntry> &read, bool merge) {
    // Folders keep the sizes added up for them (FCMD-10), unless what's
    // directly inside changed, which changes the folder's date.
    QList<FileEntry> fresh = read;
    if (s_showParent && m_folder != QLatin1String("/") && !m_folder.isEmpty()) {
        FileEntry up;
        up.name = QStringLiteral("..");
        up.isDir = true;
        up.isParent = true;
        up.mimeName = QStringLiteral("inode/directory");
        fresh.prepend(up);
    }
    QStringList changed;
    for (FileEntry &e : fresh) {
        if (!e.isDir || !m_folderSizes.contains(e.name))
            continue;
        const int row = m_rows.value(e.name, -1);
        if (merge && row >= 0 && m_entries.at(row).modified != e.modified) {
            m_folderSizes.remove(e.name);
            changed << e.name;
            continue;
        }
        e.size = m_folderSizes.value(e.name);
    }
    if (!merge) {
        beginResetModel();
        m_entries = fresh;
        m_headers.clear();
        m_rows.clear();
        for (int i = 0; i < m_entries.size(); ++i)
            m_rows.insert(m_entries.at(i).name, i);
        endResetModel();
        emit loaded();
        addUpIfAutomatic();
        readRatings();
        readNotes();
        return;
    }

    QHash<QString, int> freshRows;
    for (int i = 0; i < fresh.size(); ++i)
        freshRows.insert(fresh.at(i).name, i);

    // Gone: removed from the end, a run of neighbours at a time.
    for (int row = int(m_entries.size()) - 1; row >= 0;) {
        if (freshRows.contains(m_entries.at(row).name)) {
            --row;
            continue;
        }
        int first = row;
        while (first > 0 && !freshRows.contains(m_entries.at(first - 1).name))
            --first;
        beginRemoveRows({}, first, row);
        for (int r = first; r <= row; ++r)
            forget(m_entries.at(r).name);
        m_entries.remove(first, row - first + 1);
        // Rows are looked up by name while the signals are handled (the
        // sort of folders open in place, groups), so the table is kept
        // true before each one.
        reindexRows();
        endRemoveRows();
        row = first - 1;
    }

    // Changed: updated in place.
    for (int row = 0; row < m_entries.size(); ++row) {
        FileEntry &now = fresh[freshRows.value(m_entries.at(row).name)];
        const FileEntry &was = m_entries.at(row);
        const bool later = !now.notesRead;
        if (later) {
            // As they were, until they're read again.
            now.notes = was.notes;
            now.notesRead = was.notesRead;
        }
        if (!was.sameAs(now)) {
            // Its picture and details stay when only what's noted of it has
            // changed.
            FileEntry file = was;
            file.notes = now.notes;
            if (!file.sameAs(now)) {
                forget(now.name);
                // It may be another file by now.
                now.notesRead = now.notesRead && !later;
            }
            m_entries[row] = now;
            emit dataChanged(index(row, 0), index(row, columnCount() - 1));
        }
    }

    // New: added at the end; the sort puts them in place.
    QSet<QString> known;
    for (const FileEntry &e : std::as_const(m_entries))
        known.insert(e.name);
    QList<FileEntry> added;
    for (const FileEntry &e : fresh)
        if (!known.contains(e.name))
            added << e;
    if (!added.isEmpty()) {
        if (s_newAtEnd)
            for (const FileEntry &e : std::as_const(added))
                if (!e.isParent)
                    m_arrivals.insert(e.name, ++m_arrived);
        beginInsertRows({}, int(m_entries.size()), int(m_entries.size() + added.size() - 1));
        m_entries << added;
        reindexRows();
        endInsertRows();
    }

    // VIEW-13: folders open in place that have gone are closed.
    if (!m_expanded.isEmpty()) {
        const qsizetype before = m_expanded.size();
        m_expanded.removeIf([this](const QString &name) {
            const int row = m_rows.value(name, -1);
            return row < 0 || !m_entries.at(row).isDir;
        });
        if (m_expanded.size() != before)
            watchExpanded();
    }

    // Folders whose contents changed are added up again.
    if (!changed.isEmpty())
        addUpFolders(changed);
    addUpIfAutomatic();
    readRatings();
    readNotes();
}


FileModel::~FileModel() {
    if (m_inotify >= 0)
        ::close(m_inotify);
    *m_sizeCancel = true;
    liveModels().remove(this);
}

void FileModel::noteChanged(const QStringList &paths) {
    for (FileModel *model : std::as_const(liveModels())) {
        model->noteTouched(paths);
        model->recount(paths);
    }
}

void FileModel::labelsChanged() {
    for (FileModel *model : std::as_const(liveModels()))
        if (!model->m_entries.isEmpty())
            emit model->dataChanged(model->index(0, 0), model->index(int(model->m_entries.size()) - 1, model->columnCount() - 1));
}

void FileModel::readNotes() {
    if (m_inArchive || m_folder.isEmpty() || !isOnNetwork())
        return;
    const auto start = [this](const QStringList &names, const QStringList &paths) {
        const int request = ++m_requests;
        for (const QString &name : names)
            m_notesPending.insert(name, request);
        auto *watcher = new QFutureWatcher<QList<FileNotes>>(this);
        connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, names, request] {
            watcher->deleteLater();
            const QList<FileNotes> notes = watcher->result();
            for (int i = 0; i < notes.size(); ++i) {
                // Not of the file as it was, or a folder left since.
                if (m_notesPending.value(names.at(i)) != request)
                    continue;
                m_notesPending.remove(names.at(i));
                const int row = rowOf(names.at(i));
                if (row < 0)
                    continue;
                m_entries[row].notesRead = true;
                if (m_entries.at(row).notes == notes.at(i))
                    continue;
                m_entries[row].notes = notes.at(i);
                emit dataChanged(index(row, 0), index(row, columnCount() - 1));
            }
        });
        watcher->setFuture(QtConcurrent::run(sizePool(), [cancel = m_sizeCancel, paths] {
            QList<FileNotes> notes;
            for (const QString &path : paths) {
                if (*cancel)
                    break;
                notes << FileNotes::read(path);
            }
            return notes;
        }));
    };
    QStringList names, paths;
    for (int row = 0; row < m_entries.size(); ++row) {
        const FileEntry &e = m_entries.at(row);
        if (e.isParent || e.notesRead || m_notesPending.contains(e.name))
            continue;
        names << e.name;
        paths << filePath(row);
        if (names.size() == 200) {
            start(names, paths);
            names.clear();
            paths.clear();
        }
    }
    if (!names.isEmpty())
        start(names, paths);
}

void FileModel::setShowParent(bool on) {
    if (s_showParent == on)
        return;
    s_showParent = on;
    for (FileModel *model : std::as_const(liveModels()))
        if (!model->m_folder.isEmpty())
            model->refresh();
}

void FileModel::setDetailTips(bool on) {
    s_detailTips = on;
}

void FileModel::setNewAtEnd(bool on) {
    s_newAtEnd = on;
}

bool FileModel::newAtEnd() {
    return s_newAtEnd;
}

bool FileModel::showsParent() {
    return s_showParent;
}

void FileModel::setAutoFolderSizes(bool on) {
    const bool was = s_autoFolderSizes;
    s_autoFolderSizes = on;
    if (on && !was)
        for (FileModel *model : std::as_const(liveModels()))
            model->addUpIfAutomatic();
}

bool FileModel::autoFolderSizes() {
    return s_autoFolderSizes;
}

void FileModel::addUpIfAutomatic() {
    // Not every folder of a whole tree.
    if (!s_autoFolderSizes || m_folder.isEmpty() || isFlat() || FolderSize::isNetwork(m_folder))
        return;
    QStringList names;
    for (const FileEntry &e : std::as_const(m_entries))
        if (e.isDir && !e.isParent && !m_folderSizes.contains(e.name) && !m_sizing.contains(e.name))
            names << e.name;
    if (!names.isEmpty())
        addUpFolders(names);
}

void FileModel::setWantsRatings(bool on) {
    m_wantsRatings = on;
    readRatings();
}

void FileModel::readRatings() {
    if (!m_wantsRatings || m_inArchive || m_folder.isEmpty() || !FileTags::canRead(FileTags::Kind::Picture))
        return;
    const auto start = [this](const QStringList &names, const QStringList &paths) {
        const int request = ++m_requests;
        for (const QString &name : names)
            m_ratingsPending.insert(name, request);
        auto *watcher = new QFutureWatcher<QList<int>>(this);
        connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, names, request] {
            watcher->deleteLater();
            const QList<int> ratings = watcher->result();
            int first = INT_MAX, last = -1;
            for (int i = 0; i < ratings.size(); ++i) {
                // Not of the file as it was, or a folder left since.
                if (m_ratingsPending.value(names.at(i)) != request)
                    continue;
                m_ratingsPending.remove(names.at(i));
                m_ratings.insert(names.at(i), ratings.at(i));
                if (const int row = rowOf(names.at(i)); row >= 0) {
                    first = qMin(first, row);
                    last = qMax(last, row);
                }
            }
            if (last >= 0)
                emit dataChanged(index(first, int(Column::Rating)), index(last, int(Column::Rating)));
        });
        watcher->setFuture(QtConcurrent::run(sizePool(), [cancel = m_sizeCancel, paths] {
            QList<int> ratings;
            if (*cancel)
                return ratings;
            for (const FileTags::Result &one : FileTags::readAll(paths, FileTags::Kind::Picture))
                ratings << qRound(one.values.value("rating").value(0).toDouble());
            return ratings;
        }));
    };
    // Some at a time, so the first show soon and leaving stops the rest.
    QStringList names, paths;
    for (int row = 0; row < m_entries.size(); ++row) {
        const FileEntry &e = m_entries.at(row);
        if (e.isDir || FileTags::kindOf(e.mimeName) != FileTags::Kind::Picture || m_ratings.contains(e.name) ||
            m_ratingsPending.contains(e.name))
            continue;
        names << e.name;
        paths << filePath(row);
        if (names.size() == 100) {
            start(names, paths);
            names.clear();
            paths.clear();
        }
    }
    if (!names.isEmpty())
        start(names, paths);
}

void FileModel::rate(int row, int stars) {
    if (!canRate(row) || stars < 0 || stars > 5)
        return;
    struct Outcome {
        bool done = false;
        QString error;
        QList<LoggedStep> steps;
    };
    const QString path = filePath(row);
    // The program's, not the list's: a tab can close while it's written, and
    // Undo has to know of it all the same.
    auto *watcher = new QFutureWatcher<Outcome>(qApp);
    connect(watcher, &QFutureWatcherBase::finished, qApp, [this, self = QPointer<FileModel>(this), watcher, path, stars, name = m_entries.at(row).name] {
        watcher->deleteLater();
        const Outcome out = watcher->result();
        if (!out.steps.isEmpty())
            OperationLog::instance()->record(tr("Rating"), out.steps, {}, false,
                                             tr("Rate %1").arg(QFileInfo(path).fileName()));
        if (!self)
            return;
        if (const int row = rowOf(name); out.done && row >= 0 && filePath(row) == path) {
            m_ratings.insert(name, stars);
            emit dataChanged(index(row, int(Column::Rating)), index(row, int(Column::Rating)));
        }
        if (!out.done)
            emit ratingFailed(out.error);
    });
    // One at a time: a second click on the same picture waits for the first.
    static QThreadPool *const pool = [] {
        auto *p = new QThreadPool(qApp);
        p->setMaxThreadCount(1);
        return p;
    }();
    watcher->setFuture(QtConcurrent::run(pool, [path, stars] {
        Outcome out;
        FileTags::Values before;
        out.done = FileTags::write(path, {{"rating", stars ? QStringList{QString::number(stars)} : QStringList()}}, &out.error, &before);
        if (!before.isEmpty())
            out.steps << LoggedStep::tagged(path, before);
        return out;
    }));
}

void FileModel::addUpFolders(const QStringList &wanted) {
    QStringList names = wanted;
    if (names.isEmpty())
        for (const FileEntry &e : std::as_const(m_entries))
            if (e.isDir && !e.isParent)
                names << e.name;
    const QString folder = m_folder.endsWith('/') ? m_folder : m_folder + '/';
    QPointer<FileModel> self = this;
    for (const QString &name : std::as_const(names)) {
        const int row = m_rows.value(name, -1);
        if (row < 0 || !m_entries.at(row).isDir || m_entries.at(row).isParent || m_sizing.contains(name))
            continue;
        m_sizing.insert(name);
        emit dataChanged(index(row, int(Column::Size)), index(row, int(Column::Size)));
        sizePool()->start([self, cancel = m_sizeCancel, path = folder + name, name] {
            if (*cancel)
                return;
            FolderSize::Count count;
            // Stops part way when the list moves to another folder.
            count.stop = cancel.get();
            FolderSize::add({path}, count);
            const qint64 bytes = count.bytes;
            QMetaObject::invokeMethod(qApp, [self, cancel, name, bytes] {
                if (!self || *cancel)
                    return;
                self->m_sizing.remove(name);
                const int row = self->m_rows.value(name, -1);
                if (row < 0 || !self->m_entries.at(row).isDir)
                    return;
                self->m_folderSizes.insert(name, bytes);
                self->m_entries[row].size = bytes;
                emit self->dataChanged(self->index(row, 0), self->index(row, self->columnCount() - 1));
                if (self->m_sizing.isEmpty())
                    emit self->foldersAddedUp();
            }, Qt::QueuedConnection);
        });
    }
}

void FileModel::recount(const QStringList &paths) {
    const QString folder = m_folder.endsWith('/') ? m_folder : m_folder + '/';
    QStringList again;
    for (const QString &path : paths) {
        if (!path.startsWith(folder))
            continue;
        const QString name = path.mid(folder.size()).section('/', 0, 0);
        if (path.mid(folder.size()).contains('/') && m_folderSizes.contains(name) && !again.contains(name))
            again << name;
    }
    for (const QString &name : std::as_const(again))
        m_folderSizes.remove(name);
    if (!again.isEmpty())
        addUpFolders(again);
}

QString FileModel::filePath(int row) const {
    const QString &name = m_entries.at(row).name;
    return m_folder.endsWith('/') ? m_folder + name : m_folder + '/' + name;
}

QThreadPool *FileModel::workPoolFor(const QString &mimeName) {
    // Sounds and videos are decoded for waveforms and read for their facts,
    // seconds a file; on the media pool the viewer pane uses, they don't hold
    // up the pictures.
    const bool media = !mimeName.startsWith(QLatin1String("image/")) && FileFacts::canHave(mimeName);
    return media ? MediaWork::pool() : thumbnailPool();
}

void FileModel::reindexRows() {
    m_rows.clear();
    for (int i = 0; i < m_entries.size(); ++i)
        m_rows.insert(m_entries.at(i).name, i);
}

int FileModel::rowOf(const QString &name) const {
    return m_rows.value(name, -1);
}

void FileModel::setSortOptions(const SortOptions &options) {
    m_sortOptions = options;
    m_collator.setNumericMode(options.natural);
    for (const FileEntry &e : std::as_const(m_entries)) {
        e.nameKey.reset();
        e.baseKey.reset();
        e.extensionKey.reset();
    }
}

const QCollatorSortKey &FileModel::key(const FileEntry &entry, int which) const {
    std::optional<QCollatorSortKey> &slot = which == 0 ? entry.nameKey : which == 1 ? entry.baseKey : entry.extensionKey;
    if (!slot) {
        QString text = which == 0 ? entry.leaf() : which == 1 ? entry.baseName() : entry.extension();
        if (which != 2)
            for (const QString &word : m_sortOptions.skipWords)
                // "The Wall" sorts under W; "Theory" and "The" stay put.
                if (text.size() > word.size() + 1 && text.at(word.size()).isSpace() &&
                    text.startsWith(word, Qt::CaseInsensitive)) {
                    text = text.mid(word.size() + 1).trimmed();
                    break;
                }
        if (m_sortOptions.wordSort)
            text.remove('-').remove('\'').remove(QChar(0x2019));
        slot = m_collator.sortKey(text);
    }
    return *slot;
}

int FileModel::compareNames(int a, int b) const {
    const FileEntry &x = m_entries.at(a);
    const FileEntry &y = m_entries.at(b);
    int result = 0;
    if (m_sortOptions.extensionsSeparately) {
        result = key(x, 1).compare(key(y, 1));
        if (result == 0)
            result = key(x, 2).compare(key(y, 2));
    } else {
        result = key(x, 0).compare(key(y, 0));
    }
    // Names that only differ in case still get a fixed order.
    return result != 0 ? result : x.name.compare(y.name);
}

void FileModel::setThumbnailSize(int size, double ratio) {
    if (size == m_thumbnailSize && ratio == m_thumbnailRatio)
        return;
    // Between two sizes the old pictures stay until the new ones are ready.
    if (size == 0 || m_thumbnailSize == 0)
        m_thumbnails.clear();
    m_thumbnailSize = size;
    m_thumbnailRatio = ratio;
    m_thumbnailsPending.clear();
    *m_thumbnailWanted = ++m_thumbnailGeneration; // drops thumbnails still being made at the old size
    if (!m_entries.isEmpty())
        emit dataChanged(index(0, 0), index(int(m_entries.size()) - 1, 0), {Qt::DecorationRole});
}

void FileModel::lookChanged() {
    m_thumbnails.clear();
    m_thumbnailsPending.clear();
    m_makers.clear();
    *m_thumbnailWanted = ++m_thumbnailGeneration;
    if (!m_entries.isEmpty())
        emit dataChanged(index(0, 0), index(int(m_entries.size()) - 1, columnCount() - 1));
    emit headerDataChanged(Qt::Horizontal, 0, columnCount() - 1);
}

void FileModel::datesChanged() {
    if (!m_entries.isEmpty())
        emit dataChanged(index(0, 0), index(int(m_entries.size()) - 1, columnCount() - 1), {Qt::ToolTipRole});
}

void FileModel::forget(const QString &name) {
    m_thumbnails.remove(name);
    // One being made now is of the file as it was.
    m_thumbnailsPending.remove(name);
    m_facts.remove(name);
    m_factsPending.remove(name);
    m_ratings.remove(name);
    m_ratingsPending.remove(name);
    m_notesPending.remove(name);
}

bool FileModel::isOnNetwork() const {
    if (!m_network)
        m_network = FolderSize::isNetwork(m_folder);
    return *m_network;
}

FileModel::Makers FileModel::makersFor(const FileEntry &e) const {
    auto it = m_makers.constFind(e.mimeName);
    if (it == m_makers.constEnd()) {
        Makers makers;
        makers.picture = Thumbnails::canMake(e.mimeName);
        makers.text = ListLook::current().textThumbs && ThumbMakers::isText(e.mimeName);
        makers.sound = ListLook::current().waveforms && e.mimeName.startsWith(QLatin1String("audio/"));
        it = m_makers.insert(e.mimeName, makers);
    }
    Makers makers = *it;
    makers.picture = makers.picture || ImageFormats::hasConverter(e.name) || Model3D::isModel(e.name) ||
                     SlicedFile::isSliced(e.name);
    return makers;
}

bool FileModel::canHaveThumbnail(const FileEntry &e) const {
    if (m_thumbnailSize <= 0 || m_noThumbnails || e.isParent)
        return false;
    if (e.isDir)
        // Looking inside every folder would be slow over a network.
        return ListLook::current().folderPicture != ListLook::FolderPicture::Off && !m_inArchive && !isOnNetwork();
    const Makers makers = makersFor(e);
    return makers.picture || makers.text || (makers.sound && !m_inArchive && !isOnNetwork());
}

void FileModel::requestThumbnail(int row) const {
    const FileEntry &e = m_entries.at(row);
    if (m_thumbnailsPending.contains(e.name))
        return;
    const int request = ++m_requests;
    m_thumbnailsPending.insert(e.name, request);
    struct Result {
        QImage image;
        QSize drawn;
        FileFacts facts;
        bool stale = false;
    };
    auto *self = const_cast<FileModel *>(this);
    const ListLook &look = ListLook::current();
    // In the screen's own pixels.
    const int side = qMin(1024, qRound(m_thumbnailSize * m_thumbnailRatio));
    const double ratio = double(side) / m_thumbnailSize;
    const int generation = m_thumbnailGeneration;
    const QString name = e.name;
    auto *watcher = new QFutureWatcher<Result>(self);
    connect(watcher, &QFutureWatcherBase::finished, self, [self, watcher, name, request, generation, side, ratio] {
        watcher->deleteLater();
        // Not wanted any more, or of the file as it was before it changed.
        if (generation != self->m_thumbnailGeneration || self->m_thumbnailsPending.value(name) != request)
            return;
        self->m_thumbnailsPending.remove(name);
        const Result result = watcher->result();
        if (result.stale)
            return;
        auto *thumb = new Thumb;
        thumb->generation = generation;
        if (!result.image.isNull()) {
            QPixmap pixmap = QPixmap::fromImage(result.image);
            pixmap.setDevicePixelRatio(ratio);
            thumb->icon = QIcon(pixmap);
            if (result.drawn.isValid())
                thumb->covers = QSizeF(double(result.drawn.width()) / side, double(result.drawn.height()) / side);
        }
        self->m_thumbnails.insert(name, thumb, result.image.isNull() ? 1 : qMax(1, side * side * 4 / 1024));
        if (!result.facts.isEmpty())
            self->keepFacts(name, result.facts);
        const int at = self->rowOf(name);
        if (at >= 0)
            emit self->dataChanged(self->index(at, 0), self->index(at, 0), {Qt::DecorationRole});
    });
    QImage folderIcon;
    if (e.isDir) {
        folderIcon = iconFor(e).pixmap(QSize(side, side), 1.0).toImage();
        if (!folderIcon.isNull() && folderIcon.size() != QSize(side, side))
            folderIcon = ThumbMakers::inSquare(folderIcon, side, ListLook::Fit::Enlarge);
    }
    auto make = [path = filePath(row), mimeName = e.mimeName, isDir = e.isDir, side, generation, folderIcon,
                 wanted = m_thumbnailWanted, fit = look.thumbFit, folders = look.folderPicture,
                 folderNames = look.folderPictureNames, dimensions = look.thumbDimensions,
                 makers = e.isDir ? Makers() : makersFor(e),
                 color = QGuiApplication::palette().color(QPalette::Accent)] {
        Result result;
        // Scrolled or zoomed on before its turn came.
        if (*wanted != generation) {
            result.stale = true;
            return result;
        }
        const int asked = ThumbMakers::sideToAskFor(side, fit);
        if (isDir) {
            QList<QImage> pictures;
            for (const QString &picture :
                 ThumbMakers::folderPictures(path, folderNames, folders == ListLook::FolderPicture::One ? 1 : 4)) {
                const QImage image = Thumbnails::thumbnail(
                    picture, QMimeDatabase().mimeTypeForFile(picture, QMimeDatabase::MatchExtension).name(), side);
                if (!image.isNull())
                    pictures << image;
            }
            result.image = ThumbMakers::folderFront(folderIcon, pictures, side);
            return result;
        }
        QImage image;
        bool page = false;
        // VWR-08: whatever the viewer can read, camera RAW files included;
        // inside an archive, what Qt reads from memory (ARC-01).
        QString archive, inner;
        if (Archives::split(path, &archive, &inner)) {
            // Not worth running 7-Zip for every picture (ARC-11).
            if (Archives::readsThroughSevenZip(archive))
                return result;
            QString error;
            const QByteArray data = Archives::read(archive, inner, makers.picture ? 64 << 20 : 1 << 20, &error);
            if (makers.picture) {
                QBuffer buffer;
                buffer.setData(data);
                QImageReader reader(&buffer);
                reader.setAutoTransform(true);
                const QSize full = reader.size();
                if (dimensions && full.isValid())
                    result.facts.dimensions =
                        reader.transformation() & QImageIOHandler::TransformationRotate90 ? full.transposed() : full;
                if (full.isValid() && (full.width() > asked || full.height() > asked))
                    reader.setScaledSize(full.scaled(asked, asked, Qt::KeepAspectRatio));
                image = reader.read();
            }
            if (image.isNull() && (Model3D::isModel(inner) || SlicedFile::isSliced(inner))) {
                QBuffer buffer;
                buffer.setData(data);
                buffer.open(QIODevice::ReadOnly);
                image = Thumbnails::ofModel(&buffer, inner, asked);
            }
            if (image.isNull() && makers.text) {
                image = ThumbMakers::textPage(data.left(ThumbMakers::kTextBytes), side);
                page = true;
            }
        } else {
            // VIEW-10: from the shared cache, or made and kept there.
            if (makers.picture)
                image = Thumbnails::thumbnail(path, mimeName, asked);
            if (!image.isNull() && dimensions)
                result.facts = FileFacts::read(path, mimeName);
            if (image.isNull() && makers.text) {
                QFile file(path);
                if (QFileInfo(path).isFile() && file.open(QIODevice::ReadOnly))
                    image = ThumbMakers::textPage(file.read(ThumbMakers::kTextBytes), side);
                page = !image.isNull();
            }
            if (image.isNull() && makers.sound) {
                const QList<uchar> peaks = Waveform::peaks(path);
                if (!peaks.isEmpty()) {
                    image = QImage(side, side, QImage::Format_ARGB32_Premultiplied);
                    image.fill(Qt::transparent);
                    QPainter painter(&image);
                    Waveform::draw(&painter, image.rect().adjusted(side / 16, side / 4, -side / 16, -side / 4), peaks,
                                   color);
                    painter.end();
                    // Drawn to the square already: nothing to border.
                    result.image = image;
                    return result;
                }
            }
        }
        // A page of text is drawn to fit; filling would cut off its first
        // lines.
        result.image = ThumbMakers::inSquare(image, side, page ? ListLook::Fit::Reduce : fit, &result.drawn);
        return result;
    };
    // The last screenful asked for comes first: those scrolled past can
    // wait.
    watcher->setFuture(
        QtConcurrent::task(std::move(make)).onThreadPool(*workPoolFor(e.isDir ? QString() : e.mimeName)).withPriority(request / 50).spawn());
}

void FileModel::keepFacts(const QString &name, const FileFacts &facts) {
    m_facts.insert(name, facts);
    const int row = rowOf(name);
    if (row < 0)
        return;
    emit dataChanged(index(row, 0), index(row, 0), {Qt::DecorationRole});
    emit factsRead(row);
}

const FileFacts *FileModel::facts(int row) const {
    const FileEntry &e = m_entries.at(row);
    if (e.isDir || !FileFacts::canHave(e.mimeName) || m_inArchive)
        return nullptr;
    const auto it = m_facts.constFind(e.name);
    if (it != m_facts.constEnd())
        return &*it;
    if (m_factsPending.contains(e.name))
        return nullptr;
    const int request = ++m_requests;
    m_factsPending.insert(e.name, request);
    auto *self = const_cast<FileModel *>(this);
    auto *watcher = new QFutureWatcher<FileFacts>(self);
    connect(watcher, &QFutureWatcherBase::finished, self, [self, watcher, name = e.name, request] {
        watcher->deleteLater();
        if (self->m_factsPending.value(name) != request)
            return;
        self->m_factsPending.remove(name);
        self->keepFacts(name, watcher->result());
    });
    watcher->setFuture(QtConcurrent::run(workPoolFor(e.mimeName), [path = filePath(row), mimeName = e.mimeName] {
        return FileFacts::read(path, mimeName);
    }));
    return nullptr;
}

QString FileModel::fieldText(int row, const QString &field) const {
    if (DetailFields::isFact(field)) {
        const FileFacts *known = facts(row);
        return known ? known->text(field) : QString();
    }
    return text(row, Columns::fromId(field));
}

QString FileModel::shownName(int row) const {
    const FileEntry &e = m_entries.at(row);
    return e.isParent ? e.name : ListLook::current().shownName(e.leaf(), e.isDir, e.mimeName);
}

void FileModel::retranslate() {
    m_typeNames.clear();
    if (!m_entries.empty())
        emit dataChanged(index(0, 0), index(rowCount() - 1, columnCount() - 1));
}

int FileModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : int(m_entries.size() + m_headers.size());
}

int FileModel::columnCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : Columns::count();
}

QIcon FileModel::iconFor(const FileEntry &entry) const {
    if (entry.isParent)
        return FileIcons::themed(QStringLiteral("go-up"), FileIcons::folder());
    if (!entry.isDir)
        return FileIcons::forFile(entry.name, entry.mimeName, entry.size);
    if (m_folderIcon.isNull())
        m_folderIcon = FileIcons::folder();
    return m_folderIcon;
}

QString FileModel::typeName(const FileEntry &entry) const {
    if (entry.isParent)
        return tr("Up a folder");
    auto it = m_typeNames.constFind(entry.mimeName);
    if (it != m_typeNames.constEnd())
        return *it;
    const QString name = entry.isDir ? tr("Folder") : QMimeDatabase().mimeTypeForName(entry.mimeName).comment();
    m_typeNames.insert(entry.mimeName, name);
    return name;
}

QString FileModel::userName(uint id) const {
    auto it = m_users.constFind(id);
    if (it != m_users.constEnd())
        return *it;
    QString name = QString::number(id);
    passwd pw;
    passwd *found = nullptr;
    char buffer[4096];
    if (getpwuid_r(id, &pw, buffer, sizeof buffer, &found) == 0 && found)
        name = QString::fromLocal8Bit(found->pw_name);
    m_users.insert(id, name);
    return name;
}

QString FileModel::groupName(uint id) const {
    auto it = m_groups.constFind(id);
    if (it != m_groups.constEnd())
        return *it;
    QString name = QString::number(id);
    group gr;
    group *found = nullptr;
    char buffer[4096];
    if (getgrgid_r(id, &gr, buffer, sizeof buffer, &found) == 0 && found)
        name = QString::fromLocal8Bit(found->gr_name);
    m_groups.insert(id, name);
    return name;
}

QString FileModel::text(int row, Column column) const {
    const FileEntry &e = m_entries.at(row);
    switch (column) {
    case Column::Name: return e.leaf();
    case Column::Extension: return e.extension();
    case Column::Size:
        if (e.isDir)
            return m_folderSizes.contains(e.name) ? sizeText(m_folderSizes.value(e.name))
                   : m_sizing.contains(e.name)    ? QStringLiteral("…")
                                                  : QString();
        return sizeText(e.size);
    case Column::Type: return typeName(e);
    case Column::Modified: return dateText(e.modified);
    case Column::Created: return dateText(e.created);
    case Column::Accessed: return dateText(e.accessed);
    case Column::Permissions: return permissionText(e);
    case Column::Owner: return userName(e.ownerId);
    case Column::Group: return groupName(e.groupId);
    case Column::LinkTarget: return e.linkTarget;
    case Column::FullPath: return filePath(row);
    case Column::PackedSize: return e.isDir || e.packedSize < 0 ? QString() : sizeText(e.packedSize);
    case Column::Ratio:
        if (e.isDir || e.packedSize < 0 || e.size <= 0)
            return {};
        // How much of the size is left, packed: 30% is small.
        return QStringLiteral("%1%").arg(qRound(100.0 * double(e.packedSize) / double(e.size)));
    case Column::Checksum: return e.checksum;
    case Column::Method: return e.method;
    case Column::Added: return dateText(e.added);
    case Column::Location: return e.folderPart();
    case Column::Rating: {
        if (!canRate(row))
            return {};
        const int stars = rating(row);
        return QString(stars, QChar(0x2605)) + QString(5 - stars, QChar(0x2606));
    }
    case Column::Labels: return Labels::namesNow(e.notes.labels).join(QStringLiteral(", "));
    case Column::Comment: return QString(e.notes.comment).replace('\n', ' ');
    case Column::Count: break;
    }
    return {};
}

QVariant FileModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= rowCount())
        return {};
    const Column column = Column(index.column());
    if (index.row() >= m_entries.size()) {
        // A group's heading, drawn by the list.
        const FileEntry &h = m_headers.at(index.row() - m_entries.size());
        if ((role == Qt::DisplayRole || role == Qt::EditRole || role == NameRole) && column == Column::Name)
            return role == NameRole ? h.name : h.group.title;
        if (role == GroupRole)
            return h.group.id;
        return {};
    }
    const FileEntry &e = m_entries.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
        return column == Column::Name ? shownName(index.row()) : text(index.row(), column);
    case Qt::EditRole:
        return column == Column::Name ? e.leaf() : text(index.row(), column);
    case NameRole:
        return e.name;
    case Qt::DecorationRole:
        if (column != Column::Name)
            return {};
        if (canHaveThumbnail(e)) {
            const Thumb *thumb = m_thumbnails.object(e.name);
            if (!m_measuring && (!thumb || thumb->generation != m_thumbnailGeneration))
                requestThumbnail(index.row());
            if (thumb && !thumb->icon.isNull())
                return thumb->icon;
        }
        return iconFor(e);
    case Qt::TextAlignmentRole:
        return Columns::rightAligned(column) ? QVariant(Qt::AlignRight | Qt::AlignVCenter) : QVariant();
    case PictureRole: {
        const Thumb *thumb = m_thumbnailSize > 0 ? m_thumbnails.object(e.name) : nullptr;
        return thumb && thumb->generation == m_thumbnailGeneration && !thumb->covers.isEmpty() ? QVariant(thumb->covers)
                                                                                              : QVariant();
    }
    case FolderRole:
        return e.isDir;
    case LabelsRole:
        return e.notes.labels.isEmpty() ? QVariant() : QVariant(Labels::namesNow(e.notes.labels));
    case CutRole:
        return FileClipboard::instance()->isCut(filePath(index.row()));
    case Qt::ToolTipRole: {
        // A long one doesn't fit its column.
        if (column == Column::Comment && !e.notes.comment.isEmpty())
            return e.notes.comment;
        if (column != Column::Name || e.isParent)
            return {};
        QStringList lines;
        if (s_detailTips) {
            lines << e.name;
            for (const QString &field :
                 DetailFields::tip(ListLook::current(), DetailFields::kindOf(e.isDir, e.mimeName))) {
                const QString value = fieldText(index.row(), field);
                if (value.isEmpty())
                    continue;
                // A folder's type says it all.
                lines << (e.isDir && field == QLatin1String("type") ? value
                                                                     : tr("%1: %2").arg(DetailFields::title(field), value));
            }
        } else if (m_thumbnailSize > 0 && !ListLook::current().thumbNames) {
            // Nothing else says which file it is.
            lines << e.name;
        }
        if (e.isLink)
            lines << tr("Link to %1").arg(e.linkTarget);
        return lines.isEmpty() ? QVariant() : QVariant(lines.join('\n'));
    }
    default:
        return {};
    }
}

QVariant FileModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal || section < 0 || section >= Columns::count())
        return {};
    if (role == Qt::DisplayRole)
        return ListLook::current().columnTitle(Column(section));
    if (role == Qt::TextAlignmentRole) {
        // A heading stands over its column's text.
        switch (ListLook::current().column(Column(section)).align) {
        case ColumnLook::Align::Usual: break;
        case ColumnLook::Align::Left: return QVariant(Qt::AlignLeft | Qt::AlignVCenter);
        case ColumnLook::Align::Centre: return QVariant(Qt::AlignCenter);
        case ColumnLook::Align::Right: return QVariant(Qt::AlignRight | Qt::AlignVCenter);
        }
        if (Columns::rightAligned(Column(section)))
            return QVariant(Qt::AlignRight | Qt::AlignVCenter);
    }
    return {};
}

QString FileModel::sizeText(qint64 bytes) {
    // Qt says "1 bytes"; small sizes get a proper plural.
    if (bytes < 1000)
        return tr("%n bytes", "", int(bytes));
    // Qt's Sinhala units have the "{0}" of a pattern left in them.
    return QLocale().formattedDataSize(bytes, 1, QLocale::DataSizeTraditionalFormat).remove(QLatin1String("{0}")).trimmed();
}
