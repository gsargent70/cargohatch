#pragma once

#include <QString>

#include <functional>

class QIODevice;

// The files in a zip that's in a device able to seek, such as a 3MF
// (VWR-23, VWR-25), each read as it's unpacked. Calls `file` with every
// name, without any '/' at its start, until that says false. False when it
// isn't a zip.
namespace ZipDevice {
bool each(QIODevice *device, const std::function<bool(const QString &name, QIODevice *contents)> &file);
}
