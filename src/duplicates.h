#pragma once

#include "finder.h"

#include <QObject>

#include <atomic>
#include <memory>

// FIND-07: files that are the same, by what they're called, how big they
// are, when they were changed, or what's in them.
struct DuplicateQuery {
    QStringList folders;
    bool subfolders = true;
    bool hidden = false;
    bool oneDrive = true;
    // Names to leave out, as in Find (FIND-06).
    QString exclude;

    // What makes two files the same; at least one. Contents implies size.
    bool byName = false;
    bool bySize = false;
    bool byDate = false;
    bool byContents = true;
    // Files smaller than this many bytes are left out; empty files are
    // always the same as each other, so they're left out unless asked for.
    qint64 minSize = 1;
    // Hard links to one file take no more room, so they count once.
    bool linksOnce = true;

    QString error() const;
    void save(class QSettings &settings) const;
    static DuplicateQuery load(QSettings &settings);
};

struct DuplicateGroup {
    QList<FindResult> files;
    qint64 size() const { return files.isEmpty() ? 0 : files.first().entry.size; }
    // The room the copies after the first take.
    qint64 wasted() const { return size() * (files.size() - 1); }
};

// Works through the folders on a worker thread.
class Duplicates : public QObject {
    Q_OBJECT

public:
    explicit Duplicates(QObject *parent = nullptr);
    ~Duplicates() override;

    void start(const DuplicateQuery &query);
    void stop();
    bool isRunning() const { return m_state != nullptr; }
    // What it's doing, for the status line.
    QString progress() const;

    // Works it out on this thread. Groups come biggest waste first.
    struct Progress {
        std::atomic<int> files{0};
        std::atomic<qint64> toRead{0};
        std::atomic<qint64> read{0};
    };
    static QList<DuplicateGroup> find(const DuplicateQuery &query, const std::atomic<bool> &stop,
                                      Progress *progress = nullptr);
    static QList<DuplicateGroup> findAll(const DuplicateQuery &query);
    // Checksums worked out are kept while the file's size and date stay
    // the same; this forgets them.
    static void forgetChecksums();

signals:
    void finished(const QList<DuplicateGroup> &groups, bool stopped);

private:
    struct State;
    void poll();
    std::shared_ptr<State> m_state;
    class QTimer *m_timer;
};
