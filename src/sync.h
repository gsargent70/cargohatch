#pragma once

#include <QDateTime>
#include <QObject>
#include <QStringList>

#include <atomic>
#include <memory>

class QSettings;

// FIND-09: bringing two folders into line.
struct SyncQuery {
    enum class Direction {
        // The left folder is copied to the right one.
        ToRight,
        ToLeft,
        // Each side gets what's new or newer on the other.
        BothWays,
    };
    QString left, right;
    Direction direction = Direction::ToRight;
    // Files are compared by what's in them, not by their size and date.
    bool byContents = false;
    bool subfolders = true;
    bool hidden = false;
    // One way only: what's on the receiving side and not on the other goes
    // to the trash.
    bool deleteExtras = false;
    // Dates an hour apart count as the same, as some drives store them in
    // local time and summer time moves them.
    bool ignoreHour = false;
    // Names to leave out, as in Find.
    QString exclude;

    QString error() const;
    void save(QSettings &settings) const;
    static SyncQuery load(QSettings &settings);
};

// One thing to do, by its path inside both folders.
struct SyncItem {
    enum class Action { CopyRight, CopyLeft, DeleteLeft, DeleteRight, Conflict };
    QString path;
    Action action = Action::Conflict;
    // Whether the side that has it holds a folder.
    bool isDir = false;
    // What each side has: whether it's there, and for a file its size and
    // date.
    struct Side {
        bool exists = false;
        bool isDir = false;
        qint64 size = 0;
        QDateTime modified;
    };
    Side left, right;
    // For a conflict, why nothing is done by itself.
    QString why;
};

class Sync : public QObject {
    Q_OBJECT

public:
    explicit Sync(QObject *parent = nullptr);
    ~Sync() override;

    // Compares on a worker thread; finished() follows.
    void start(const SyncQuery &query);
    void stop();
    bool isRunning() const { return m_state != nullptr; }
    QString progress() const;

    // On this thread. `same`, if given, counts the files found alike.
    static QList<SyncItem> compare(const SyncQuery &query, const std::atomic<bool> &stop, int *same = nullptr,
                                   std::atomic<int> *files = nullptr);
    static QList<SyncItem> compareAll(const SyncQuery &query, int *same = nullptr);
    // Whether two files hold the same bytes.
    static bool sameContents(const QString &a, const QString &b, const std::atomic<bool> &stop);

signals:
    void finished(const QList<SyncItem> &items, int same, bool stopped);

private:
    struct State;
    void poll();
    std::shared_ptr<State> m_state;
    class QTimer *m_timer;
};
