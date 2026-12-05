#pragma once

#include <QList>
#include <QObject>
#include <QPointer>

class OperationRunner;

// COPY-07: every file operation under way, in the order they were started.
// Big ones (copies, moves, extracting, making archives) wait their turn when
// one already running writes to the same drive, as two at once on one disk
// are slower than one after the other; reading from the same drive doesn't
// count. LST-13's jobs bar lists them.
class Jobs : public QObject {
    Q_OBJECT

public:
    static Jobs *instance();

    // One job per drive at a time (on at first); off, everything starts
    // straight away.
    void setOnePerDrive(bool on);
    bool onePerDrive() const { return m_onePerDrive; }
    // Progress windows open by themselves (off at first: the jobs bar
    // shows the progress, and Details opens the window).
    void setProgressWindows(bool on) { m_progressWindows = on; }
    bool progressWindows() const { return m_progressWindows; }

    QList<OperationRunner *> jobs() const;
    // Whether `job` would have to wait for one started before it.
    bool mustWait(const OperationRunner *job) const;

signals:
    void changed();

private:
    friend class OperationRunner;
    explicit Jobs(QObject *parent = nullptr);
    void add(OperationRunner *job);
    void remove(OperationRunner *job);
    // Starts the waiting jobs that can go now.
    void startWaiting();

    QList<QPointer<OperationRunner>> m_jobs;
    bool m_onePerDrive = true;
    bool m_progressWindows = false;
};
