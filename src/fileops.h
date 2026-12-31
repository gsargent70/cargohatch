#pragma once

#include <QFileDevice>
#include <QDateTime>
#include <QElapsedTimer>
#include <QObject>
#include <QSet>

#include "imageconvert.h"
#include "operationlog.h"
#include "updaterule.h"
#include <QHash>
#include <QSet>
#include <QStringList>

#include <atomic>
#include <functional>
#include <optional>

struct FileEntry;
namespace Archives {
class Reader;
class Writer;
enum class Format;
} // namespace Archives

// What to do when a copied or moved item's name is already taken in the
// destination (COPY-02). Folders that meet folders are always merged; the
// policy decides for the files inside them.
enum class WhenExists {
    Ask,
    Skip,
    Replace,
    // Replace only if the incoming file is newer.
    KeepNewer,
    // Give the incoming item a free name: "name (2).ext".
    RenameNew,
    // Give the existing item a free name, then copy.
    RenameOld,
    // Carry on from where a shorter, earlier copy stopped.
    Resume,
    // Move the existing item to the trash, then copy.
    TrashOld,
    Count,
};

namespace WhenExistsNames {
QString id(WhenExists policy);
WhenExists fromId(const QString &id);
QString title(WhenExists policy);
} // namespace WhenExistsNames

// What a new archive is like (ARC-02).
struct ArchiveOptions {
    // The archive's name, without its extension; empty for one worked out
    // from the items. Not used when each item gets its own.
    QString name;
    Archives::Format format{};
    // 0, stored as it is, to 9, smallest.
    int level = 5;
    // A zip, or a 7z when 7-Zip is installed (ARC-12).
    QString password;
    // A 7z with a password hides the names in it too.
    bool hideNames = false;
    // ARC-12: parts of this many bytes, numbered .001, .002 and so on;
    // 0 for one file. Zip and 7z only, through 7-Zip.
    qint64 splitBytes = 0;
    // An archive for each item, named after it, instead of one for all.
    bool eachItem = false;
    // Items are kept with their whole path from /, not from their folder.
    bool fullPaths = false;
    // A single folder's contents go at the top, without the folder.
    bool withoutSingleFolder = false;
    // The archive takes the date of the newest file in it.
    bool dateAsNewest = false;
};

class QFile;

// Copies, moves, links, trashes or deletes files (COPY-01, COPY-02, DEL-01,
// CLIP-01), extracts them from archives (ARC-04) or makes archives of them
// (ARC-02).
//
// run() does the work and blocks, so the GUI calls it on a worker thread
// and listens to progress(); tests call it directly. Errors don't stop the
// operation: each one is recorded and the rest carry on.
class FileOperation : public QObject {
    Q_OBJECT

public:
    // Extract takes archives, whose contents are all extracted, or items
    // inside archives, as "/x/photos.zip/2024"; each archive is read
    // through once.
    // Archive puts the sources into new archives in the destination folder.
    // RenameInArchive renames items inside an archive (ARC-03); Copy and
    // Move into a folder inside an archive add to it, and Delete (or Trash)
    // of items inside one takes them out of it.
    // NewFolderInArchive makes the sources, paths inside an archive, as
    // folders; DuplicateInArchive copies the sources, items inside an
    // archive, beside themselves under free names (ARC-16).
    enum class Kind {
        Copy,
        Move,
        Trash,
        Delete,
        Link,
        Extract,
        Archive,
        RenameInArchive,
        NewFolderInArchive,
        DuplicateInArchive,
        Convert,
        Split,
        Join
    };
    // Split cuts the one source into numbered parts of setPartBytes(), and
    // Join puts the sources together, in their order, as setJoinedName(),
    // in the destination (FCMD-07, FCMD-08). Neither replaces anything:
    // names that are taken get a number.
    // Convert makes other pictures of the sources (FCMD-11), in the
    // destination or beside each.
    // What a link made by Kind::Link is.
    enum class LinkType { Symbolic, Relative, Hard };

    // An existing item in the way of an incoming one.
    struct Conflict {
        QString source;
        QString target;
        bool sourceIsDir = false;
        bool targetIsDir = false;
        qint64 sourceSize = 0;
        qint64 targetSize = 0;
        QDateTime sourceModified;
        QDateTime targetModified;
        // The existing file can't be written to, so replacing it deserves
        // a second thought (COPY-03).
        bool targetReadOnly = false;
    };
    // The answer to a conflict. `forAll` applies it to the rest as well.
    // For two folders, Replace means merge. A `newName` given with
    // RenameNew is used instead of a free name.
    struct Resolution {
        WhenExists action = WhenExists::Skip;
        bool forAll = false;
        bool cancel = false;
        QString newName;
    };
    using Resolver = std::function<Resolution(const Conflict &)>;

    // A permanent delete asking about one item (DEL-02).
    struct DeleteQuestion {
        enum class Reason { File, Folder, ReadOnly };
        QString path;
        Reason reason = Reason::File;
    };
    enum class DeleteAnswer { Delete, DeleteAll, Skip, Cancel };
    // COPY-10: what to do when an item can't be copied, moved or deleted:
    // try it again (after freeing some room, say), leave it, leave this and
    // every later one without asking, or stop altogether.
    enum class ErrorAnswer { Retry, Skip, SkipAll, Stop };
    using ErrorResolver = std::function<ErrorAnswer(const QString &message)>;
    // COPY-27: a copy or move counted first that needs more room on a drive
    // than is free there. The answer is whether to go on anyway.
    struct RoomQuestion {
        // The drive, by name, and a folder on it.
        QString drive;
        QString folder;
        qint64 needed = 0;
        qint64 free = 0;
    };
    using RoomResolver = std::function<bool(const RoomQuestion &)>;
    using DeleteResolver = std::function<DeleteAnswer(const DeleteQuestion &)>;
    struct DeleteConfirmation {
        bool eachFile = false;
        bool eachFolder = false;
        // Files the user can't write to are deleted without asking.
        bool readOnlyWithoutAsking = false;
    };

    // `destination` is the folder to copy or move into; it is created if it
    // doesn't exist. Trash and Delete ignore it.
    FileOperation(Kind kind, const QStringList &sources, const QString &destination = {}, QObject *parent = nullptr);

    Kind kind() const { return m_kind; }
    QStringList sources() const { return m_sources; }
    QString destination() const { return m_destination; }

    void setWhenExists(WhenExists policy) { m_policy = policy; }
    // Asked when the policy is Ask. Without one, Ask skips.
    void setResolver(Resolver resolver) { m_resolver = std::move(resolver); }
    // Copies into the items' own folder under free names (COPY-01 "here").
    void setDuplicate(bool duplicate) { m_duplicate = duplicate; }
    // COPY-19: what those are called, as CopyNames::duplicate(); the usual
    // "name (2)" if empty.
    void setDuplicateNames(const QString &pattern) { m_duplicateNames = pattern; }
    QString duplicateNames() const { return m_duplicateNames; }
    // COPY-19: the destination is a new folder for what's moved: undoing the
    // move removes it again, and so does moving nothing after all.
    void setIntoNewFolder(bool on) { m_intoNewFolder = on; }
    // Copying an item into the folder it is already in makes a copy under a
    // free name, instead of being an error. For pasting (CLIP-01).
    void setCopyOntoItself(bool copy) { m_copyOntoItself = copy; }
    // COPY-05: what a copy keeps besides its permissions and dates. A move
    // keeps everything, as it does within a drive.
    struct Keep {
        // Tags, comments, where a download came from: what programs have
        // noted on the file (the user's extended attributes).
        bool notes = true;
        // Its owner and group, where the user may give them, and its access
        // list. Otherwise the copy belongs to whoever makes it, or to the
        // group of the folder it's in.
        bool owner = false;
    };
    void setKeep(const Keep &keep) { m_keep = keep; }
    void setLinkType(LinkType type) { m_linkType = type; }
    // FIND-09, COPY-12: for a copy or a move, the folder each source goes
    // into, in the order of the sources, instead of the one destination.
    // Folders that aren't there are made.
    void setTargets(const QStringList &folders) { m_targets = folders; }
    QStringList targets() const { return m_targets; }
    // COPY-12: with targets, the name each source gets; empty for its own.
    void setTargetNames(const QStringList &names) { m_targetNames = names; }
    // Extracting, each archive's items go into a new folder named after
    // it, unless they are a single folder already.
    void setExtractToOwnFolders(bool own) { m_ownFolders = own; }
    // The folder an archive extracts into: "photos" for "photos.tar.gz".
    static QString folderNameFor(const QString &archive);
    // With setTargetNames(), a picture gets the name given (VWR-18), and
    // what has that name already goes to the trash: the user has agreed.
    void setConversion(const ImageConvert::Options &options) { m_conversion = options; }
    void setPartBytes(qint64 bytes) { m_partBytes = bytes; }
    void setJoinedName(const QString &name) { m_joinedName = name; }
    void setArchiveOptions(const ArchiveOptions &options) { m_archiveOptions = options; }
    // For RenameInArchive: paths inside `archive`, old to new, all at once,
    // so names can trade places.
    void setArchiveRenames(const QString &archive, const QList<QPair<QString, QString>> &renames) {
        m_renameArchive = archive;
        m_renames = renames;
    }
    // Whether these choices are carried out by 7-Zip, rather than
    // libarchive: parts, a 7z with a password, and any 7z when 7-Zip is
    // installed, as it compresses on every core.
    static bool usesSevenZip(const ArchiveOptions &options);
    // The name, without extension, an archive of `items` gets by default:
    // the item's own for one, the folder's for several.
    static QString archiveNameFor(const QStringList &items);
    // `name` if `name` + `extension` is free in `folder`, else the first free
    // of "name (2)", "name (3)"…, keeping a long extension like ".tar.gz"
    // whole.
    static QString freeArchiveName(const QString &folder, const QString &name, const QString &extension);
    // ARC-10: extracts items from inside archives into a new private
    // folder there and then, for handing to another application by
    // dragging or the clipboard. Refuses more than `limit` bytes, as the
    // window waits meanwhile. Returns the items made; `error` says why when
    // something went wrong.
    static QStringList extractForHandOff(const QStringList &paths, qint64 limit, QString *error);
    static constexpr qint64 kHandOffLimit = qint64(256) << 20;
    // Ask before merging two folders, instead of merging them quietly.
    void setAskBeforeMerging(bool ask) { m_askMerge = ask; }
    // Ask before replacing a file that is read-only, even when the policy
    // says to replace.
    void setAskBeforeReplacingReadOnly(bool ask) { m_askReadOnly = ask; }
    void setDeleteConfirmation(const DeleteConfirmation &confirm) { m_deleteConfirm = confirm; }
    // DEL-03: what a delete, or a move to the trash, does with a folder
    // that has something in it: it goes too, it's left (and listed in
    // skipped()), or nothing at all is deleted. A folder holding nothing
    // but empty folders is empty.
    enum class FullFolders { Delete, Leave, Stop };
    void setFullFolders(FullFolders choice) { m_fullFolders = choice; }
    static FullFolders fullFoldersFromId(const QString &id);
    // Whether nothing was deleted, as every item was a folder to leave.
    bool leftEverything() const { return m_leftEverything; }
    void setDeleteResolver(DeleteResolver resolver) { m_deleteResolver = std::move(resolver); }
    // Without one, a failure is noted and the work goes on, as before.
    void setErrorResolver(ErrorResolver resolver) { m_errorResolver = std::move(resolver); }
    // COPY-27: asked before a copy or move starts if it won't fit. Without
    // one, or with the check off, or unattended, the job just starts. Only
    // jobs that count first know how much they need.
    void setRoomResolver(RoomResolver resolver) { m_roomResolver = std::move(resolver); }
    void setCheckRoom(bool check) { m_checkRoom = check; }
    // For tests: how much room is free in a folder, in place of the drive's
    // own answer. Empty puts that back.
    static void setFreeSpaceProbe(std::function<qint64(const QString &folder)> probe);
    // COPY-10: a file already there with the same size and date (to two
    // seconds) is left as it is, without asking.
    void setSkipIdentical(bool skip) { m_skipIdentical = skip; }
    // COPY-04: copies only the files the rule picks, replacing those there
    // without asking; folders already there are merged. For a copy between
    // folders on the disk.
    void setUpdate(const UpdateRule &rule) { m_update = rule; }
    bool isUpdate() const { return m_update.has_value(); }
    // How many files an update copied, and how many it found there already
    // and left.
    int updated() const { return m_updated; }
    int upToDate() const { return m_upToDate; }
    // COPY-09: whether a copy, move or delete counts its files before it
    // starts, so the progress can say how much is left. Without, it starts
    // at once, and progress() and fileStarted() give no total.
    void setCountFirst(bool count) { m_countFirst = count; }
    bool countsFirst() const { return m_countFirst; }
    // ARC-11: asked for an archive's password when extracting needs one;
    // true once it has been given. Without one, protected items fail.
    using PasswordResolver = std::function<bool(const QString &archive)>;
    void setPasswordResolver(PasswordResolver resolver) { m_passwordResolver = std::move(resolver); }

    // ARC-03: an archive written again with changes.
    struct Rewrite {
        QString archive;
        // Paths inside, with what's under them.
        QSet<QString> remove;
        // Old path inside to new, with what's under it.
        QHash<QString, QString> renames;
        // Items on the disk, each to the path inside it goes to. Folders
        // are added alone; what's in them has entries of its own.
        QList<QPair<QString, QString>> adds;
        // New, empty folders, by path inside.
        QStringList newFolders;
        // Items copied, with what's under them, to a new path inside.
        QHash<QString, QString> copies;
    };

    void run();
    // Safe to call from any thread; stops at the next file or chunk.
    void cancel() { m_cancelled = true; }
    bool isCancelled() const { return m_cancelled; }
    // COPY-08. Also safe from any thread. Pausing holds the work at the
    // next chunk; skipping drops the file being copied.
    void setPaused(bool paused) { m_paused = paused; }
    bool isPaused() const { return m_paused; }
    void skipCurrent() { m_skipCurrent = true; }
    // Unattended, anything that would ask is skipped instead, and listed
    // in skipped().
    void setUnattended(bool unattended) { m_unattended = unattended; }
    bool isUnattended() const { return m_unattended; }

    // One line per item that failed, saying why.
    QStringList errors() const { return m_errors; }
    // The top-level items that now exist in the destination.
    QStringList created() const { return m_created; }
    // Items left alone without the user choosing to, because the operation
    // was unattended or the file was skipped from the progress window.
    QStringList skipped() const { return m_skipped; }
    // FCMD-15, FCMD-16: what was done, step by step, to log and undo.
    QList<LoggedStep> steps() const { return m_steps; }

    // A name like `name` that isn't taken in `folder`: "photo (2).jpg".
    static QString freeName(const QString &folder, const QString &name);

signals:
    // COPY-09: it is still counting, and has found this much so far. Bytes
    // are for copies and moves. progress() follows once it's done.
    void counting(int items, qint64 bytes);
    // `done` and `total` are bytes for copies and moves, items otherwise;
    // `fileDone` and `fileSize` are for the file being copied. A `total` of 0
    // isn't known.
    void progress(qint64 done, qint64 total, qint64 fileDone, qint64 fileSize, const QString &name);
    // Another file has started: `number` of `count`, counting from 1.
    void fileStarted(int number, int count, const QString &path);

private:
    // Something arriving, on the disk or in an archive.
    struct Incoming {
        QString path;
        bool isDir = false;
        bool isFile = false;
        qint64 size = 0;
        QDateTime modified;
    };
    struct Planned;
    void extract(const QString &destination);
    void extractArchive(const QString &archive, const QStringList &inner, const QString &destination);
    void plan(const QString &archive, const QString &inner, const FileEntry &entry, const QString &folder,
              bool topLevel, Planned &planned);
    bool writeEntry(Archives::Reader &reader, const QString &display, const QString &target, bool append,
                    qint64 size);
    void splitFile();
    void joinFiles();
    // Copies up to `most` bytes from one to the other; false, with the
    // reason noted, if it couldn't or was cancelled.
    bool pour(QFile &in, const QString &from, QFileDevice &out, const QString &to, qint64 most);
    qint64 m_partBytes = 0;
    QString m_joinedName;
    void convertPictures();
    bool convertPicture(const QString &source, const QString &folder, const QString &as, const QString &scratch);
    ImageConvert::Options m_conversion;
    void makeFoldersInArchive();
    void duplicateInArchive();
    bool rewriteArchive(const Rewrite &rewrite);
    void addIntoArchive(const QString &archive, const QString &inner);
    // Plans `source` going in at `inner`, merging with folders already
    // there and resolving taken names; false if any of it was left out.
    bool planAdd(const QString &archive, const QString &source, const QString &inner, Rewrite &rewrite);
    void removeFromArchives();
    // Changes to one archive take turns: each writes it whole again, from
    // what was there when it began, so of two at once the last to finish
    // would undo the other. Held while planning too.
    class ArchiveTurn {
    public:
        ArchiveTurn(FileOperation &operation, QStringList archives);
        ~ArchiveTurn();
        ArchiveTurn(const ArchiveTurn &) = delete;
        ArchiveTurn &operator=(const ArchiveTurn &) = delete;
        // False if stopped while waiting.
        bool taken() const { return m_taken; }

    private:
        QStringList m_archives;
        bool m_taken = false;
    };
    // The archives the items at `paths` are in.
    static QStringList archivesOf(const QStringList &paths);
    // Takes what's at `path` off the disk, now that it's in an archive;
    // what isn't as it was then, or wasn't there, stays.
    bool takeAway(const QString &path);
    // DEL-03: sorts out the folders that have something in them; false if
    // nothing is to be deleted.
    bool sortOutFullFolders();
    // Whether the folder `path`, on the disk or in an archive, holds
    // anything but empty folders; `error` says why it can't be told.
    bool isFullFolder(const QString &path, QString *error) const;
    void renameInArchive();
    void createArchives(const QString &destination);
    void writeArchive(const QStringList &items, const QString &target);
    void writeWithSevenZip(const QStringList &items, const QString &target);
    // False once the archive can't go on: cancelled, or it can't be written.
    // A folder's contents too, unless `recurse` is false.
    bool addToArchive(Archives::Writer &writer, const QString &path, const QString &inner, bool recurse = true);
    // `as` is the name it gets there, if not its own.
    void transfer(const QString &source, const QString &folder, bool topLevel, const QString &as = {});
    bool copyFile(const QString &source, const QString &target, bool append);
    bool copyLink(const QString &source, const QString &target);
    // Links never replace anything: a taken name gets a number.
    void makeLink(const QString &source, const QString &folder);
    bool removeTree(const QString &path);
    // Decides what to do about `target` being taken. Returns false to skip,
    // with `target` possibly changed to a free name and `append` set for a
    // resume.
    bool resolve(const QString &source, QString *target, bool *append);
    bool resolve(const Incoming &incoming, QString *target, bool *append);
    // What there is to do for `source`, going to `target`: its files and
    // their bytes. For an update, only those it will copy.
    struct Tally {
        int files = 0;
        // With the folders.
        int items = 0;
        qint64 bytes = 0;
    };
    // Stops short when cancelled, and waits while paused.
    void tally(const QString &source, const QString &target, Tally *tally);
    // The same for everything, before the work starts, saying how it gets on.
    Tally countAll();
    // COPY-27: false if there isn't room for the job and the user would
    // rather not try.
    bool roomToSpare();
    // What each source came to in countAll().
    QList<qint64> m_sourceBytes;
    RoomResolver m_roomResolver;
    bool m_checkRoom = true;
    // Counts `source` as done when it isn't going to `target` after all.
    void passBy(const QString &source, const QString &target);
    // The same for what's left of a file that isn't copied.
    void leaveOut(qint64 bytes, const QString &name);
    // Where the source at `i` goes: its own name in its folder there.
    QString targetOf(int i) const;
    // IDEA-48: whether a new file in `folder` has to be on the drive before
    // the work goes on; and what's done about those that don't, after each
    // one, and at the end (`last`).
    bool mustBeSafe(const QString &folder);
    void settle(bool last = false);
    void fail(const QString &message);
    void advance(qint64 amount, const QString &name);
    void startFile(const QString &path, qint64 size);
    // Waits while paused; false if cancelled meanwhile.
    bool waitWhilePaused();
    Resolution ask(const Conflict &conflict);
    // Whether a permanent delete may go ahead with `path`.
    bool confirmDelete(const QString &path, DeleteQuestion::Reason reason);

    Kind m_kind;
    QStringList m_sources;
    QList<LoggedStep> m_steps;
    // Folders this operation made: what goes into them needs no steps of its own.
    QSet<QString> m_newFolders;
    // Those made while copying the item in hand, by device and inode.
    QSet<QPair<quint64, quint64>> m_madeHere;
    // What's in a folder, saying what of it can't be read.
    QStringList childrenOf(const QString &folder);
    ErrorResolver m_errorResolver;
    bool m_skipIdentical = false;
    bool m_skipAllErrors = false;
    // Runs `step`; if it fails, asks whether to try again (COPY-10).
    template <typename Step> bool attempt(Step step);
    bool askRetry(const QString &message);
    QStringList m_targets;
    QStringList m_targetNames;
    QString m_destination;
    WhenExists m_policy = WhenExists::Ask;
    bool m_policyForAll = false;
    Resolver m_resolver;
    bool m_duplicate = false;
    QString m_duplicateNames;
    bool m_intoNewFolder = false;
    // One time for everything an operation names.
    QDateTime m_started;
    QString duplicateName(const QString &folder, const QString &name, bool isFolder) const;
    std::optional<UpdateRule> m_update;
    int m_updated = 0;
    Keep m_keep;
    // The drives written to: what has to be done for each, by number, and
    // a folder on those with files still on their way.
    QHash<quint64, int> m_settling;
    QHash<quint64, QString> m_unsettled;
    QElapsedTimer m_settleClock;
    void work();
    bool m_countFirst = true;
    bool m_counting = false;
    QElapsedTimer m_countClock;
    int m_upToDate = 0;
    bool m_copyOntoItself = false;
    LinkType m_linkType = LinkType::Symbolic;
    bool m_ownFolders = false;
    ArchiveOptions m_archiveOptions;
    QString m_renameArchive;
    // Items extracting left alone, their names being taken (ARC-17).
    int m_leftAlone = 0;
    QList<QPair<QString, QString>> m_renames;
    QString m_archiveTarget;
    qint64 m_newestSeconds = -1;
    long m_newestNanoseconds = 0;
    std::atomic<bool> m_cancelled{false};
    QStringList m_errors;
    QStringList m_created;
    qint64 m_total = 0;
    qint64 m_done = 0;
    QElapsedTimer m_clock;
    QElapsedTimer m_fileClock;
    bool m_askMerge = false;
    bool m_askReadOnly = true;
    bool m_readOnlyForAll = false;
    WhenExists m_mergeAction = WhenExists::Replace;
    bool m_mergeForAll = false;
    DeleteConfirmation m_deleteConfirm;
    DeleteResolver m_deleteResolver;
    FullFolders m_fullFolders = FullFolders::Delete;
    // The sources that stay because of it.
    QSet<QString> m_leftFull;
    bool m_leftEverything = false;
    PasswordResolver m_passwordResolver;
    bool m_deleteAll[3] = {false, false, false};
    std::atomic<bool> m_paused{false};
    std::atomic<bool> m_skipCurrent{false};
    std::atomic<bool> m_unattended{false};
    QStringList m_skipped;
    // What couldn't be read into the archive being written; a move keeps it.
    QStringList m_notArchived;
    // What went in, as it was found then: a move takes away only that.
    struct Found;
    QHash<QString, std::shared_ptr<const Found>> m_archived;
    int m_files = 0;
    int m_fileNumber = 0;
    qint64 m_fileDone = 0;
    qint64 m_fileSize = 0;
};
