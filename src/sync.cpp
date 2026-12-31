#include "sync.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>

#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <map>
#include <unistd.h>

namespace {

QString tr(const char *text) {
    return QCoreApplication::translate("Sync", text);
}

// Dates this close count as the same: FAT drives keep them to two seconds.
constexpr qint64 kSlackMs = 2000;

QList<QRegularExpression> wildcards(const QString &text) {
    QList<QRegularExpression> list;
    for (const QString &part : text.split(';', Qt::SkipEmptyParts)) {
        const QString trimmed = part.trimmed();
        if (trimmed.isEmpty())
            continue;
        QRegularExpression re(QRegularExpression::wildcardToRegularExpression(
            trimmed, QRegularExpression::UnanchoredWildcardConversion));
        re.setPattern(QRegularExpression::anchoredPattern(re.pattern()));
        re.setPatternOptions(QRegularExpression::CaseInsensitiveOption);
        list << re;
    }
    return list;
}

SyncItem::Side sideOf(const QFileInfo &info) {
    SyncItem::Side s;
    s.exists = info.exists() || info.isSymLink();
    // A link is copied as a link, so it's never gone into.
    s.isDir = info.isDir() && !info.isSymLink();
    s.size = s.isDir ? 0 : info.size();
    s.modified = info.lastModified(QTimeZone::UTC);
    return s;
}

// Why what's in a folder can't be told; empty if it can. An empty list says
// the same for a folder with nothing in it as for one that can't be read.
QString whyUnreadable(const QString &folder) {
    const QByteArray path = QFile::encodeName(folder);
    errno = 0;
    if (DIR *dir = ::opendir(path.constData())) {
        // A share that has dropped may only say so now.
        while (::readdir(dir)) {
        }
        const int error = errno;
        ::closedir(dir);
        errno = error;
        // Its items can be named but not looked at without this.
        if (error == 0 && ::access(path.constData(), X_OK) == 0)
            return {};
    }
    return tr("Couldn't read %1: %2").arg(folder, QString::fromLocal8Bit(std::strerror(errno)));
}

} // namespace

QString SyncQuery::error() const {
    if (left.isEmpty() || right.isEmpty())
        return tr("Choose the two folders to bring into line.");
    if (!QFileInfo(left).isDir())
        return tr("There's no folder %1.").arg(left);
    if (!QFileInfo(right).isDir())
        return tr("There's no folder %1.").arg(right);
    const QString l = QFileInfo(left).canonicalFilePath(), r = QFileInfo(right).canonicalFilePath();
    if (l == r)
        return tr("The two folders are the same folder.");
    if (l.startsWith(r + '/') || r.startsWith(l + '/'))
        return tr("One folder is inside the other.");
    return {};
}

void SyncQuery::save(QSettings &s) const {
    s.setValue("left", left);
    s.setValue("right", right);
    s.setValue("direction", int(direction));
    s.setValue("byContents", byContents);
    s.setValue("subfolders", subfolders);
    s.setValue("hidden", hidden);
    s.setValue("deleteExtras", deleteExtras);
    s.setValue("ignoreHour", ignoreHour);
    s.setValue("exclude", exclude);
}

SyncQuery SyncQuery::load(QSettings &s) {
    SyncQuery q;
    q.left = s.value("left").toString();
    q.right = s.value("right").toString();
    q.direction = Direction(qBound(0, s.value("direction", 0).toInt(), 2));
    q.byContents = s.value("byContents", false).toBool();
    q.subfolders = s.value("subfolders", true).toBool();
    q.hidden = s.value("hidden", false).toBool();
    q.deleteExtras = s.value("deleteExtras", false).toBool();
    q.ignoreHour = s.value("ignoreHour", false).toBool();
    q.exclude = s.value("exclude").toString();
    return q;
}

bool Sync::sameContents(const QString &a, const QString &b, const std::atomic<bool> &stop) {
    QFile fa(a), fb(b);
    if (!fa.open(QIODevice::ReadOnly) || !fb.open(QIODevice::ReadOnly))
        return false;
    if (fa.size() != fb.size())
        return false;
    while (!stop) {
        const QByteArray da = fa.read(1 << 20), db = fb.read(1 << 20);
        if (da != db)
            return false;
        if (da.isEmpty())
            return true;
    }
    return false;
}

QList<SyncItem> Sync::compare(const SyncQuery &query, const std::atomic<bool> &stop, int *same,
                              std::atomic<int> *files) {
    if (same)
        *same = 0;
    if (!query.error().isEmpty())
        return {};
    const QList<QRegularExpression> excluded = wildcards(query.exclude);
    auto skipped = [&](const QString &name) {
        if (!query.hidden && name.startsWith('.'))
            return true;
        for (const QRegularExpression &re : excluded)
            if (re.match(name).hasMatch())
                return true;
        return false;
    };
    const bool toRight = query.direction != SyncQuery::Direction::ToLeft;
    const bool toLeft = query.direction != SyncQuery::Direction::ToRight;
    const bool oneWay = query.direction != SyncQuery::Direction::BothWays;
    QList<SyncItem> items;

    std::function<void(const QString &)> walk = [&](const QString &relative) {
        if (stop)
            return;
        const QString lFolder = relative.isEmpty() ? query.left : query.left + '/' + relative;
        const QString rFolder = relative.isEmpty() ? query.right : query.right + '/' + relative;
        const auto filters = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System;
        std::map<QString, std::pair<QFileInfo, QFileInfo>> names;
        for (const QFileInfo &info : QDir(lFolder).entryInfoList(filters))
            if (!skipped(info.fileName()))
                names[info.fileName()].first = info;
        for (const QFileInfo &info : QDir(rFolder).entryInfoList(filters))
            if (!skipped(info.fileName()))
                names[info.fileName()].second = info;
        // Asked after listing, so a drive that went away meanwhile counts. What
        // one side doesn't have isn't known then, so nothing is planned here.
        QString why = whyUnreadable(lFolder);
        if (why.isEmpty())
            why = whyUnreadable(rFolder);
        if (!why.isEmpty()) {
            SyncItem item;
            item.path = relative.isEmpty() ? QStringLiteral(".") : relative;
            item.isDir = true;
            item.left.exists = item.left.isDir = item.right.exists = item.right.isDir = true;
            item.why = why;
            items << item;
            return;
        }
        QStringList below;
        for (const auto &[name, pair] : names) {
            if (stop)
                return;
            SyncItem item;
            item.path = relative.isEmpty() ? name : relative + '/' + name;
            item.left = pair.first.filePath().isEmpty() ? SyncItem::Side() : sideOf(pair.first);
            item.right = pair.second.filePath().isEmpty() ? SyncItem::Side() : sideOf(pair.second);
            const SyncItem::Side &l = item.left, &r = item.right;
            item.isDir = l.exists ? l.isDir : r.isDir;
            if (item.isDir && !query.subfolders)
                continue;
            if (files)
                ++*files;
            if (l.exists != r.exists) {
                // On one side only: copied across, or an extra.
                const bool onLeft = l.exists;
                if (onLeft ? toRight : toLeft)
                    item.action = onLeft ? SyncItem::Action::CopyRight : SyncItem::Action::CopyLeft;
                else if (oneWay && query.deleteExtras)
                    item.action = onLeft ? SyncItem::Action::DeleteLeft : SyncItem::Action::DeleteRight;
                else
                    continue;
                items << item;
                continue;
            }
            if (l.isDir && r.isDir) {
                below << item.path;
                continue;
            }
            if (l.isDir != r.isDir) {
                item.why = tr("A folder on one side, a file on the other");
                items << item;
                continue;
            }
            const qint64 apart = l.modified.msecsTo(r.modified);
            auto near = [&](qint64 ms) {
                return qAbs(ms) <= kSlackMs || (query.ignoreHour && qAbs(qAbs(ms) - 3600000) <= kSlackMs);
            };
            bool differ = l.size != r.size;
            if (!differ)
                differ = query.byContents ? !sameContents(lFolder + '/' + name, rFolder + '/' + name, stop)
                                          : !near(apart);
            if (!differ) {
                if (same)
                    ++*same;
                continue;
            }
            // Which is newer; dates the same (or an hour out) say nothing.
            const int newer = near(apart) ? 0 : apart < 0 ? -1 : 1; // -1 left, 1 right
            if (query.direction == SyncQuery::Direction::ToRight) {
                item.action = newer == 1 ? SyncItem::Action::Conflict : SyncItem::Action::CopyRight;
                if (newer == 1)
                    item.why = tr("The right one is newer");
            } else if (query.direction == SyncQuery::Direction::ToLeft) {
                item.action = newer == -1 ? SyncItem::Action::Conflict : SyncItem::Action::CopyLeft;
                if (newer == -1)
                    item.why = tr("The left one is newer");
            } else if (newer == 0) {
                item.why = tr("Different, but from the same time");
            } else {
                item.action = newer < 0 ? SyncItem::Action::CopyRight : SyncItem::Action::CopyLeft;
            }
            items << item;
        }
        for (const QString &sub : std::as_const(below))
            walk(sub);
    };
    walk({});
    return stop ? QList<SyncItem>() : items;
}

QList<SyncItem> Sync::compareAll(const SyncQuery &query, int *same) {
    const std::atomic<bool> stop{false};
    return compare(query, stop, same);
}

struct Sync::State {
    std::atomic<bool> stop{false};
    std::atomic<bool> done{false};
    std::atomic<int> files{0};
    QList<SyncItem> items;
    int same = 0;
};

Sync::Sync(QObject *parent) : QObject(parent), m_timer(new QTimer(this)) {
    m_timer->setInterval(100);
    connect(m_timer, &QTimer::timeout, this, &Sync::poll);
}

Sync::~Sync() {
    if (m_state)
        m_state->stop = true;
}

void Sync::start(const SyncQuery &query) {
    stop();
    auto state = std::make_shared<State>();
    m_state = state;
    (void)QtConcurrent::run([state, query] {
        state->items = compare(query, state->stop, &state->same, &state->files);
        state->done = true;
    });
    m_timer->start();
}

void Sync::stop() {
    if (!m_state)
        return;
    m_state->stop = true;
    m_state.reset();
    m_timer->stop();
    emit finished({}, 0, true);
}

QString Sync::progress() const {
    return m_state ? tr("Comparing… %n items so far", nullptr, m_state->files.load()) : QString();
}

void Sync::poll() {
    if (!m_state || !m_state->done)
        return;
    const QList<SyncItem> items = std::move(m_state->items);
    const int same = m_state->same;
    m_state.reset();
    m_timer->stop();
    emit finished(items, same, false);
}
