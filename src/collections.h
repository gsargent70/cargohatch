#pragma once

#include <QString>
#include <QStringList>

// COLL-01: collections, lists of files and folders from anywhere, kept by
// name. Each is a folder of symbolic links under the data folder
// (~/.local/share/cargohatch/collections), so it opens in a tab like any
// folder, and its sub-folders are sub-collections. What happens to a
// member happens to the file it stands for, except that deleting one only
// takes it out of the collection.
namespace Collections {

// The folder holding them; it's made when first wanted.
QString root();
// For tests: another folder to keep them in; empty for the usual one.
void setRoot(const QString &folder);

// Whether `path` is the root, a collection or anything in one.
bool isInside(const QString &path);
// Whether `path` is a member: a link straight inside a collection.
bool isMember(const QString &path);

// The collections, by name, in order.
QStringList names();
// The folder of the collection `name`; "Trips/2024" names a
// sub-collection.
QString folderOf(const QString &name);
// Makes it if need be; false, saying why, if it can't be made.
bool create(const QString &name, QString *error = nullptr);

// Adds `paths` to the collection folder `folder`, each as a link named
// after it (with a free name if that's taken by another). Items already
// in it are left as they are, and members of other collections stand for
// what they point to. The links made.
QStringList add(const QString &folder, const QStringList &paths, QString *error = nullptr);
// Empties the collection folder `folder` and fills it with `paths`.
QStringList fill(const QString &folder, const QStringList &paths, QString *error = nullptr);
// Takes members, and sub-collections with everything in them, out of
// their collections; the files they stand for stay where they are. The
// number taken out.
int remove(const QStringList &paths, QString *error = nullptr);
// What each path stands for: a member's file or folder, anything else
// itself.
QStringList resolve(const QStringList &paths);
// Takes out the members of the collection folder `folder` whose files
// have gone; how many.
int prune(const QString &folder);

// The collection Find's results go into (FIND-04).
QString findResults();

} // namespace Collections
