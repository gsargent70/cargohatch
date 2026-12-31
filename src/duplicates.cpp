#include "duplicates.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QHash>
#include <QMutex>
#include <QSettings>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>

#include <sys/stat.h>

namespace {

QString tr(const char *text) {
    return QCoreApplication::translate("Duplicates", text);
}

// How much of each end of a file is read to tell most files apart before
// reading them whole.
constexpr qint64 kQuickPart = 64 * 1024;

struct Checksum {
    qint64 size;
    QDateTime modified;
    QByteArray quick, whole;
};

QMutex s_checksumsLock;
QHash<QString, Checksum> s_checksums;

// The start and end of the file, or all of it; empty if it can't be read.
QByteArray checksum(const FindResult &file, bool whole, const std::atomic<bool> &stop, std::atomic<qint64> *read) {
    const QString path = file.path();
    {
        QMutexLocker lock(&s_checksumsLock);
        const auto it = s_checksums.constFind(path);
        if (it != s_checksums.constEnd() && it->size == file.entry.size && it->modified == file.entry.modified) {
            const QByteArray known = whole ? it->whole : it->quick;
            if (!known.isEmpty())
                return known;
        }
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash hash(QCryptographicHash::Sha1);
    const qint64 size = file.entry.size;
    if (!whole || size <= 2 * kQuickPart) {
        // Small files are read whole either way, so the two sums match.
        const QByteArray head = f.read(kQuickPart);
        hash.addData(head);
        qint64 got = head.size();
        if (size > kQuickPart) {
            if (!f.seek(qMax(kQuickPart, size - kQuickPart)))
                return {};
            const QByteArray tail = f.read(kQuickPart);
            hash.addData(tail);
            got += tail.size();
        }
        // Files that can't be read would all have the sum of nothing.
        if (f.error() != QFile::NoError || got < qMin(size, 2 * kQuickPart))
            return {};
        if (read)
            *read += qMin(size, 2 * kQuickPart);
    } else {
        QByteArray buffer;
        while (!stop) {
            buffer = f.read(1 << 20);
            if (buffer.isEmpty())
                break;
            hash.addData(buffer);
            if (read)
                *read += buffer.size();
        }
        if (stop || f.error() != QFile::NoError)
            return {};
    }
    const QByteArray sum = hash.result();
    QMutexLocker lock(&s_checksumsLock);
    Checksum &kept = s_checksums[path];
    if (kept.size != size || kept.modified != file.entry.modified)
        kept = {size, file.entry.modified, {}, {}};
    (whole ? kept.whole : kept.quick) = sum;
    // A small file's quick sum is its whole sum.
    if (size <= 2 * kQuickPart)
        kept.quick = kept.whole = sum;
    return sum;
}

// Splits each group by `key`, keeping only the parts with more than one.
template <typename Key>
QList<QList<FindResult>> split(const QList<QList<FindResult>> &groups, Key key, const std::atomic<bool> &stop) {
    QList<QList<FindResult>> out;
    for (const QList<FindResult> &group : groups) {
        if (stop)
            return {};
        QHash<QByteArray, QList<FindResult>> parts;
        QList<QByteArray> order;
        for (const FindResult &file : group) {
            const QByteArray k = key(file);
            // A file that couldn't be read matches nothing.
            if (k.isNull())
                continue;
            if (!parts.contains(k))
                order << k;
            parts[k] << file;
        }
        for (const QByteArray &k : std::as_const(order))
            if (parts.value(k).size() > 1)
                out << parts.value(k);
    }
    return out;
}

} // namespace

QString DuplicateQuery::error() const {
    if (folders.isEmpty())
        return tr("Choose a folder to look in.");
    if (!byName && !bySize && !byDate && !byContents)
        return tr("Choose what makes files the same.");
    return {};
}

void DuplicateQuery::save(QSettings &s) const {
    s.setValue("folders", folders);
    s.setValue("subfolders", subfolders);
    s.setValue("hidden", hidden);
    s.setValue("oneDrive", oneDrive);
    s.setValue("exclude", exclude);
    s.setValue("byName", byName);
    s.setValue("bySize", bySize);
    s.setValue("byDate", byDate);
    s.setValue("byContents", byContents);
    s.setValue("minSize", minSize);
    s.setValue("linksOnce", linksOnce);
}

DuplicateQuery DuplicateQuery::load(QSettings &s) {
    DuplicateQuery q;
    q.folders = s.value("folders").toStringList();
    q.subfolders = s.value("subfolders", true).toBool();
    q.hidden = s.value("hidden", false).toBool();
    q.oneDrive = s.value("oneDrive", true).toBool();
    q.exclude = s.value("exclude").toString();
    q.byName = s.value("byName", false).toBool();
    q.bySize = s.value("bySize", false).toBool();
    q.byDate = s.value("byDate", false).toBool();
    q.byContents = s.value("byContents", true).toBool();
    q.minSize = qMax<qint64>(0, s.value("minSize", 1).toLongLong());
    q.linksOnce = s.value("linksOnce", true).toBool();
    return q;
}

QList<DuplicateGroup> Duplicates::find(const DuplicateQuery &query, const std::atomic<bool> &stop, Progress *progress) {
    if (!query.error().isEmpty())
        return {};
    FindQuery walk;
    walk.folders = query.folders;
    walk.subfolders = query.subfolders;
    walk.hidden = query.hidden;
    walk.oneDrive = query.oneDrive;
    walk.exclude = query.exclude;
    walk.kind = FindQuery::Kind::Files;
    walk.ignoreAccents = false;

    // Each file once: a folder given twice, or inside another, or a hard
    // link to one already seen, adds nothing.
    QList<FindResult> files;
    QSet<QString> seenPaths;
    // Hard links, by the file they share: the first path in order stays,
    // whatever order the folders list them in.
    QHash<QPair<quint64, quint64>, qsizetype> seenFiles;
    // And one name of a file, reached by another way: through a link to its
    // folder, or a drive mounted twice. Deleting the "copy" would delete the
    // only one, so it's never listed twice, whatever's chosen for links.
    QHash<QString, qsizetype> seenNames;
    QHash<QString, QPair<quint64, quint64>> parents;
    Finder::search(
        walk,
        [&](const FindResult &r) {
            if (r.entry.isLink || r.entry.size < query.minSize)
                return;
            const QString path = r.path();
            if (seenPaths.contains(path))
                return;
            seenPaths.insert(path);
            // Some network drives number nothing: there, no telling.
            struct stat st;
            if (::lstat(QFile::encodeName(path).constData(), &st) == 0 && st.st_ino != 0) {
                const QPair<quint64, quint64> id(st.st_dev, st.st_ino);
                const auto again = [&](auto &seen, const auto &key) {
                    const auto it = seen.constFind(key);
                    if (it == seen.constEnd()) {
                        seen.insert(key, files.size());
                        return false;
                    }
                    if (path < files.at(*it).path())
                        files[*it] = r;
                    return true;
                };
                if (st.st_nlink <= 1 || query.linksOnce) {
                    if (again(seenFiles, id))
                        return;
                } else {
                    const QString folder = r.folder;
                    auto parent = parents.constFind(folder);
                    if (parent == parents.constEnd()) {
                        struct stat at {};
                        ::stat(QFile::encodeName(folder).constData(), &at);
                        parent = parents.insert(folder, {at.st_dev, at.st_ino});
                    }
                    if (again(seenNames, QStringLiteral("%1 %2 %3").arg(parent->first).arg(parent->second).arg(r.entry.name)))
                        return;
                }
            }
            files << r;
            if (progress)
                ++progress->files;
        },
        stop);
    if (stop)
        return {};

    QList<QList<FindResult>> groups{files};
    // The cheap measures first, so the files to read are as few as can be.
    const bool size = query.bySize || query.byContents;
    groups = split(
        groups,
        [&](const FindResult &f) {
            QByteArray key;
            if (query.byName)
                key += f.entry.name.toUtf8() + '\0';
            if (size)
                key += QByteArray::number(f.entry.size) + '\0';
            if (query.byDate)
                key += QByteArray::number(f.entry.modified.toSecsSinceEpoch());
            return key.isNull() ? QByteArray("") : key;
        },
        stop);
    if (query.byContents) {
        if (progress) {
            qint64 total = 0;
            for (const auto &g : std::as_const(groups))
                for (const FindResult &f : g)
                    total += f.entry.size > 2 * kQuickPart ? f.entry.size + 2 * kQuickPart : f.entry.size;
            progress->toRead = total;
        }
        std::atomic<qint64> *read = progress ? &progress->read : nullptr;
        groups = split(groups, [&](const FindResult &f) { return checksum(f, false, stop, read); }, stop);
        groups = split(
            groups,
            [&](const FindResult &f) {
                return f.entry.size > 2 * kQuickPart ? checksum(f, true, stop, read) : checksum(f, false, stop, read);
            },
            stop);
    }
    if (stop)
        return {};
    QList<DuplicateGroup> out;
    for (QList<FindResult> &g : groups) {
        std::sort(g.begin(), g.end(), [](const FindResult &a, const FindResult &b) { return a.path() < b.path(); });
        out << DuplicateGroup{g};
    }
    std::stable_sort(out.begin(), out.end(), [](const DuplicateGroup &a, const DuplicateGroup &b) {
        if (a.wasted() != b.wasted())
            return a.wasted() > b.wasted();
        return a.files.first().path() < b.files.first().path();
    });
    return out;
}

QList<DuplicateGroup> Duplicates::findAll(const DuplicateQuery &query) {
    const std::atomic<bool> stop{false};
    return find(query, stop);
}

void Duplicates::forgetChecksums() {
    QMutexLocker lock(&s_checksumsLock);
    s_checksums.clear();
}

struct Duplicates::State {
    std::atomic<bool> stop{false};
    std::atomic<bool> done{false};
    Progress progress;
    QList<DuplicateGroup> groups;
};

Duplicates::Duplicates(QObject *parent) : QObject(parent), m_timer(new QTimer(this)) {
    m_timer->setInterval(100);
    connect(m_timer, &QTimer::timeout, this, &Duplicates::poll);
}

Duplicates::~Duplicates() {
    if (m_state)
        m_state->stop = true;
}

void Duplicates::start(const DuplicateQuery &query) {
    stop();
    auto state = std::make_shared<State>();
    m_state = state;
    (void)QtConcurrent::run([state, query] {
        state->groups = find(query, state->stop, &state->progress);
        state->done = true;
    });
    m_timer->start();
}

void Duplicates::stop() {
    if (!m_state)
        return;
    m_state->stop = true;
    m_state.reset();
    m_timer->stop();
    emit finished({}, true);
}

QString Duplicates::progress() const {
    if (!m_state)
        return {};
    const Progress &p = m_state->progress;
    if (p.toRead > 0)
        return tr("Comparing contents… %1%").arg(qMin<qint64>(100, p.read * 100 / qMax<qint64>(1, p.toRead)));
    return tr("Looking through %n files…", nullptr, p.files);
}

void Duplicates::poll() {
    if (!m_state || !m_state->done)
        return;
    const QList<DuplicateGroup> groups = std::move(m_state->groups);
    m_state.reset();
    m_timer->stop();
    emit finished(groups, false);
}
