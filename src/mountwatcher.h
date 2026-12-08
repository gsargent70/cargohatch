#pragma once

#include <QFile>
#include <QObject>
#include <QSet>
#include <QStringList>

#include <memory>

class QSocketNotifier;

// Says when drives go away: a USB stick ejected, a share disconnected,
// anything unmounted (TAB-20). It reads /proc/self/mounts, which the
// kernel flags whenever the mounts change.
class MountWatcher : public QObject {
    Q_OBJECT

public:
    static MountWatcher *instance();

    // The mount points listed in the text of /proc/self/mounts.
    static QSet<QString> mountPoints(const QByteArray &mounts);
    // A field of it, with the octal escapes for spaces and such undone.
    static QString unescape(const QByteArray &field);

    // Compares `mounts` with what was mounted before, sending removed() for
    // what's gone and added() for what's new. Called with the real table as it changes; tests call it
    // with their own.
    void update(const QByteArray &mounts);

signals:
    void removed(const QStringList &mountPoints);
    void added(const QStringList &mountPoints);

private:
    MountWatcher();
    ~MountWatcher() override;

    QFile m_file;
    std::unique_ptr<QSocketNotifier> m_notifier;
    QSet<QString> m_points;
};
