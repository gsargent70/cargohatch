#pragma once

#include <QDateTime>
#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QTimer>

// ARC-15: files opened from inside an archive that can be changed, in
// their private copies (ARC-10). When an application saves one, changed()
// asks for it to be put back in the archive. Many editors save by writing
// a new file and renaming it over the old one, so the copy's folder is
// watched as well as the file.
class Checkouts : public QObject {
    Q_OBJECT

public:
    explicit Checkouts(QObject *parent = nullptr);

    // Watches `copy`, the private copy of `item`, a path inside an archive.
    void add(const QString &copy, const QString &item);
    int count() const { return int(m_items.size()); }
    // ARC-18: the archive paths of the files handed out whose copies are
    // still there, which a program may still have open.
    QStringList items() const;
    // How long to wait after the last change before putting it back, as
    // saving can take several writes.
    void setSettleTime(int milliseconds) { m_settle = milliseconds; }

signals:
    void changed(const QString &copy, const QString &item);

private:
    struct Item {
        QString item;
        QDateTime modified;
        qint64 size = -1;
        QTimer *timer = nullptr;
    };
    void look(const QString &folder);

    QFileSystemWatcher m_watcher;
    QHash<QString, Item> m_items;
    int m_settle = 1000;
};
