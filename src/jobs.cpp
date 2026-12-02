#include "jobs.h"

#include "operationrunner.h"

#include <QCoreApplication>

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
    m_jobs << job;
    emit changed();
}

void Jobs::remove(OperationRunner *job) {
    m_jobs.removeAll(job);
    m_jobs.removeAll(nullptr);
    startWaiting();
    emit changed();
}

void Jobs::startWaiting() {
    for (OperationRunner *job : jobs())
        if (job->isWaiting() && !mustWait(job))
            job->begin();
}
