#include "leftbehind.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace {
QString s_file;
}

LeftBehind *LeftBehind::instance() {
    static LeftBehind *the = [] {
        auto *l = new LeftBehind;
        l->load();
        return l;
    }();
    return the;
}

void LeftBehind::setFile(const QString &path) {
    s_file = path;
    LeftBehind *l = instance();
    QMutexLocker lock(&l->m_mutex);
    l->m_notes.clear();
    l->m_asking = false;
    l->load();
}

QString LeftBehind::file() {
    if (!s_file.isEmpty())
        return s_file;
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/cargohatch/left-behind.json";
}

void LeftBehind::load() {
    QFile f(file());
    if (!f.open(QIODevice::ReadOnly))
        return;
    for (const QJsonValue &v : QJsonDocument::fromJson(f.readAll()).array()) {
        const QJsonObject o = v.toObject();
        Note note{o["target"].toString(), QDateTime::fromString(o["when"].toString(), Qt::ISODateWithMs)};
        if (!note.target.isEmpty() && note.when.isValid())
            m_notes << note;
    }
}

// With the mutex held.
void LeftBehind::save() {
    QJsonArray list;
    for (const Note &note : std::as_const(m_notes))
        list.append(QJsonObject{{"target", note.target}, {"when", note.when.toString(Qt::ISODateWithMs)}});
    if (list.isEmpty()) {
        QFile::remove(file());
        return;
    }
    QDir().mkpath(QFileInfo(file()).path());
    QSaveFile f(file());
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(list).toJson(QJsonDocument::Compact));
        f.commit();
    }
}

void LeftBehind::note(const QString &target, const QDateTime &when) {
    QMutexLocker lock(&m_mutex);
    for (Note &note : m_notes)
        if (note.target == target) {
            note.when = when;
            save();
            return;
        }
    m_notes << Note{target, when};
    save();
}

QStringList LeftBehind::pending() const {
    QMutexLocker lock(&m_mutex);
    QStringList list;
    for (const Note &note : m_notes)
        list << note.target;
    return list;
}

bool LeftBehind::isTemporaryFor(const QString &fileName, const QString &target) {
    const QString name = QFileInfo(target).fileName();
    if (fileName.size() != name.size() + 7 || !fileName.startsWith(name) || fileName.at(name.size()) != '.')
        return false;
    for (int i = name.size() + 1; i < fileName.size(); ++i) {
        const QChar c = fileName.at(i);
        if (!(c.isDigit() || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')))
            return false;
    }
    return true;
}

void LeftBehind::check() {
    QList<Leftover> seen;
    {
        QMutexLocker lock(&m_mutex);
        if (m_notes.isEmpty() || m_asking)
            return;
        const QDateTime now = QDateTime::currentDateTime();
        QList<Note> still;
        bool changed = false;
        for (const Note &note : std::as_const(m_notes)) {
            const QString folder = QFileInfo(note.target).absolutePath();
            if (!QFileInfo(folder).isDir()) {
                // Not back yet; given up on after a while.
                if (note.when.daysTo(now) <= kForgetAfterDays)
                    still << note;
                else
                    changed = true;
                continue;
            }
            const QFileInfoList entries =
                QDir(folder).entryInfoList({QFileInfo(note.target).fileName() + ".??????"},
                                           QDir::Files | QDir::Hidden | QDir::System | QDir::NoSymLinks);
            bool any = false;
            for (const QFileInfo &entry : entries) {
                if (!isTemporaryFor(entry.fileName(), note.target))
                    continue;
                const qint64 at = entry.lastModified().secsTo(note.when);
                if (at > kBeforeSeconds || at < -kAfterSeconds)
                    continue;
                seen << Leftover{entry.absoluteFilePath(), note.target, entry.size(), entry.lastModified()};
                any = true;
            }
            if (any)
                still << note;
            else
                changed = true;
        }
        m_notes = still;
        if (changed)
            save();
        if (seen.isEmpty())
            return;
        m_asking = true;
    }
    emit found(seen);
}

void LeftBehind::forget(const QList<Leftover> &leftovers) {
    QMutexLocker lock(&m_mutex);
    for (const Leftover &leftover : leftovers)
        m_notes.removeIf([&](const Note &note) { return note.target == leftover.target; });
    m_asking = false;
    save();
}

QStringList LeftBehind::remove(const QList<Leftover> &leftovers) {
    QStringList problems;
    for (const Leftover &leftover : leftovers) {
        const QFileInfo info(leftover.path);
        if (!info.exists())
            continue;
        // Written to since: something else is using the name now.
        if (info.isSymLink() || info.size() != leftover.size || info.lastModified() != leftover.modified) {
            problems << QCoreApplication::translate("LeftBehind", "%1 has changed since, so it was left alone.")
                            .arg(leftover.path);
            continue;
        }
        QFile f(leftover.path);
        if (!f.remove())
            problems << QCoreApplication::translate("LeftBehind", "%1 couldn't be removed: %2")
                            .arg(leftover.path, f.errorString());
    }
    forget(leftovers);
    return problems;
}

void LeftBehind::keep(const QList<Leftover> &leftovers) {
    forget(leftovers);
}
