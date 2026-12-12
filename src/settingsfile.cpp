#include "settingsfile.h"
#include "backgroundsave.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QHash>
#include <QList>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>

#include <cerrno>
#include <csignal>

namespace {

// One copy: where it is, the real file, and what was last sent there.
class Copy : public QObject {
public:
    Copy(const QString &copy, const QString &real) : m_copy(copy), m_real(real) {
        m_send.setSingleShot(true);
        m_send.setInterval(200);
        connect(&m_send, &QTimer::timeout, this, &Copy::send);
        // QSettings puts a new file in place each time, which the watcher
        // on the file loses; the folder's watcher sees it come back.
        auto changed = [this] {
            if (!m_watcher.files().contains(m_copy) && QFileInfo::exists(m_copy))
                m_watcher.addPath(m_copy);
            m_send.start();
        };
        connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, changed);
        connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, changed);
        m_watcher.addPath(QFileInfo(copy).absolutePath());
        if (QFileInfo::exists(copy))
            m_watcher.addPath(copy);
    }

    // Sends the copy to the real file if it changed.
    void send() {
        m_send.stop();
        QFile file(m_copy);
        if (!file.open(QIODevice::ReadOnly))
            return;
        const QByteArray bytes = file.readAll();
        if (mine(bytes))
            return;
        remember(bytes);
        BackgroundSave::write(m_real, bytes);
    }

    bool takeIn() {
        const std::optional<QByteArray> bytes = BackgroundSave::read(m_real);
        if (!bytes || mine(*bytes))
            return false;
        // Someone else's: into the copy, which isn't sent back unchanged.
        remember(*bytes);
        QSaveFile file(m_copy);
        if (!file.open(QIODevice::WriteOnly))
            return false;
        file.write(*bytes);
        return file.commit();
    }

    QString copy() const { return m_copy; }
    QString real() const { return m_real; }

private:
    static QByteArray hash(const QByteArray &bytes) { return QCryptographicHash::hash(bytes, QCryptographicHash::Sha1); }
    // The last few sent or taken in: the real file changing to one of them is
    // this program's own save arriving, not someone else's.
    bool mine(const QByteArray &bytes) const { return m_recent.contains(hash(bytes)); }
    void remember(const QByteArray &bytes) {
        m_recent.prepend(hash(bytes));
        while (m_recent.size() > 16)
            m_recent.removeLast();
    }

    QString m_copy;
    QString m_real;
    QTimer m_send;
    QFileSystemWatcher m_watcher;
    QList<QByteArray> m_recent;
};

QHash<const QSettings *, Copy *> &copies() {
    static QHash<const QSettings *, Copy *> all;
    return all;
}

// Copies left by CargoHatches that ended without tidying up (a crash, a
// power cut) are removed; what was in them reached the real file already.
void tidy(const QString &root) {
    for (const QString &name : QDir(root).entryList({QStringLiteral("settings-*")}, QDir::Dirs)) {
        bool ok = false;
        const int pid = name.mid(9).toInt(&ok);
        if (ok && pid > 0 && ::kill(pid, 0) != 0 && errno == ESRCH)
            QDir(root + '/' + name).removeRecursively();
    }
}

// The usual file, kept once open() has pointed Qt's scheme at the copy.
QString s_default;

} // namespace

namespace SettingsFile {

QString defaultPath() {
    if (!s_default.isEmpty())
        return s_default;
    return QSettings(QSettings::IniFormat, QSettings::UserScope, "cargohatch", "cargohatch").fileName();
}

std::unique_ptr<QSettings> open(const QString &chosen) {
    const QString real = chosen.isEmpty() ? defaultPath() : chosen;
    const QString runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtime.isEmpty() || !QFileInfo(runtime).isDir()) {
        return chosen.isEmpty()
                   ? std::make_unique<QSettings>(QSettings::IniFormat, QSettings::UserScope, "cargohatch", "cargohatch")
                   : std::make_unique<QSettings>(chosen, QSettings::IniFormat);
    }
    const QString root = runtime + QStringLiteral("/cargohatch");
    tidy(root);
    const QString folder = root + QStringLiteral("/settings-") + QString::number(QCoreApplication::applicationPid());
    QDir(folder).removeRecursively();
    // The usual file keeps its place in Qt's scheme, so /etc/xdg still gives
    // the starting settings.
    const QString copy =
        chosen.isEmpty() ? folder + QStringLiteral("/cargohatch/cargohatch.ini") : folder + QStringLiteral("/chosen.ini");
    QDir().mkpath(QFileInfo(copy).absolutePath());
    QFile::setPermissions(root, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    if (QFileInfo::exists(real))
        QFile::copy(real, copy);
    std::unique_ptr<QSettings> settings;
    if (chosen.isEmpty()) {
        s_default = real;
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, folder);
        settings = std::make_unique<QSettings>(QSettings::IniFormat, QSettings::UserScope, "cargohatch", "cargohatch");
    } else {
        settings = std::make_unique<QSettings>(copy, QSettings::IniFormat);
    }
    copies().insert(settings.get(), new Copy(copy, real));
    return settings;
}

QString path(const QSettings &settings) {
    Copy *copy = copies().value(&settings);
    return copy ? copy->real() : settings.fileName();
}

bool takeIn(QSettings &settings) {
    Copy *copy = copies().value(&settings);
    return copy && copy->takeIn();
}

void close(std::unique_ptr<QSettings> settings) {
    if (!settings)
        return;
    Copy *copy = copies().take(settings.get());
    settings->sync();
    settings.reset();
    if (copy) {
        copy->send();
        QDir(QFileInfo(copy->copy()).absolutePath()).removeRecursively();
        // The usual file's copy is a folder further down.
        const QString folder = QFileInfo(QFileInfo(copy->copy()).absolutePath()).absolutePath();
        if (QFileInfo(folder).fileName().startsWith(QLatin1String("settings-")))
            QDir(folder).removeRecursively();
        delete copy;
    }
    BackgroundSave::flush();
}

} // namespace SettingsFile
