#include "savedsets.h"

#include <QCollator>
#include <QSettings>
#include <QUrl>

namespace SavedSets {
namespace {

// A user's name may hold "/" or other characters settings keys treat
// specially.
QString key(const char *root, const QString &name) {
    return QString("%1/%2").arg(root, QString::fromLatin1(QUrl::toPercentEncoding(name)));
}

QStringList names(QSettings &settings, const char *root) {
    settings.beginGroup(root);
    QStringList list;
    for (const QString &group : settings.childGroups())
        list << QUrl::fromPercentEncoding(group.toLatin1());
    settings.endGroup();
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(list.begin(), list.end(), collator);
    return list;
}

} // namespace

QStringList tabGroupNames(QSettings &settings) {
    return names(settings, "tabGroups");
}

bool hasTabGroup(QSettings &settings, const QString &name) {
    return tabGroupNames(settings).contains(name);
}

void saveTabGroup(QSettings &settings, const QString &name, const ListerState &tabs) {
    settings.remove(key("tabGroups", name));
    tabs.save(settings, key("tabGroups", name), true);
    settings.sync();
}

ListerState loadTabGroup(QSettings &settings, const QString &name) {
    return ListerState::load(settings, key("tabGroups", name));
}

void removeTabGroup(QSettings &settings, const QString &name) {
    settings.remove(key("tabGroups", name));
    settings.sync();
}

QStringList layoutNames(QSettings &settings) {
    return names(settings, "layouts");
}

bool hasLayout(QSettings &settings, const QString &name) {
    return layoutNames(settings).contains(name);
}

void saveWindows(QSettings &settings, const QString &group, const QList<ListerState> &windows) {
    settings.remove(group);
    settings.setValue(group + "/windows", int(windows.size()));
    for (int i = 0; i < windows.size(); ++i)
        windows.at(i).save(settings, QString("%1/window%2").arg(group, QString::number(i)));
    settings.sync();
}

QList<ListerState> loadWindows(QSettings &settings, const QString &group) {
    QList<ListerState> windows;
    const int count = settings.value(group + "/windows", 0).toInt();
    for (int i = 0; i < count; ++i) {
        const ListerState state = ListerState::load(settings, QString("%1/window%2").arg(group, QString::number(i)));
        if (!state.isEmpty())
            windows << state;
    }
    return windows;
}

void saveLayout(QSettings &settings, const QString &name, const QList<ListerState> &windows) {
    const QString group = key("layouts", name);
    // Saving over a layout keeps it hidden if it was.
    const bool hidden = isLayoutHidden(settings, name);
    saveWindows(settings, group, windows);
    if (hidden) {
        settings.setValue(group + "/hidden", true);
        settings.sync();
    }
}

QList<ListerState> loadLayout(QSettings &settings, const QString &name) {
    return loadWindows(settings, key("layouts", name));
}

void removeLayout(QSettings &settings, const QString &name) {
    settings.remove(key("layouts", name));
    settings.sync();
}

bool isLayoutHidden(QSettings &settings, const QString &name) {
    return settings.value(key("layouts", name) + "/hidden", false).toBool();
}

void setLayoutHidden(QSettings &settings, const QString &name, bool hidden) {
    if (!hasLayout(settings, name))
        return;
    if (hidden)
        settings.setValue(key("layouts", name) + "/hidden", true);
    else
        settings.remove(key("layouts", name) + "/hidden");
    settings.sync();
}

QStringList layoutFolders(const QString &name) {
    QStringList parts = name.split('/', Qt::SkipEmptyParts);
    for (QString &part : parts)
        part = part.trimmed();
    parts.removeAll(QString());
    if (!parts.isEmpty())
        parts.removeLast();
    return parts;
}

QString layoutTitle(const QString &name) {
    QStringList parts = name.split('/', Qt::SkipEmptyParts);
    for (QString &part : parts)
        part = part.trimmed();
    parts.removeAll(QString());
    return parts.isEmpty() ? name : parts.last();
}

} // namespace SavedSets
