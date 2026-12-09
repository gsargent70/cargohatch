#include "appimage.h"

#include "applications.h"
#include "autostart.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace AppImage {

namespace {

QString s_file;
QString s_folder;

// The line that marks an entry CargoHatch wrote, so the user's own, or a
// package's, is never changed.
const char *const kMark = "X-CargoHatch-AppImage=true";

bool isOurs(const QString &path) {
    QFile entry(path);
    return entry.open(QIODevice::ReadOnly) && entry.readAll().contains(kMark);
}

} // namespace

void takeEnvironment() {
    s_file = qEnvironmentVariable("APPIMAGE");
    s_folder = qEnvironmentVariable("APPDIR");
    for (const char *name : {"APPIMAGE", "APPDIR", "ARGV0", "OWD"})
        qunsetenv(name);
}

QString file() {
    return s_file;
}

QString folder() {
    return s_folder;
}

void setForTests(const QString &file, const QString &folder) {
    s_file = file;
    s_folder = folder;
}

QString program() {
    return !s_file.isEmpty() ? s_file : QCoreApplication::applicationFilePath();
}

QString desktopEntryFile() {
    return Applications::userFolder() + QStringLiteral("/cargohatch.desktop");
}

bool installDesktopEntry(QString *error) {
    const QString path = desktopEntryFile();
    // Installed by a package, or by the user: that one is used.
    if (Applications::byId(QStringLiteral("cargohatch.desktop")).isValid() && !isOurs(path))
        return true;
    if (s_file.isEmpty()) {
        if (error)
            *error = QCoreApplication::translate("AppImage", "CargoHatch has no entry in the app launcher.");
        return false;
    }
    // The icon, from the AppImage, into the user's icon theme.
    if (!s_folder.isEmpty())
        for (int size : {16, 32, 48, 64, 128, 256, 512}) {
            const QString sizes = QStringLiteral("%1x%1").arg(size);
            const QString from = s_folder + QStringLiteral("/usr/share/icons/hicolor/%1/apps/cargohatch.png").arg(sizes);
            const QString to = QFileInfo(Applications::userFolder()).absolutePath() +
                               QStringLiteral("/icons/hicolor/%1/apps/cargohatch.png").arg(sizes);
            if (!QFile::exists(from))
                continue;
            QDir().mkpath(QFileInfo(to).absolutePath());
            QFile::remove(to);
            QFile::copy(from, to);
        }
    const QString text = QStringLiteral("[Desktop Entry]\n"
                                        "Type=Application\n"
                                        "Name=CargoHatch\n"
                                        "GenericName=File Manager\n"
                                        "Comment=A power-user file manager\n"
                                        "Exec=%1 %U\n"
                                        "Icon=cargohatch\n"
                                        "Terminal=false\n"
                                        "Categories=System;FileTools;FileManager;\n"
                                        "MimeType=inode/directory;\n"
                                        "StartupWMClass=cargohatch\n"
                                        "%2\n")
                             .arg(Autostart::quoted(s_file), QString::fromLatin1(kMark));
    QFile current(path);
    if (current.open(QIODevice::ReadOnly) && current.readAll() == text.toUtf8())
        return true;
    current.close();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile entry(path);
    if (entry.open(QIODevice::WriteOnly)) {
        entry.write(text.toUtf8());
        if (entry.commit()) {
            Applications::reread();
            return true;
        }
    }
    if (error)
        *error = QCoreApplication::translate("Autostart", "%1 couldn't be written.").arg(path);
    return false;
}

} // namespace AppImage
