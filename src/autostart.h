#pragma once

#include <QString>
#include <QStringList>

// CFG-03: starting CargoHatch when the user logs in, through an entry in
// ~/.config/autostart, which desktops (and Omarchy, through uwsm) run at
// login.
namespace Autostart {

// `argument` quoted as desktop entries' Exec lines need, for paths with spaces.
QString quoted(const QString &argument);
// The entry's path.
QString file();
// Whether CargoHatch's entry is there and not turned off.
bool isOn();
// Writes the entry, starting CargoHatch with `arguments`, or removes it.
bool setOn(bool on, const QStringList &arguments = {}, QString *error = nullptr);

} // namespace Autostart
