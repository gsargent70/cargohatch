#include "backgroundsave.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QSaveFile>
#include <QStringList>
#include <QThread>
#include <QWaitCondition>

#include <thread>

namespace {

struct Job {
    std::optional<QByteArray> bytes; // nullopt removes the file
    quint64 number = 0;
};

struct Saver {
    QMutex mutex;
    QWaitCondition done;
    QHash<QString, Job> waiting; // by path, until written
    QStringList order;           // paths in the order asked for
    bool running = false;
    quint64 next = 0;
    int delayMs = 0;
};

Saver &saver() {
    static Saver s;
    return s;
}

void put(const QString &path, const std::optional<QByteArray> &bytes) {
    if (bytes) {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QSaveFile file(path);
        if (file.open(QIODevice::WriteOnly)) {
            file.write(*bytes);
            file.commit();
        }
    } else {
        QFile::remove(path);
    }
}

void run() {
    Saver &s = saver();
    QMutexLocker lock(&s.mutex);
    while (!s.order.isEmpty()) {
        const QString path = s.order.takeFirst();
        const Job job = s.waiting.value(path);
        const int delay = s.delayMs;
        lock.unlock();
        if (delay > 0)
            QThread::msleep(delay);
        put(path, job.bytes);
        lock.relock();
        // Asked for again meanwhile: that one is still to come.
        if (s.waiting.value(path).number == job.number)
            s.waiting.remove(path);
    }
    s.running = false;
    s.done.wakeAll();
}

void ask(const QString &path, const std::optional<QByteArray> &bytes) {
    Saver &s = saver();
    QMutexLocker lock(&s.mutex);
    s.waiting.insert(path, Job{bytes, ++s.next});
    if (!s.order.contains(path))
        s.order << path;
    if (!s.running) {
        s.running = true;
        std::thread(run).detach();
    }
}

} // namespace

namespace BackgroundSave {

void write(const QString &path, const QByteArray &bytes) {
    ask(path, bytes);
}

void remove(const QString &path) {
    ask(path, std::nullopt);
}

std::optional<QByteArray> read(const QString &path) {
    {
        Saver &s = saver();
        QMutexLocker lock(&s.mutex);
        const auto it = s.waiting.constFind(path);
        if (it != s.waiting.cend())
            return it->bytes;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return std::nullopt;
    return file.readAll();
}

void flush() {
    Saver &s = saver();
    QMutexLocker lock(&s.mutex);
    while (s.running)
        s.done.wait(&s.mutex);
}

void setDelayForTests(int ms) {
    Saver &s = saver();
    QMutexLocker lock(&s.mutex);
    s.delayMs = ms;
}

} // namespace BackgroundSave
