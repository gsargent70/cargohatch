#include "soundplayer.h"

#include <QAudioOutput>
#include <QCloseEvent>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMediaPlayer>
#include <QMimeDatabase>
#include <QSlider>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent>

#include "filefacts.h"
#include "icons.h"
#include "waveform.h"

SoundPlayer::SoundPlayer(QWidget *parent)
    : QWidget(parent, Qt::Dialog),
      m_player(new QMediaPlayer(this)),
      m_audio(new QAudioOutput(this)),
      m_name(new QLabel(this)),
      m_about(new QLabel(this)),
      m_time(new QLabel(this)),
      m_waveform(new WaveformView(this)),
      m_position(new QSlider(Qt::Horizontal, this)),
      m_volume(new QSlider(Qt::Horizontal, this)),
      m_previous(new QToolButton(this)),
      m_play(new QToolButton(this)),
      m_next(new QToolButton(this)) {
    setObjectName("soundPlayer");
    m_player->setAudioOutput(m_audio);
    for (QLabel *label : {m_name, m_about}) {
        label->setTextFormat(Qt::PlainText);
        label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    }
    QFont big = m_name->font();
    big.setBold(true);
    m_name->setFont(big);
    m_about->setForegroundRole(QPalette::PlaceholderText);
    m_waveform->setMinimumHeight(60);
    m_volume->setRange(0, 100);
    m_volume->setValue(100);
    m_volume->setMaximumWidth(110);
    for (QToolButton *button : {m_previous, m_play, m_next})
        button->setAutoRaise(true);

    // Left to right in every language, as the waveform is.
    auto *row = new QWidget(this);
    row->setLayoutDirection(Qt::LeftToRight);
    auto *controls = new QHBoxLayout(row);
    controls->setContentsMargins(0, 0, 0, 0);
    controls->addWidget(m_previous);
    controls->addWidget(m_play);
    controls->addWidget(m_next);
    controls->addWidget(m_position, 1);
    controls->addWidget(m_time);
    controls->addWidget(m_volume);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_name);
    layout->addWidget(m_about);
    layout->addWidget(m_waveform, 1);
    layout->addWidget(row);
    resize(fontMetrics().averageCharWidth() * 70, fontMetrics().height() * 11);
    // Every key comes to the window.
    setFocusPolicy(Qt::StrongFocus);
    for (QWidget *child : findChildren<QWidget *>())
        child->setFocusPolicy(Qt::NoFocus);

    connect(m_previous, &QToolButton::clicked, this, [this] { step(-1); });
    connect(m_next, &QToolButton::clicked, this, [this] { step(1); });
    connect(m_play, &QToolButton::clicked, this, &SoundPlayer::togglePlaying);
    connect(m_volume, &QSlider::valueChanged, this, [this](int percent) {
        // Loudness as it's heard isn't even along the scale.
        m_audio->setVolume(float(QtAudio::convertVolume(percent / 100.0, QtAudio::LogarithmicVolumeScale, QtAudio::LinearVolumeScale)));
        emit volumeChanged(percent);
    });
    connect(m_position, &QSlider::sliderMoved, this, [this](int ms) { m_player->setPosition(ms); });
    connect(m_waveform, &WaveformView::seekRequested, this, [this](double place) {
        m_player->setPosition(qint64(place * m_player->duration()));
        m_waveform->setPlayed(place);
    });
    connect(m_player, &QMediaPlayer::durationChanged, this, [this](qint64 ms) {
        m_position->setRange(0, int(ms));
        updateTime();
    });
    connect(m_player, &QMediaPlayer::positionChanged, this, &SoundPlayer::updateTime);
    connect(m_player, &QMediaPlayer::playbackStateChanged, this, &SoundPlayer::updateButtons);
    connect(m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus status) {
        if (status == QMediaPlayer::EndOfMedia)
            step(1);
    });
    // Dealt with afterwards, as the player is in the middle of the file that
    // failed. A second error from it mustn't be blamed on the next one.
    connect(m_player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error, const QString &why) {
        const QString file = m_player->source().toLocalFile();
        QMetaObject::invokeMethod(this, [this, file, why] { failed(file, why); }, Qt::QueuedConnection);
    });
    showText();
    updateButtons();
}

void SoundPlayer::failed(const QString &file, const QString &why) {
    if (file != path() || file.isEmpty())
        return;
    m_failed.insert(file);
    m_problem = tr("%1 couldn't be played: %2").arg(QFileInfo(file).fileName(), why);
    // On to the next that hasn't failed already.
    for (int next = m_index + 1; next < m_paths.size(); ++next)
        if (!m_failed.contains(m_paths.at(next))) {
            play(next);
            return;
        }
    showText();
    updateButtons();
}

bool SoundPlayer::isSound(const QString &mimeName) {
    // Notes for an instrument, not sound; and lists of files, not files.
    return (mimeName.startsWith(QLatin1String("audio/")) && mimeName != QLatin1String("audio/midi") &&
            !mimeName.endsWith(QLatin1String("mpegurl")) && !mimeName.endsWith(QLatin1String("scpls"))) ||
           mimeName == QLatin1String("application/ogg");
}

void SoundPlayer::open(const QStringList &paths, int index) {
    m_paths = paths;
    m_failed.clear();
    m_problem.clear();
    play(qBound(0, index, qMax(0, int(paths.size()) - 1)));
}

void SoundPlayer::play(int index) {
    if (index < 0 || index >= m_paths.size())
        return;
    m_index = index;
    const QString file = path();
    m_waveform->setPeaks({});
    m_waveform->setPlayed(0);
    m_player->setSource(QUrl::fromLocalFile(file));
    m_player->play();
    showText();
    updateButtons();

    struct Found {
        QList<uchar> peaks;
        FileFacts facts;
    };
    auto *watcher = new QFutureWatcher<Found>(this);
    connect(watcher, &QFutureWatcher<Found>::finished, this, [this, watcher, file] {
        watcher->deleteLater();
        if (file != path())
            return;
        const Found found = watcher->result();
        m_waveform->setPeaks(found.peaks);
        QStringList about{found.facts.title, found.facts.artist, found.facts.album};
        about.removeAll(QString());
        m_about->setProperty("facts", about.join(QStringLiteral(" · ")));
        showText();
    });
    m_about->setProperty("facts", QString());
    watcher->setFuture(QtConcurrent::run(MediaWork::pool(), [file, latest = m_latest, mine = ++*m_latest] {
        // Skipped past while it waited its turn.
        if (*latest != mine)
            return Found{};
        return Found{Waveform::peaks(file), FileFacts::read(file, QMimeDatabase().mimeTypeForFile(file).name())};
    }));
}

bool SoundPlayer::step(int delta) {
    const int to = m_index + delta;
    if (to < 0 || to >= m_paths.size())
        return false;
    m_problem.clear();
    play(to);
    return true;
}

void SoundPlayer::togglePlaying() {
    if (isPlaying())
        m_player->pause();
    else if (!m_paths.isEmpty())
        m_player->play();
}

bool SoundPlayer::isPlaying() const {
    return m_player->playbackState() == QMediaPlayer::PlayingState;
}

void SoundPlayer::setVolume(int percent) {
    m_volume->setValue(qBound(0, percent, 100));
}

int SoundPlayer::volume() const {
    return m_volume->value();
}

QString SoundPlayer::statusText() const {
    return m_about->text();
}

void SoundPlayer::showText() {
    const QString name = QFileInfo(path()).fileName();
    setWindowTitle(name.isEmpty() ? tr("Sound Player") : tr("%1 – Sound Player").arg(name));
    m_name->setText(name);
    QStringList about;
    if (m_paths.size() > 1)
        about << tr("%1 of %2").arg(m_index + 1).arg(m_paths.size());
    if (const QString facts = m_about->property("facts").toString(); !facts.isEmpty())
        about << facts;
    if (!m_problem.isEmpty())
        about << m_problem;
    m_about->setText(about.join(QStringLiteral(" · ")));
    m_about->setToolTip(m_problem);
    m_previous->setToolTip(tr("Previous"));
    m_next->setToolTip(tr("Next"));
    m_volume->setToolTip(tr("Volume"));
    m_volume->setAccessibleName(tr("Volume"));
    m_position->setAccessibleName(tr("Position"));
}

void SoundPlayer::updateButtons() {
    m_play->setIcon(isPlaying() ? Icons::pause(palette()) : Icons::play(palette()));
    m_play->setToolTip(isPlaying() ? tr("Pause") : tr("Play"));
    m_previous->setIcon(Icons::skip(false, palette()));
    m_next->setIcon(Icons::skip(true, palette()));
    m_play->setEnabled(!m_paths.isEmpty());
    m_previous->setEnabled(m_index > 0);
    m_next->setEnabled(m_index + 1 < m_paths.size());
}

void SoundPlayer::updateTime() {
    const qint64 now = m_player->position(), whole = m_player->duration();
    m_time->setText(FileFacts::lengthText(now) + QStringLiteral(" / ") + FileFacts::lengthText(whole));
    if (!m_position->isSliderDown())
        m_position->setValue(int(now));
    if (whole > 0)
        m_waveform->setPlayed(double(now) / double(whole));
}

void SoundPlayer::seekBy(int seconds) {
    m_player->setPosition(qBound(qint64(0), m_player->position() + seconds * 1000, m_player->duration()));
}

void SoundPlayer::keyPressEvent(QKeyEvent *event) {
    const Qt::KeyboardModifiers modifiers = event->modifiers() & ~Qt::KeypadModifier;
    if (modifiers == Qt::ControlModifier && event->key() == Qt::Key_W) {
        close();
        return;
    }
    if (modifiers != Qt::NoModifier)
        return QWidget::keyPressEvent(event);
    switch (event->key()) {
    case Qt::Key_Space:
    case Qt::Key_MediaTogglePlayPause:
        togglePlaying();
        return;
    case Qt::Key_Left:
        seekBy(-5);
        return;
    case Qt::Key_Right:
        seekBy(5);
        return;
    case Qt::Key_PageUp:
    case Qt::Key_MediaPrevious:
        step(-1);
        return;
    case Qt::Key_PageDown:
    case Qt::Key_MediaNext:
        step(1);
        return;
    case Qt::Key_Up:
        setVolume(volume() + 5);
        return;
    case Qt::Key_Down:
        setVolume(volume() - 5);
        return;
    case Qt::Key_Home:
        m_player->setPosition(0);
        return;
    case Qt::Key_Escape:
    case Qt::Key_Q:
        close();
        return;
    default:
        QWidget::keyPressEvent(event);
    }
}

void SoundPlayer::changeEvent(QEvent *event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        showText();
        updateButtons();
    } else if (event->type() == QEvent::PaletteChange) {
        updateButtons();
    }
}

void SoundPlayer::closeEvent(QCloseEvent *event) {
    // Nothing goes on playing out of sight, or holds a file open.
    m_player->stop();
    m_player->setSource(QUrl());
    m_paths.clear();
    m_index = -1;
    m_waveform->setPeaks({});
    QWidget::closeEvent(event);
}
