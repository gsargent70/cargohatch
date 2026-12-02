#include "autostart.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>

namespace Autostart {

namespace {

// Quoted as the desktop entry rules ask, for paths with spaces.
QString quoted(const QString &argument) {
    static const QString special = QStringLiteral(" \t\n\"'\\><~|&;$*?#()`");
    bool plain = !argument.isEmpty();
    for (const QChar c : argument)
        plain = plain && !special.contains(c);
    if (plain)
        return argument;
    QString out = argument;
    out.replace('\\', QStringLiteral("\\\\")).replace('"', QStringLiteral("\\\"")).replace('$', QStringLiteral("\\$"))
        .replace('`', QStringLiteral("\\`"));
    return '"' + out + '"';
}

} // namespace

QString file() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
           QStringLiteral("/autostart/cargohatch.desktop");
}

bool isOn() {
    QFile entry(file());
    if (!entry.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;
    for (const QByteArray &raw : entry.readAll().split('\n')) {
        const QByteArray line = raw.trimmed();
        if (line == "Hidden=true" || line == "X-GNOME-Autostart-enabled=false")
            return false;
    }
    return true;
}

bool setOn(bool on, const QStringList &arguments, QString *error) {
    const QString path = file();
    if (!on) {
        if (!QFile::exists(path) || QFile::remove(path))
            return true;
        if (error)
            *error = QCoreApplication::translate("Autostart", "%1 couldn't be removed.").arg(path);
        return false;
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    QStringList exec{QStringLiteral("cargohatch")};
    for (const QString &argument : arguments)
        exec << quoted(argument);
    QSaveFile entry(path);
    if (entry.open(QIODevice::WriteOnly | QIODevice::Text)) {
        const QString text = QStringLiteral("[Desktop Entry]\n"
                                            "Type=Application\n"
                                            "Name=CargoHatch\n"
                                            "Comment=Open CargoHatch's windows when you log in\n"
                                            "Exec=%1\n"
                                            "Icon=cargohatch\n"
                                            "Terminal=false\n")
                                 .arg(exec.join(' '));
        entry.write(text.toUtf8());
        if (entry.commit())
            return true;
    }
    if (error)
        *error = QCoreApplication::translate("Autostart", "%1 couldn't be written.").arg(path);
    return false;
}

} // namespace Autostart
