#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

// The desktop's trash, as the freedesktop.org trash spec lays it out: the
// home trash in ~/.local/share/Trash, and a .Trash-<uid> (or .Trash/<uid>)
// at the top of other drives. Items go in through QFile::moveToTrash;
// this lists them, puts them back (DEL-06) and empties it (DEL-05).
namespace Trash {

struct Item {
    // Where it is now, in a trash's files folder, and its .trashinfo.
    QString file;
    QString info;
    // Where it was, and when it was put in the trash.
    QString originalPath;
    QDateTime deleted;
    bool isDir = false;
    // Files only; -1 for folders.
    qint64 size = -1;

    QString name() const;
};

// Every trash folder there is, the home one first.
QStringList folders();
// What's in all of them, newest first.
QList<Item> items();
// Puts `item` back where it was, making its folder again if it's gone; if
// the name has been taken since, it comes back as "name (2)". `restoredTo`
// says where it went. False, with `error` set, if it couldn't.
bool restore(const Item &item, QString *restoredTo = nullptr, QString *error = nullptr);
// Deletes `item` for good.
bool remove(const Item &item, QString *error = nullptr);
// Deletes everything in every trash; returns what couldn't be deleted.
QStringList empty();
// How many items there are, quickly, for menus.
int count();

// For tests: the trash folders to use instead.
void setFolders(const QStringList &folders);

} // namespace Trash
