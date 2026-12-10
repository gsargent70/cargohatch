#pragma once

#include <QSize>
#include <QString>

#include <atomic>

class QThreadPool;

// What's written inside a file that the lists can show (VIEW-12, VIEW-20,
// VWR-09): a picture's or video's dimensions, how long music and videos last,
// and a song's tags. Read by Qt, so no other program is needed.
struct FileFacts {
    QSize dimensions;
    qint64 lengthMs = -1;
    QString title;
    QString artist;
    QString album;
    QString track;
    QString genre;

    // A field of DetailFields as text; empty when the file doesn't say.
    QString text(const QString &field) const;
    bool isEmpty() const;

    // Reads `path`, of type `mimeName`. Not for the main thread: it can take
    // a moment, longer for a slow drive.
    static FileFacts read(const QString &path, const QString &mimeName);
    // Whether there can be any for this type.
    static bool canHave(const QString &mimeName);

    // "3:07", "1:02:45".
    static QString lengthText(qint64 ms);
    // The comments in an Ogg file's first pages, which Qt doesn't pass on.
    static void readOggTags(const QByteArray &start, FileFacts *facts);
};

// Reading media takes an event loop of its own on the worker thread; this
// stops any still waiting as the program ends.
namespace MediaWork {
extern std::atomic<bool> stopping;
// Threads for what the viewer pane reads, finished with before the program
// ends.
QThreadPool *pool();
}
