#include "folderhistory.h"

#include "archives.h"
#include "taboptions.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>

namespace {

QString s_file;
int s_transitMs = 2000;
// Old folders go once there are this many.
constexpr int kKept = 500;

qint64 now() {
    static QElapsedTimer clock;
    if (!clock.isValid())
        clock.start();
    return clock.elapsed();
}

} // namespace

FolderHistory *FolderHistory::instance() {
    static FolderHistory *history = [] {
        auto *h = new FolderHistory(QCoreApplication::instance());
        QObject::connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, h, &FolderHistory::save);
        return h;
    }();
    return history;
}

FolderHistory::FolderHistory(QObject *parent) : QObject(parent) {
    m_settle.setInterval(500);
    connect(&m_settle, &QTimer::timeout, this, &FolderHistory::settle);
    m_write.setSingleShot(true);
    m_write.setInterval(2000);
    connect(&m_write, &QTimer::timeout, this, &FolderHistory::save);
}

void FolderHistory::setFile(const QString &path) {
    s_file = path;
    FolderHistory *h = instance();
    h->m_visits.clear();
    h->m_pending.clear();
    h->m_loaded = false;
}

void FolderHistory::setTransitMs(int ms) {
    s_transitMs = ms;
}

void FolderHistory::load() {
    if (m_loaded)
        return;
    m_loaded = true;
    m_file = !s_file.isEmpty() ? s_file
                               : QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) +
                                     QStringLiteral("/cargohatch/folders.json");
    QFile file(m_file);
    if (!file.open(QIODevice::ReadOnly))
        return;
    for (const QJsonValue &value : QJsonDocument::fromJson(file.readAll()).array()) {
        const QJsonObject o = value.toObject();
        Visit v{o.value("path").toString(), QDateTime::fromString(o.value("last").toString(), Qt::ISODateWithMs),
                o.value("count").toInt()};
        if (!v.path.isEmpty() && v.count > 0)
            m_visits << v;
    }
}

void FolderHistory::save() {
    m_write.stop();
    if (!m_loaded)
        return;
    QJsonArray list;
    for (const Visit &v : std::as_const(m_visits))
        list << QJsonObject{{"path", v.path}, {"last", v.last.toString(Qt::ISODateWithMs)}, {"count", v.count}};
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSaveFile file(m_file);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(list).toJson(QJsonDocument::Compact));
        file.commit();
    }
}

void FolderHistory::setOptions(const Options &options) {
    m_options = options;
    if (!options.record)
        m_pending.clear();
}

void FolderHistory::visit(const void *who, const QString &path) {
    if (!m_options.record || path.isEmpty())
        return;
    if (!m_options.archives && Archives::isInside(path))
        return;
    if (!m_options.skipTransit || s_transitMs <= 0) {
        record(path);
        return;
    }
    // The visit before, if it was short, was passing through.
    m_pending.insert(who, {path, now()});
    if (!m_settle.isActive())
        m_settle.start();
}

void FolderHistory::settle() {
    const qint64 t = now();
    for (auto it = m_pending.begin(); it != m_pending.end();) {
        if (t - it->since >= s_transitMs) {
            record(it->path);
            it = m_pending.erase(it);
        } else {
            ++it;
        }
    }
    if (m_pending.isEmpty())
        m_settle.stop();
}

void FolderHistory::record(const QString &path) {
    load();
    // Each visit is later than the one before, even within a millisecond,
    // so the order stays as they came.
    QDateTime when = QDateTime::currentDateTime();
    for (const Visit &v : std::as_const(m_visits))
        if (v.last >= when)
            when = v.last.addMSecs(1);
    auto it = std::find_if(m_visits.begin(), m_visits.end(), [&](const Visit &v) { return v.path == path; });
    if (it != m_visits.end()) {
        it->last = when;
        ++it->count;
    } else {
        m_visits << Visit{path, when, 1};
    }
    if (m_visits.size() > kKept) {
        std::sort(m_visits.begin(), m_visits.end(), [](const Visit &a, const Visit &b) { return a.last > b.last; });
        m_visits.resize(kKept);
    }
    m_write.start();
    emit changed();
}

QList<FolderHistory::Visit> FolderHistory::recent(int max) const {
    const_cast<FolderHistory *>(this)->load();
    QList<Visit> list = m_visits;
    std::sort(list.begin(), list.end(), [](const Visit &a, const Visit &b) { return a.last > b.last; });
    if (list.size() > max)
        list.resize(qMax(0, max));
    return list;
}

QList<FolderHistory::Visit> FolderHistory::frequent(int max, int minimum, const QStringList &exclusions,
                                                    const QStringList &skip) const {
    const_cast<FolderHistory *>(this)->load();
    QStringList patterns;
    for (const QString &pattern : exclusions)
        if (!pattern.trimmed().isEmpty())
            patterns << TabOptions::expandPattern(pattern);
    QList<Visit> list;
    for (const Visit &v : m_visits) {
        if (v.count < minimum || skip.contains(v.path))
            continue;
        if (std::any_of(patterns.begin(), patterns.end(), [&](const QString &p) { return TabOptions::isUnder(p, v.path); }))
            continue;
        list << v;
    }
    // Often, and lately: a visit counts for less as the weeks go by.
    const QDateTime today = QDateTime::currentDateTime();
    auto score = [&](const Visit &v) { return v.count / (1.0 + v.last.daysTo(today) / 14.0); };
    std::sort(list.begin(), list.end(), [&](const Visit &a, const Visit &b) { return score(a) > score(b); });
    if (list.size() > max)
        list.resize(qMax(0, max));
    return list;
}

void FolderHistory::clear() {
    load();
    m_visits.clear();
    m_pending.clear();
    save();
    emit changed();
}
