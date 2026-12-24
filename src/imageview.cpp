#include "imageview.h"

#include <QContextMenuEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QWheelEvent>

#include <cmath>

// Draws the picture fitted to its size, or at a scale of its own, turned
// and mirrored as asked.
class ImageCanvas : public QWidget {
    Q_OBJECT

public:
    explicit ImageCanvas(QWidget *parent) : QWidget(parent) {}

    void setImage(const QImage &image) {
        m_image = image;
        transform();
    }
    void resetOrientation() {
        m_turns = 0;
        m_turned = {};
        m_view = QTransform();
    }
    void setFit(bool fit) {
        m_fit = fit;
        if (!fit)
            m_scale = 1.0;
        resizeToScale();
    }
    bool isFit() const { return m_fit; }
    void setEnlarge(bool enlarge) {
        m_enlarge = enlarge;
        update();
    }
    void setScale(double scale) {
        m_fit = false;
        m_scale = scale;
        resizeToScale();
    }
    double scale() const {
        if (!m_fit || m_shown.isNull())
            return m_scale;
        return double(imageRect().width()) / m_shown.width();
    }
    void turn(int quarters) {
        m_turns = ((m_turns + quarters) % 4 + 4) % 4;
        m_turned = m_turned.then({false, ((quarters % 4) + 4) % 4});
        const QSize before = m_shown.size();
        const QRect crop = m_crop;
        m_view = m_view * QTransform().rotate(90 * quarters);
        transform();
        // The part chosen turns with the picture.
        if (!crop.isEmpty())
            setCrop(QImage::trueMatrix(QTransform().rotate(90 * quarters), before.width(), before.height()).mapRect(crop));
    }
    void flip(bool horizontal) {
        m_view = m_view * QTransform().scale(horizontal ? -1 : 1, horizontal ? 1 : -1);
        m_turned = m_turned.then({true, horizontal ? 0 : 2});
        transform();
        if (!m_crop.isEmpty())
            setCrop(horizontal ? QRect(m_shown.width() - m_crop.x() - m_crop.width(), m_crop.y(), m_crop.width(), m_crop.height())
                               : QRect(m_crop.x(), m_shown.height() - m_crop.y() - m_crop.height(), m_crop.width(), m_crop.height()));
    }
    int turns() const { return m_turns; }
    void setGamma(double gamma) {
        m_gamma = qBound(0.2, gamma, 5.0);
        // Once for all the presses that are waiting: every pixel changes.
        m_stale = true;
        update();
    }
    double gamma() const { return m_gamma; }
    const QImage &painted() {
        if (m_stale)
            colour();
        return m_drawn;
    }
    // The button that's down makes no click when it comes up.
    void endClick() { m_moved = true; }
    void setMagnifying(bool on) {
        m_magnifying = on;
        m_mouse = mapFromGlobal(QCursor::pos());
        setMouseTracking(m_cropping || m_magnifying);
        update();
    }
    bool isMagnifying() const { return m_magnifying; }
    ImageConvert::Turn turned() const { return m_turned; }
    void setCropping(bool on) {
        m_cropping = on;
        setMouseTracking(m_cropping || m_magnifying);
        if (!on) {
            unsetCursor();
            setCrop({});
        } else {
            setCursor(Qt::CrossCursor);
        }
        update();
    }
    bool isCropping() const { return m_cropping; }
    void setCrop(const QRect &crop) {
        const QRect fits = crop.intersected(m_shown.rect());
        if (fits == m_crop)
            return;
        m_crop = fits;
        update();
        emit cropChanged();
    }
    QRect crop() const { return m_crop; }
    QRectF uprightCrop() const {
        if (m_crop.isEmpty() || m_image.isNull())
            return {};
        const QRectF own = QImage::trueMatrix(m_view, m_image.width(), m_image.height()).inverted().mapRect(QRectF(m_crop));
        return QRectF(own.x() / m_image.width(), own.y() / m_image.height(), own.width() / m_image.width(), own.height() / m_image.height());
    }
    QSize shownSize() const { return m_shown.size(); }
    QRect imageRect() const {
        if (!m_fit || m_shown.isNull()) {
            const QSize size = m_shown.size() * m_scale;
            return QRect(QPoint(qMax(0, (width() - size.width()) / 2), qMax(0, (height() - size.height()) / 2)), size);
        }
        QSize size = m_shown.size();
        if (m_enlarge || size.width() > width() || size.height() > height())
            size.scale(this->size(), Qt::KeepAspectRatio);
        return QRect(QPoint((width() - size.width()) / 2, (height() - size.height()) / 2), size);
    }
    void setCheckered(bool on) {
        if (on == m_checkered)
            return;
        m_checkered = on;
        update();
    }
    void setBackdrop(const QColor &colour) {
        m_backdrop = colour;
        update();
    }

signals:
    void clicked(const QPoint &at);
    void doubleClicked(const QPoint &at);
    void middleClicked();
    void stepWanted(int delta);
    // The wheel turned over `at`, by `steps` notches (up is positive).
    void wheeled(double steps, const QPoint &at, bool control);
    void dragged(const QPoint &by);
    void cropChanged();
    void menuRequested(const QPoint &at);

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        if (m_backdrop.isValid())
            painter.fillRect(rect(), m_backdrop);
        if (m_shown.isNull())
            return;
        const QRect r = imageRect();
        // A checkerboard behind see-through images, so their edges show.
        if (m_checkered && m_shown.hasAlphaChannel()) {
            const QColor light = palette().color(QPalette::Base);
            const QColor dark = palette().color(QPalette::AlternateBase).darker(110);
            painter.save();
            painter.setClipRect(r);
            const int step = 8;
            for (int y = r.top(); y < r.bottom(); y += step)
                for (int x = r.left(); x < r.right(); x += step)
                    painter.fillRect(x, y, step, step, (((x - r.left()) / step + (y - r.top()) / step) % 2) ? dark : light);
            painter.restore();
        }
        // Enlarged pixels stay sharp, so detail can be seen.
        painter.setRenderHint(QPainter::SmoothPixmapTransform, scale() < 1.0);
        painter.drawImage(r, painted());
        if (m_cropping && !m_crop.isEmpty()) {
            // What's cut away is dimmed; the edge shows on any picture.
            const QRectF part = seen(m_crop);
            QPainterPath away;
            away.addRect(r);
            QPainterPath kept;
            kept.addRect(part);
            painter.fillPath(away.subtracted(kept), QColor(0, 0, 0, 150));
            painter.setPen(QPen(Qt::black, 1));
            painter.drawRect(part.adjusted(-1, -1, 0, 0));
            painter.setPen(QPen(Qt::white, 1, Qt::DashLine));
            painter.drawRect(part.adjusted(-1, -1, 0, 0));
        }
        if (m_magnifying && r.contains(m_mouse))
            paintGlass(painter, r);
    }
    void paintGlass(QPainter &painter, const QRect &r) {
        // At least the picture's own size, or three times what's shown.
        const double by = qMax(1.0, scale() * 3);
        const QPointF at((m_mouse.x() - r.x()) / scale(), (m_mouse.y() - r.y()) / scale());
        const QRectF from(at.x() - kGlass / by / 2, at.y() - kGlass / by / 2, kGlass / by, kGlass / by);
        const QRectF glass = glassRect();
        painter.save();
        painter.setClipRect(glass);
        painter.fillRect(glass, Qt::black);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, by < 2);
        // Only the part of it that's on the picture, in whole pixels, which
        // are drawn exactly where they belong.
        const QRect part = from.toAlignedRect().intersected(painted().rect());
        painter.drawImage(QRectF(glass.x() + (part.x() - from.x()) * by, glass.y() + (part.y() - from.y()) * by, part.width() * by, part.height() * by), m_drawn, part);
        painter.restore();
        painter.setPen(QPen(Qt::black, 3));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(glass);
        painter.setPen(QPen(Qt::white, 1));
        painter.drawRect(glass);
    }
    QRectF glassRect() const { return QRectF(m_mouse.x() - kGlass / 2, m_mouse.y() - kGlass / 2, kGlass, kGlass); }
    void leaveEvent(QEvent *) override {
        m_mouse = QPoint(-1000, -1000);
        if (m_magnifying)
            update();
    }
    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton) {
            m_pressed = event->globalPosition().toPoint();
            m_last = m_pressed;
            m_moved = false;
            if (m_cropping)
                startCrop(event->position());
        }
    }
    void mouseDoubleClickEvent(QMouseEvent *event) override {
        mousePressEvent(event);
        if (event->button() == Qt::LeftButton && !m_cropping)
            emit doubleClicked(event->position().toPoint());
    }
    void mouseMoveEvent(QMouseEvent *event) override {
        if (m_magnifying) {
            const QRectF before = glassRect();
            m_mouse = event->position().toPoint();
            update(before.united(glassRect()).toAlignedRect().adjusted(-3, -3, 3, 3));
        }
        if (!(event->buttons() & Qt::LeftButton)) {
            if (m_cropping)
                setCursor(cursorFor(edgesAt(event->position())));
            return;
        }
        if (m_cropping) {
            dragCrop(event->position(), event->modifiers() & Qt::ShiftModifier);
            return;
        }
        const QPoint now = event->globalPosition().toPoint();
        if ((now - m_pressed).manhattanLength() > 4)
            m_moved = true;
        if (m_moved) {
            emit dragged(now - m_last);
            m_last = now;
        }
    }
    void mouseReleaseEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton && !m_moved && !m_cropping)
            emit clicked(event->position().toPoint());
        else if (event->button() == Qt::MiddleButton)
            emit middleClicked();
        else if (event->button() == Qt::BackButton || event->button() == Qt::ForwardButton)
            emit stepWanted(event->button() == Qt::BackButton ? -1 : 1);
    }
    void wheelEvent(QWheelEvent *event) override {
        if (m_shown.isNull())
            return QWidget::wheelEvent(event);
        emit wheeled(event->angleDelta().y() / 120.0, event->position().toPoint(), event->modifiers() & Qt::ControlModifier);
        event->accept();
    }
    void contextMenuEvent(QContextMenuEvent *event) override { emit menuRequested(event->globalPos()); }

private:
    // Where a part of the picture is on the canvas, and back.
    QRectF seen(const QRect &part) const {
        const QRectF r = imageRect();
        const double x = r.width() / m_shown.width(), y = r.height() / m_shown.height();
        return QRectF(r.x() + part.x() * x, r.y() + part.y() * y, part.width() * x, part.height() * y);
    }
    QPoint inPicture(const QPointF &at) const {
        const QRectF r = imageRect();
        return QPoint(qBound(0, qRound((at.x() - r.x()) * m_shown.width() / r.width()), m_shown.width()),
                      qBound(0, qRound((at.y() - r.y()) * m_shown.height() / r.height()), m_shown.height()));
    }
    // The edges of the part under the mouse; all of them for its inside.
    Qt::Edges edgesAt(const QPointF &at) const {
        if (m_crop.isEmpty())
            return {};
        const QRectF part = seen(m_crop);
        constexpr double reach = 8;
        if (!part.adjusted(-reach, -reach, reach, reach).contains(at))
            return {};
        Qt::Edges edges;
        if (qAbs(at.x() - part.left()) <= reach)
            edges |= Qt::LeftEdge;
        else if (qAbs(at.x() - part.right()) <= reach)
            edges |= Qt::RightEdge;
        if (qAbs(at.y() - part.top()) <= reach)
            edges |= Qt::TopEdge;
        else if (qAbs(at.y() - part.bottom()) <= reach)
            edges |= Qt::BottomEdge;
        return edges ? edges : Qt::LeftEdge | Qt::RightEdge | Qt::TopEdge | Qt::BottomEdge;
    }
    static Qt::CursorShape cursorFor(Qt::Edges edges) {
        const bool x = edges & (Qt::LeftEdge | Qt::RightEdge), y = edges & (Qt::TopEdge | Qt::BottomEdge);
        if (edges == (Qt::LeftEdge | Qt::RightEdge | Qt::TopEdge | Qt::BottomEdge))
            return Qt::SizeAllCursor;
        if (x && y)
            return bool(edges & Qt::LeftEdge) == bool(edges & Qt::TopEdge) ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor;
        return x ? Qt::SizeHorCursor : y ? Qt::SizeVerCursor : Qt::CrossCursor;
    }
    void startCrop(const QPointF &at) {
        m_edges = edgesAt(at);
        m_from = inPicture(at);
        m_before = m_crop;
        if (!m_edges)
            setCrop({});
    }
    void dragCrop(const QPointF &at, bool keepShape) {
        const QPoint now = inPicture(at);
        if (m_edges == (Qt::LeftEdge | Qt::RightEdge | Qt::TopEdge | Qt::BottomEdge)) {
            QPoint to = m_before.topLeft() + now - m_from;
            to.setX(qBound(0, to.x(), m_shown.width() - m_before.width()));
            to.setY(qBound(0, to.y(), m_shown.height() - m_before.height()));
            setCrop(QRect(to, m_before.size()));
            return;
        }
        // The corner that stays, and the one that goes with the mouse.
        QPoint fixed = m_from, moving = now;
        if (m_edges) {
            const QPoint least = m_before.topLeft(), most(m_before.x() + m_before.width(), m_before.y() + m_before.height());
            fixed = QPoint(m_edges & Qt::LeftEdge ? most.x() : least.x(), m_edges & Qt::TopEdge ? most.y() : least.y());
            moving = QPoint(m_edges & Qt::LeftEdge    ? now.x()
                            : m_edges & Qt::RightEdge ? now.x()
                                                      : most.x(),
                            m_edges & Qt::TopEdge      ? now.y()
                            : m_edges & Qt::BottomEdge ? now.y()
                                                       : most.y());
        }
        if (keepShape) {
            // As big as fits the drag, so it never runs off the picture.
            const QPoint span = moving - fixed;
            const double share = qMin(double(qAbs(span.x())) / m_shown.width(), double(qAbs(span.y())) / m_shown.height());
            moving = fixed + QPoint(qRound(m_shown.width() * share) * (span.x() < 0 ? -1 : 1),
                                    qRound(m_shown.height() * share) * (span.y() < 0 ? -1 : 1));
        }
        setCrop(QRect(QPoint(qMin(fixed.x(), moving.x()), qMin(fixed.y(), moving.y())),
                      QSize(qAbs(moving.x() - fixed.x()), qAbs(moving.y() - fixed.y()))));
    }

    void transform() {
        m_shown = m_view.isIdentity() ? m_image : m_image.transformed(m_view);
        colour();
        resizeToScale();
        update();
    }
    // What's painted: the picture, lighter or darker.
    void colour() {
        m_stale = false;
        if (m_gamma == 1.0 || m_shown.isNull()) {
            m_drawn = m_shown;
            return;
        }
        uchar table[256];
        for (int i = 0; i < 256; ++i)
            table[i] = uchar(qRound(255 * std::pow(i / 255.0, 1 / m_gamma)));
        m_drawn = m_shown.convertToFormat(m_shown.hasAlphaChannel() ? QImage::Format_ARGB32 : QImage::Format_RGB32);
        for (int y = 0; y < m_drawn.height(); ++y) {
            auto *line = reinterpret_cast<QRgb *>(m_drawn.scanLine(y));
            for (int x = 0; x < m_drawn.width(); ++x)
                line[x] = qRgba(table[qRed(line[x])], table[qGreen(line[x])], table[qBlue(line[x])], qAlpha(line[x]));
        }
    }
    void resizeToScale() {
        if (!m_fit)
            resize(m_shown.size() * m_scale);
        update();
    }

    QImage m_image;
    QImage m_shown;
    QImage m_drawn;
    double m_gamma = 1.0;
    bool m_stale = false;
    bool m_magnifying = false;
    QPoint m_mouse{-1000, -1000};
    static constexpr double kGlass = 260;
    bool m_fit = true;
    bool m_enlarge = false;
    double m_scale = 1.0;
    int m_turns = 0;
    ImageConvert::Turn m_turned;
    bool m_cropping = false;
    QRect m_crop, m_before;
    Qt::Edges m_edges;
    QPoint m_from;
    QTransform m_view;
    QColor m_backdrop;
    bool m_checkered = true;
    QPoint m_pressed, m_last;
    bool m_moved = false;
};

ImageView::ImageView(QWidget *parent) : QScrollArea(parent), m_canvas(new ImageCanvas(this)) {
    setWidget(m_canvas);
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);
    setAlignment(Qt::AlignCenter);
    connect(m_canvas, &ImageCanvas::clicked, this, [this](const QPoint &at) {
        emit clicked();
        emit clickedAt(m_canvas->mapTo(viewport(), at));
    });
    connect(m_canvas, &ImageCanvas::doubleClicked, this, [this](const QPoint &at) {
        emit doubleClicked();
        emit doubleClickedAt(m_canvas->mapTo(viewport(), at));
    });
    connect(m_canvas, &ImageCanvas::middleClicked, this, &ImageView::middleClicked);
    connect(m_canvas, &ImageCanvas::stepWanted, this, &ImageView::stepWanted);
    connect(m_canvas, &ImageCanvas::cropChanged, this, &ImageView::cropChanged);
    connect(m_canvas, &ImageCanvas::menuRequested, this, &ImageView::menuRequested);
    connect(m_canvas, &ImageCanvas::wheeled, this, [this](double steps, const QPoint &at, bool control) {
        if (m_wheelSteps && !control) {
            turnWheel(steps);
            return;
        }
        zoomBy(std::pow(1.25, steps), at);
    });
    connect(m_canvas, &ImageCanvas::dragged, this, [this](const QPoint &by) {
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() - by.x());
        verticalScrollBar()->setValue(verticalScrollBar()->value() - by.y());
    });
}

void ImageView::turnWheel(double notches) {
    // Turned back the other way, it starts afresh.
    m_turnedBy = m_turnedBy * notches < 0 ? notches : m_turnedBy + notches;
    if (qAbs(m_turnedBy) < 1)
        return;
    const int delta = m_turnedBy > 0 ? -1 : 1;
    m_turnedBy = 0;
    emit stepWanted(delta);
}

void ImageView::setImage(const QImage &image) {
    m_canvas->setImage(image);
}

void ImageView::resetOrientation() {
    m_canvas->resetOrientation();
}

void ImageView::setFit(bool fit) {
    setWidgetResizable(fit);
    m_canvas->setFit(fit);
    emit zoomChanged();
}

bool ImageView::isFit() const {
    return m_canvas->isFit();
}

void ImageView::setEnlarge(bool enlarge) {
    m_canvas->setEnlarge(enlarge);
    emit zoomChanged();
}

void ImageView::zoomBy(double factor, QPoint at) {
    if (m_canvas->shownSize().isEmpty())
        return;
    const double before = m_canvas->scale();
    const QSize shown = m_canvas->shownSize();
    const double least = qMin(1.0, 32.0 / qMax(shown.width(), shown.height()));
    const double after = qBound(least, before * factor, 16.0);
    if (qFuzzyCompare(after, before))
        return;
    // Keep the point under the mouse (or the middle) where it is.
    const QRect r = m_canvas->imageRect();
    if (at.x() < 0)
        at = m_canvas->mapFrom(viewport(), viewport()->rect().center());
    const QPointF inImage = QPointF(at - r.topLeft()) / before;
    const QPoint inView = m_canvas->mapTo(viewport(), at);
    setWidgetResizable(false);
    m_canvas->setScale(after);
    const QRect now = m_canvas->imageRect();
    horizontalScrollBar()->setValue(int(now.left() + inImage.x() * after - inView.x()));
    verticalScrollBar()->setValue(int(now.top() + inImage.y() * after - inView.y()));
    emit zoomChanged();
}

double ImageView::scale() const {
    return m_canvas->scale();
}

void ImageView::rotate(int quarters) {
    m_canvas->turn(quarters);
    emit zoomChanged();
}

void ImageView::flip(bool horizontal) {
    m_canvas->flip(horizontal);
}

int ImageView::quarterTurns() const {
    return m_canvas->turns();
}

ImageConvert::Turn ImageView::turned() const {
    return m_canvas->turned();
}

void ImageView::setGamma(double gamma) {
    m_canvas->setGamma(gamma);
    emit zoomChanged();
}

double ImageView::gamma() const {
    return m_canvas->gamma();
}

void ImageView::setMagnifying(bool on) {
    m_canvas->setMagnifying(on);
}

bool ImageView::isMagnifying() const {
    return m_canvas->isMagnifying();
}

void ImageView::endClick() {
    m_canvas->endClick();
}

QImage ImageView::painted() const {
    return m_canvas->painted();
}

void ImageView::setCropping(bool on) {
    m_canvas->setCropping(on);
}

bool ImageView::isCropping() const {
    return m_canvas->isCropping();
}

void ImageView::setCrop(const QRect &crop) {
    m_canvas->setCrop(crop);
}

QRect ImageView::crop() const {
    return m_canvas->crop();
}

QRectF ImageView::uprightCrop() const {
    return m_canvas->uprightCrop();
}

QSize ImageView::shownSize() const {
    return m_canvas->shownSize();
}

QRect ImageView::imageRect() const {
    return m_canvas->imageRect();
}

void ImageView::setCheckered(bool on) {
    m_canvas->setCheckered(on);
}

void ImageView::setBackdrop(const QColor &colour) {
    m_canvas->setBackdrop(colour);
    viewport()->setAutoFillBackground(colour.isValid());
    if (!colour.isValid())
        return;
    QPalette p = palette();
    p.setColor(QPalette::Window, colour);
    viewport()->setPalette(p);
}

#include "imageview.moc"
