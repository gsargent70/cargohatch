#pragma once

#include <QDateTime>
#include <QList>
#include <QObject>
#include <QPair>
#include <QStringList>

#include "filetags.h"

// One thing a file operation did, in a form that can be turned round.
struct LoggedStep {
    enum class Kind {
        // `from` was moved (or renamed) to `to`.
        Moved,
        // `to` was made: a copy, a link, a new folder or file. Its size and
        // date are noted, so it isn't undone once it's been changed.
        Created,
        // `from` went to the trash, where it is now `to`.
        Trashed,
        // Names in the folder `from` were changed, old to new.
        Renamed,
        // The tags in `from` were changed; `tags` is what they were.
        Tagged,
        // The labels or comment of `from` were changed; `tags` is what they
        // were, by "labels" and "comment".
        Noted,
        // `from` was written over, or deleted for good: it can't come back.
        Replaced,
        Deleted,
    };
    Kind kind = Kind::Created;
    QString from, to;
    QList<QPair<QString, QString>> names;
    FileTags::Values tags;
    // What they were changed to, read back: once the file says something
    // else, Undo leaves it. Empty where that isn't known.
    FileTags::Values written;
    qint64 size = -1;
    QDateTime modified;
    // COPY-19: a folder made to move things into: undone only once they're
    // all out of it again.
    bool onlyIfEmpty = false;

    bool canBeUndone() const { return kind != Kind::Replaced && kind != Kind::Deleted; }
    // A line saying what it was.
    QString text() const;

    static LoggedStep moved(const QString &from, const QString &to);
    // Notes the item's size and date as they are now.
    static LoggedStep created(const QString &path);
    static LoggedStep trashed(const QString &from, const QString &inTrash);
    static LoggedStep renamed(const QString &folder, const QList<QPair<QString, QString>> &names);
    // The same for names in sub-folders, in the order they were renamed: a
    // step for each folder, so Undo goes back through them.
    static QList<LoggedStep> renamedIn(const QString &folder, const QList<QPair<QString, QString>> &names);
    // These read the file as it is now, which can take a moment.
    static LoggedStep tagged(const QString &path, const FileTags::Values &before);
    static LoggedStep noted(const QString &path, const FileTags::Values &before);
    static LoggedStep replaced(const QString &path);
    static LoggedStep deleted(const QString &path);
};

// FCMD-16: what file operations did, newest last. FCMD-15: the ones from
// this run of CargoHatch can be undone and redone, in order.
struct LoggedOperation {
    qint64 id = 0;
    QDateTime when;
    // "Copy of 3 Items", fit to follow "Undo ".
    QString title;
    // IDEA-33: what it was done to, for the log: "Copy project to out".
    // Empty in entries from before, which show the title.
    QString what;
    QList<LoggedStep> steps;
    QStringList problems;
    bool stopped = false;
    bool undone = false;
    // Made in this run, so its steps still describe the files.
    bool thisRun = false;

    bool canBeUndone() const;
    // Something was done, so Undo has to deal with it, even if only to say
    // it can't.
    bool didSomething() const { return !steps.isEmpty(); }
};

class OperationLog : public QObject {
    Q_OBJECT

public:
    static OperationLog *instance();
    // How an item is named in the log's lines (IDEA-33): its name, or the
    // folder's path for one without, such as "/".
    static QString nameOf(const QString &path);
    // For tests: the file it's kept in; read again from there.
    static void setFile(const QString &path);
    static QString file();

    // Whether operations are noted at all (on at first), and how many are
    // kept.
    void setEnabled(bool on) { m_enabled = on; }
    bool isEnabled() const { return m_enabled; }
    void setLimit(int entries);
    int limit() const { return m_limit; }

    // Notes an operation; nothing is noted without steps or problems. A new
    // one can't be redone past, so what was undone can't be redone after it.
    void record(const QString &title, const QList<LoggedStep> &steps, const QStringList &problems = {},
                bool stopped = false, const QString &what = {});
    const QList<LoggedOperation> &entries() const { return m_entries; }
    void clear();

    // The operation Undo would undo, and Redo redo; null if none. Undo
    // stops at one it can't undo (a permanent delete) rather than passing
    // it to undo something older by surprise; check canBeUndone().
    const LoggedOperation *nextUndo() const;
    const LoggedOperation *nextRedo() const;

    // Turns steps round, last first: what's done is undone. The steps that
    // would turn it back again go in `inverse`, and what couldn't be done
    // in `problems`. Runs on any thread.
    static void invert(const QList<LoggedStep> &steps, QList<LoggedStep> *inverse, QStringList *problems);
    // After Undo or Redo of `id` has run: notes its new steps (the inverse)
    // and whether it now stands undone.
    void turned(qint64 id, const QList<LoggedStep> &inverse, bool undone);

signals:
    void changed();

private:
    explicit OperationLog(QObject *parent = nullptr);
    void load();
    void save();
    LoggedOperation *find(qint64 id);

    QList<LoggedOperation> m_entries;
    qint64 m_nextId = 1;
    bool m_enabled = true;
    int m_limit = 1000;
};
