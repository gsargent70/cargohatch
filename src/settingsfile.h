#pragma once

#include <QString>

#include <memory>

class QSettings;

// The settings file, saved without holding up the window: QSettings writes
// a copy in the runtime folder (in memory, so at once), and the copy goes
// to the real file on BackgroundSave's thread. Saving straight to the real
// file waited for the disk, seconds when it's busy, and the desktop said
// CargoHatch wasn't responding.
namespace SettingsFile {

// Opens the usual settings (~/.config/cargohatch/cargohatch.ini, with
// /etc/xdg/cargohatch/cargohatch.ini giving the starting settings), or
// `chosen` if not empty (CFG-07). Without a runtime folder, the real file
// is used as it is.
std::unique_ptr<QSettings> open(const QString &chosen);
// The real file behind `settings`; its own file if it isn't a copy.
QString path(const QSettings &settings);
// The usual settings file, ~/.config/cargohatch/cargohatch.ini.
QString defaultPath();
// Brings what another program wrote into the real file into the copy, as
// it can be shared (CFG-07). True if there was anything; QSettings::sync()
// then reads it.
bool takeIn(QSettings &settings);
// Writes the last changes, waits until they're in the real file, and
// removes the copy: at the end of the program.
void close(std::unique_ptr<QSettings> settings);

} // namespace SettingsFile
