#pragma once

#include <QList>
#include <QStringList>

#include "listerstate.h"

class QSettings;

// Named, saved sets the user can come back to: tab groups (TAB-13), the tabs
// of one window, and layouts (LST-19), every window at once. Names can be
// anything the user types; they are encoded for the settings file.
namespace SavedSets {

QStringList tabGroupNames(QSettings &settings);
bool hasTabGroup(QSettings &settings, const QString &name);
void saveTabGroup(QSettings &settings, const QString &name, const ListerState &tabs);
ListerState loadTabGroup(QSettings &settings, const QString &name);
void removeTabGroup(QSettings &settings, const QString &name);

// A set of windows kept under `group`: a layout's, or the windows open
// when the program last ended, or those closed recently (CFG-03, LST-36).
void saveWindows(QSettings &settings, const QString &group, const QList<ListerState> &windows);
QList<ListerState> loadWindows(QSettings &settings, const QString &group);

QStringList layoutNames(QSettings &settings);
bool hasLayout(QSettings &settings, const QString &name);
void saveLayout(QSettings &settings, const QString &name, const QList<ListerState> &windows);
QList<ListerState> loadLayout(QSettings &settings, const QString &name);
void removeLayout(QSettings &settings, const QString &name);
// LST-31: a hidden layout is left out of the Open Layout menu, but can
// still be opened by name, as with --layout.
bool isLayoutHidden(QSettings &settings, const QString &name);
void setLayoutHidden(QSettings &settings, const QString &name, bool hidden);
// The folders a layout is in, from the "/" in its name ("Work/Photos" is
// Photos in Work), and its own name.
QStringList layoutFolders(const QString &name);
QString layoutTitle(const QString &name);

} // namespace SavedSets
