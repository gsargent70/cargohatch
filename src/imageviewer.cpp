#include "imageviewer.h"

#include "collections.h"
#include "filefacts.h"

#include "filemodel.h"
#include "filetags.h"
#include "imageformats.h"
#include "imageview.h"

#include <QActionGroup>
#include <QApplication>
#include <QBuffer>
#include <QClipboard>
#include <QCloseEvent>
#include <QFileDialog>
#include <QMessageBox>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QMouseEvent>
#include <QMovie>
#include <QPainter>
#include <QRandomGenerator>
#include <QScreen>
#include <QStackedWidget>
#include <QThreadPool>
#include <QTimer>
#include <QVBoxLayout>
#include <QVariantAnimation>
#include <QWheelEvent>
#include <QtConcurrent>

#include <algorithm>
#include <cmath>

namespace {

// Pictures can be big: read them on threads of their own, a couple at a
// time, so one on a slow mount doesn't hold up the next. Never destroyed,
// so quitting doesn't wait for a read.
QThreadPool *readPool() {
    static QThreadPool *pool = [] {
        auto *p = new QThreadPool;
        p->setMaxThreadCount(2);
        return p;
    }();
    return pool;
}

Preview::Limits limits() {
    Preview::Limits l;
    // Large enough for a camera's full picture; bigger ones are scaled
    // down as they're read, which keeps memory in hand.
    l.imageSide = 8192;
    l.animationBytes = 256 * 1024 * 1024;
    return l;
}

// Asks the desktop not to blank or lock the screen while slides show. What
// it answers with gives the screen back; if we go, it does so by itself.
void keepScreenOn(bool on) {
    static quint32 cookie = 0;
    static bool wanted = false;
    wanted = on;
    const auto call = [](const QString &method, const QVariantList &arguments) {
        QDBusMessage message = QDBusMessage::createMethodCall("org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver",
                                                              "org.freedesktop.ScreenSaver", method);
        message.setArguments(arguments);
        return QDBusConnection::sessionBus().asyncCall(message);
    };
    if (on && !cookie) {
        auto *watcher = new QDBusPendingCallWatcher(call("Inhibit", {QStringLiteral("CargoHatch"), ImageViewer::tr("Slideshow")}), qApp);
        QObject::connect(watcher, &QDBusPendingCallWatcher::finished, qApp, [watcher, call] {
            watcher->deleteLater();
            const QDBusPendingReply<quint32> reply = *watcher;
            if (reply.isError())
                return;
            // Stopped before the answer came, or asked twice.
            if (!wanted || cookie)
                call("UnInhibit", {reply.value()});
            else
                cookie = reply.value();
        });
    } else if (!on && cookie) {
        call("UnInhibit", {cookie});
        cookie = 0;
    }
}

std::function<void(bool)> s_keepScreen = keepScreenOn;

// The viewers whose slides are moving, in any window: the screen is kept on
// till the last of them stops.
void keepScreenFor(const QObject *viewer, bool on) {
    static QSet<const QObject *> showing;
    const bool before = !showing.isEmpty();
    if (on)
        showing.insert(viewer);
    else
        showing.remove(viewer);
    if (before != !showing.isEmpty())
        s_keepScreen(!before);
}

int s_slideTime = 0;

} // namespace

ImageViewer::ImageViewer(QWidget *parent)
    : QWidget(parent, Qt::Window),
      m_pool(readPool()),
      m_watcher(new QFileSystemWatcher(this)),
      m_changed(new QTimer(this)),
      m_slideTimer(new QTimer(this)),
      m_pointerTimer(new QTimer(this)),
      m_cover(new QLabel(this)),
      m_fade(new QVariantAnimation(this)),
      m_pages(new QStackedWidget(this)),
      m_message(new QLabel(m_pages)),
      m_view(new ImageView(m_pages)),
      m_details(new QLabel(this)),
      m_mark(new QLabel(this)),
      m_info(new QLabel(this)),
      m_histogram(new QLabel(this)) {
    setObjectName("imageViewer");
    setAttribute(Qt::WA_DeleteOnClose, false);
    m_message->setAlignment(Qt::AlignCenter);
    m_message->setWordWrap(true);
    m_message->setTextFormat(Qt::PlainText);
    m_message->setMargin(24);
    m_message->setForegroundRole(QPalette::PlaceholderText);
    m_pages->addWidget(m_message);
    m_message->installEventFilter(this);
    m_view->viewport()->installEventFilter(this);
    m_pages->addWidget(m_view);
    m_details->setTextFormat(Qt::PlainText);
    m_details->setContentsMargins(8, 3, 8, 4);
    m_details->setForegroundRole(QPalette::PlaceholderText);
    m_details->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_pages, 1);
    layout->addWidget(m_details);

    // Every key comes to the window, rather than scrolling the picture.
    setFocusPolicy(Qt::StrongFocus);
    for (QWidget *child : findChildren<QWidget *>())
        child->setFocusPolicy(Qt::NoFocus);
    connect(m_view, &ImageView::doubleClickedAt, this, [this](const QPoint &at) {
        // At an edge it's two clicks, not one of these.
        if (edgeStep(at.x()) != 0)
            return;
        // The window may have another size when the button comes up, and an
        // edge there.
        m_view->endClick();
        act(m_mouse.doubleClick);
    });
    connect(m_view, &ImageView::clickedAt, this, [this](const QPoint &at) {
        if (const int delta = edgeStep(at.x()))
            step(delta);
    });
    connect(m_view, &ImageView::middleClicked, this, [this] { act(m_mouse.middleClick); });
    connect(m_view, &ImageView::stepWanted, this, &ImageViewer::step);
    connect(m_view, &ImageView::menuRequested, this, &ImageViewer::showMenu);
    connect(m_view, &ImageView::cropChanged, this, &ImageViewer::updateDetails);
    connect(m_view, &ImageView::zoomChanged, this, &ImageViewer::updateDetails);
    // Saving often comes as a burst of changes; look once they settle.
    m_changed->setSingleShot(true);
    m_changed->setInterval(300);
    connect(m_changed, &QTimer::timeout, this, &ImageViewer::checkFiles);
    connect(m_watcher, &QFileSystemWatcher::fileChanged, m_changed, qOverload<>(&QTimer::start));
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, m_changed, qOverload<>(&QTimer::start));

    for (QLabel *panel : {m_info, m_histogram, m_mark}) {
        // Readable over any picture, whatever the theme.
        panel->setAttribute(Qt::WA_TransparentForMouseEvents);
        panel->setStyleSheet(QStringLiteral("background: rgba(0, 0, 0, 170); color: white; padding: 8px;"));
        panel->hide();
    }
    m_mark->setObjectName("pictureMark");
    m_info->setTextFormat(Qt::RichText);
    m_info->setObjectName("pictureInfo");
    m_histogram->setObjectName("pictureHistogram");
    m_slideTimer->setSingleShot(true);
    connect(m_slideTimer, &QTimer::timeout, this, &ImageViewer::nextSlide);
    m_pointerTimer->setSingleShot(true);
    m_pointerTimer->setInterval(2000);
    connect(m_pointerTimer, &QTimer::timeout, this, &ImageViewer::hidePointer);
    m_cover->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_cover->hide();
    m_fade->setDuration(700);
    m_fade->setStartValue(1.0);
    m_fade->setEndValue(0.0);
    connect(m_fade, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        QPixmap faded(m_last.size());
        faded.setDevicePixelRatio(m_last.devicePixelRatio());
        faded.fill(Qt::transparent);
        QPainter painter(&faded);
        painter.setOpacity(value.toDouble());
        painter.drawPixmap(0, 0, m_last);
        painter.end();
        m_cover->setPixmap(faded);
    });
    connect(m_fade, &QVariantAnimation::finished, this, [this] {
        m_cover->hide();
        m_last = QPixmap();
    });

    // Most of the screen, to start with.
    if (const QScreen *screen = parent && parent->screen() ? parent->screen() : QApplication::primaryScreen())
        resize(screen->availableGeometry().size() * 4 / 5);
    showMessage(QString());
}

ImageViewer::~ImageViewer() {
    if (m_slideshow)
        keepScreenFor(this, false);
    clearMovie();
}

bool ImageViewer::isPicture(const QString &path, const QString &mimeName) {
    return mimeName.startsWith(QLatin1String("image/")) || ImageFormats::hasConverter(path);
}

void ImageViewer::open(const QStringList &paths, int index) {
    m_paths = paths;
    m_index = qBound(0, index, int(paths.size()) - 1);
    m_direction = 1;
    // Pictures read for another list may have changed since.
    m_cache.clear();
    m_shuffled.clear();
    if (m_slideshow && m_slides.random)
        shuffle();
    showCurrent();
}

int ImageViewer::indexAt(int delta) const {
    if (m_paths.isEmpty())
        return -1;
    const bool shuffled = !m_shuffled.isEmpty();
    int at = (shuffled ? int(m_shuffled.indexOf(path())) : m_index) + delta;
    const int count = int(m_paths.size());
    // Round and round while slides show.
    if (m_slideshow && m_slides.repeat)
        at = ((at % count) + count) % count;
    if (at < 0 || at >= count)
        return -1;
    return shuffled ? int(m_paths.indexOf(m_shuffled.at(at))) : at;
}

bool ImageViewer::isNear(const QString &file) const {
    for (const int delta : {0, 1, -1})
        if (const int at = indexAt(delta); at >= 0 && m_paths.at(at) == file)
            return true;
    return false;
}

bool ImageViewer::step(int delta) {
    const int to = indexAt(delta);
    if (to < 0)
        return false;
    m_index = to;
    m_direction = delta < 0 ? -1 : 1;
    showCurrent();
    return true;
}

void ImageViewer::showFirst() {
    if (m_index > 0) {
        m_index = 0;
        m_direction = 1;
        showCurrent();
    }
}

void ImageViewer::showLast() {
    if (m_index + 1 < m_paths.size()) {
        m_index = int(m_paths.size()) - 1;
        m_direction = -1;
        showCurrent();
    }
}

void ImageViewer::goTo(int index) {
    if (index < 0 || index >= m_paths.size() || index == m_index)
        return;
    m_direction = index < m_index ? -1 : 1;
    m_index = index;
    showCurrent();
}

void ImageViewer::showCurrent() {
    updateTitle();
    if (!path().isEmpty())
        emit pictureChanged(path());
    const QString current = path();
    if (current.isEmpty()) {
        m_loading = false;
        present(Preview());
        return;
    }
    // Keep only what's near: the one shown and its neighbours.
    for (auto it = m_cache.begin(); it != m_cache.end();) {
        if (!isNear(it.key()))
            it = m_cache.erase(it);
        else
            ++it;
    }
    if (m_cache.contains(current)) {
        m_loading = false;
        present(m_cache.value(current));
        return;
    }
    m_loading = true;
    // Say so if it takes a while, but don't flash it for quick ones.
    QTimer::singleShot(300, this, [this, current] {
        if (m_loading && path() == current)
            showMessage(tr("Loading %1…").arg(QFileInfo(current).fileName()));
    });
    request(current);
}

void ImageViewer::request(const QString &file) {
    if (m_cache.contains(file) || m_reading.contains(file))
        return;
    m_reading.insert(file);
    auto *watcher = new QFutureWatcher<Preview>(this);
    connect(watcher, &QFutureWatcher<Preview>::finished, this, [this, watcher, file] {
        watcher->deleteLater();
        m_reading.remove(file);
        if (!isNear(file))
            return; // moved on too far for it to matter
        m_cache.insert(file, watcher->result());
        if (file == path() && m_loading) {
            m_loading = false;
            present(m_cache.value(file));
        } else {
            readAhead();
        }
    });
    watcher->setFuture(QtConcurrent::run(m_pool, [file] { return Preview::load(file, limits()); }));
}

void ImageViewer::readAhead() {
    // Once the picture shown is read, the next one the way things are
    // going, then the one the other way.
    if (m_loading)
        return;
    for (int delta : {m_direction, -m_direction}) {
        if (const int at = indexAt(delta); at >= 0)
            request(m_paths[at]);
    }
}

void ImageViewer::present(const Preview &preview) {
    const bool samePath = preview.path == m_preview.path && !preview.path.isEmpty();
    if (!samePath)
        coverWithLast();
    m_preview = preview;
    clearMovie();
    using Kind = Preview::Kind;
    switch (preview.kind) {
    case Kind::Image:
    case Kind::Animation:
        // A new picture starts upright and fitted.
        if (!samePath || m_startAfresh) {
            setCropping(false);
            m_view->resetOrientation();
            m_view->setFit(true);
        }
        m_startAfresh = false;
        m_view->setImage(preview.image);
        if (preview.kind == Kind::Animation) {
            m_movieData = new QBuffer(this);
            m_movieData->setData(preview.data);
            m_movieData->open(QIODevice::ReadOnly);
            m_movie = new QMovie(m_movieData, QByteArray(), this);
            connect(m_movie, &QMovie::frameChanged, this, [this] { m_view->setImage(m_movie->currentImage()); });
            m_movie->start();
        }
        m_pages->setCurrentWidget(m_view);
        break;
    case Kind::None:
        showMessage(QString());
        break;
    case Kind::Error:
        showMessage(preview.error);
        break;
    default:
        showMessage(preview.note.isEmpty() ? tr("%1 isn't a picture that can be shown.").arg(preview.name)
                                           : preview.name + "\n\n" + preview.note);
        break;
    }
    updateDetails();
    updatePanels();
    watch();
    readAhead();
    m_unshown = m_pages->currentWidget() == m_view ? 0 : m_unshown + 1;
    waitForNextSlide();
    emit loaded();
}

void ImageViewer::watch() {
    if (!m_watcher->files().isEmpty())
        m_watcher->removePaths(m_watcher->files());
    if (!m_watcher->directories().isEmpty())
        m_watcher->removePaths(m_watcher->directories());
    const QFileInfo info(path());
    // Something inside an archive isn't on the disk to watch.
    if (path().isEmpty() || !info.exists())
        return;
    m_watcher->addPath(info.absoluteFilePath());
    m_watcher->addPath(info.absolutePath());
}

void ImageViewer::checkFiles() {
    const QString current = path();
    if (current.isEmpty())
        return;
    if (m_loading || m_saving == current) {
        m_changed->start(); // look again once it's read, or saved
        return;
    }
    // Neighbours read ahead may be out of date too, or gone.
    auto stale = [](const Preview &p) {
        const QFileInfo info(p.path);
        return !info.exists() || info.size() != p.size || info.lastModified() != p.modified;
    };
    for (auto it = m_cache.begin(); it != m_cache.end();) {
        if (it.key() != current && stale(it.value()))
            it = m_cache.erase(it);
        else
            ++it;
    }
    if (!QFileInfo::exists(current)) {
        // The next picture takes its place, or the one before at the end.
        const QString gone = QFileInfo(current).fileName();
        m_cache.remove(current);
        m_shuffled.removeAll(current);
        m_marked.removeAll(current);
        m_paths.removeAt(m_index);
        if (m_paths.isEmpty()) {
            m_index = -1;
            m_preview = Preview();
            clearMovie();
            stopSlideshow();
            watch();
            updateTitle();
            updateDetails();
            updatePanels();
            showMessage(tr("%1 has been deleted or moved.").arg(gone));
            emit loaded();
            return;
        }
        m_index = qMin(m_index, int(m_paths.size()) - 1);
        showCurrent();
        return;
    }
    if (m_preview.path == current && stale(m_preview)) {
        // Read again; the zoom and turn stay, as it's the same picture.
        m_cache.remove(current);
        m_facts.remove(current);
        m_askedFacts.remove(current);
        m_loading = true;
        request(current);
        return;
    }
    watch(); // saved as a new file with the same contents and time
}

void ImageViewer::showMessage(const QString &text) {
    m_message->setText(text);
    m_pages->setCurrentWidget(m_message);
}

QString ImageViewer::messageText() const {
    return m_pages->currentWidget() == m_message ? m_message->text() : QString();
}

QString ImageViewer::detailsText() const {
    return m_details->text();
}

void ImageViewer::updateTitle() {
    const QString name = QFileInfo(path()).fileName();
    if (name.isEmpty())
        setWindowTitle(tr("Image Viewer"));
    else if (m_paths.size() > 1)
        setWindowTitle(tr("%1 (%2 of %3) – Image Viewer").arg(name).arg(m_index + 1).arg(m_paths.size()));
    else
        setWindowTitle(tr("%1 – Image Viewer").arg(name));
}

void ImageViewer::updateDetails() {
    const Preview &p = m_preview;
    QStringList parts;
    if (!m_saving.isEmpty() && m_saving == p.path)
        parts << tr("Saving…");
    if (m_view->isCropping()) {
        if (m_view->crop().isEmpty()) {
            parts << tr("Drag over the part to keep; Escape stops");
        } else {
            // In the picture's own pixels, even when it's shown from fewer.
            QSize size = ImageConvert::cropOf(p.imageSize, m_view->uprightCrop()).size();
            if (m_view->quarterTurns() % 2)
                size.transpose();
            parts << tr("Keeping %1 × %2").arg(size.width()).arg(size.height())
                  << tr("Ctrl+S saves it, Ctrl+Shift+S saves another file, Escape stops");
        }
        m_details->setText(parts.join(QStringLiteral(" · ")));
        return;
    }
    if (!p.name.isEmpty())
        parts << p.name;
    if (m_paths.size() > 1)
        parts << tr("%1 of %2").arg(m_index + 1).arg(m_paths.size());
    if (p.imageSize.isValid())
        parts << tr("%1 × %2").arg(p.imageSize.width()).arg(p.imageSize.height());
    // How big it's shown, against the picture's own size.
    if ((p.kind == Preview::Kind::Image || p.kind == Preview::Kind::Animation) && !p.image.isNull() &&
        p.imageSize.isValid() && p.imageSize.width() > 0) {
        const int turned = m_view->quarterTurns() % 2 ? p.image.height() : p.image.width();
        const int own = m_view->quarterTurns() % 2 ? p.imageSize.height() : p.imageSize.width();
        if (own > 0)
            parts << tr("%1%").arg(qRound(m_view->scale() * 100.0 * turned / own));
    }
    if (m_view->gamma() != 1.0)
        parts << tr("gamma %1").arg(QLocale().toString(m_view->gamma(), 'f', 1));
    if (!m_marked.isEmpty())
        parts << tr("%n marked", nullptr, int(m_marked.size()));
    if (p.size >= 0)
        parts << FileModel::sizeText(p.size);
    if (p.modified.isValid())
        parts << QLocale().toString(p.modified, QLocale::ShortFormat);
    if (!p.note.isEmpty() && (p.kind == Preview::Kind::Image || p.kind == Preview::Kind::Animation))
        parts << p.note;
    m_details->setText(parts.join(QStringLiteral(" · ")));
}

void ImageViewer::setPanels(bool info, bool histogram) {
    if (info == m_infoShown && histogram == m_histogramShown)
        return;
    m_infoShown = info;
    m_histogramShown = histogram;
    updatePanels();
    emit panelsChanged(info, histogram);
}

QString ImageViewer::infoText() const {
    return m_info->isHidden() ? QString() : m_info->text();
}

void ImageViewer::copyPicture() {
    // As it's shown: turned, and lighter or darker.
    const QImage picture = m_view->painted();
    if (!picture.isNull() && !isLoading())
        QGuiApplication::clipboard()->setImage(picture);
}

void ImageViewer::setMarked(const QString &picture, bool on) {
    if (picture.isEmpty() || on == isMarked(picture))
        return;
    if (on)
        m_marked << picture;
    else
        m_marked.removeAll(picture);
    updateDetails();
    updatePanels();
}

void ImageViewer::clearMarks() {
    m_marked.clear();
    updateDetails();
    updatePanels();
}

void ImageViewer::setMouse(const Mouse &mouse) {
    m_mouse = mouse;
    m_view->setWheelSteps(mouse.wheelSteps);
}

QString ImageViewer::clickId(Click click) {
    switch (click) {
    case Click::Nothing: return QStringLiteral("nothing");
    case Click::FullScreen: return QStringLiteral("fullScreen");
    case Click::ActualSize: return QStringLiteral("actualSize");
    case Click::Close: return QStringLiteral("close");
    }
    return {};
}

ImageViewer::Click ImageViewer::clickFromId(const QString &id, Click otherwise) {
    for (const Click click : {Click::Nothing, Click::FullScreen, Click::ActualSize, Click::Close})
        if (clickId(click) == id)
            return click;
    return otherwise;
}

int ImageViewer::edgeStep(int x) const {
    if (!m_mouse.edgeClicks || m_view->isCropping())
        return 0;
    const int width = m_pages->width(), edge = qMax(40, width / 7);
    return x < edge ? -1 : x >= width - edge ? 1 : 0;
}

void ImageViewer::act(Click click) {
    switch (click) {
    case Click::Nothing:
        break;
    case Click::FullScreen:
        setFullScreen(!m_fullScreen);
        break;
    case Click::ActualSize:
        // And back again.
        m_view->setFit(!m_view->isFit());
        break;
    case Click::Close:
        // Once the click is over: the view is still busy with it.
        QTimer::singleShot(0, this, &QWidget::close);
        break;
    }
}

ImageViewer::Histogram ImageViewer::histogramOf(const QImage &image) {
    Histogram h{QList<int>(256), QList<int>(256), QList<int>(256), QList<int>(256)};
    if (image.isNull())
        return h;
    // Half a million pixels say as much as twenty million.
    const int step = qMax(1, int(std::sqrt(double(image.width()) * image.height() / 500000)));
    for (int y = 0; y < image.height(); y += step) {
        const QImage line = image.copy(0, y, image.width(), 1).convertToFormat(QImage::Format_ARGB32);
        const auto *pixels = reinterpret_cast<const QRgb *>(line.constScanLine(0));
        for (int x = 0; x < image.width(); x += step) {
            const QRgb pixel = pixels[x];
            if (qAlpha(pixel) == 0)
                continue;
            ++h.red[qRed(pixel)];
            ++h.green[qGreen(pixel)];
            ++h.blue[qBlue(pixel)];
            ++h.light[qGray(pixel)];
        }
    }
    return h;
}

void ImageViewer::changeGamma(int steps) {
    // Rounded, so ten steps up and ten down come back to 1.
    m_view->setGamma(qRound(m_view->gamma() * 10 + steps) / 10.0);
}

void ImageViewer::readFacts(const QString &file) {
    if (m_askedFacts.contains(file))
        return;
    m_askedFacts.insert(file);
    using Facts = std::optional<QList<QPair<QString, QString>>>;
    auto *watcher = new QFutureWatcher<Facts>(this);
    connect(watcher, &QFutureWatcher<Facts>::finished, this, [this, watcher, file] {
        watcher->deleteLater();
        // Saved again meanwhile, it has been asked anew.
        if (!m_askedFacts.contains(file))
            return;
        const Facts facts = watcher->result();
        if (!facts) {
            // Passed over; perhaps come back to.
            m_askedFacts.remove(file);
            if (file == path())
                updatePanels();
            return;
        }
        m_facts.insert(file, *facts);
        if (file == path())
            updatePanels();
    });
    // Not among the pictures being read, which would wait for ExifTool; and
    // not for one that has been stepped past.
    watcher->setFuture(QtConcurrent::run(MediaWork::pool(), [file, latest = m_latestFacts, mine = ++*m_latestFacts]() -> Facts {
        if (*latest != mine || MediaWork::stopping)
            return std::nullopt;
        QList<QPair<QString, QString>> facts;
        const FileTags::Values tags = FileTags::canRead(FileTags::Kind::Picture) ? FileTags::read(file) : FileTags::Values();
        for (const QString &field : FileTags::fields(FileTags::Kind::Picture))
            if (const QString value = tags.value(field).join(QStringLiteral(", ")); !value.isEmpty())
                facts << qMakePair(FileTags::title(field), value);
        return facts + FileTags::shotFacts(file);
    }));
}

void ImageViewer::updatePanels() {
    const Preview &p = m_preview;
    const bool shown = m_pages->currentWidget() == m_view;
    m_mark->setText(QStringLiteral("★ ") + tr("Marked"));
    m_mark->setVisible(isMarked(path()) && !path().isEmpty());
    m_info->setVisible(m_infoShown && shown);
    // Of one that moves, the picture that's up now.
    const QImage counted = m_histogramShown && shown ? (p.image.isNull() ? m_view->painted() : p.image) : QImage();
    m_histogram->setVisible(!counted.isNull());
    if (m_infoShown && shown) {
        QList<QPair<QString, QString>> rows{{tr("Name"), p.name}, {tr("Type"), p.mimeComment}};
        if (p.imageSize.isValid())
            rows << qMakePair(tr("Dimensions"), tr("%1 × %2").arg(p.imageSize.width()).arg(p.imageSize.height()));
        if (p.size >= 0)
            rows << qMakePair(tr("Size"), FileModel::sizeText(p.size));
        if (p.modified.isValid())
            rows << qMakePair(tr("Modified"), QLocale().toString(p.modified, QLocale::ShortFormat));
        rows += m_facts.value(p.path);
        QString text = QStringLiteral("<table>");
        for (const auto &[title, value] : std::as_const(rows)) {
            // A description can go on for pages.
            QString brief = value.simplified();
            if (brief.size() > 200)
                brief = brief.left(200) + QStringLiteral("…");
            text += QStringLiteral("<tr><td style='padding-right:12px; color:#bbbbbb'>%1</td><td>%2</td></tr>")
                        .arg(title.toHtmlEscaped(), brief.toHtmlEscaped());
        }
        m_info->setText(text + QStringLiteral("</table>"));
        readFacts(p.path);
    }
    if (!counted.isNull()) {
        const Histogram h = histogramOf(counted);
        const double ratio = devicePixelRatioF();
        QPixmap graph(QSize(256, 100) * ratio);
        graph.setDevicePixelRatio(ratio);
        graph.fill(Qt::transparent);
        QPainter painter(&graph);
        // Pure black and white can dwarf the rest; they're left to run off
        // the top.
        int most = 1;
        for (const QList<int> *channel : {&h.red, &h.green, &h.blue})
            most = qMax(most, *std::max_element(channel->cbegin() + 1, channel->cend() - 1));
        if (most == 1)
            for (const QList<int> *channel : {&h.red, &h.green, &h.blue})
                most = qMax(most, *std::max_element(channel->cbegin(), channel->cend()));
        painter.setCompositionMode(QPainter::CompositionMode_Plus);
        const auto draw = [&](const QList<int> &channel, const QColor &colour) {
            for (int i = 0; i < 256; ++i)
                painter.fillRect(QRectF(i, 100 - qMin(100.0, 100.0 * channel.at(i) / most), 1, 100), colour);
        };
        draw(h.red, QColor(200, 0, 0));
        draw(h.green, QColor(0, 200, 0));
        draw(h.blue, QColor(0, 0, 200));
        painter.end();
        m_histogram->setPixmap(graph);
    }
    placePanels();
}

void ImageViewer::placePanels() {
    constexpr int gap = 12;
    const QRect area = m_pages->geometry();
    m_info->setMaximumWidth(qMax(100, area.width() / 2));
    for (QLabel *panel : {m_info, m_histogram, m_mark}) {
        panel->adjustSize();
        panel->raise();
    }
    m_info->move(area.left() + gap, area.top() + gap);
    m_mark->move(area.right() - gap - m_mark->width(), area.top() + gap);
    m_histogram->move(area.right() - gap - m_histogram->width(), area.bottom() - gap - m_histogram->height());
}

void ImageViewer::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    // Once the layout has placed the picture.
    QTimer::singleShot(0, this, &ImageViewer::placePanels);
}

bool ImageViewer::canEdit() const {
    // One inside an archive isn't a file of its own.
    return m_preview.kind == Preview::Kind::Image && !m_loading && m_preview.path == path() && m_saving.isEmpty() &&
           QFileInfo::exists(path());
}

void ImageViewer::setCropping(bool on) {
    if (on == m_view->isCropping() || (on && !canEdit()))
        return;
    if (on)
        stopSlideshow();
    m_view->setCropping(on);
    m_details->setVisible(on || !m_fullScreen);
    updateDetails();
}

ImageConvert::Options ImageViewer::edits() const {
    ImageConvert::Options options;
    options.quality = 95;
    options.crop = m_view->uprightCrop();
    options.turn = m_view->turned();
    options.keepDate = false;
    return options;
}

bool ImageViewer::isEdited() const {
    return canEdit() && (!m_view->crop().isEmpty() || !m_view->turned().isNone());
}

void ImageViewer::save() {
    if (!isEdited())
        return;
    ImageConvert::Options options = edits();
    options.replace = true;
    m_saving = path();
    updateDetails();
    emit saveRequested(path(), options, path());
}

void ImageViewer::saveAs(const QString &chosen) {
    if (!canEdit())
        return;
    const QString source = path();
    const ImageConvert::Options wanted = edits();
    QString target = chosen;
    if (target.isEmpty()) {
        QStringList filters;
        QString first;
        // Beside the picture itself, not in a collection it's in.
        const QString real = Collections::resolve({source}).value(0, source);
        const QString suffix = QFileInfo(source).suffix().toLower();
        for (const ImageConvert::Format &format : ImageConvert::formats()) {
            if (!format.available)
                continue;
            filters << QStringLiteral("%1 (%2)").arg(format.title, QStringLiteral("*.") + format.extension);
            if (format.extension == suffix || (format.id == "jpeg" && suffix == "jpeg"))
                first = filters.constLast();
        }
        QString start = first.isEmpty() ? QFileInfo(real).path() + '/' + QFileInfo(real).completeBaseName() + ".jpg" : real;
        QString filter = first.isEmpty() ? filters.first() : first;
        while (target.isEmpty()) {
            QFileDialog dialog(this, tr("Save Picture As"), QFileInfo(start).path());
            dialog.setAcceptMode(QFileDialog::AcceptSave);
            dialog.setNameFilters(filters);
            dialog.selectNameFilter(filter);
            dialog.selectFile(QFileInfo(start).fileName());
            if (dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty())
                return;
            target = dialog.selectedFiles().constFirst();
            if (!QFileInfo(target).suffix().isEmpty())
                break;
            // Named without an extension: the kind chosen in the list. The
            // dialog hasn't asked about a file of that name, so it's shown
            // again with it.
            filter = dialog.selectedNameFilter();
            target += '.' + filter.section(QStringLiteral("*."), 1).remove(')');
            if (QFileInfo::exists(target)) {
                QMessageBox::warning(this, tr("Save Picture As"), tr("%1 already exists.").arg(QFileInfo(target).fileName()));
                start = target;
                target.clear();
            }
        }
    }
    // Stepped on meanwhile, or the picture's gone: nothing to save.
    if (path() != source || !canEdit())
        return;
    const QString suffix = QFileInfo(target).suffix().toLower();
    ImageConvert::Options options = wanted;
    for (const ImageConvert::Format &format : ImageConvert::formats())
        if (format.extension == suffix || (format.id == "jpeg" && suffix == "jpeg") || (format.id == "tiff" && suffix == "tiff"))
            options.format = format.id;
    if (options.format.isEmpty()) {
        QMessageBox::warning(this, tr("Save Picture As"),
                             tr("%1 doesn't end with a kind of picture CargoHatch can write, such as .jpg or .png.")
                                 .arg(QFileInfo(target).fileName()));
        return;
    }
    if (const QString to = QFileInfo(target).absoluteFilePath();
        to == QFileInfo(source).absoluteFilePath() || to == Collections::resolve({source}).value(0)) {
        options.replace = true;
        m_saving = source;
        updateDetails();
    }
    emit saveRequested(source, options, target);
}

void ImageViewer::savingDone(const QString &saved, bool ok) {
    if (m_saving != saved)
        return;
    m_saving.clear();
    if (ok) {
        m_cache.remove(saved);
        m_facts.remove(saved);
        m_askedFacts.remove(saved);
        if (saved == path()) {
            m_startAfresh = true;
            m_loading = true;
            request(saved);
            return;
        }
    }
    updateDetails();
    m_changed->start();
}

void ImageViewer::setFullScreen(bool on) {
    if (on == m_fullScreen)
        return;
    m_fullScreen = on;
    if (!on)
        stopSlideshow();
    m_details->setVisible(!on || m_view->isCropping());
    // Nothing but the picture, on black.
    m_view->setBackdrop(on ? QColor(Qt::black) : QColor());
    if (on) {
        m_wasMaximized = isMaximized();
        showFullScreen();
    } else if (m_wasMaximized) {
        showMaximized();
    } else {
        showNormal();
    }
}

void ImageViewer::setSlideTime(int msecs) {
    s_slideTime = msecs;
}

void ImageViewer::setScreenKeeper(std::function<void(bool)> keeper) {
    s_keepScreen = std::move(keeper);
}

void ImageViewer::setSlides(const Slides &slides) {
    if (slides == m_slides)
        return;
    const bool order = slides.random != m_slides.random;
    m_slides = slides;
    m_slides.seconds = qBound(1, slides.seconds, 3600);
    if (m_slideshow && order) {
        m_shuffled.clear();
        if (m_slides.random)
            shuffle();
    }
    waitForNextSlide();
}

void ImageViewer::changeSlides(const Slides &slides) {
    setSlides(slides);
    emit slidesChanged(m_slides);
}

void ImageViewer::shuffle() {
    m_shuffled = m_paths;
    std::shuffle(m_shuffled.begin(), m_shuffled.end(), *QRandomGenerator::global());
    // From the one shown.
    if (const int at = int(m_shuffled.indexOf(path())); at > 0)
        m_shuffled.move(at, 0);
}

void ImageViewer::startSlideshow() {
    if (m_slideshow || m_paths.isEmpty())
        return;
    setCropping(false);
    m_slideshow = true;
    m_paused = false;
    m_unshown = m_pages->currentWidget() == m_view ? 0 : 1;
    if (m_slides.random)
        shuffle();
    m_slidesFilled = !m_fullScreen;
    setFullScreen(true);
    keepScreenFor(this, true);
    // Over the picture and its own widgets, so moving the pointer is seen.
    for (QWidget *child : m_view->findChildren<QWidget *>()) {
        child->setMouseTracking(true);
        child->installEventFilter(this);
    }
    m_pointerTimer->start();
    waitForNextSlide();
    readAhead();
    emit slideshowChanged(true);
}

void ImageViewer::stopSlideshow() {
    if (!m_slideshow)
        return;
    m_slideshow = m_paused = false;
    m_shuffled.clear();
    m_slideTimer->stop();
    m_pointerTimer->stop();
    m_fade->stop();
    m_cover->hide();
    m_last = QPixmap();
    for (QWidget *child : m_view->findChildren<QWidget *>()) {
        child->removeEventFilter(this);
        child->unsetCursor();
    }
    m_view->viewport()->installEventFilter(this);
    unsetCursor();
    keepScreenFor(this, false);
    if (m_slidesFilled)
        setFullScreen(false);
    readAhead();
    emit slideshowChanged(false);
}

void ImageViewer::pauseSlideshow(bool pause) {
    if (!m_slideshow || pause == m_paused)
        return;
    m_paused = pause;
    keepScreenFor(this, !pause);
    waitForNextSlide();
}

void ImageViewer::waitForNextSlide() {
    m_slideTimer->stop();
    if (!m_slideshow || m_paused || m_loading)
        return;
    const bool shown = m_preview.kind == Preview::Kind::Image || m_preview.kind == Preview::Kind::Animation;
    // Nothing here can be shown: no racing round and round.
    if (!shown && m_unshown >= m_paths.size()) {
        stopSlideshow();
        return;
    }
    // One that can't be shown is soon passed.
    const int wait = s_slideTime > 0 ? s_slideTime : m_slides.seconds * 1000;
    m_slideTimer->start(shown ? wait : qMin(wait, 500));
}

void ImageViewer::nextSlide() {
    if (!m_slideshow || m_paused)
        return;
    // One picture has nowhere to go, and stays till it's stopped.
    if (m_paths.size() == 1 && m_slides.repeat)
        return;
    // Still busy with a menu or a window of its own.
    if (QApplication::activePopupWidget() || QApplication::activeModalWidget()) {
        m_slideTimer->start(500);
        return;
    }
    if (!step(1))
        stopSlideshow();
}

void ImageViewer::coverWithLast() {
    m_fade->stop();
    m_cover->hide();
    if (!m_slideshow || !m_slides.fade || !isVisible() || m_pages->currentWidget() != m_view)
        return;
    m_last = m_view->grab();
    m_cover->setPixmap(m_last);
    m_cover->setGeometry(m_pages->geometry());
    m_cover->show();
    m_cover->raise();
    m_fade->start();
}

void ImageViewer::hidePointer() {
    if (!m_slideshow || QApplication::activePopupWidget())
        return;
    for (QWidget *child : m_view->findChildren<QWidget *>())
        child->setCursor(Qt::BlankCursor);
}

bool ImageViewer::eventFilter(QObject *watched, QEvent *event) {
    // VWR-06: around a small picture, and where one can't be shown, the
    // mouse does as it does on a picture.
    if (watched == m_message || watched == m_view->viewport()) {
        switch (event->type()) {
        case QEvent::Wheel: {
            auto *wheel = static_cast<QWheelEvent *>(event);
            const int turned = wheel->angleDelta().y();
            if (m_mouse.wheelSteps && !(wheel->modifiers() & Qt::ControlModifier))
                m_view->turnWheel(turned / 120.0);
            else if (watched != m_message)
                m_view->zoomBy(std::pow(1.25, turned / 120.0));
            return true;
        }
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick: {
            auto *press = static_cast<QMouseEvent *>(event);
            if (press->button() == Qt::LeftButton) {
                if (const int edge = edgeStep(int(press->position().x())))
                    step(edge);
                else if (event->type() == QEvent::MouseButtonDblClick)
                    act(m_mouse.doubleClick);
            } else if (press->button() == Qt::BackButton || press->button() == Qt::ForwardButton) {
                step(press->button() == Qt::BackButton ? -1 : 1);
            } else if (press->button() == Qt::MiddleButton) {
                act(m_mouse.middleClick);
            }
            return true;
        }
        case QEvent::ContextMenu:
            showMenu(static_cast<QContextMenuEvent *>(event)->globalPos());
            return true;
        default:
            break;
        }
    }
    if (m_slideshow && event->type() == QEvent::MouseMove) {
        for (QWidget *child : m_view->findChildren<QWidget *>())
            child->unsetCursor();
        m_pointerTimer->start();
    }
    return QWidget::eventFilter(watched, event);
}

void ImageViewer::setEnlarge(bool enlarge) {
    if (enlarge == m_enlarge)
        return;
    m_enlarge = enlarge;
    m_view->setEnlarge(enlarge);
    emit enlargeChanged(enlarge);
}

void ImageViewer::showMenu(const QPoint &at) {
    QMenu menu(this);
    QAction *previous = menu.addAction(tr("Previous Picture"), this, [this] { step(-1); });
    previous->setEnabled(indexAt(-1) >= 0);
    QAction *next = menu.addAction(tr("Next Picture"), this, [this] { step(1); });
    next->setEnabled(indexAt(1) >= 0);
    menu.addSeparator();
    menu.addAction(tr("Zoom In"), this, [this] { m_view->zoomBy(1.25); });
    menu.addAction(tr("Zoom Out"), this, [this] { m_view->zoomBy(1 / 1.25); });
    QAction *fit = menu.addAction(tr("Fit to Window"), this, [this] { m_view->setFit(true); });
    fit->setEnabled(!m_view->isFit());
    menu.addAction(tr("Actual Size"), this, [this] { m_view->setFit(false); });
    QAction *enlarge = menu.addAction(tr("Enlarge Small Pictures to Fit"), this, [this](bool on) { setEnlarge(on); });
    enlarge->setCheckable(true);
    enlarge->setChecked(m_enlarge);
    menu.addSeparator();
    menu.addAction(tr("Rotate Left"), this, [this] { m_view->rotate(-1); });
    menu.addAction(tr("Rotate Right"), this, [this] { m_view->rotate(1); });
    menu.addAction(tr("Flip Horizontally"), this, [this] { m_view->flip(true); });
    menu.addAction(tr("Flip Vertically"), this, [this] { m_view->flip(false); });
    QAction *crop = menu.addAction(tr("Crop"), this, [this](bool on) { setCropping(on); });
    crop->setCheckable(true);
    crop->setChecked(m_view->isCropping());
    crop->setEnabled(canEdit());
    menu.addSeparator();
    menu.addAction(tr("Save"), this, &ImageViewer::save)->setEnabled(isEdited());
    menu.addAction(tr("Save As…"), this, [this] { saveAs(); })->setEnabled(canEdit());
    menu.addAction(tr("Copy"), this, &ImageViewer::copyPicture)->setEnabled(!m_view->painted().isNull());
    menu.addSeparator();
    QAction *mark = menu.addAction(tr("Mark"), this, [this](bool on) { setMarked(path(), on); });
    mark->setCheckable(true);
    mark->setChecked(isMarked(path()));
    mark->setEnabled(!path().isEmpty());
    QMenu *marks = menu.addMenu(tr("Marked Pictures"));
    marks->setEnabled(!m_marked.isEmpty());
    marks->addAction(tr("Look Through Them"), this, [this] {
        const QStringList all = m_marked;
        open(all, qMax(0, int(all.indexOf(path()))));
    });
    marks->addAction(tr("Select Them in the List"), this, &ImageViewer::selectMarkedWanted);
    if (m_fillCollections)
        m_fillCollections(marks->addMenu(tr("Add to Collection")));
    marks->addSeparator();
    marks->addAction(tr("Clear Marks"), this, &ImageViewer::clearMarks);
    QAction *linked = menu.addAction(tr("Keep in Step with the List"), this, [this](bool on) {
        m_linked = on;
        emit linkedChanged(on);
    });
    linked->setCheckable(true);
    linked->setChecked(m_linked);
    menu.addSeparator();
    QMenu *look = menu.addMenu(tr("Look Closer"));
    const auto toggle = [look](const QString &text, bool on, auto change) {
        QAction *action = look->addAction(text);
        action->setCheckable(true);
        action->setChecked(on);
        QObject::connect(action, &QAction::toggled, look, change);
    };
    toggle(tr("Information"), m_infoShown, [this](bool on) { setPanels(on, m_histogramShown); });
    toggle(tr("Histogram"), m_histogramShown, [this](bool on) { setPanels(m_infoShown, on); });
    toggle(tr("Magnifier"), m_view->isMagnifying(), [this](bool on) { m_view->setMagnifying(on); });
    look->addSeparator();
    look->addAction(tr("Lighter"), this, [this] { changeGamma(1); });
    look->addAction(tr("Darker"), this, [this] { changeGamma(-1); });
    look->addAction(tr("As It Is"), this, [this] { m_view->setGamma(1.0); })->setEnabled(m_view->gamma() != 1.0);
    menu.addSeparator();
    QAction *show = menu.addAction(m_slideshow ? tr("Stop Slideshow") : tr("Start Slideshow"), this,
                                   [this] { m_slideshow ? stopSlideshow() : startSlideshow(); });
    show->setEnabled(!m_paths.isEmpty());
    if (m_slideshow) {
        QAction *pause = menu.addAction(tr("Pause Slideshow"), this, [this](bool on) { pauseSlideshow(on); });
        pause->setCheckable(true);
        pause->setChecked(m_paused);
    }
    QMenu *slides = menu.addMenu(tr("Slideshow Options"));
    auto *times = new QActionGroup(slides);
    QList<int> seconds{2, 3, 5, 10, 20, 30, 60};
    if (!seconds.contains(m_slides.seconds)) {
        seconds << m_slides.seconds;
        std::sort(seconds.begin(), seconds.end());
    }
    for (const int each : std::as_const(seconds)) {
        QAction *time = slides->addAction(tr("%n seconds each", nullptr, each), this, [this, each] {
            Slides now = m_slides;
            now.seconds = each;
            changeSlides(now);
        });
        time->setCheckable(true);
        time->setChecked(each == m_slides.seconds);
        times->addAction(time);
    }
    slides->addSeparator();
    const auto option = [&](const QString &text, bool Slides::*value) {
        QAction *choice = slides->addAction(text, this, [this, value](bool on) {
            Slides now = m_slides;
            now.*value = on;
            changeSlides(now);
        });
        choice->setCheckable(true);
        choice->setChecked(m_slides.*value);
    };
    option(tr("Random Order"), &Slides::random);
    option(tr("Start Again After the Last"), &Slides::repeat);
    option(tr("Fade from One to the Next"), &Slides::fade);
    menu.addSeparator();
    QAction *full = menu.addAction(tr("Full Screen"), this, [this](bool on) { setFullScreen(on); });
    full->setCheckable(true);
    full->setChecked(m_fullScreen);
    menu.addAction(tr("Close"), this, &QWidget::close);
    menu.exec(at);
}

void ImageViewer::keyPressEvent(QKeyEvent *event) {
    const Qt::KeyboardModifiers modifiers = event->modifiers() & ~Qt::KeypadModifier;
    if (modifiers == Qt::ControlModifier && event->key() == Qt::Key_W) {
        close();
        return;
    }
    if (modifiers == Qt::ControlModifier && event->key() == Qt::Key_C) {
        copyPicture();
        return;
    }
    if (event->key() == Qt::Key_S && modifiers == Qt::ControlModifier) {
        save();
        return;
    }
    if (event->key() == Qt::Key_S && modifiers == (Qt::ControlModifier | Qt::ShiftModifier)) {
        saveAs();
        return;
    }
    if (modifiers != Qt::NoModifier && modifiers != Qt::ShiftModifier)
        return QWidget::keyPressEvent(event);
    switch (event->key()) {
    case Qt::Key_Right:
    case Qt::Key_Down:
    case Qt::Key_PageDown:
    case Qt::Key_Space:
        step(1);
        return;
    case Qt::Key_Left:
    case Qt::Key_Up:
    case Qt::Key_PageUp:
    case Qt::Key_Backspace:
        step(-1);
        return;
    case Qt::Key_Home:
        showFirst();
        return;
    case Qt::Key_End:
        showLast();
        return;
    case Qt::Key_Plus:
    case Qt::Key_Equal:
        m_view->zoomBy(1.25);
        return;
    case Qt::Key_Minus:
        m_view->zoomBy(1 / 1.25);
        return;
    case Qt::Key_0:
    case Qt::Key_Asterisk:
        m_view->setFit(true);
        return;
    case Qt::Key_1:
        m_view->setFit(false);
        return;
    case Qt::Key_L:
        m_view->rotate(-1);
        return;
    case Qt::Key_R:
        m_view->rotate(1);
        return;
    case Qt::Key_F:
    case Qt::Key_F11:
    case Qt::Key_Return:
    case Qt::Key_Enter:
        setFullScreen(!m_fullScreen);
        return;
    case Qt::Key_M:
        setMarked(path(), !isMarked(path()));
        return;
    case Qt::Key_I:
        setPanels(!m_infoShown, m_histogramShown);
        return;
    case Qt::Key_H:
        setPanels(m_infoShown, !m_histogramShown);
        return;
    case Qt::Key_Z:
        m_view->setMagnifying(!m_view->isMagnifying());
        return;
    case Qt::Key_G:
        changeGamma(modifiers & Qt::ShiftModifier ? -1 : 1);
        return;
    case Qt::Key_N:
        m_view->setGamma(1.0);
        return;
    case Qt::Key_C:
        setCropping(!m_view->isCropping());
        return;
    case Qt::Key_S:
    case Qt::Key_F5:
        m_slideshow ? stopSlideshow() : startSlideshow();
        return;
    case Qt::Key_P:
        pauseSlideshow(!m_paused);
        return;
    case Qt::Key_BracketLeft:
    case Qt::Key_BracketRight:
        if (m_slideshow) {
            // Slower and faster, as the time on the slide.
            Slides now = m_slides;
            now.seconds = qBound(1, now.seconds + (event->key() == Qt::Key_BracketRight ? 1 : -1), 3600);
            changeSlides(now);
        }
        return;
    case Qt::Key_Escape:
        if (m_view->isCropping())
            setCropping(false);
        else if (m_slideshow && !m_slidesFilled)
            stopSlideshow();
        else if (m_fullScreen)
            setFullScreen(false);
        else
            close();
        return;
    case Qt::Key_Q:
        close();
        return;
    default:
        QWidget::keyPressEvent(event);
    }
}

void ImageViewer::changeEvent(QEvent *event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        updateTitle();
        updateDetails();
    }
}

void ImageViewer::closeEvent(QCloseEvent *event) {
    // Leave it ready to open again as a window, holding nothing.
    stopSlideshow();
    setCropping(false);
    setFullScreen(false);
    clearMovie();
    m_cache.clear();
    m_facts.clear();
    m_askedFacts.clear();
    m_view->setGamma(1.0);
    m_view->setMagnifying(false);
    m_paths.clear();
    m_index = -1;
    m_preview = Preview();
    m_view->setImage(QImage());
    showMessage(QString());
    updatePanels();
    QWidget::closeEvent(event);
}

void ImageViewer::clearMovie() {
    if (m_movie) {
        m_movie->stop();
        delete m_movie;
        m_movie = nullptr;
    }
    delete m_movieData;
    m_movieData = nullptr;
}
