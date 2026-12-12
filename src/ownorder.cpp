#include "ownorder.h"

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

QJsonObject readAll() {
    QFile f(OwnOrder::file());
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

} // namespace

QString OwnOrder::file() {
    if (!s_file.isEmpty())
        return s_file;
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/cargohatch/order.json";
}

void OwnOrder::setFile(const QString &path) {
    s_file = path;
}

QStringList OwnOrder::load(const QString &folder) {
    QStringList names;
    for (const QJsonValue &v : readAll().value(QDir::cleanPath(folder)).toArray())
        names << v.toString();
    return names;
}

bool OwnOrder::save(const QString &folder, const QStringList &names) {
    QJsonObject all = readAll();
    const QString key = QDir::cleanPath(folder);
    if (names.isEmpty())
        all.remove(key);
    else
        all.insert(key, QJsonArray::fromStringList(names));
    QDir().mkpath(QFileInfo(file()).path());
    // Written whole, then put in place, so a crash leaves the last one.
    QSaveFile f(file());
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(QJsonDocument(all).toJson(QJsonDocument::Compact));
    return f.commit();
}

QStringList OwnOrder::moved(QStringList order, const QStringList &moved, const QString &before) {
    for (const QString &name : moved)
        order.removeAll(name);
    qsizetype at = before.isEmpty() || moved.contains(before) ? -1 : order.indexOf(before);
    if (at < 0)
        at = order.size();
    for (const QString &name : moved)
        order.insert(at++, name);
    return order;
}
