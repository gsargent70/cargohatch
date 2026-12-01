#include "imageview.h"

#include <QContextMenuEvent>
#include <QMouseEvent>
#include <QPainter>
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
        m_view = m_view * QTransform().rotate(90 * quarters);
        transform();
    }
    void flip(bool horizontal) {
        m_view = m_view * QTransform().scale(horizontal ? -1 : 1, horizontal ? 1 : -1);
        transform();
    }
    int turns() const { return m_turns; }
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
    void setBackdrop(const QColor &colour) {
        m_backdrop = colour;
        update();
    }

signals:
    void clicked();
    void doubleClicked();
    // The wheel turned over `at`, by `steps` notches (up is positive).
    void wheeled(double steps, const QPoint &at);
    void dragged(const QPoint &by);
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
        if (m_shown.hasAlphaChannel()) {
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
        painter.drawImage(r, m_shown);
    }
    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton) {
            m_pressed = event->globalPosition().toPoint();
            m_last = m_pressed;
            m_moved = false;
        }
    }
    void mouseDoubleClickEvent(QMouseEvent *event) override {
        mousePressEvent(event);
        if (event->button() == Qt::LeftButton)
            emit doubleClicked();
    }
    void mouseMoveEvent(QMouseEvent *event) override {
        if (!(event->buttons() & Qt::LeftButton))
            return;
        const QPoint now = event->globalPosition().toPoint();
        if ((now - m_pressed).manhattanLength() > 4)
            m_moved = true;
        if (m_moved) {
            emit dragged(now - m_last);
            m_last = now;
        }
    }
    void mouseReleaseEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton && !m_moved)
            emit clicked();
    }
    void wheelEvent(QWheelEvent *event) override {
        if (m_shown.isNull())
            return QWidget::wheelEvent(event);
        emit wheeled(event->angleDelta().y() / 120.0, event->position().toPoint());
        event->accept();
    }
    void contextMenuEvent(QContextMenuEvent *event) override { emit menuRequested(event->globalPos()); }

private:
    void transform() {
        m_shown = m_view.isIdentity() ? m_image : m_image.transformed(m_view);
        resizeToScale();
        update();
    }
    void resizeToScale() {
        if (!m_fit)
            resize(m_shown.size() * m_scale);
        update();
    }

    QImage m_image;
    QImage m_shown;
    bool m_fit = true;
    bool m_enlarge = false;
    double m_scale = 1.0;
    int m_turns = 0;
    QTransform m_view;
    QColor m_backdrop;
    QPoint m_pressed, m_last;
    bool m_moved = false;
};

ImageView::ImageView(QWidget *parent) : QScrollArea(parent), m_canvas(new ImageCanvas(this)) {
    setWidget(m_canvas);
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);
    setAlignment(Qt::AlignCenter);
    connect(m_canvas, &ImageCanvas::clicked, this, &ImageView::clicked);
    connect(m_canvas, &ImageCanvas::doubleClicked, this, &ImageView::doubleClicked);
    connect(m_canvas, &ImageCanvas::menuRequested, this, &ImageView::menuRequested);
    connect(m_canvas, &ImageCanvas::wheeled, this, [this](double steps, const QPoint &at) {
        zoomBy(std::pow(1.25, steps), at);
    });
    connect(m_canvas, &ImageCanvas::dragged, this, [this](const QPoint &by) {
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() - by.x());
        verticalScrollBar()->setValue(verticalScrollBar()->value() - by.y());
    });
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

QSize ImageView::shownSize() const {
    return m_canvas->shownSize();
}

QRect ImageView::imageRect() const {
    return m_canvas->imageRect();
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
