#pragma once

#include <QAbstractTableModel>
#include <QCollator>
#include <QDateTime>
#include <QFile>
#include <QFileSystemWatcher>
#include <QHash>
#include <QIcon>
#include <QSet>
#include <QTimer>

#include <algorithm>
#include <atomic>
#include <memory>
#include <optional>

#include "viewformat.h"

// One item in a folder, read once and kept, so sorting and painting never
// touch the disk.
struct FileEntry {
    QString name;
    bool isDir = false;
    bool isLink = false;
    bool isHidden = false;
    // Named in the folder's .hidden file (FILT-03).
    bool isListedHidden = false;
    qint64 size = 0;
    QDateTime modified;
    QDateTime created;
    QDateTime accessed;
    // A link's own date, when it was made (COLL-01); empty for anything
    // that isn't a link.
    QDateTime added;
    QFile::Permissions permissions;
    uint ownerId = 0;
    uint groupId = 0;
    QString mimeName;
    QString linkTarget;
    // ARC-07, for items inside archives that say: the size packed, -1 if
    // not known; the CRC as hex; how it was packed.
    qint64 packedSize = -1;
    QString checksum;
    QString method;
    // NAV-09: the ".." item at the top, which goes up; it can't be
    // selected, so nothing that acts on items ever gets it.
    bool isParent = false;

    // Sort keys, made the first time a sort needs them (SORT-03).
    mutable std::optional<QCollatorSortKey> nameKey;
    mutable std::optional<QCollatorSortKey> baseKey;
    mutable std::optional<QCollatorSortKey> extensionKey;

    // The part after the last dot, unless the name starts with its only dot.
    QString extension() const;
    QString baseName() const;
    // Whether anything shown about the item differs.
    bool sameAs(const FileEntry &other) const;
};

// The items of one folder (VIEW-02): CargoHatch's own model instead of Qt's
// QFileSystemModel, so it can have any columns, sort names naturally and
// later list things that aren't local folders. The folder is read on a
// worker thread and re-read when it changes on disk; changes are merged in
// so the selection and scroll position survive.
class QMimeDatabase;
class QFileInfo;

class FileModel : public QAbstractTableModel {
    Q_OBJECT

public:
    // True for an item that has been cut and not pasted yet (CLIP-01).
    static constexpr int CutRole = Qt::UserRole + 1;
    // Whether the item is a folder.
    static constexpr int FolderRole = Qt::UserRole + 2;

    explicit FileModel(QObject *parent = nullptr);
    // Describes the files' types again in the current language.
    void retranslate();
    ~FileModel() override;

    QString folder() const { return m_folder; }
    // Clears the list and reads `path` in the background; loaded() follows.
    void setFolder(const QString &path);
    // Reads the folder again and merges the differences.
    void refresh();
    bool isLoading() const { return m_loading; }
    // While paused, changes on disk are noted but not read; resuming reads
    // the folder again if anything changed (TAB-16, for tabs out of sight).
    void setPaused(bool paused);
    bool isPaused() const { return m_paused; }
    bool isStale() const { return m_stale; }

    const FileEntry &entry(int row) const { return m_entries.at(row); }
    QString filePath(int row) const;
    // The row of the item called `name`, or -1.
    int rowOf(const QString &name) const;

    // How names compare (SORT-03).
    struct SortOptions {
        bool natural = true;
        // Hyphens and apostrophes are skipped, so "co-op" sorts with "coop".
        bool wordSort = false;
        // Names are compared without their extensions first.
        bool extensionsSeparately = false;
    };
    void setSortOptions(const SortOptions &options);
    const SortOptions &sortOptions() const { return m_sortOptions; }
    // Negative, zero or positive, as for strcmp.
    int compareNames(int a, int b) const;

    // Image files show a preview this many pixels across; 0 for none.
    void setThumbnailSize(int size);

    // FCMD-10: adds up the folders named, or every folder here if none are,
    // on worker threads; each size shows in the Size column as it comes,
    // and sorts. Sizes are kept until the folder changes or recount() says
    // something inside changed.
    void addUpFolders(const QStringList &names = {});
    // Whether folders are still being added up.
    bool isAddingUp() const { return !m_sizing.isEmpty(); }
    // A folder's size here once added up, -1 before.
    qint64 folderSize(const QString &name) const { return m_folderSizes.value(name, -1); }
    // After files have changed at `paths`: adds up again the folders here
    // that hold any of them and had been added up.
    void recount(const QStringList &paths);
    // Tells every list that files changed at `paths`, as a copy, move or
    // delete finishes, so the folder sizes holding them are added up again.
    static void noteChanged(const QStringList &paths);
    // Whether every folder shown is added up without asking, except on
    // network drives (off at first).
    static void setAutoFolderSizes(bool on);
    static bool autoFolderSizes();
    // Adds up the folders not added up yet, if that's automatic.
    void addUpIfAutomatic();
    // SORT-06: items that arrive while the folder is shown go at the end
    // of the list, in the order they came, until it's sorted again or left
    // (off at first: they're sorted into place).
    static void setNewAtEnd(bool on);
    // CFG-13: hovering over a name shows the item's type, size and date
    // (off at first: only a link's target).
    static void setDetailTips(bool on);
    static bool newAtEnd();
    // When the item in `row` arrived, counting from 1; 0 if it was there
    // when the folder was read.
    int arrival(int row) const { return m_arrivals.value(m_entries.at(row).name, 0); }
    // Sorting again puts them in their places.
    void forgetArrivals() { m_arrivals.clear(); }
    // NAV-09: whether lists start with a ".." item (off at first); lists
    // already showing are read again.
    static void setShowParent(bool on);
    static bool showsParent();
    // Whether this list has the ".." item.
    // (Looked for rather than looked up, as it's asked while rows are
    // being added, before the names are indexed.)
    bool hasParentItem() const {
        return std::any_of(m_entries.cbegin(), m_entries.cend(), [](const FileEntry &e) { return e.isParent; });
    }

    // Reads `path` without touching the model; it runs on a worker thread.
    // A path inside an archive lists that folder of it (ARC-01); `error`, if
    // given, says why an archive couldn't be read.
    static QList<FileEntry> readFolder(const QString &path, QString *error = nullptr);
    // What went wrong reading the folder last, if anything.
    QString error() const { return m_error; }
    // The names in `folder`'s .hidden file, one per line.
    static QSet<QString> hiddenNames(const QString &folder);
    // Reads one item.
    static FileEntry readEntry(const QFileInfo &info, const QMimeDatabase &mimes);
    // After the item in `row` has been renamed on disk to `newName`: updates
    // it in place, so it keeps its place in the selection (REN-01).
    void renameEntry(int row, const QString &newName);
    Qt::ItemFlags flags(const QModelIndex &index) const override;

    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

    // A size as shown everywhere: "1 byte", "512 bytes", "1.4 MB".
    static QString sizeText(qint64 bytes);

    // Text for each column, also used by tests.
    QString text(int row, Column column) const;

signals:
    // The folder has been read for the first time.
    void loaded();
    // The list is up to date: nothing more is waiting to be read.
    void settled();
    // Every folder asked for has been added up (FCMD-10).
    void foldersAddedUp();
    // The folder couldn't be read: an archive that's damaged, say.
    void readFailed(const QString &message);

private:
    void startRead(bool merge);
    void apply(const QList<FileEntry> &entries, bool merge);
    QIcon iconFor(const FileEntry &entry) const;
    QString typeName(const FileEntry &entry) const;
    QString userName(uint id) const;
    QString groupName(uint id) const;
    const QCollatorSortKey &key(const FileEntry &entry, int which) const;
    void requestThumbnail(int row) const;

    QString m_folder;
    QList<FileEntry> m_entries;
    QHash<QString, int> m_rows;
    int m_generation = 0;
    bool m_loading = false;
    bool m_rereadWanted = false;
    bool m_paused = false;
    bool m_stale = false;
    QFileSystemWatcher m_watcher;
    // What's watched: the folder, or the archive file it's inside.
    QString m_watched;
    // Files written in place (saved over, appended to): the watcher above
    // only hears of files added, removed or renamed. Linux's inotify, for
    // a file in the folder closed after writing.
    int m_inotify = -1;
    int m_writeWatch = -1;
    class QSocketNotifier *m_inotifyNotifier = nullptr;
    QString m_error;
    // Inside a compressed tar, each picture would mean reading the archive
    // from the start, so there are no thumbnails.
    bool m_noThumbnails = false;
    // FCMD-10: added-up folder sizes by name, and the ones on their way.
    QHash<QString, qint64> m_folderSizes;
    QHash<QString, int> m_arrivals;
    int m_arrived = 0;
    QSet<QString> m_sizing;
    std::shared_ptr<std::atomic<bool>> m_sizeCancel = std::make_shared<std::atomic<bool>>(false);
    QTimer m_refreshTimer;
    SortOptions m_sortOptions;
    QCollator m_collator;
    int m_thumbnailSize = 0;
    int m_thumbnailGeneration = 0;
    mutable QHash<QString, QIcon> m_thumbnails;
    mutable QSet<QString> m_thumbnailsPending;
    mutable QHash<QString, QIcon> m_icons;
    mutable QHash<QString, QString> m_typeNames;
    mutable QHash<uint, QString> m_users;
    mutable QHash<uint, QString> m_groups;
};
