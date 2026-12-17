#include "jobs.h"

#include "afterjobs.h"
#include "operationrunner.h"
#include "sounds.h"

#include <QCoreApplication>
#include <QDialog>

Jobs *Jobs::instance() {
    static Jobs *jobs = new Jobs(qApp);
    return jobs;
}

Jobs::Jobs(QObject *parent) : QObject(parent) {}

void Jobs::setOnePerDrive(bool on) {
    m_onePerDrive = on;
    if (!on)
        startWaiting();
}

void Jobs::setSounds(bool done, bool problem) {
    m_soundDone = done;
    m_soundProblem = problem;
    if (done || problem)
        Sounds::prepare();
}

void Jobs::setAfterwards(Afterwards what) {
    if (what == m_afterwards)
        return;
    m_afterwards = what;
    m_troubled = false;
    emit afterwardsChanged();
}

QList<OperationRunner *> Jobs::jobs() const {
    QList<OperationRunner *> list;
    for (const QPointer<OperationRunner> &job : m_jobs)
        if (job)
            list << job;
    return list;
}

bool Jobs::mustWait(const OperationRunner *job) const {
    if (!m_onePerDrive || !job->takesTurns())
        return false;
    // Only those started before it count.
    for (const QPointer<OperationRunner> &other : m_jobs) {
        if (other == job)
            break;
        if (!other)
            continue;
        // Earlier ones that are running, or waiting themselves (so the
        // order stays as started), on a drive this one uses.
        if (other->takesTurns() && !other->isFinished() && other->sharesDriveWith(job))
            return true;
    }
    return false;
}

void Jobs::add(OperationRunner *job) {
    // CFG-08: one started during the countdown is waited for too.
    if (QDialog *countdown = AfterJobs::countdown()) {
        const auto what = Afterwards(countdown->property("afterwards").toInt());
        AfterJobs::cancel();
        setAfterwards(what);
    }
    m_jobs << job;
    emit changed();
}

void Jobs::remove(OperationRunner *job) {
    m_jobs.removeAll(job);
    m_jobs.removeAll(nullptr);
    const FileOperation *operation = job->operation();
    const bool stopped = operation->isCancelled();
    const bool problem = !operation->errors().isEmpty();
    if (!stopped && problem && m_soundProblem)
        Sounds::play(Sounds::Event::Problem);
    else if (!stopped && !problem && m_soundDone && job->runTime() >= m_longJobMs)
        Sounds::play(Sounds::Event::Done);
    m_troubled = m_troubled || stopped || problem;
    startWaiting();
    emit changed();
    if (jobs().isEmpty() && m_afterwards != Afterwards::Nothing) {
        const Afterwards what = m_afterwards;
        const bool troubled = m_troubled;
        setAfterwards(Afterwards::Nothing);
        AfterJobs::finished(what, troubled);
    }
}

void Jobs::startWaiting() {
    for (OperationRunner *job : jobs())
        if (job->isWaiting() && !mustWait(job))
            job->begin();
}
