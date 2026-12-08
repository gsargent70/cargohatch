#include "mountwatcher.h"

#include <QSocketNotifier>

#include <algorithm>

MountWatcher *MountWatcher::instance() {
    static MountWatcher watcher;
    return &watcher;
}

MountWatcher::MountWatcher() {
    m_file.setFileName("/proc/self/mounts");
    if (!m_file.open(QIODevice::ReadOnly | QIODevice::Unbuffered))
        return;
    m_points = mountPoints(m_file.readAll());
    m_notifier = std::make_unique<QSocketNotifier>(m_file.handle(), QSocketNotifier::Exception);
    connect(m_notifier.get(), &QSocketNotifier::activated, this, [this] {
        // Reading it is what stops the kernel from saying so again.
        m_file.seek(0);
        update(m_file.readAll());
    });
}

MountWatcher::~MountWatcher() = default;

QString MountWatcher::unescape(const QByteArray &field) {
    QByteArray raw;
    for (int i = 0; i < field.size(); ++i) {
        bool octal = false;
        const int code = field.at(i) == '\\' ? field.mid(i + 1, 3).toInt(&octal, 8) : 0;
        if (octal)
            i += 3;
        raw += octal ? char(code) : field.at(i);
    }
    return QFile::decodeName(raw);
}

QSet<QString> MountWatcher::mountPoints(const QByteArray &mounts) {
    QSet<QString> points;
    for (const QByteArray &line : mounts.split('\n')) {
        const QList<QByteArray> fields = line.split(' ');
        if (fields.size() >= 3)
            points.insert(unescape(fields.at(1)));
    }
    return points;
}

void MountWatcher::update(const QByteArray &mounts) {
    const QSet<QString> now = mountPoints(mounts);
    QStringList gone;
    for (const QString &point : std::as_const(m_points))
        if (!now.contains(point) && point != "/")
            gone << point;
    QStringList came;
    for (const QString &point : now)
        if (!m_points.contains(point))
            came << point;
    m_points = now;
    std::sort(gone.begin(), gone.end());
    std::sort(came.begin(), came.end());
    if (!gone.isEmpty())
        emit removed(gone);
    if (!came.isEmpty())
        emit added(came);
}
