#include "imageviewer.h"

#include "filemodel.h"
#include "imageformats.h"
#include "imageview.h"

#include <QApplication>
#include <QBuffer>
#include <QCloseEvent>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QMovie>
#include <QScreen>
#include <QStackedWidget>
#include <QThreadPool>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrent>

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

} // namespace

ImageViewer::ImageViewer(QWidget *parent)
    : QWidget(parent, Qt::Window),
      m_pool(readPool()),
      m_watcher(new QFileSystemWatcher(this)),
      m_changed(new QTimer(this)),
      m_pages(new QStackedWidget(this)),
      m_message(new QLabel(m_pages)),
      m_view(new ImageView(m_pages)),
      m_details(new QLabel(this)) {
    setObjectName("imageViewer");
    setAttribute(Qt::WA_DeleteOnClose, false);
    m_message->setAlignment(Qt::AlignCenter);
    m_message->setWordWrap(true);
    m_message->setTextFormat(Qt::PlainText);
    m_message->setMargin(24);
    m_message->setForegroundRole(QPalette::PlaceholderText);
    m_pages->addWidget(m_message);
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
    connect(m_view, &ImageView::doubleClicked, this, [this] { setFullScreen(!m_fullScreen); });
    connect(m_view, &ImageView::menuRequested, this, &ImageViewer::showMenu);
    connect(m_view, &ImageView::zoomChanged, this, &ImageViewer::updateDetails);
    // Saving often comes as a burst of changes; look once they settle.
    m_changed->setSingleShot(true);
    m_changed->setInterval(300);
    connect(m_changed, &QTimer::timeout, this, &ImageViewer::checkFiles);
    connect(m_watcher, &QFileSystemWatcher::fileChanged, m_changed, qOverload<>(&QTimer::start));
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, m_changed, qOverload<>(&QTimer::start));

    // Most of the screen, to start with.
    if (const QScreen *screen = parent && parent->screen() ? parent->screen() : QApplication::primaryScreen())
        resize(screen->availableGeometry().size() * 4 / 5);
    showMessage(QString());
}

ImageViewer::~ImageViewer() {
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
    showCurrent();
}

bool ImageViewer::step(int delta) {
    const int to = m_index + delta;
    if (m_paths.isEmpty() || to < 0 || to >= m_paths.size())
        return false;
    m_index = to;
    m_direction = delta < 0 ? -1 : 1;
    showCurrent();
    return true;
}

void ImageViewer::showFirst() {
    if (!m_paths.isEmpty())
        step(-m_index);
}

void ImageViewer::showLast() {
    if (!m_paths.isEmpty())
        step(int(m_paths.size()) - 1 - m_index);
}

void ImageViewer::showCurrent() {
    updateTitle();
    const QString current = path();
    if (current.isEmpty()) {
        m_loading = false;
        present(Preview());
        return;
    }
    // Keep only what's near: the one shown and its neighbours.
    for (auto it = m_cache.begin(); it != m_cache.end();) {
        const int at = int(m_paths.indexOf(it.key()));
        if (at < 0 || qAbs(at - m_index) > 1)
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
        const int at = int(m_paths.indexOf(file));
        if (at < 0 || qAbs(at - m_index) > 1)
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
        const int at = m_index + delta;
        if (at >= 0 && at < m_paths.size())
            request(m_paths[at]);
    }
}

void ImageViewer::present(const Preview &preview) {
    const bool samePath = preview.path == m_preview.path && !preview.path.isEmpty();
    m_preview = preview;
    clearMovie();
    using Kind = Preview::Kind;
    switch (preview.kind) {
    case Kind::Image:
    case Kind::Animation:
        // A new picture starts upright and fitted.
        if (!samePath) {
            m_view->resetOrientation();
            m_view->setFit(true);
        }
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
    watch();
    readAhead();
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
    if (m_loading) {
        m_changed->start(); // look again once it's read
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
        m_paths.removeAt(m_index);
        if (m_paths.isEmpty()) {
            m_index = -1;
            m_preview = Preview();
            clearMovie();
            watch();
            updateTitle();
            updateDetails();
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
    if (p.size >= 0)
        parts << FileModel::sizeText(p.size);
    if (p.modified.isValid())
        parts << QLocale().toString(p.modified, QLocale::ShortFormat);
    if (!p.note.isEmpty() && (p.kind == Preview::Kind::Image || p.kind == Preview::Kind::Animation))
        parts << p.note;
    m_details->setText(parts.join(QStringLiteral(" · ")));
}

void ImageViewer::setFullScreen(bool on) {
    if (on == m_fullScreen)
        return;
    m_fullScreen = on;
    m_details->setVisible(!on);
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
    previous->setEnabled(m_index > 0);
    QAction *next = menu.addAction(tr("Next Picture"), this, [this] { step(1); });
    next->setEnabled(m_index + 1 < m_paths.size());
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
    case Qt::Key_Escape:
        if (m_fullScreen)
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
    setFullScreen(false);
    clearMovie();
    m_cache.clear();
    m_paths.clear();
    m_index = -1;
    m_preview = Preview();
    m_view->setImage(QImage());
    showMessage(QString());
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
