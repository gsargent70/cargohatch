#include "modelview.h"

#include "model3d.h"

#include <QContextMenuEvent>
#include <QFutureWatcher>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QThreadPool>
#include <QTimer>
#include <QWheelEvent>
#include <QtConcurrent>

#include <cmath>

namespace {

// Drawing uses all the cores itself, so one or two pictures at a time will
// do. Never destroyed, so quitting doesn't wait for it.
QThreadPool *drawPool() {
    static QThreadPool *pool = [] {
        auto *p = new QThreadPool;
        p->setMaxThreadCount(2);
        return p;
    }();
    return pool;
}

} // namespace

ModelView::ModelView(QWidget *parent) : QWidget(parent), m_still(new QTimer(this)) {
    setObjectName("modelView");
    setFocusPolicy(Qt::ClickFocus);
    m_still->setSingleShot(true);
    m_still->setInterval(120);
    connect(m_still, &QTimer::timeout, this, [this] {
        m_moving = false;
        draw();
    });
}

ModelView::~ModelView() {
    *m_gone = true;
}

void ModelView::setModel(const std::shared_ptr<const Model3D> &model, bool keepView) {
    m_model = model;
    ++*m_modelNumber;
    if (!keepView)
        m_view = {};
    // The last one's picture isn't this one's.
    m_picture = {};
    changed(false);
}

void ModelView::setView(const ModelPicture::View &view) {
    if (view == m_view)
        return;
    m_view = view;
    m_view.tilt = qBound(-90.0, m_view.tilt, 90.0);
    m_view.turn = std::fmod(m_view.turn, 360.0);
    m_view.zoom = qBound(0.1, m_view.zoom, 200.0);
    changed(true);
}

void ModelView::resetView() {
    setView({});
}

void ModelView::zoomBy(double factor, QPoint at) {
    ModelPicture::View view = m_view;
    view.zoom = qBound(0.1, view.zoom * factor, 200.0);
    const double by = view.zoom / m_view.zoom, side = qMax(1, qMin(width(), height()));
    // What's under the pointer stays there.
    const QPointF from = at.x() < 0 ? QPointF() : (QPointF(at) - QPointF(width() / 2.0, height() / 2.0)) / side;
    view.moved = from + (view.moved - from) * by;
    setView(view);
}

void ModelView::turnBy(double turn, double tilt) {
    ModelPicture::View view = m_view;
    view.turn += turn;
    view.tilt = qBound(-90.0, view.tilt + tilt, 90.0);
    setView(view);
}

void ModelView::setWireframe(bool on) {
    if (on == m_wireframe)
        return;
    m_wireframe = on;
    changed(false);
}

void ModelView::setGrid(bool on) {
    m_grid = on;
    update();
}

int ModelView::gridStep() const {
    if (!m_model)
        return 10;
    // A centimetre, as print beds are marked, unless that's too many lines.
    const double most = qMax(m_model->size().x(), m_model->size().y());
    double step = 10;
    while (most / step > 60 && step < 1e8)
        step *= 10;
    return int(step);
}

bool ModelView::isDrawing() const {
    return m_model && (m_running || m_drawn != m_change || !m_smooth);
}

void ModelView::changed(bool moving) {
    ++m_change;
    m_moving = moving;
    if (moving)
        m_still->start();
    else
        m_still->stop();
    draw();
    update();
}

void ModelView::draw() {
    // One at a time: the newest is drawn once this one's done.
    if (m_running || !m_model || !isVisible() || size().isEmpty())
        return;
    const bool smooth = !m_moving;
    if (m_drawn == m_change && (m_smooth || !smooth))
        return;
    const QSize pixels = (QSizeF(size()) * devicePixelRatioF()).toSize();
    ModelPicture::Look look;
    look.color = modelColor();
    look.wireframe = m_wireframe;
    look.smooth = smooth;
    m_running = true;
    auto *watcher = new QFutureWatcher<QImage>(this);
    connect(watcher, &QFutureWatcherBase::finished, this,
            [this, watcher, change = m_change, smooth, view = m_view, model = m_model, ratio = devicePixelRatioF()] {
                watcher->deleteLater();
                m_running = false;
                if (const QImage picture = watcher->result(); model == m_model && !picture.isNull()) {
                    m_picture = picture;
                    m_picture.setDevicePixelRatio(ratio);
                    m_pictureView = view;
                    m_drawn = change;
                    m_smooth = smooth;
                    update();
                }
                draw();
            });
    watcher->setFuture(QtConcurrent::run(
        drawPool(), [model = m_model, view = m_view, pixels, look, gone = m_gone, latest = m_modelNumber, mine = int(*m_modelNumber)] {
            return ModelPicture::draw(*model, view, pixels, look, [&] { return !*gone && *latest == mine; });
        }));
}

QColor ModelView::modelColor() const {
    // A light grey with a little of the theme's accent.
    const QColor accent = palette().color(QPalette::Highlight), plain(0xd4, 0xda, 0xe0);
    const auto mix = [](int a, int b) { return (a * 17 + b * 3) / 20; };
    return QColor(mix(plain.red(), accent.red()), mix(plain.green(), accent.green()), mix(plain.blue(), accent.blue()));
}

void ModelView::paintGrid(QPainter &painter) const {
    const QVector3D low = m_model->low, high = m_model->high;
    const double step = gridStep();
    // A square or more beyond the model on every side.
    const double x0 = (std::floor(low.x() / step) - 1) * step, x1 = (std::ceil(high.x() / step) + 1) * step;
    const double y0 = (std::floor(low.y() / step) - 1) * step, y1 = (std::ceil(high.y() / step) + 1) * step;
    QColor color = palette().color(QPalette::WindowText);
    const auto at = [&](double x, double y) { return ModelPicture::place(*m_model, m_view, size(), x, y, low.z()); };
    painter.setRenderHint(QPainter::Antialiasing);
    const auto line = [&](double place, const QPointF &a, const QPointF &b) {
        color.setAlphaF(std::fmod(std::abs(std::round(place / step)), 5) == 0 ? 0.28f : 0.13f);
        painter.setPen(QPen(color, 1));
        painter.drawLine(a, b);
    };
    for (int i = 0; x0 + i * step <= x1 + step / 2; ++i)
        line(x0 + i * step, at(x0 + i * step, y0), at(x0 + i * step, y1));
    for (int i = 0; y0 + i * step <= y1 + step / 2; ++i)
        line(y0 + i * step, at(x0, y0 + i * step), at(x1, y0 + i * step));
}

void ModelView::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    if (!m_model)
        return;
    // The model stands on it, so from above it's behind the model wherever
    // they meet, and from below in front.
    const bool under = m_view.tilt < 0;
    if (m_grid && !under)
        paintGrid(painter);
    if (!m_picture.isNull()) {
        painter.save();
        if (m_pictureView.zoom != m_view.zoom || m_pictureView.moved != m_view.moved ||
            m_picture.size() != (QSizeF(size()) * devicePixelRatioF()).toSize()) {
            // The last picture where the next will be, until it's drawn.
            const double side = qMin(width(), height()), by = m_view.zoom / m_pictureView.zoom;
            painter.translate(QPointF(width() / 2.0, height() / 2.0) + m_view.moved * side);
            painter.scale(by, by);
            const QSizeF was = m_picture.deviceIndependentSize();
            painter.translate(-QPointF(was.width() / 2, was.height() / 2) -
                              m_pictureView.moved * qMin(was.width(), was.height()));
        }
        painter.drawImage(QPointF(0, 0), m_picture);
        painter.restore();
    }
    if (m_grid && under)
        paintGrid(painter);
    if (m_drawn != m_change)
        const_cast<ModelView *>(this)->draw(); // shown for the first time
}

void ModelView::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    changed(true);
}

void ModelView::changeEvent(QEvent *event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange)
        changed(false);
}

void ModelView::mousePressEvent(QMouseEvent *event) {
    m_last = event->position().toPoint();
    if (event->button() == Qt::LeftButton || event->button() == Qt::MiddleButton)
        event->accept();
    else
        QWidget::mousePressEvent(event);
}

void ModelView::mouseMoveEvent(QMouseEvent *event) {
    const QPoint at = event->position().toPoint(), by = at - m_last;
    m_last = at;
    if (!(event->buttons() & (Qt::LeftButton | Qt::MiddleButton)) || by.isNull())
        return;
    if ((event->buttons() & Qt::MiddleButton) || (event->modifiers() & Qt::ShiftModifier)) {
        ModelPicture::View view = m_view;
        view.moved += QPointF(by) / qMax(1, qMin(width(), height()));
        setView(view);
        return;
    }
    // Across the view is half a turn.
    const double degrees = 180.0 / qMax(100, qMin(width(), height()));
    turnBy(by.x() * degrees, by.y() * degrees);
}

void ModelView::mouseReleaseEvent(QMouseEvent *event) {
    event->accept();
}

void ModelView::mouseDoubleClickEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton)
        resetView();
}

void ModelView::wheelEvent(QWheelEvent *event) {
    if (event->angleDelta().y())
        zoomBy(std::pow(1.2, event->angleDelta().y() / 120.0), event->position().toPoint());
    event->accept();
}

void ModelView::contextMenuEvent(QContextMenuEvent *event) {
    emit menuRequested(event->globalPos());
}

void ModelView::keyPressEvent(QKeyEvent *event) {
    switch (event->modifiers() & ~(Qt::KeypadModifier | Qt::ShiftModifier) ? 0 : event->key()) {
    case Qt::Key_Left:
        return turnBy(-15, 0);
    case Qt::Key_Right:
        return turnBy(15, 0);
    case Qt::Key_Up:
        return turnBy(0, -15);
    case Qt::Key_Down:
        return turnBy(0, 15);
    case Qt::Key_Plus:
    case Qt::Key_Equal:
        return zoomBy(1.25);
    case Qt::Key_Minus:
        return zoomBy(0.8);
    case Qt::Key_Home:
        return resetView();
    default:
        QWidget::keyPressEvent(event);
    }
}
