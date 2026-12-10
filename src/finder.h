#pragma once

#include "filefilter.h"
#include "filemodel.h"

#include <QObject>
#include <QRegularExpression>
#include <QStringList>

#include <atomic>
#include <functional>
#include <memory>

class QSettings;

// FIND-01, FIND-03, FIND-06: what to look for, and where.
struct FindQuery {
    // How the name is matched.
    enum class NameMode {
        // Every word appears somewhere in the name, in any order.
        AllWords,
        // At least one of the words does.
        AnyWord,
        // The whole name matches one of the patterns (* and ?), several
        // separated by ";".
        Wildcards,
        // A regular expression matches part of the name.
        Regex,
    };
    // FIND-10: empty folders hold nothing at all; folders with no data
    // hold only empty files and folders like that.
    enum class Kind { Any, Files, Folders, EmptyFolders, NoDataFolders };

    // Empty matches every name.
    QString name;
    NameMode nameMode = NameMode::AllWords;
    bool nameCase = false;
    bool ignoreAccents = true;
    Kind kind = Kind::Any;

    // FIND-03: text the file must contain; empty for any. Only files are
    // looked in, read as UTF-8.
    QString text;
    bool textRegex = false;
    bool textCase = false;
    bool textWholeWords = false;
    // The text's words, any of which will do, rather than the phrase.
    bool textAnyWord = false;

    // FIND-02: rules the item must pass as well. A search runs away from
    // the settings, so saved filters must be written out in it first
    // (FileFilter::expanded).
    FileFilter filter;

    // Where to look. Folders inside archives can be searched too.
    QStringList folders;
    bool subfolders = true;
    // Looks inside the archives it comes across (ARC-01).
    bool archives = false;
    // Items whose names start with a dot, and what's inside such folders.
    bool hidden = false;
    // Doesn't go into other drives mounted inside the folders, nor into
    // /proc and the like.
    bool oneDrive = true;
    // FIND-05: reads plocate's index of the disk instead of the folders,
    // which is much quicker but only as new as the index, and can't look
    // inside archives.
    bool useIndex = false;
    // FIND-06: names (wildcards, separated by ";") left out: matching
    // folders aren't gone into.
    QString exclude;

    // What's wrong with it, or empty if it can be searched.
    QString error() const;
    bool operator==(const FindQuery &o) const;

    void save(QSettings &settings) const;
    static FindQuery load(QSettings &settings);
};

// One item found.
struct FindResult {
    // The folder it's in; inside an archive, a path inside it.
    QString folder;
    FileEntry entry;
    QString path() const { return folder.endsWith('/') ? folder + entry.name : folder + '/' + entry.name; }
};

// Looks for items on a worker thread, handing them over as they're found.
class Finder : public QObject {
    Q_OBJECT

public:
    explicit Finder(QObject *parent = nullptr);
    ~Finder() override;

    // Stops any search under way and starts this one.
    void start(const FindQuery &query);
    void stop();
    bool isRunning() const { return m_state != nullptr; }
    // How many folders have been looked through, and the one being read.
    int foldersSearched() const;
    QString searching() const;

    // Searches on this thread, calling `found` for each match; `stop`
    // cuts it short. `folders`, if given, counts the folders read.
    static void search(const FindQuery &query, const std::function<void(const FindResult &)> &found,
                       const std::atomic<bool> &stop, std::atomic<int> *folders = nullptr,
                       const std::function<void(const QString &)> &entering = {});
    // FIND-10, SEL-10: whether the folder at `path` (on the disk or in an
    // archive) holds nothing, or with `noData`, nothing but empty files and
    // folders. Hidden items count.
    static bool isEmptyFolder(const QString &path, bool noData = false);
    // FIND-05: whether plocate is there to search its index.
    static bool hasIndex();
    // Folders a search going through them doesn't go into.
    static bool passesBy(const QString &folder);
    // The program (and its first arguments) run to read the index; for
    // tests. Empty for plocate.
    static void setLocateCommand(const QStringList &command);
    // Everything matching, for tests and small jobs.
    static QList<FindResult> findAll(const FindQuery &query);

signals:
    // More items found.
    void found(const QList<FindResult> &results);
    // The search ended, by itself or because it was stopped.
    void finished(bool stopped);

private:
    struct State;
    void poll();
    std::shared_ptr<State> m_state;
    class QTimer *m_timer;
};
