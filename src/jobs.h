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

    // LOOK-05: a sound when a job that took longer than `longJobMs` is
    // done, and when one has a problem; one that's stopped makes none.
    void setSounds(bool done, bool problem);
    static constexpr int kLongJobMs = 5000;
    void setLongJobMs(int ms) { m_longJobMs = ms; }

    // CFG-08: what happens once every job is done (AfterJobs does it). It
    // holds for the jobs running now, then goes back to Nothing.
    enum class Afterwards { Nothing, Quit, Sleep, ShutDown };
    Afterwards afterwards() const { return m_afterwards; }
    void setAfterwards(Afterwards what);
    // Work that runs outside the jobs list (Undo and Redo, Empty Trash) is
    // waited for too; `troubled`: it had a problem.
    void otherWorkStarted();
    void otherWorkFinished(bool troubled);

    QList<OperationRunner *> jobs() const;
    // Whether `job` would have to wait for one started before it.
    bool mustWait(const OperationRunner *job) const;

signals:
    void changed();
    void afterwardsChanged();

private:
    friend class OperationRunner;
    explicit Jobs(QObject *parent = nullptr);
    void add(OperationRunner *job);
    void remove(OperationRunner *job);
    // Starts the waiting jobs that can go now.
    void startWaiting();
    // A job or other work began during the countdown: it stops, and what
    // was chosen waits for that too.
    void holdCountdown();
    // Everything's done: the chosen thing happens.
    void finishIfDone();

    QList<QPointer<OperationRunner>> m_jobs;
    bool m_onePerDrive = true;
    bool m_progressWindows = false;
    bool m_soundDone = false, m_soundProblem = false;
    int m_longJobMs = kLongJobMs;
    Afterwards m_afterwards = Afterwards::Nothing;
    // A job had a problem or was stopped since the choice was made.
    bool m_troubled = false;
    int m_otherWork = 0;
};
