#pragma once

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QObject>
#include <QStringList>
#include <QTimer>

// FAV-03, FAV-02: the folders visited, when last and how often, for the
// Recent Folders menu and the folders suggested as frequent. Kept apart
// from the settings, in ~/.local/state/cargohatch/folders.json, as it's
// personal and changes all the time (and a shared settings file shouldn't
// carry it).
class FolderHistory : public QObject {
    Q_OBJECT

public:
    struct Visit {
        QString path;
        QDateTime last;
        int count = 0;
    };
    struct Options {
        // FAV-04: off, nothing is recorded (and the menus are empty).
        bool record = true;
        // Folders inside archives.
        bool archives = false;
        // A folder left within a couple of seconds was only passed
        // through, and doesn't count.
        bool skipTransit = true;
    };

    static FolderHistory *instance();
    // For tests: where it's kept, and how long a visit takes to count.
    static void setFile(const QString &path);
    static void setTransitMs(int ms);

    void setOptions(const Options &options);
    const Options &options() const { return m_options; }

    // A tab (`who`) has arrived in `path`.
    void visit(const void *who, const QString &path);
    // Every visit counted so far, most recent first.
    QList<Visit> recent(int max) const;
    // Folders visited at least `minimum` times, most used (and recently)
    // first, leaving out those under any of `exclusions` (TabOptions
    // patterns) and the paths in `skip`.
    QList<Visit> frequent(int max, int minimum, const QStringList &exclusions, const QStringList &skip = {}) const;
    void clear();
    // Writes it now rather than in a moment.
    void save();

signals:
    void changed();

private:
    explicit FolderHistory(QObject *parent = nullptr);
    void load();
    void record(const QString &path);
    void settle();

    Options m_options;
    QList<Visit> m_visits;
    struct Pending {
        QString path;
        qint64 since;
    };
    QHash<const void *, Pending> m_pending;
    QTimer m_settle;
    QTimer m_write;
    QString m_file;
    bool m_loaded = false;
};
