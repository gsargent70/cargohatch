#pragma once

#include <QString>
#include <QStringList>

// SORT-05: the order a user dragged a folder's items into, kept in
// CargoHatch's own data folder (not in the folder itself, or on the files),
// one list of names for each folder, by the folder's path.
namespace OwnOrder {

// The names in `folder`'s order, first to last; empty if it has none.
QStringList load(const QString &folder);
// Saves `names` as `folder`'s order; an empty list forgets it.
bool save(const QString &folder, const QStringList &names);

// Where the orders are kept: order.json in the data folder.
QString file();
// For tests: keeps the orders in `path` instead; empty goes back.
void setFile(const QString &path);

// `order` with `moved` taken out and put back together just before
// `before`, or at the end when `before` is empty or one of them.
QStringList moved(QStringList order, const QStringList &moved, const QString &before);

} // namespace OwnOrder
