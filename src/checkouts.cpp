#include "checkouts.h"

#include "archives.h"

#include <QFileInfo>

Checkouts::Checkouts(QObject *parent) : QObject(parent) {
    // The folder for saves that put a new file in place, the file for saves
    // into it.
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, &Checkouts::look);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this,
            [this](const QString &path) { look(QFileInfo(path).absolutePath()); });
}

void Checkouts::add(const QString &copy, const QString &item) {
    const QFileInfo info(copy);
    Item &entry = m_items[copy];
    entry.item = item;
    entry.modified = info.lastModified();
    entry.size = info.size();
    // Its password, if it has one, is needed again to put the file back.
    if (!entry.timer) {
        QString archive;
        if (Archives::split(item, &archive))
            Archives::hold(archive);
        entry.timer = new QTimer(this);
        entry.timer->setSingleShot(true);
        connect(entry.timer, &QTimer::timeout, this, [this, copy] {
            const auto it = m_items.constFind(copy);
            if (it != m_items.cend() && QFileInfo::exists(copy))
                emit changed(copy, it->item);
        });
    }
    if (!m_watcher.directories().contains(info.absolutePath()))
        m_watcher.addPath(info.absolutePath());
    if (!m_watcher.files().contains(copy))
        m_watcher.addPath(copy);
}

void Checkouts::look(const QString &folder) {
    for (auto it = m_items.begin(); it != m_items.end(); ++it) {
        const QFileInfo info(it.key());
        if (info.absolutePath() != folder || !info.exists())
            continue;
        // A file put in place of the old one is watched afresh.
        if (!m_watcher.files().contains(it.key()))
            m_watcher.addPath(it.key());
        if (info.lastModified() == it->modified && info.size() == it->size)
            continue;
        it->modified = info.lastModified();
        it->size = info.size();
        it->timer->start(m_settle);
    }
}

QStringList Checkouts::items() const {
    QStringList list;
    for (auto it = m_items.cbegin(); it != m_items.cend(); ++it)
        if (QFileInfo::exists(it.key()))
            list << it.value().item;
    list.sort();
    return list;
}
