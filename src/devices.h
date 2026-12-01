#pragma once

#include <QList>
#include <QObject>
#include <QString>

#include <functional>

class QProcess;
class QTimer;

// ARC-09: phones, cameras and music players, reached through gvfs (the
// gvfs-mtp, gvfs-gphoto2 and, for iPhones, gvfs-afc packages). gvfs makes each one a folder under
// /run/user/<id>/gvfs once it's mounted, which any program can read; `gio`
// lists them, mounts them and says when they come and go.
namespace Devices {

struct Device {
    QString name;
    // "mtp://Google_Pixel_7_1234/".
    QString uri;
    // Where its files are once mounted.
    QString path;
    QString icon;
    bool mounted = false;
};

// The folder gvfs puts its mounts in.
QString gvfsFolder();
// The folder a device's files appear in: "mtp://Host/" goes to
// "<gvfs>/mtp:host=Host".
QString pathFor(const QString &uri);
// The phones and cameras in `gio mount -li` output.
QList<Device> parse(const QByteArray &output);

// Keeps the list up to date. One for the whole program.
class Watcher : public QObject {
    Q_OBJECT

public:
    static Watcher *instance();
    QList<Device> devices() const { return m_devices; }
    // The device `path` is on, or one with an empty uri.
    Device deviceFor(const QString &path) const;
    // Mounts the device `path` is on, if it isn't yet, then calls `done`
    // with an empty string, or why it couldn't.
    void ensureMounted(const QString &path, QObject *context, std::function<void(const QString &error)> done);
    // Unmounts the device, so it can be unplugged.
    void eject(const QString &path, QObject *context, std::function<void(const QString &error)> done);
    // For tests: a list, instead of what `gio` says.
    void setDevices(const QList<Device> &devices);

signals:
    void changed();

private:
    explicit Watcher(QObject *parent);
    ~Watcher() override;
    void refresh();
    void run(const QStringList &arguments, QObject *context, std::function<void(const QString &)> done);

    QList<Device> m_devices;
    QProcess *m_monitor = nullptr;
    QTimer *m_settle = nullptr;
    bool m_fixed = false;
};

} // namespace Devices
