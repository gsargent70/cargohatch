#include "viewerpane.h"

#include "fileicons.h"
#include "findbar.h"
#include "filemodel.h"
#include "imageview.h"
#include "model3d.h"
#include "modelview.h"
#include "slicedfile.h"
#include "listlook.h"
#include "icons.h"
#include "taboptions.h"
#include "waveform.h"

#include <QAudioOutput>
#include <QBuffer>
#include <QEvent>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QScrollBar>
#include <QFontDatabase>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QIcon>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QMediaPlayer>
#include <QMenu>
#include <QMouseEvent>
#include <QMovie>
#include <QPainter>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QSlider>
#include <QStorageInfo>
#include <QStackedWidget>
#include <QTextBlock>
#include <QTextDocument>
#include <QThreadPool>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVideoFrame>
#include <QVideoSink>
#include <QVideoWidget>
#include <QApplication>
#include <QtConcurrent>

#include <algorithm>
#include <cmath>

namespace {

// Loads may wait a long time on a network mount that has gone away. The pool
// is never destroyed, so quitting never waits for them.
QThreadPool *loadPool() {
    static QThreadPool *pool = [] {
        auto *p = new QThreadPool;
        p->setMaxThreadCount(4);
        return p;
    }();
    return pool;
}

QString duration(qint64 ms) {
    const qint64 s = ms / 1000;
    return s >= 3600 ? QString("%1:%2:%3")
                           .arg(s / 3600)
                           .arg((s / 60) % 60, 2, 10, QChar('0'))
                           .arg(s % 60, 2, 10, QChar('0'))
                     : QString("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QChar('0'));
}

} // namespace

ViewerPane::ViewerPane(QWidget *parent)
    : QWidget(parent),
      m_watcher(new QFileSystemWatcher(this)),
      m_changed(new QTimer(this)),
      m_pool(loadPool()),
      m_delay(new QTimer(this)),
      m_title(new QLabel(this)),
      m_previous(new QToolButton(this)),
      m_next(new QToolButton(this)),
      m_fit(new QToolButton(this)),
      m_hexButton(new QToolButton(this)),
      m_wireframe(new QToolButton(this)),
      m_play(new QToolButton(this)),
      m_lock(new QToolButton(this)),
      m_pages(new QStackedWidget(this)),
      m_message(new QLabel(m_pages)),
      m_image(new ImageView(m_pages)),
      m_model(new ModelView(m_pages)),
      m_text(new QPlainTextEdit(m_pages)),
      m_find(new FindBar(this)),
      m_details(new QLabel(this)) {
    setObjectName("viewerPane");
    // Moving through a list with the arrow keys loads only where it stops.
    m_delay->setSingleShot(true);
    m_delay->setInterval(40);
    connect(m_delay, &QTimer::timeout, this, &ViewerPane::startLoad);
    // Saving often comes as a burst of changes; look once they settle.
    m_changed->setSingleShot(true);
    m_changed->setInterval(300);
    connect(m_changed, &QTimer::timeout, this, &ViewerPane::checkFile);
    connect(m_watcher, &QFileSystemWatcher::fileChanged, m_changed, qOverload<>(&QTimer::start));
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, m_changed, qOverload<>(&QTimer::start));

    m_title->setTextFormat(Qt::PlainText);
    m_title->setMinimumWidth(40);
    QFont bold = m_title->font();
    bold.setBold(true);
    m_title->setFont(bold);
    m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

    // For the keyboard to be put here when nothing in it can take it (LST-27).
    setFocusPolicy(Qt::ClickFocus);
    for (QToolButton *button : {m_previous, m_next, m_fit, m_hexButton, m_wireframe, m_play, m_lock}) {
        button->setAutoRaise(true);
        button->setFocusPolicy(Qt::NoFocus);
    }
    m_fit->setCheckable(true);
    m_hexButton->setCheckable(true);
    m_wireframe->setCheckable(true);
    connect(m_wireframe, &QToolButton::toggled, m_model, &ModelView::setWireframe);
    m_lock->setCheckable(true);
    connect(m_previous, &QToolButton::clicked, this, &ViewerPane::previousRequested);
    connect(m_next, &QToolButton::clicked, this, &ViewerPane::nextRequested);
    connect(m_fit, &QToolButton::toggled, this, &ViewerPane::setActualSize);
    connect(m_hexButton, &QToolButton::toggled, this, &ViewerPane::setHex);
    connect(m_lock, &QToolButton::toggled, this, &ViewerPane::setLocked);
    connect(m_play, &QToolButton::clicked, this, [this] {
        if (!m_player)
            return;
        if (m_priming) {
            // Play pressed before the first picture: just keep playing.
            m_priming = false;
            m_audio->setMuted(false);
            updateButtons();
            return;
        }
        if (m_player->playbackState() == QMediaPlayer::PlayingState)
            m_player->pause();
        else
            m_player->play();
    });

    auto *bar = new QHBoxLayout;
    bar->setContentsMargins(6, 2, 2, 2);
    bar->setSpacing(2);
    bar->addWidget(m_title, 1);
    for (QToolButton *button : {m_play, m_fit, m_hexButton, m_wireframe, m_previous, m_next, m_lock})
        bar->addWidget(button);

    m_message->setAlignment(Qt::AlignCenter);
    m_message->setWordWrap(true);
    m_message->setTextFormat(Qt::PlainText);
    m_message->setMargin(12);
    m_message->setForegroundRole(QPalette::PlaceholderText);
    connect(m_image, &ImageView::clicked, this, [this] { m_fit->toggle(); });
    connect(m_image, &ImageView::zoomChanged, this, [this] {
        // Zooming one picture leaves the choice for the next alone; the
        // button just offers to fit this one again.
        const QSignalBlocker block(m_fit);
        m_fit->setChecked(!m_image->isFit());
        updateButtons();
        updateDetails();
    });
    connect(m_image, &ImageView::menuRequested, this, [this](const QPoint &at) {
        QMenu menu(this);
        connect(menu.addAction(tr("Zoom In")), &QAction::triggered, this, [this] { zoomBy(1.25); });
        connect(menu.addAction(tr("Zoom Out")), &QAction::triggered, this, [this] { zoomBy(1 / 1.25); });
        QAction *fit = menu.addAction(tr("Fit to Pane"));
        fit->setEnabled(!m_image->isFit());
        connect(fit, &QAction::triggered, this, [this] { setActualSize(false); });
        connect(menu.addAction(tr("Actual Size")), &QAction::triggered, this, [this] { setActualSize(true); });
        menu.addSeparator();
        connect(menu.addAction(tr("Rotate Left")), &QAction::triggered, this, [this] { rotate(-1); });
        connect(menu.addAction(tr("Rotate Right")), &QAction::triggered, this, [this] { rotate(1); });
        connect(menu.addAction(tr("Flip Horizontally")), &QAction::triggered, this, [this] { flip(true); });
        connect(menu.addAction(tr("Flip Vertically")), &QAction::triggered, this, [this] { flip(false); });
        menu.exec(at);
    });
    connect(m_model, &ModelView::menuRequested, this, [this](const QPoint &at) {
        QMenu menu(this);
        connect(menu.addAction(tr("Zoom In")), &QAction::triggered, this, [this] { zoomBy(1.25); });
        connect(menu.addAction(tr("Zoom Out")), &QAction::triggered, this, [this] { zoomBy(1 / 1.25); });
        connect(menu.addAction(tr("Reset View")), &QAction::triggered, m_model, &ModelView::resetView);
        menu.addSeparator();
        QAction *wireframe = menu.addAction(tr("Wireframe"));
        wireframe->setCheckable(true);
        wireframe->setChecked(m_wireframe->isChecked());
        connect(wireframe, &QAction::toggled, m_wireframe, &QToolButton::setChecked);
        QAction *grid = menu.addAction(tr("Grid"));
        grid->setCheckable(true);
        grid->setChecked(m_model->hasGrid());
        connect(grid, &QAction::toggled, this, [this](bool on) {
            m_model->setGrid(on);
            updateDetails();
            emit gridChosen(on);
        });
        menu.exec(at);
    });
    m_text->setObjectName("viewerText");
    m_text->setReadOnly(true);
    m_text->setFrameShape(QFrame::NoFrame);
    m_text->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_text->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_pages->addWidget(m_message);
    m_pages->addWidget(m_image);
    m_pages->addWidget(m_model);
    m_pages->addWidget(m_text);
    m_text->installEventFilter(this);
    m_text->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_text, &QWidget::customContextMenuRequested, this, &ViewerPane::showTextMenu);
    connect(m_find, &FindBar::textChanged, this, &ViewerPane::findMatches);
    connect(m_find, &FindBar::stepRequested, this, &ViewerPane::findStep);
    connect(m_find, &FindBar::accepted, this, [this] { findStep(1); });
    connect(m_find, &FindBar::closeRequested, this, &ViewerPane::closeFind);

    m_details->setTextFormat(Qt::PlainText);
    m_details->setWordWrap(true);
    m_details->setContentsMargins(6, 2, 6, 4);
    m_details->setForegroundRole(QPalette::PlaceholderText);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(bar);
    layout->addWidget(m_pages, 1);
    layout->addWidget(m_find);
    layout->addWidget(m_details);
    setMinimumSize(160, 120);

    retranslate();
    present(Preview());
}

ViewerPane::~ViewerPane() {
    // A load still running finds no one to tell.
    *m_latest = ++m_generation;
}

void ViewerPane::showPath(const QString &path, bool force) {
    if (m_locked && !force)
        return;
    if (path == m_path && !force && (m_loading || m_preview.path == path))
        return;
    m_path = path;
    m_title->setText(QFileInfo(path).fileName().isEmpty() ? path : QFileInfo(path).fileName());
    m_title->setToolTip(path);
    m_delay->start();
}

void ViewerPane::startLoad() {
    const quint64 generation = ++m_generation;
    *m_latest = generation;
    stop();
    m_changed->stop();
    if (m_path.isEmpty()) {
        m_loading = false;
        present(Preview());
        return;
    }
    m_loading = true;
    // Say so if it takes a while, but don't flash the message for quick ones.
    QTimer::singleShot(300, this, [this, generation] {
        if (generation == m_generation && m_loading)
            showMessage(tr("Loading…"));
    });
    auto *watcher = new QFutureWatcher<Preview>(this);
    connect(watcher, &QFutureWatcher<Preview>::finished, this, [this, watcher, generation] {
        watcher->deleteLater();
        if (generation != m_generation)
            return;
        m_loading = false;
        present(watcher->result());
    });
    const QString path = m_path;
    const QStringList exclusions = m_exclusions;
    const bool network = m_skipNetwork;
    watcher->setFuture(QtConcurrent::run(m_pool, [path, exclusions, network, latest = m_latest, generation] {
        Preview::Limits limits;
        if (!isExcluded(path, exclusions, network)) {
            limits.documents = true;
            limits.models = true;
            limits.wanted = [latest, generation] { return *latest == generation; };
            return Preview::load(path, limits);
        }
        limits.detailsOnly = true;
        Preview p = Preview::load(path, limits);
        if (p.kind == Preview::Kind::Info && p.note.isEmpty())
            p.note = tr("Previews are turned off here.");
        return p;
    }));
}

void ViewerPane::setExclusions(const QStringList &patterns, bool network) {
    QStringList expanded;
    for (const QString &pattern : patterns)
        if (const QString e = TabOptions::expandPattern(pattern); !e.isEmpty())
            expanded << e;
    if (expanded == m_exclusions && network == m_skipNetwork)
        return;
    m_exclusions = expanded;
    m_skipNetwork = network;
    // What's shown now may be somewhere that just changed.
    if (!m_path.isEmpty())
        showPath(m_path, true);
}

bool ViewerPane::isExcluded(const QString &path, const QStringList &expanded, bool network) {
    for (const QString &base : expanded)
        if (TabOptions::isUnder(base, path))
            return true;
    if (network) {
        static const QStringList remote{"nfs", "nfs4", "cifs", "smb3", "smbfs", "fuse.sshfs", "fuse.rclone",
                                        "fuse.gvfsd-fuse", "9p", "davfs", "fuse.davfs2", "ceph", "glusterfs"};
        if (remote.contains(QString::fromLatin1(QStorageInfo(path).fileSystemType())))
            return true;
    }
    return false;
}

void ViewerPane::present(const Preview &preview) {
    m_preview = preview;
    clearMovie();
    // A big one's memory is given back as soon as something else shows.
    if (preview.kind != Preview::Kind::Model)
        m_model->setModel({});
    using Kind = Preview::Kind;
    switch (preview.kind) {
    case Kind::None:
        m_title->clear();
        showMessage(tr("Select a file to see it here."));
        break;
    case Kind::Error:
        showMessage(preview.error, "dialog-warning");
        break;
    case Kind::Folder: {
        QString text = preview.name + '\n';
        if (preview.moreItems)
            text += tr("More than %L1 items").arg(preview.items);
        else if (preview.items == 0)
            text += tr("Empty folder");
        else
            text += tr("%n items", "", preview.items);
        if (preview.hiddenItems > 0)
            text += '\n' + tr("%n hidden", "", preview.hiddenItems);
        showMessage(text, FileIcons::folder());
        break;
    }
    case Kind::Image:
    case Kind::Pdf:
        if (preview.path != m_orientedPath)
            m_image->resetOrientation();
        showImage(preview.image);
        break;
    case Kind::Animation:
        if (preview.path != m_orientedPath)
            m_image->resetOrientation();
        m_movieData = new QBuffer(this);
        m_movieData->setData(preview.data);
        m_movieData->open(QIODevice::ReadOnly);
        m_movie = new QMovie(m_movieData, QByteArray(), this);
        connect(m_movie, &QMovie::frameChanged, this, [this] { m_image->setImage(m_movie->currentImage()); });
        showImage(QImage());
        m_movie->start();
        break;
    case Kind::Model:
        m_model->setModel(preview.model, preview.path == m_orientedPath);
        m_orientedPath = preview.path;
        m_pages->setCurrentWidget(m_model);
        break;
    case Kind::Text:
    case Kind::Hex:
        showText();
        break;
    case Kind::Media:
        showMedia();
        break;
    case Kind::Info:
        showMessage(preview.note.isEmpty() ? preview.name : preview.name + "\n\n" + preview.note,
                    FileIcons::forFile(preview.name, preview.mimeName, preview.size));
        break;
    }
    m_keepScroll = -1;
    if (!canFind())
        closeFind(false);
    updateButtons();
    updateDetails();
    watch();
    emit loaded();
}

void ViewerPane::watch() {
    if (!m_watcher->files().isEmpty())
        m_watcher->removePaths(m_watcher->files());
    if (!m_watcher->directories().isEmpty())
        m_watcher->removePaths(m_watcher->directories());
    using Kind = Preview::Kind;
    if (m_preview.kind == Kind::None || m_preview.kind == Kind::Error || m_preview.kind == Kind::Folder)
        return;
    const QFileInfo info(m_preview.path);
    // Something inside an archive isn't on the disk to watch.
    if (!info.exists())
        return;
    m_watcher->addPath(info.absoluteFilePath());
    m_watcher->addPath(info.absolutePath());
}

void ViewerPane::checkFile() {
    if (m_preview.path.isEmpty() || m_loading)
        return;
    const QFileInfo info(m_preview.path);
    if (!info.exists()) {
        const QString gone = m_preview.path;
        present(Preview());
        showMessage(tr("%1 has been deleted or moved.").arg(QFileInfo(gone).fileName()));
        m_path.clear();
        emit fileRemoved(gone);
        return;
    }
    // The folder changes for other files too; only this one matters.
    if (info.size() == m_preview.size && info.lastModified() == m_preview.modified) {
        watch(); // saved as a new file with the same contents and time
        return;
    }
    if (m_pages->currentWidget() == m_text)
        m_keepScroll = m_text->verticalScrollBar()->value();
    startLoad();
}

void ViewerPane::showMessage(const QString &text, const QString &iconName) {
    showMessage(text, iconName.isEmpty() ? QIcon() : FileIcons::themed(iconName, FileIcons::themed("text-x-generic")));
}

void ViewerPane::showMessage(const QString &text, const QIcon &icon) {
    m_message->setText(text);
    if (!icon.isNull()) {
        // The icon sits above the words, both in the middle.
        m_message->setPixmap(QPixmap());
        m_message->setTextFormat(Qt::RichText);
        QByteArray png;
        QBuffer buffer(&png);
        icon.pixmap(64, 64).save(&buffer, "PNG");
        m_message->setText(QString("<img src=\"data:image/png;base64,%1\"><br>%2")
                               .arg(QString::fromLatin1(png.toBase64()), text.toHtmlEscaped().replace('\n', "<br>")));
        m_message->setProperty("plain", text);
        m_pages->setCurrentWidget(m_message);
        return;
    }
    m_message->setTextFormat(Qt::PlainText);
    m_message->setText(text);
    m_message->setProperty("plain", text);
    m_pages->setCurrentWidget(m_message);
}

void ViewerPane::showImage(const QImage &image) {
    // A new file starts fitted or at actual size, as chosen, not zoomed in
    // where the last one was.
    const bool same = m_preview.path == m_orientedPath;
    m_orientedPath = m_preview.path;
    m_image->setCheckered(!m_preview.ofModel);
    m_image->setImage(image);
    if (!same || m_image->isFit() == m_actualSize) {
        m_image->setFit(!m_actualSize);
    }
    const QSignalBlocker block(m_fit);
    m_fit->setChecked(!m_image->isFit());
    m_pages->setCurrentWidget(m_image);
}

void ViewerPane::showText() {
    const bool hex = m_preview.kind == Preview::Kind::Hex || m_hex;
    m_shownPerRow = hex ? hexPerRow() : 0;
    QString text = hex ? Preview::hexDump(m_preview.data, m_preview.size, m_shownPerRow) : m_preview.text;
    m_text->setLineWrapMode(m_wrap && !hex ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
    m_text->setPlainText(text);
    // The same file read again keeps what was looked for.
    if (m_find->isVisible() && canFind())
        findMatches();
    else
        m_matches.clear();
    if (m_keepScroll >= 0)
        m_text->verticalScrollBar()->setValue(m_keepScroll);
    m_keepScroll = -1;
    m_pages->setCurrentWidget(m_text);
}

void ViewerPane::showMedia() {
    if (!m_mediaPage) {
        // Made only when first needed: most people preview few media files,
        // and the player starts the multimedia back end.
        m_mediaPage = new QWidget(m_pages);
        m_video = new QVideoWidget(m_mediaPage);
        m_audioLabel = new QLabel(m_mediaPage);
        m_audioLabel->setAlignment(Qt::AlignCenter);
        m_audioLabel->setWordWrap(true);
        m_audioLabel->setTextFormat(Qt::PlainText);
        m_position = new QSlider(Qt::Horizontal, m_mediaPage);
        m_position->setFocusPolicy(Qt::NoFocus);
        m_time = new QLabel(m_mediaPage);
        // Left to right in every language, as the waveform is.
        auto *row = new QWidget(m_mediaPage);
        row->setLayoutDirection(Qt::LeftToRight);
        auto *controls = new QHBoxLayout(row);
        controls->setContentsMargins(6, 2, 6, 2);
        controls->addWidget(m_position, 1);
        controls->addWidget(m_time);
        auto *layout = new QVBoxLayout(m_mediaPage);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(m_video, 1);
        layout->addWidget(m_audioLabel, 1);
        m_waveform = new WaveformView(m_mediaPage);
        m_waveform->hide();
        layout->addWidget(m_waveform, 1);
        layout->addWidget(row);
        m_pages->addWidget(m_mediaPage);

        m_player = new QMediaPlayer(this);
        m_audio = new QAudioOutput(this);
        m_player->setAudioOutput(m_audio);
        m_player->setVideoOutput(m_video);
        auto showTime = [this] {
            m_time->setText(duration(m_player->position()) + " / " + duration(m_player->duration()));
        };
        connect(m_player, &QMediaPlayer::durationChanged, this, [this, showTime](qint64 ms) {
            m_position->setRange(0, int(ms));
            showTime();
            updateDetails();
        });
        connect(m_player, &QMediaPlayer::positionChanged, this, [this, showTime](qint64 ms) {
            if (!m_position->isSliderDown())
                m_position->setValue(int(ms));
            if (m_player->duration() > 0)
                m_waveform->setPlayed(double(ms) / m_player->duration());
            showTime();
        });
        connect(m_position, &QSlider::sliderMoved, m_player, [this](int ms) { m_player->setPosition(ms); });
        connect(m_waveform, &WaveformView::seekRequested, m_player, [this](double place) {
            m_player->setPosition(qint64(place * m_player->duration()));
            // At once, even while it's paused.
            m_waveform->setPlayed(place);
        });
        connect(m_player, &QMediaPlayer::playbackStateChanged, this, &ViewerPane::updateButtons);
        connect(m_video->videoSink(), &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &frame) {
            if (!m_priming || !frame.isValid())
                return;
            m_priming = false;
            m_player->pause();
            m_player->setPosition(0);
            m_audio->setMuted(false);
            updateButtons();
        });
        connect(m_player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error, const QString &message) {
            if (m_preview.kind == Preview::Kind::Media)
                showMessage(tr("This file can't be played: %1").arg(message), "dialog-warning");
        });
    }
    m_video->setVisible(m_preview.video);
    m_audioLabel->setVisible(!m_preview.video);
    m_audioLabel->setText(m_preview.name);
    m_facts = {};
    m_waveform->setPeaks({});
    readMediaFacts();
    m_position->setValue(0);
    m_time->clear();
    m_pages->setCurrentWidget(m_mediaPage);
    m_player->setSource(QUrl::fromLocalFile(m_preview.path));
    m_priming = false;
    m_audio->setMuted(false);
    if (m_autoPlay) {
        m_player->play();
    } else if (m_preview.video) {
        // Show the first picture rather than a blank square: play it
        // without sound until a picture arrives.
        m_priming = true;
        m_audio->setMuted(true);
        m_player->play();
    }
}

void ViewerPane::readMediaFacts() {
    const int request = ++m_factsRequest;
    const QString path = m_preview.path;
    const auto wanted = [this, request] { return request == m_factsRequest && m_preview.kind == Preview::Kind::Media; };
    auto *facts = new QFutureWatcher<FileFacts>(this);
    connect(facts, &QFutureWatcherBase::finished, this, [this, facts, wanted] {
        facts->deleteLater();
        if (!wanted())
            return;
        m_facts = facts->result();
        // "Title" by whom, as a player shows it, then the file's own name.
        QStringList lines;
        for (const QString &line : {m_facts.title, m_facts.artist, m_preview.name})
            if (!line.isEmpty())
                lines << line;
        m_audioLabel->setText(lines.join('\n'));
        updateDetails();
    });
    facts->setFuture(QtConcurrent::run(MediaWork::pool(), [path, mimeName = m_preview.mimeName] {
        return FileFacts::read(path, mimeName);
    }));
    if (m_preview.video || !ListLook::current().waveforms)
        return;
    auto *peaks = new QFutureWatcher<QList<uchar>>(this);
    connect(peaks, &QFutureWatcherBase::finished, this, [this, peaks, wanted] {
        peaks->deleteLater();
        if (wanted())
            m_waveform->setPeaks(peaks->result());
    });
    peaks->setFuture(QtConcurrent::run(MediaWork::pool(), [path] { return Waveform::peaks(path); }));
}

bool ViewerPane::isPlaying() const {
    return m_player && !m_priming && m_player->playbackState() == QMediaPlayer::PlayingState;
}

bool ViewerPane::hasVideoFrame() const {
    return m_video && m_video->videoSink()->videoFrame().isValid();
}

void ViewerPane::stop() {
    m_priming = false;
    if (m_player) {
        m_player->stop();
        m_player->setSource(QUrl());
    }
    clearMovie();
}

void ViewerPane::clearMovie() {
    if (m_movie) {
        m_movie->stop();
        delete m_movie;
        m_movie = nullptr;
    }
    delete m_movieData;
    m_movieData = nullptr;
}

void ViewerPane::setLocked(bool locked) {
    if (locked == m_locked)
        return;
    m_locked = locked;
    const QSignalBlocker block(m_lock);
    m_lock->setChecked(locked);
    m_lock->setToolTip(locked ? tr("Locked: keeps this file while the selection moves") : tr("Lock Viewer Pane"));
    emit lockChanged(locked);
}

void ViewerPane::setWrapText(bool wrap) {
    if (wrap == m_wrap)
        return;
    m_wrap = wrap;
    if (m_pages->currentWidget() == m_text)
        showText();
}

void ViewerPane::setHex(bool hex) {
    m_hex = hex;
    const QSignalBlocker block(m_hexButton);
    m_hexButton->setChecked(hex);
    if (m_preview.kind == Preview::Kind::Text)
        showText();
    if (!canFind() && m_find->isVisible())
        closeFind(m_find->isAncestorOf(QApplication::focusWidget()));
    updateButtons();
}

void ViewerPane::setActualSize(bool actual) {
    m_actualSize = actual;
    const QSignalBlocker block(m_fit);
    m_fit->setChecked(actual);
    m_image->setFit(!actual);
    updateButtons();
    updateDetails();
}

void ViewerPane::zoomBy(double factor, QPoint at) {
    if (m_pages->currentWidget() == m_image)
        m_image->zoomBy(factor, at);
    else if (m_pages->currentWidget() == m_model)
        m_model->zoomBy(factor, at);
}

void ViewerPane::setModelGrid(bool on) {
    if (on == m_model->hasGrid())
        return;
    m_model->setGrid(on);
    updateDetails();
}

double ViewerPane::zoom() const {
    return m_image->scale();
}

void ViewerPane::rotate(int quarters) {
    m_image->rotate(quarters);
}

void ViewerPane::flip(bool horizontal) {
    m_image->flip(horizontal);
}

int ViewerPane::quarterTurns() const {
    return m_image->quarterTurns();
}

QSize ViewerPane::shownImageSize() const {
    return m_image->shownSize();
}

void ViewerPane::updateButtons() {
    using Kind = Preview::Kind;
    const Kind kind = m_preview.kind;
    m_fit->setVisible(kind == Kind::Image || kind == Kind::Pdf || kind == Kind::Animation);
    m_fit->setText(m_image->isFit() ? tr("Actual Size") : tr("Fit"));
    m_hexButton->setVisible(kind == Kind::Text);
    m_hexButton->setText(m_hex ? tr("Text") : tr("Hex"));
    m_wireframe->setVisible(kind == Kind::Model);
    m_play->setVisible(kind == Kind::Media && m_pages->currentWidget() == m_mediaPage);
    m_play->setText(isPlaying() ? tr("Pause") : tr("Play"));
}

void ViewerPane::updateDetails() {
    const Preview &p = m_preview;
    QStringList parts;
    // The system doesn't know most sliced files, and "Unknown" isn't so.
    if (!p.mimeComment.isEmpty() && !(p.sliced && p.mimeName == "application/octet-stream"))
        parts << p.mimeComment;
    if (p.imageSize.isValid())
        parts << tr("%1 × %2").arg(p.imageSize.width()).arg(p.imageSize.height());
    if (p.kind == Preview::Kind::Model && p.model) {
        const QLocale numbers;
        const auto number = [&numbers](double value) { return numbers.toString(value, 'f', 1); };
        const QVector3D size = p.model->size();
        parts << tr("%1 × %2 × %3 mm").arg(number(size.x()), number(size.y()), number(size.z()));
        if (p.model->volume >= 0)
            parts << tr("Volume: %1 cm³").arg(numbers.toString(p.model->volume / 1000, 'f', p.model->volume < 100000 ? 2 : 0));
        parts << tr("Triangles: %1").arg(numbers.toString(p.model->triangles()));
        if (m_model->hasGrid())
            parts << tr("Grid: %1 mm").arg(numbers.toString(m_model->gridStep()));
    }
    if (p.sliced) {
        const QLocale numbers;
        const SlicedFile &print = *p.sliced;
        const auto number = [&numbers](double value) { return numbers.toString(value, 'f', value < 10 ? 2 : 1); };
        if (print.plates > 1)
            parts << tr("Plates: %1").arg(print.plates);
        if (print.seconds > 0) {
            const qint64 minutes = qMax<qint64>(1, qRound64(print.seconds / 60.0));
            parts << tr("Print time: %1")
                         .arg(minutes < 60 ? tr("%1 min").arg(minutes)
                                           : tr("%1 h %2 min").arg(numbers.toString(minutes / 60)).arg(minutes % 60));
        }
        QStringList used;
        if (print.grams > 0)
            used << tr("%1 g").arg(number(print.grams));
        if (print.metres > 0)
            used << tr("%1 m").arg(number(print.metres));
        if (print.millilitres > 0)
            used << tr("%1 ml").arg(number(print.millilitres));
        if (!used.isEmpty())
            parts << (print.millilitres > 0 ? tr("Resin: %1") : tr("Filament: %1")).arg(used.join(QStringLiteral(", ")));
        if (print.layerHeight > 0)
            parts << tr("Layer height: %1 mm").arg(numbers.toString(qRound(print.layerHeight * 1000) / 1000.0));
        if (print.layers > 0)
            parts << tr("Layers: %1").arg(numbers.toString(print.layers));
    }
    // How big it's shown, against the picture's own size, when not fitted.
    if ((p.kind == Preview::Kind::Image || p.kind == Preview::Kind::Pdf || p.kind == Preview::Kind::Animation) &&
        !m_image->isFit() && !p.image.isNull() && p.imageSize.isValid() && p.imageSize.width() > 0)
        parts << tr("%1%").arg(qRound(m_image->scale() * 100.0 * p.image.width() / p.imageSize.width()));
    if (p.kind == Preview::Kind::Media && m_player && m_player->duration() > 0)
        parts << duration(m_player->duration());
    if (p.kind == Preview::Kind::Media)
        for (const QString &field : {QStringLiteral("album"), QStringLiteral("genre")})
            if (const QString text = m_facts.text(field); !text.isEmpty())
                parts << text;
    const QLocale locale;
    if (p.size >= 0)
        parts << FileModel::sizeText(p.size);
    if (p.modified.isValid())
        parts << locale.toString(p.modified, QLocale::ShortFormat);
    if ((p.kind == Preview::Kind::Text || p.kind == Preview::Kind::Hex) && p.truncated)
        parts << tr("first %1 shown").arg(FileModel::sizeText(m_hex || p.kind == Preview::Kind::Hex ? p.data.size()
                                                                                                         : p.textBytes));
    if (p.kind == Preview::Kind::None || p.kind == Preview::Kind::Error)
        parts.clear();
    m_details->setText(parts.join(QStringLiteral(" · ")));
    m_details->setVisible(!parts.isEmpty());
}

QString ViewerPane::messageText() const {
    return m_pages->currentWidget() == m_message ? m_message->property("plain").toString() : QString();
}

QString ViewerPane::contentText() const {
    return m_pages->currentWidget() == m_text ? m_text->toPlainText() : QString();
}

QString ViewerPane::detailsText() const {
    return m_details->isVisibleTo(const_cast<ViewerPane *>(this)) ? m_details->text() : QString();
}

void ViewerPane::retranslate() {
    m_previous->setToolTip(tr("Previous Item"));
    m_next->setToolTip(tr("Next Item"));
    m_lock->setToolTip(m_locked ? tr("Locked: keeps this file while the selection moves") : tr("Lock Viewer Pane"));
    m_fit->setToolTip(tr("Show the image at its own size, or fitted to the pane"));
    m_wireframe->setText(tr("Wireframe"));
    m_wireframe->setToolTip(tr("Show the edges of the triangles"));
    m_hexButton->setToolTip(tr("Show the bytes of the file"));
    const bool rtl = isRightToLeft();
    m_previous->setIcon(Icons::arrow(rtl ? Qt::RightArrow : Qt::LeftArrow, palette()));
    m_next->setIcon(Icons::arrow(rtl ? Qt::LeftArrow : Qt::RightArrow, palette()));
    m_lock->setIcon(Icons::padlock(palette()));
    updateButtons();
    updateDetails();
    if (m_preview.kind == Preview::Kind::None)
        showMessage(tr("Select a file to see it here."));
}

void ViewerPane::changeEvent(QEvent *event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange || event->type() == QEvent::PaletteChange ||
        event->type() == QEvent::LayoutDirectionChange)
        retranslate();
}

int ViewerPane::hexPerRow() const {
    const int room = m_text->viewport()->width() - 2 * int(m_text->document()->documentMargin());
    const int wide = m_text->fontMetrics().horizontalAdvance(QString(Preview::hexRowWidth(m_preview.size, 16), 'M'));
    return wide <= room ? 16 : 8;
}

void ViewerPane::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    if (m_shownPerRow && m_pages->currentWidget() == m_text && hexPerRow() != m_shownPerRow)
        showText();
}

void ViewerPane::hideEvent(QHideEvent *event) {
    QWidget::hideEvent(event);
    if (m_player)
        m_player->pause();
}


void ViewerPane::setLockable(bool lockable) {
    m_lockable = lockable;
    m_lock->setVisible(lockable);
}

// --- Finding in text (VWR-07) -----------------------------------------------

bool ViewerPane::canFind() const {
    return m_pages->currentWidget() == m_text && m_shownPerRow == 0 && m_preview.kind == Preview::Kind::Text;
}

void ViewerPane::openFind() {
    if (!canFind())
        return;
    // What's selected, if it's a word or a few.
    const QString selected = m_text->textCursor().selectedText();
    const bool use = !selected.isEmpty() && selected.size() <= 200 && !selected.contains(QChar::ParagraphSeparator);
    m_find->open(use ? selected : m_find->text());
    m_find->editor()->selectAll();
}

void ViewerPane::findMatches() {
    m_matches.clear();
    m_match = -1;
    const QString text = m_text->toPlainText(), wanted = m_find->text();
    if (!wanted.isEmpty())
        for (qsizetype at = text.indexOf(wanted, 0, Qt::CaseInsensitive); at >= 0;
             at = text.indexOf(wanted, at + wanted.size(), Qt::CaseInsensitive))
            m_matches << int(at);
    // The first from where the text was, so typing more doesn't move on.
    const int from = m_text->textCursor().selectionStart();
    const auto next = std::lower_bound(m_matches.cbegin(), m_matches.cend(), from);
    if (!m_matches.isEmpty())
        showMatch(next == m_matches.cend() ? 0 : int(next - m_matches.cbegin()));
    else
        showMatches();
}

void ViewerPane::findStep(int step) {
    if (!canFind() || m_matches.isEmpty())
        return;
    const int count = int(m_matches.size());
    showMatch(((m_match + step) % count + count) % count);
}

void ViewerPane::showMatch(int match) {
    m_match = match;
    QTextCursor cursor = m_text->textCursor();
    // The start last, so it's what's kept in view.
    cursor.setPosition(m_matches.at(match) + int(m_find->text().size()));
    cursor.setPosition(m_matches.at(match), QTextCursor::KeepAnchor);
    m_text->setTextCursor(cursor);
    showMatches();
}

void ViewerPane::showMatches() {
    m_find->setResult(m_match + 1, int(m_matches.size()));
    QList<QTextEdit::ExtraSelection> marks;
    const int length = int(m_find->text().size());
    // Around the one gone to: marking every "e" in a long file is slow.
    constexpr int most = 500;
    const int first = qMax(0, m_match - most / 2);
    for (int i = first; i < qMin(int(m_matches.size()), first + most); ++i) {
        QTextEdit::ExtraSelection mark;
        QColor color = palette().color(QPalette::Highlight);
        color.setAlpha(i == m_match ? 200 : 80);
        mark.format.setBackground(color);
        mark.cursor = QTextCursor(m_text->document());
        mark.cursor.setPosition(m_matches.at(i));
        mark.cursor.setPosition(m_matches.at(i) + length, QTextCursor::KeepAnchor);
        marks << mark;
    }
    m_text->setExtraSelections(marks);
}

void ViewerPane::closeFind(bool refocus) {
    m_find->hide();
    m_text->setExtraSelections({});
    // F3 still goes on through a file that's still shown.
    if (!canFind())
        m_matches.clear();
    if (refocus)
        takeFocus();
}

void ViewerPane::goToLine(int line) {
    if (!canFind())
        return;
    const QTextBlock block = m_text->document()->findBlockByNumber(qBound(1, line, m_text->blockCount()) - 1);
    QTextCursor cursor(block);
    cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    m_text->setTextCursor(cursor);
    m_text->centerCursor();
}

void ViewerPane::askForLine() {
    const int now = m_text->textCursor().blockNumber() + 1, last = m_text->blockCount();
    bool ok = false;
    const int line = QInputDialog::getInt(this, tr("Go to Line"), tr("Line, from 1 to %L1:").arg(last), now, 1, last, 1, &ok);
    if (ok)
        goToLine(line);
}

void ViewerPane::showTextMenu(const QPoint &at) {
    QMenu *menu = m_text->createStandardContextMenu(at);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    // QuickShow's keys are its own, so it has no use for these.
    if (canFind() && m_lockable) {
        menu->addSeparator();
        QAction *find = menu->addAction(tr("Find in Text…"), this, &ViewerPane::openFind);
        find->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_F));
        QAction *line = menu->addAction(tr("Go to Line…"), this, &ViewerPane::askForLine);
        line->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_G));
        find->setShortcutVisibleInContextMenu(true);
        line->setShortcutVisibleInContextMenu(true);
    }
    menu->popup(m_text->viewport()->mapToGlobal(at));
}

bool ViewerPane::eventFilter(QObject *watched, QEvent *event) {
    if (watched == m_text && (event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress) &&
        canFind() && m_lockable) {
        // With the keyboard in the text these are for it, not the file list.
        auto *key = static_cast<QKeyEvent *>(event);
        const QKeyCombination keys(key->modifiers() & ~Qt::KeypadModifier, Qt::Key(key->key()));
        const bool find = keys == (Qt::CTRL | Qt::Key_F), line = keys == (Qt::CTRL | Qt::Key_G);
        const bool next = keys == QKeyCombination(Qt::Key_F3), previous = keys == (Qt::SHIFT | Qt::Key_F3);
        if (find || line || ((next || previous) && !m_matches.isEmpty())) {
            event->accept();
            if (event->type() == QEvent::KeyPress) {
                if (find)
                    openFind();
                else if (line)
                    askForLine();
                else
                    findStep(next ? 1 : -1);
            }
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void ViewerPane::takeFocus() {
    QWidget *page = m_pages->currentWidget();
    if (page == m_text || page == m_image || page == m_model)
        page->setFocus(Qt::OtherFocusReason);
    else
        setFocus(Qt::OtherFocusReason);
}
