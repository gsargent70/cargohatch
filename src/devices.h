#pragma once

#include <QList>
#include <QObject>
#include <QString>

#include <functional>
#include <optional>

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
// The phones and cameras in `gio mount -li` output, and the network shares
// mounted (NET-14).
QList<Device> parse(const QByteArray &output);

// NET-14: whether `text` is the address of a share gio can mount:
// smb://, sftp://, ftp://, ftps://, dav://, davs://, nfs://, afp://.
bool isRemoteAddress(const QString &text);
// Where a mounted share's files are, found among gvfs's folders by the
// address's kind, server, share and user; empty if it isn't mounted.
QString localPathFor(const QString &uri);

// NET-15: the folder gvfs made for the share or device `path` is on
// ("<gvfs>/smb-share:server=nas,share=photos"), or empty if it isn't on one.
QString rootOf(const QString &path);
// A name for that folder, for tabs, titles and the location bar: gio's own
// ("photos on nas") while it lists the mount, otherwise one made from the
// folder's name.
QString nameOf(const QString &root);
// The name made from a gvfs folder's name alone: "photos on nas" for
// "smb-share:server=nas,share=photos", the server for sftp, ftp and dav,
// the device for phones and cameras. Empty if it isn't one gvfs makes.
QString nameFromFolder(const QString &folderName);
// `path` as shown: under a share, its name and the rest of the path
// ("photos on nas/2024"); otherwise `path` itself.
QString shownPath(const QString &path);

// A question gio asks while connecting: the user, domain or password, or
// a choice (whether to trust a server it doesn't know).
struct Prompt {
    // What gio said before asking ("Enter password for…").
    QString message;
    // "User", "Domain", "Password", "Choice" or another word.
    QString label;
    // The answer offered, from gio's brackets.
    QString preset;
    bool secret = false;
    QStringList choices;
};
// Answers a prompt; nothing cancels the connection.
using Answerer = std::function<std::optional<QString>(const Prompt &)>;

// For tests: the gio program to run, and the folder gvfs mounts in.
void setGioCommand(const QString &program);
void setGvfsFolder(const QString &folder);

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
    // NET-14: mounts the share at `uri`, answering gio's questions with
    // `answer`, then calls `done` with where its files are, or why it
    // couldn't (empty error).
    void connectTo(const QString &uri, QObject *context, Answerer answer,
                   std::function<void(const QString &path, const QString &error)> done);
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
