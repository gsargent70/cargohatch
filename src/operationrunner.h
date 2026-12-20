#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>

#include "fileops.h"
#include "progresswindow.h"

class QWidget;

// Runs a FileOperation on a worker thread, shows its progress window once
// it has taken more than a moment (COPY-08), answers its questions with
// dialogs (COPY-03, DEL-02), and reports errors and skipped items at the
// end. Deletes itself and the operation when done.
class OperationRunner : public QObject {
    Q_OBJECT

public:
    // Starts `operation`, which the runner takes over. Dialogs are parented
    // to `window` while it exists.
    static OperationRunner *start(FileOperation *operation, QWidget *window);

    FileOperation *operation() const { return m_operation; }
    // Leaves errors to whoever handles finished() instead of showing them;
    // for tests, which can't answer a dialog.
    void setQuiet(bool quiet) { m_quiet = quiet; }
    // The progress window, once it is showing.
    ProgressWindow *progressWindow() const { return m_window; }
    // Shows the progress window now rather than after the usual delay.
    void showProgress();

    // COPY-07: waiting for an earlier job on the same drive to finish.
    bool isWaiting() const { return m_waiting; }
    bool isFinished() const { return m_finished; }
    // Starts it now, whatever else is running.
    void startNow();
    // Stops it: one waiting never starts, one running stops at the next
    // file, keeping what's done.
    void stop();
    // Whether it waits its turn at all: copies, moves, extracting and
    // making archives do.
    bool takesTurns() const;
    bool sharesDriveWith(const OperationRunner *other) const;
    // COPY-07: the places whose drives a job takes turns on: where it
    // writes, not where it reads, so copies from one drive to two others
    // run at once. Only when it writes nowhere else, its own.
    static QStringList turnPlaces(const FileOperation *operation);
    // For the jobs bar (LST-13): what it's called, and how far it's got.
    QString title() const { return title(m_operation); }
    qint64 progressDone() const { return m_done; }
    qint64 progressTotal() const { return m_total; }
    QString currentPath() const { return m_path; }
    // COPY-09: still counting, with this much found so far.
    bool isCounting() const { return m_counting; }
    int countedItems() const { return m_countedItems; }
    // How long it has been running (LOOK-05), not counting a wait for its
    // turn.
    qint64 runTime() const { return m_clock.isValid() ? m_clock.elapsed() : 0; }

    // How a permanent delete asks about one item (DEL-02).
    static FileOperation::DeleteAnswer askDelete(const FileOperation::DeleteQuestion &question, QWidget *parent);
    // COPY-10: asks what to do about an item that failed.
    static FileOperation::ErrorAnswer askError(const QString &message, QWidget *parent);
    // COPY-27: true to go on although it won't fit.
    static bool askRoom(const FileOperation::RoomQuestion &question, bool move, QWidget *parent);
    // FCMD-16: what an operation is called in the log and the Edit menu.
    static QString title(const FileOperation *operation);
    // IDEA-33: the log's line for it once it has run, naming what it was
    // done to: "Copy project to out". Empty where the title says it all.
    static QString description(const FileOperation *operation);

signals:
    // After the errors (if any) have been shown.
    void finished(FileOperation *operation);
    // It started after waiting its turn.
    void started();

private:
    OperationRunner(FileOperation *operation, QWidget *window);
    void done();
    friend class Jobs;
    // Starts the work on a worker thread.
    void begin();

    bool m_waiting = false;
    QElapsedTimer m_clock;
    bool m_begun = false;
    // The drives it reads from or writes to.
    QList<quint64> m_drives;

    FileOperation *m_operation;
    QPointer<QWidget> m_parent;
    QPointer<ProgressWindow> m_window;
    bool m_finished = false;
    bool m_quiet = false;
    // The latest progress, for a window that opens late.
    qint64 m_done = 0, m_total = 0, m_fileDone = 0, m_fileSize = 0;
    int m_number = 0, m_count = 0;
    bool m_counting = false;
    int m_countedItems = 0;
    qint64 m_countedBytes = 0;
    QString m_path;
};
