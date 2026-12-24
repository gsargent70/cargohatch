#include "operationlog.h"
#include "backgroundsave.h"

#include "batchrename.h"
#include "fileops.h"
#include "labels.h"
#include "trash.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

#include <cerrno>
#include <iterator>
#include <cstdio>
#include <cstring>

namespace {

QString s_file;

QString tr(const char *text) {
    return QCoreApplication::translate("OperationLog", text);
}

QString shortPath(const QString &path) {
    const QString home = QDir::homePath();
    if (path == home)
        return QStringLiteral("~");
    if (path.startsWith(home + '/'))
        return '~' + path.mid(home.size());
    return path;
}

const char *const kKinds[] = {"moved", "created", "trashed", "renamed", "tagged", "noted", "replaced", "deleted"};
static_assert(std::size(kKinds) == size_t(LoggedStep::Kind::Deleted) + 1);

QJsonObject toJson(const LoggedStep &s) {
    QJsonObject o{{"kind", kKinds[int(s.kind)]}};
    if (!s.from.isEmpty())
        o["from"] = s.from;
    if (!s.to.isEmpty())
        o["to"] = s.to;
    if (!s.names.isEmpty()) {
        QJsonArray names;
        for (const auto &[from, to] : s.names)
            names.append(QJsonArray{from, to});
        o["names"] = names;
    }
    const auto put = [&o](const char *key, const FileTags::Values &values) {
        QJsonObject tags;
        for (auto it = values.cbegin(); it != values.cend(); ++it)
            tags[it.key()] = QJsonArray::fromStringList(it.value());
        if (!tags.isEmpty())
            o[QLatin1String(key)] = tags;
    };
    put("tags", s.tags);
    put("written", s.written);
    if (s.size >= 0)
        o["size"] = s.size;
    if (s.modified.isValid())
        o["modified"] = s.modified.toString(Qt::ISODateWithMs);
    return o;
}

LoggedStep stepFromJson(const QJsonObject &o) {
    LoggedStep s;
    const QString kind = o["kind"].toString();
    for (int i = 0; i < int(std::size(kKinds)); ++i)
        if (kind == QLatin1String(kKinds[i]))
            s.kind = LoggedStep::Kind(i);
    s.from = o["from"].toString();
    s.to = o["to"].toString();
    for (const QJsonValue &pair : o["names"].toArray())
        s.names << qMakePair(pair.toArray().at(0).toString(), pair.toArray().at(1).toString());
    const auto take = [&o](const char *key) {
        FileTags::Values values;
        const QJsonObject tags = o[QLatin1String(key)].toObject();
        for (auto it = tags.begin(); it != tags.end(); ++it) {
            QStringList list;
            for (const QJsonValue &value : it.value().toArray())
                list << value.toString();
            values.insert(it.key(), list);
        }
        return values;
    };
    s.tags = take("tags");
    s.written = take("written");
    s.size = o["size"].toInteger(-1);
    s.modified = QDateTime::fromString(o["modified"].toString(), Qt::ISODateWithMs);
    return s;
}

// What the file says now in those fields; nothing if it can't be read.
FileTags::Values saysNow(const QString &path, LoggedStep::Kind kind, const QStringList &fields) {
    FileTags::Values all, some;
    if (kind == LoggedStep::Kind::Noted) {
        const FileNotes notes = FileNotes::read(path);
        if (!notes.sure)
            return {};
        all = {{"labels", notes.labels}, {"comment", notes.comment.isEmpty() ? QStringList() : QStringList{notes.comment}}};
    } else {
        QString error;
        all = FileTags::read(path, &error);
        if (!error.isEmpty())
            return {};
    }
    for (const QString &field : fields)
        some.insert(field, all.value(field));
    return some;
}

bool exists(const QString &path) {
    const QFileInfo info(path);
    return info.exists() || info.isSymLink();
}

// Moves `from` to `to`, across drives too.
bool moveItem(const QString &from, const QString &to, QString *error) {
    QDir().mkpath(QFileInfo(to).path());
    if (std::rename(QFile::encodeName(from).constData(), QFile::encodeName(to).constData()) == 0)
        return true;
    if (errno != EXDEV) {
        *error = tr("Couldn't move %1 back: %2").arg(shortPath(from), QString::fromLocal8Bit(std::strerror(errno)));
        return false;
    }
    // Another drive: copied there, then removed here, under the name it
    // had; the same name is free, as was checked.
    FileOperation op(FileOperation::Kind::Move, {from}, QFileInfo(to).path());
    op.setUnattended(true);
    op.run();
    const QString landed = QFileInfo(to).path() + '/' + QFileInfo(from).fileName();
    if (!op.errors().isEmpty() || !exists(landed)) {
        *error = op.errors().value(0, tr("Couldn't move %1 back.").arg(shortPath(from)));
        return false;
    }
    if (landed != to && std::rename(QFile::encodeName(landed).constData(), QFile::encodeName(to).constData()) != 0) {
        *error = tr("Couldn't give %1 its name back.").arg(shortPath(to));
        return false;
    }
    return true;
}

} // namespace

// --- Steps -----------------------------------------------------------------

LoggedStep LoggedStep::moved(const QString &from, const QString &to) {
    LoggedStep s;
    s.kind = Kind::Moved;
    s.from = from;
    s.to = to;
    return s;
}

LoggedStep LoggedStep::created(const QString &path) {
    LoggedStep s;
    s.kind = Kind::Created;
    s.to = path;
    const QFileInfo info(path);
    if (info.isFile() && !info.isSymLink()) {
        s.size = info.size();
        s.modified = info.lastModified();
    }
    return s;
}

LoggedStep LoggedStep::trashed(const QString &from, const QString &inTrash) {
    LoggedStep s;
    s.kind = Kind::Trashed;
    s.from = from;
    s.to = inTrash;
    return s;
}

QList<LoggedStep> LoggedStep::renamedIn(const QString &folder, const QList<QPair<QString, QString>> &names) {
    QList<LoggedStep> steps;
    QString last;
    for (const auto &[from, to] : names) {
        const QString in = from.left(from.lastIndexOf('/') + 1);
        if (steps.isEmpty() || in != last)
            steps << renamed(in.isEmpty() ? folder : folder + '/' + in.chopped(1), {});
        last = in;
        steps.last().names << qMakePair(from.mid(in.size()), to.mid(in.size()));
    }
    return steps;
}

LoggedStep LoggedStep::renamed(const QString &folder, const QList<QPair<QString, QString>> &names) {
    LoggedStep s;
    s.kind = Kind::Renamed;
    s.from = folder;
    s.names = names;
    return s;
}

LoggedStep LoggedStep::tagged(const QString &path, const FileTags::Values &before) {
    LoggedStep s;
    s.kind = Kind::Tagged;
    s.from = path;
    s.tags = before;
    s.written = saysNow(path, s.kind, before.keys());
    return s;
}

LoggedStep LoggedStep::noted(const QString &path, const FileTags::Values &before) {
    LoggedStep s;
    s.kind = Kind::Noted;
    s.from = path;
    s.tags = before;
    s.written = saysNow(path, s.kind, before.keys());
    return s;
}

LoggedStep LoggedStep::replaced(const QString &path) {
    LoggedStep s;
    s.kind = Kind::Replaced;
    s.from = path;
    return s;
}

LoggedStep LoggedStep::deleted(const QString &path) {
    LoggedStep s;
    s.kind = Kind::Deleted;
    s.from = path;
    return s;
}

QString LoggedStep::text() const {
    switch (kind) {
    case Kind::Moved:
        return tr("Moved %1 to %2").arg(shortPath(from), shortPath(to));
    case Kind::Created:
        return tr("Made %1").arg(shortPath(to));
    case Kind::Trashed:
        return tr("Moved %1 to the trash").arg(shortPath(from));
    case Kind::Renamed: {
        QStringList parts;
        for (const auto &[a, b] : names)
            parts << tr("%1 to %2").arg(a, b);
        return tr("Renamed in %1: %2").arg(shortPath(from), parts.join(QStringLiteral(", ")));
    }
    case Kind::Tagged: {
        QStringList fields;
        for (auto it = tags.cbegin(); it != tags.cend(); ++it)
            fields << FileTags::title(it.key());
        return tr("Changed in %1: %2").arg(shortPath(from), fields.join(QStringLiteral(", ")));
    }
    case Kind::Noted:
        return tags.contains("comment") ? tr("Changed the comment of %1").arg(shortPath(from))
                                        : tr("Changed the labels of %1").arg(shortPath(from));
    case Kind::Replaced:
        return tr("Wrote over %1").arg(shortPath(from));
    case Kind::Deleted:
        return tr("Deleted %1 for good").arg(shortPath(from));
    }
    return {};
}

bool LoggedOperation::canBeUndone() const {
    // Written over counts: undoing it says what couldn't come back.
    return std::any_of(steps.cbegin(), steps.cend(), [](const LoggedStep &s) {
        return s.canBeUndone() || s.kind == LoggedStep::Kind::Replaced;
    });
}

// --- Turning steps round (FCMD-15) ----------------------------------------

void OperationLog::invert(const QList<LoggedStep> &steps, QList<LoggedStep> *inverse, QStringList *problems) {
    for (auto it = steps.crbegin(); it != steps.crend(); ++it) {
        const LoggedStep &s = *it;
        QString error;
        if (!s.written.isEmpty() && exists(s.from) && saysNow(s.from, s.kind, s.written.keys()) != s.written) {
            *problems << tr("%1 has changed since, so it was left.").arg(shortPath(s.from));
            continue;
        }
        switch (s.kind) {
        case LoggedStep::Kind::Moved:
            if (!exists(s.to)) {
                *problems << tr("%1 is no longer there.").arg(shortPath(s.to));
            } else if (exists(s.from)) {
                *problems << tr("%1 is there again, so %2 wasn't moved back.").arg(shortPath(s.from), shortPath(s.to));
            } else if (moveItem(s.to, s.from, &error)) {
                inverse->append(LoggedStep::moved(s.to, s.from));
            } else {
                *problems << error;
            }
            break;
        case LoggedStep::Kind::Created: {
            const QFileInfo info(s.to);
            if (!exists(s.to))
                break;
            // Changed since it was made: it's someone's work now.
            if (s.size >= 0 && (info.size() != s.size || info.lastModified() != s.modified)) {
                *problems << tr("%1 has changed since, so it was left.").arg(shortPath(s.to));
                break;
            }
            if (s.onlyIfEmpty && !QDir(s.to).isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System)) {
                *problems << tr("%1 isn't empty, so it was left.").arg(shortPath(s.to));
                break;
            }
            QString inTrash;
            if (QFile::moveToTrash(s.to, &inTrash)) {
                inverse->append(LoggedStep::trashed(s.to, inTrash));
                inverse->last().onlyIfEmpty = s.onlyIfEmpty;
            } else
                *problems << tr("Couldn't move %1 to the trash.").arg(shortPath(s.to));
            break;
        }
        case LoggedStep::Kind::Trashed: {
            Trash::Item item;
            item.file = s.to;
            const QString trash = QFileInfo(QFileInfo(s.to).path()).path();
            item.info = trash + "/info/" + QFileInfo(s.to).fileName() + ".trashinfo";
            item.originalPath = s.from;
            item.isDir = QFileInfo(s.to).isDir();
            if (!exists(s.to)) {
                *problems << tr("%1 is no longer in the trash.").arg(shortPath(s.from));
                break;
            }
            QString restoredTo;
            if (Trash::restore(item, &restoredTo, &error)) {
                inverse->append(LoggedStep::created(restoredTo));
                inverse->last().onlyIfEmpty = s.onlyIfEmpty;
            } else
                *problems << error;
            break;
        }
        case LoggedStep::Kind::Renamed: {
            QList<BatchRename::Item> items;
            QList<QPair<QString, QString>> back;
            for (const auto &[from, to] : s.names) {
                BatchRename::Item item;
                item.oldName = to;
                item.newName = from;
                item.matched = true;
                items << item;
            }
            *problems << BatchRename::perform(s.from, items, nullptr, &back);
            // Those that did go back can be done again.
            if (!back.isEmpty())
                inverse->append(LoggedStep::renamed(s.from, back));
            break;
        }
        case LoggedStep::Kind::Tagged: {
            QString error;
            FileTags::Values before;
            if (FileTags::write(s.from, s.tags, &error, &before))
                inverse->append(LoggedStep::tagged(s.from, before));
            else
                *problems << error;
            break;
        }
        case LoggedStep::Kind::Noted: {
            QString error;
            FileTags::Values before;
            const bool done = FileNotes::write(s.from, s.tags, &error, &before);
            if (!before.isEmpty())
                inverse->append(LoggedStep::noted(s.from, before));
            if (!done)
                *problems << error;
            break;
        }
        case LoggedStep::Kind::Replaced:
            *problems << tr("%1 was written over, so what was there before can't come back.").arg(shortPath(s.from));
            break;
        case LoggedStep::Kind::Deleted:
            *problems << tr("%1 was deleted for good, so it can't come back.").arg(shortPath(s.from));
            break;
        }
    }
}

// --- The log ---------------------------------------------------------------

OperationLog *OperationLog::instance() {
    static OperationLog *log = new OperationLog(qApp);
    return log;
}

OperationLog::OperationLog(QObject *parent) : QObject(parent) {
    load();
}

void OperationLog::setFile(const QString &path) {
    s_file = path;
    instance()->m_entries.clear();
    instance()->load();
    emit instance()->changed();
}

QString OperationLog::file() {
    if (!s_file.isEmpty())
        return s_file;
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/cargohatch/operations.json";
}

QString OperationLog::nameOf(const QString &path) {
    const QString name = QFileInfo(QDir::cleanPath(path)).fileName();
    return name.isEmpty() ? shortPath(QDir::cleanPath(path)) : name;
}

void OperationLog::setLimit(int entries) {
    m_limit = qMax(10, entries);
    if (m_entries.size() > m_limit) {
        m_entries.remove(0, m_entries.size() - m_limit);
        save();
        emit changed();
    }
}

void OperationLog::load() {
    const std::optional<QByteArray> bytes = BackgroundSave::read(file());
    if (!bytes)
        return;
    for (const QJsonValue &v : QJsonDocument::fromJson(*bytes).array()) {
        const QJsonObject o = v.toObject();
        LoggedOperation op;
        op.id = m_nextId++;
        op.when = QDateTime::fromString(o["when"].toString(), Qt::ISODateWithMs);
        op.title = o["title"].toString();
        op.what = o["what"].toString();
        for (const QJsonValue &s : o["steps"].toArray())
            op.steps << stepFromJson(s.toObject());
        for (const QJsonValue &p : o["problems"].toArray())
            op.problems << p.toString();
        op.stopped = o["stopped"].toBool();
        op.undone = o["undone"].toBool();
        m_entries << op;
    }
}

void OperationLog::save() {
    QJsonArray list;
    for (const LoggedOperation &op : std::as_const(m_entries)) {
        QJsonArray steps, problems;
        for (const LoggedStep &s : op.steps)
            steps.append(toJson(s));
        for (const QString &p : op.problems)
            problems.append(p);
        QJsonObject o{{"when", op.when.toString(Qt::ISODateWithMs)}, {"title", op.title}, {"steps", steps}};
        if (!op.what.isEmpty())
            o["what"] = op.what;
        if (!problems.isEmpty())
            o["problems"] = problems;
        if (op.stopped)
            o["stopped"] = true;
        if (op.undone)
            o["undone"] = true;
        list.append(o);
    }
    BackgroundSave::write(file(), QJsonDocument(list).toJson(QJsonDocument::Compact));
}

void OperationLog::record(const QString &title, const QList<LoggedStep> &steps, const QStringList &problems,
                          bool stopped, const QString &what) {
    if (!m_enabled || (steps.isEmpty() && problems.isEmpty()))
        return;
    // What was undone can't be redone once something new has happened.
    for (LoggedOperation &op : m_entries)
        if (op.undone)
            op.thisRun = false;
    LoggedOperation op;
    op.id = m_nextId++;
    op.when = QDateTime::currentDateTime();
    op.title = title;
    op.what = what;
    op.steps = steps;
    op.problems = problems;
    op.stopped = stopped;
    op.thisRun = true;
    m_entries << op;
    if (m_entries.size() > m_limit)
        m_entries.remove(0, m_entries.size() - m_limit);
    save();
    emit changed();
}

void OperationLog::clear() {
    m_entries.clear();
    save();
    emit changed();
}

const LoggedOperation *OperationLog::nextUndo() const {
    for (auto it = m_entries.crbegin(); it != m_entries.crend(); ++it)
        if (it->thisRun && !it->undone && it->didSomething())
            return &*it;
    return nullptr;
}

const LoggedOperation *OperationLog::nextRedo() const {
    // The undone ones of this run are the latest; the first of them was
    // undone last.
    const LoggedOperation *found = nullptr;
    for (auto it = m_entries.crbegin(); it != m_entries.crend(); ++it) {
        // Operations that failed outright did nothing, so don't count.
        if (!it->thisRun || !it->didSomething())
            continue;
        if (!it->undone)
            break;
        found = &*it;
    }
    return found;
}

LoggedOperation *OperationLog::find(qint64 id) {
    for (LoggedOperation &op : m_entries)
        if (op.id == id)
            return &op;
    return nullptr;
}

void OperationLog::turned(qint64 id, const QList<LoggedStep> &inverse, bool undone) {
    LoggedOperation *op = find(id);
    if (!op)
        return;
    op->steps = inverse;
    op->undone = undone;
    save();
    emit changed();
}
