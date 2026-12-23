#pragma once

#include <QAbstractTableModel>
#include <QCache>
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
#include <functional>
#include <memory>
#include <optional>

#include "filefacts.h"
#include "filetags.h"
#include "grouping.h"
#include "labels.h"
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
    // VIEW-15: a group's heading, not an item. Its name is "\x01" and the
    // group's id, which no file can have; it can't be selected either.
    bool isGroup = false;
    GroupKey group;
    // FCMD-04, FCMD-05: its labels and comment, once they've been read.
    FileNotes notes;
    bool notesRead = false;
    // Neither ".." nor a heading: something in the folder.
    bool isItem() const { return !isParent && !isGroup; }

    // Sort keys, made the first time a sort needs them (SORT-03).
    mutable std::optional<QCollatorSortKey> nameKey;
    mutable std::optional<QCollatorSortKey> baseKey;
    mutable std::optional<QCollatorSortKey> extensionKey;

    // VIEW-14: in Flat View an item from a sub-folder is named by its path
    // from the folder shown ("photos/2024/a.jpg"); this is the last part,
    // its own name, and folderPart() what comes before it ("photos/2024",
    // empty for an item directly in the folder).
    QString leaf() const { return name.mid(name.lastIndexOf('/') + 1); }
    QString folderPart() const { return name.left(qMax(0, int(name.lastIndexOf('/')))); }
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
    // With thumbnails: how much of its square the picture covers, as a
    // QSizeF of parts of its width and height, for what's drawn over it;
    // nothing when the item only has an icon (VIEW-08).
    static constexpr int PictureRole = Qt::UserRole + 3;
    // The item's name in the list, which in Flat View is its path from the
    // folder shown; Qt::EditRole is its own name, the part that's renamed
    // (VIEW-14).
    static constexpr int NameRole = Qt::UserRole + 4;
    // VIEW-15: the group a heading row stands for; nothing for an item.
    static constexpr int GroupRole = Qt::UserRole + 5;
    // FCMD-05: the names of the item's labels, as they're called now.
    static constexpr int LabelsRole = Qt::UserRole + 6;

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

    const FileEntry &entry(int row) const {
        return row < m_entries.size() ? m_entries.at(row) : m_headers.at(row - m_entries.size());
    }
    // VIEW-15: the groups' headings are rows after the items, put there by
    // the list that groups them; everything that goes through the items
    // stops before them.
    int itemCount() const { return int(m_entries.size()); }
    bool isGroupRow(int row) const { return row >= m_entries.size(); }
    // Makes the headings these, keeping the rows of those already there.
    void setGroupHeaders(const QList<GroupKey> &groups);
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
        // SORT-04: words that don't count at the start of a name, such as
        // "The".
        QStringList skipWords;
    };
    void setSortOptions(const SortOptions &options);
    const SortOptions &sortOptions() const { return m_sortOptions; }
    // Negative, zero or positive, as for strcmp.
    int compareNames(int a, int b) const;

    // Files show a preview of what's in them, this many pixels across; 0
    // for none. On a screen with bigger pixels it's `ratio` times finer.
    void setThumbnailSize(int size, double ratio = 1);
    int thumbnailSize() const { return m_thumbnailSize; }
    // While a list measures its items it asks for every one's icon; this
    // keeps that from making every thumbnail in the folder.
    void setMeasuring(bool on) { m_measuring = on; }
    // After the ListLook options change, or the theme: draws thumbnails
    // afresh and reads names, dates and details again.
    void lookChanged();
    // After midnight, when Today turns into Yesterday (VIEW-05).
    void datesChanged();
    // The name as the list shows it, perhaps without its extension
    // (VIEW-18).
    QString shownName(int row) const;
    // The icon for the item's type, whatever its thumbnail is.
    QIcon typeIcon(int row) const { return iconFor(m_entries.at(row)); }
    // What's inside the file (VIEW-12, VIEW-20): null until it has been
    // read, which asking starts; factsRead() follows.
    const FileFacts *facts(int row) const;
    // A DetailFields field of the item, as text; empty if it has none, or
    // it's still being read.
    QString fieldText(int row, const QString &field) const;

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
    // delete finishes: a list showing where they were or went reads its
    // folder again (network shares don't say when they change), and the
    // folder sizes holding them are added up again.
    static void noteChanged(const QStringList &paths);
    // After the list of labels has changed: draws and sorts by them afresh.
    static void labelsChanged();
    // How often a folder on a network share is looked at for changes, which
    // the system can't report there; 0 stops it. Settable for the tests.
    static void setNetworkCheckInterval(int ms);
    // For the tests: treat this folder as on a network share, or not.
    void pretendNetwork(bool on);
    // For the tests: ignore the system's change events, as on a share.
    static void setDeafForTests(bool on);
    // Whether every folder shown is added up without asking, except on
    // network drives (off at first).
    static void setAutoFolderSizes(bool on);
    static bool autoFolderSizes();
    // VIEW-24: whether pictures' ratings are read, which takes a program and
    // a moment, so only while something shows them.
    void setWantsRatings(bool on);
    // 0 to 5; 0 too for one that has none, or isn't read yet.
    int rating(int row) const { return qBound(0, m_ratings.value(m_entries.at(row).name, 0), 5); }
    // Whether the item in `row` can be given one: a picture, read already.
    bool canRate(int row) const { return m_ratings.contains(m_entries.at(row).name); }
    // Gives a picture that many stars, or none for 0, and notes it for Undo.
    void rate(int row, int stars);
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
    // Where thumbnails and facts for a file of this type are made: sounds
    // and videos on the media pool, the rest on the thumbnail pool.
    static QThreadPool *workPoolFor(const QString &mimeName);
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

    // VIEW-14: Flat View lists every file in every sub-folder as well, read
    // in the background and shown as it comes. It stops at flatLimit()
    // items, doesn't follow links to folders and stays on the folder's own
    // drive. Hidden folders are only looked into with `hidden` on.
    // With `reread` off it waits for the next setFolder().
    void setFlat(ViewFormat::Flat flat, bool hidden, bool reread = true);
    ViewFormat::Flat flat() const { return m_flat; }
    bool isFlat() const { return m_flat != ViewFormat::Flat::Off; }
    // Whether Flat View stopped at the limit, and how many sub-folders it
    // couldn't read.
    bool flatStopped() const { return m_flatStopped; }
    int unreadFolders() const { return m_unreadFolders; }
    static int flatLimit();
    // For tests.
    static void setFlatLimit(int limit);
    // Reads `root` and the folders inside it, as setFlat() says; each batch
    // of items read goes to `batch` as it's ready. Runs on a worker thread.
    struct TreeRead {
        bool filesOnly = false;
        bool hidden = false;
        int limit = 100000;
        bool notes = true; // labels and comments
        bool stopped = false;
        int unread = 0;
        QStringList folders; // every sub-folder read
    };
    static QList<FileEntry> readTree(const QString &root, TreeRead &how,
                                     const std::function<void(const QList<FileEntry> &)> &batch = {},
                                     const std::atomic<int> *wanted = nullptr, int generation = 0);

    // VIEW-13: a folder's items listed under it, named by their path from
    // the folder shown, as in Flat View; with `allLevels`, the folders inside
    // too, as far down as they go (up to flatLimit() items). Read in the
    // background; folders open stay open as the list is read again.
    void expand(const QString &name, bool allLevels = false);
    void collapse(const QString &name);
    void collapseAll();
    bool isExpanded(const QString &name) const { return m_expanded.contains(name); }
    QStringList expandedNames() const { return {m_expanded.cbegin(), m_expanded.cend()}; }
    bool hasExpanded() const { return !m_expanded.isEmpty(); }
    bool isInArchive() const { return m_inArchive; }

    // Reads `path` without touching the model; it runs on a worker thread.
    // A path inside an archive lists that folder of it (ARC-01); `error`, if
    // given, says why an archive couldn't be read.
    // Labels and comments are only read with `notes`.
    static QList<FileEntry> readFolder(const QString &path, QString *error = nullptr, bool notes = true);
    // Why the folder at `path` can't be read, or nothing if it can.
    static QString folderError(const QString &path);
    // What went wrong reading the folder last, if anything.
    QString error() const { return m_error; }
    // The names in `folder`'s .hidden file, one per line.
    static QSet<QString> hiddenNames(const QString &folder);
    // Reads one item.
    static FileEntry readEntry(const QFileInfo &info, const QMimeDatabase &mimes, bool notes = false);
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
    void factsRead(int row);
    // Why rate() couldn't.
    void ratingFailed(const QString &error);
    // The folder couldn't be read: an archive that's damaged, say.
    void readFailed(const QString &message);

private:
    // m_rows read again from m_entries.
    void reindexRows();
    void startRead(bool merge);
    // Adds the items read so far in Flat View's first read.
    void append(const QList<FileEntry> &entries);
    void watchFolders(const QStringList &folders);
    void apply(const QList<FileEntry> &entries, bool merge);
    QIcon iconFor(const FileEntry &entry) const;
    QString typeName(const FileEntry &entry) const;
    QString userName(uint id) const;
    QString groupName(uint id) const;
    const QCollatorSortKey &key(const FileEntry &entry, int which) const;
    // How a thumbnail could be made for a type of file.
    struct Makers {
        bool picture = false; // Qt, a converter or a thumbnailer
        bool text = false;
        bool sound = false;
    };
    Makers makersFor(const FileEntry &entry) const;
    bool canHaveThumbnail(const FileEntry &entry) const;
    void requestThumbnail(int row) const;
    void keepFacts(const QString &name, const FileFacts &facts);
    void forget(const QString &name);
    // Whether the folder is on a network drive, looked up once.
    bool isOnNetwork() const;

    QString m_folder;
    QList<FileEntry> m_entries;
    QList<FileEntry> m_headers;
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
    ViewFormat::Flat m_flat = ViewFormat::Flat::Off;
    bool m_flatHidden = false;
    bool m_flatStopped = false;
    int m_unreadFolders = 0;
    // Sub-folders watched in Flat View, or open in place (VIEW-13), as well
    // as the folder.
    QStringList m_watchedFolders;
    QSet<QString> m_expanded;
    // Folders open in place, watched for changes too.
    void watchExpanded();
    // Adds items read under folders opened in place.
    void addUnder(const QList<FileEntry> &entries);
    // The read under way, so a new folder stops it.
    std::shared_ptr<std::atomic<int>> m_readWanted = std::make_shared<std::atomic<int>>(0);
    // Inside a compressed tar, each picture would mean reading the archive
    // from the start, so there are no thumbnails.
    bool m_noThumbnails = false;
    bool m_inArchive = false;
    // FCMD-10: added-up folder sizes by name, and the ones on their way.
    QHash<QString, qint64> m_folderSizes;
    // On a network drive labels and comments come after the list, as each
    // takes a moment. By name, the request it's in.
    void readNotes();
    QHash<QString, int> m_notesPending;
    void readRatings();
    bool m_wantsRatings = false;
    // -1 to 5, for pictures that have been read, and those being read.
    QHash<QString, int> m_ratings;
    QHash<QString, int> m_ratingsPending;
    QHash<QString, int> m_arrivals;
    int m_arrived = 0;
    QSet<QString> m_sizing;
    std::shared_ptr<std::atomic<bool>> m_sizeCancel = std::make_shared<std::atomic<bool>>(false);
    QTimer m_refreshTimer;
    // NET-16: a network share sends no change events, so its folder's names
    // are looked at every few seconds while it's shown; a change reads it again.
    QTimer m_networkTimer;
    // A summary of the folder's names when last read, -1 before; and a look
    // under way.
    qint64 m_folderStamp = -1;
    bool m_checking = false;
    static int s_networkCheckMs;
    static bool s_deafForTests;
    void startNetworkChecks();
    void checkNetworkFolder();
    // After a change at `paths` made here: reads the folder again if it
    // shows where any of them are.
    void noteTouched(const QStringList &paths);
    // Schedules a read for a change on disk, or notes it while paused.
    void changedOnDisk();
    SortOptions m_sortOptions;
    QCollator m_collator;
    int m_thumbnailSize = 0;
    double m_thumbnailRatio = 1;
    bool m_measuring = false;
    int m_thumbnailGeneration = 0;
    // The same number, where the threads making thumbnails see that theirs
    // isn't wanted any more.
    std::shared_ptr<std::atomic<int>> m_thumbnailWanted = std::make_shared<std::atomic<int>>(0);
    struct Thumb {
        QIcon icon; // null when none could be made
        QSizeF covers;
        int generation = 0;
    };
    // The last ones used, up to kThumbnailKilobytes of them: big ones
    // would soon fill the memory otherwise.
    static constexpr int kThumbnailKilobytes = 256 * 1024;
    mutable QCache<QString, Thumb> m_thumbnails{kThumbnailKilobytes};
    mutable QHash<QString, Makers> m_makers;
    mutable QHash<QString, FileFacts> m_facts;
    mutable QHash<QString, int> m_factsPending;
    mutable std::optional<bool> m_network;
    // Each on its way, with a number of its own: one started before its file
    // changed isn't taken for the one started after.
    mutable QHash<QString, int> m_thumbnailsPending;
    mutable int m_requests = 0;
    mutable QIcon m_folderIcon;
    mutable QHash<QString, QString> m_typeNames;
    mutable QHash<uint, QString> m_users;
    mutable QHash<uint, QString> m_groups;
};
