#pragma once

#include <QDateTime>
#include <QList>
#include <QMutex>
#include <QObject>
#include <QStringList>

// IDEA-37: unfinished copies a drive's going away left behind. A file is
// written beside its target under a temporary name ("photos.zip.Ab12Cd")
// and renamed over it at the end; when the stick is pulled out or the
// share dropped part way, nothing can remove that temporary file, and it
// is still there, full size, when the drive comes back. Such failures are
// noted here; once the drive is back, check() finds what was left and the
// user is asked whether to remove it.
class LeftBehind : public QObject {
    Q_OBJECT

public:
    struct Leftover {
        QString path;   // The unfinished copy.
        QString target; // What it was going to be.
        qint64 size = 0;
        QDateTime modified;
    };

    static LeftBehind *instance();
    // For tests: the file the notes are kept in; read again from there.
    static void setFile(const QString &path);
    static QString file();

    // A write to `target` failed because its folder went away. Safe from
    // any thread.
    void note(const QString &target, const QDateTime &when = QDateTime::currentDateTime());
    QStringList pending() const;

    // Looks beside each noted target whose folder is back: what's found is
    // sent with found(), and notes with nothing left are forgotten.
    void check();
    // Removes the leftovers given, if they're still as they were found;
    // returns what couldn't be removed. Either way they're forgotten.
    QStringList remove(const QList<Leftover> &leftovers);
    // Kept: never asked about again.
    void keep(const QList<Leftover> &leftovers);

    // The temporary file names written for `target` look like this: its
    // name, a dot and six letters or digits.
    static bool isTemporaryFor(const QString &fileName, const QString &target);
    // How long before the failure the copy may last have been written to
    // (writes still queued in memory are lost with the drive), and after.
    static constexpr qint64 kBeforeSeconds = 10 * 60;
    static constexpr qint64 kAfterSeconds = 5;
    // Notes older than this are dropped unasked.
    static constexpr qint64 kForgetAfterDays = 30;

signals:
    void found(const QList<LeftBehind::Leftover> &leftovers);

private:
    LeftBehind() = default;
    struct Note {
        QString target;
        QDateTime when;
    };
    void load();
    void save();
    void forget(const QList<Leftover> &leftovers);

    mutable QMutex m_mutex;
    QList<Note> m_notes;
    // While found() is being answered, so it isn't asked twice.
    bool m_asking = false;
};
