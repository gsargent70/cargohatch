#include "filefacts.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QMediaMetaData>
#include <QMediaPlayer>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>
#include <QtEndian>

std::atomic<bool> MediaWork::stopping{false};

QThreadPool *MediaWork::pool() {
    static QThreadPool *const pool = [] {
        auto *p = new QThreadPool;
        p->setMaxThreadCount(2);
        qAddPostRoutine([] {
            stopping = true;
            MediaWork::pool()->clear();
            MediaWork::pool()->waitForDone(2000);
        });
        return p;
    }();
    return pool;
}

namespace {

constexpr int kMostWaitMs = 5000;

FileFacts readMedia(const QString &path) {
    FileFacts facts;
    QMediaPlayer player;
    QEventLoop loop;
    QObject::connect(&player, &QMediaPlayer::mediaStatusChanged, &loop, [&loop](QMediaPlayer::MediaStatus status) {
        if (status == QMediaPlayer::LoadedMedia || status == QMediaPlayer::InvalidMedia)
            loop.quit();
    });
    QObject::connect(&player, &QMediaPlayer::errorOccurred, &loop, &QEventLoop::quit);
    QTimer stop;
    QObject::connect(&stop, &QTimer::timeout, &loop, [&loop] {
        if (MediaWork::stopping)
            loop.quit();
    });
    stop.start(50);
    QTimer::singleShot(kMostWaitMs, &loop, &QEventLoop::quit);
    player.setSource(QUrl::fromLocalFile(path));
    if (player.mediaStatus() == QMediaPlayer::LoadingMedia)
        loop.exec();
    if (player.mediaStatus() != QMediaPlayer::LoadedMedia && player.mediaStatus() != QMediaPlayer::BufferedMedia)
        return facts;
    const QMediaMetaData tags = player.metaData();
    facts.dimensions = tags.value(QMediaMetaData::Resolution).toSize();
    if (player.duration() > 0)
        facts.lengthMs = player.duration();
    facts.title = tags.stringValue(QMediaMetaData::Title);
    for (const auto key : {QMediaMetaData::ContributingArtist, QMediaMetaData::AlbumArtist, QMediaMetaData::Author})
        if (facts.artist.isEmpty())
            facts.artist = tags.stringValue(key);
    facts.album = tags.stringValue(QMediaMetaData::AlbumTitle);
    const int track = tags.value(QMediaMetaData::TrackNumber).toInt();
    if (track > 0)
        facts.track = QString::number(track);
    facts.genre = tags.stringValue(QMediaMetaData::Genre);
    return facts;
}

} // namespace

bool FileFacts::isEmpty() const {
    return !dimensions.isValid() && lengthMs < 0 && title.isEmpty() && artist.isEmpty() && album.isEmpty() &&
           track.isEmpty() && genre.isEmpty();
}

QString FileFacts::lengthText(qint64 ms) {
    if (ms < 0)
        return {};
    const qint64 seconds = (ms + 500) / 1000;
    const qint64 hours = seconds / 3600;
    const QString tail = QStringLiteral("%1:%2")
                             .arg(seconds / 60 % 60, hours > 0 ? 2 : 1, 10, QLatin1Char('0'))
                             .arg(seconds % 60, 2, 10, QLatin1Char('0'));
    return hours > 0 ? QStringLiteral("%1:%2").arg(hours).arg(tail) : tail;
}

QString FileFacts::text(const QString &field) const {
    if (field == QLatin1String("dimensions"))
        return dimensions.isValid() && !dimensions.isEmpty()
                   ? QStringLiteral("%1 × %2").arg(dimensions.width()).arg(dimensions.height())
                   : QString();
    if (field == QLatin1String("length"))
        return lengthText(lengthMs);
    if (field == QLatin1String("tagTitle"))
        return title;
    if (field == QLatin1String("artist"))
        return artist;
    if (field == QLatin1String("album"))
        return album;
    if (field == QLatin1String("track"))
        return track;
    if (field == QLatin1String("genre"))
        return genre;
    return {};
}

bool FileFacts::canHave(const QString &mimeName) {
    return mimeName.startsWith(QLatin1String("image/")) || mimeName.startsWith(QLatin1String("audio/")) ||
           mimeName.startsWith(QLatin1String("video/"));
}

FileFacts FileFacts::read(const QString &path, const QString &mimeName) {
    FileFacts facts;
    // Not a pipe or a device, which could hang this for good.
    if (!QFileInfo(path).isFile())
        return facts;
    if (mimeName.startsWith(QLatin1String("image/"))) {
        QImageReader reader(path);
        facts.dimensions = reader.size();
        if (reader.transformation() & QImageIOHandler::TransformationRotate90)
            facts.dimensions.transpose();
        return facts;
    }
    if (!canHave(mimeName))
        return facts;
    facts = readMedia(path);
    if (facts.title.isEmpty() && facts.artist.isEmpty() && facts.album.isEmpty()) {
        QFile file(path);
        if (file.open(QIODevice::ReadOnly))
            readOggTags(file.read(128 * 1024), &facts);
    }
    return facts;
}

void FileFacts::readOggTags(const QByteArray &start, FileFacts *facts) {
    if (!start.startsWith("OggS"))
        return;
    // The two kinds of Ogg sound name the packet with the comments differently; what
    // follows is the same: the maker's name, then NAME=value lines, each
    // after its length.
    qsizetype at = start.indexOf(QByteArray("\x03vorbis", 7));
    if (at >= 0) {
        at += 7;
    } else {
        at = start.indexOf("OpusTags");
        if (at < 0)
            return;
        at += 8;
    }
    const auto number = [&start, &at](quint32 *value) {
        if (start.size() - at < 4)
            return false;
        *value = qFromLittleEndian<quint32>(start.constData() + at);
        at += 4;
        return true;
    };
    quint32 length = 0;
    quint32 count = 0;
    if (!number(&length) || qint64(length) > start.size() - at)
        return;
    at += length;
    if (!number(&count))
        return;
    for (quint32 i = 0; i < count && i < 1000; ++i) {
        if (!number(&length) || qint64(length) > start.size() - at)
            return; // past what was read, or into the next page
        const QByteArray line = start.mid(at, length);
        at += length;
        const qsizetype equals = line.indexOf('=');
        if (equals < 1)
            continue;
        const QByteArray name = line.left(equals).toUpper();
        const QString value = QString::fromUtf8(line.mid(equals + 1)).trimmed();
        QString *slot = name == "TITLE"         ? &facts->title
                        : name == "ARTIST"      ? &facts->artist
                        : name == "ALBUM"       ? &facts->album
                        : name == "TRACKNUMBER" ? &facts->track
                        : name == "GENRE"       ? &facts->genre
                                                : nullptr;
        if (slot && slot->isEmpty())
            *slot = value;
    }
}
