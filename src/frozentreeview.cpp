#include "frozentreeview.h"

#include "listlook.h"

#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>

FrozenTreeView::FrozenTreeView(QWidget *parent) : QTreeView(parent) {
    setHeader(new FrozenHeader(this));
}

int FrozenTreeView::frozenColumn() const {
    return header()->logicalIndex(0);
}

int FrozenTreeView::frozenWidth() const {
    const int column = frozenColumn();
    if (column < 0 || header()->isSectionHidden(column) || isRightToLeft() || horizontalOffset() <= 0)
        return 0;
    // Never all of a narrow list: some of the other columns stay in sight.
    return qMin(header()->sectionSize(column), viewport()->width() * 2 / 3);
}

QModelIndex FrozenTreeView::indexAt(const QPoint &point) const {
    const int frozen = frozenWidth();
    if (frozen > 0 && point.x() >= 0 && point.x() < frozen)
        return QTreeView::indexAt(QPoint(columnViewportPosition(frozenColumn()) + point.x(), point.y()));
    return QTreeView::indexAt(point);
}

QRect FrozenTreeView::visualRect(const QModelIndex &index) const {
    QRect rect = QTreeView::visualRect(index);
    const int frozen = frozenWidth();
    if (frozen > 0 && index.isValid() && index.column() == frozenColumn() && !rect.isEmpty()) {
        rect.moveLeft(0);
        rect.setWidth(frozen);
    }
    return rect;
}

QRegion FrozenTreeView::visualRegionForSelection(const QItemSelection &selection) const {
    // Rows are selected whole, so the frozen part changes with them.
    QRegion region = QTreeView::visualRegionForSelection(selection);
    const int frozen = frozenWidth();
    if (frozen > 0)
        for (const QRect &r : region)
            region += QRect(0, r.top(), frozen, r.height());
    return region;
}

namespace {

Qt::PenStyle penStyle(ListLook::Line line) {
    return line == ListLook::Line::Dots ? Qt::DotLine : line == ListLook::Line::Dashes ? Qt::DashLine : Qt::SolidLine;
}

} // namespace

void FrozenTreeView::drawRow(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const {
    QTreeView::drawRow(painter, option, index);
    const ListLook &look = ListLook::current();
    if (look.rowLines == ListLook::Line::None && look.columnLines == ListLook::Line::None)
        return;
    const QRect row = option.rect;
    const QHeaderView *heading = header();
    QColor color = palette().color(QPalette::Text);
    color.setAlphaF(float(look.lineStrength / 100.0));
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, false);
    if (look.rowLines != ListLook::Line::None) {
        painter->setPen(QPen(color, 1, penStyle(look.rowLines)));
        const int end = qMin(viewport()->width(), heading->length() - heading->offset()) - 1;
        painter->drawLine(row.left(), row.bottom(), qMax(row.left(), end), row.bottom());
    }
    if (look.columnLines != ListLook::Line::None) {
        QPen pen(color, 1, penStyle(look.columnLines));
        // The dots of one row carry on from the row above's.
        pen.setDashOffset(row.top() % 8);
        painter->setPen(pen);
        for (int visual = 0; visual < heading->count(); ++visual) {
            const int column = heading->logicalIndex(visual);
            if (heading->isSectionHidden(column))
                continue;
            const int left = heading->sectionViewportPosition(column);
            const int x = isRightToLeft() ? left : left + heading->sectionSize(column) - 1;
            if (x >= 0 && x < viewport()->width())
                painter->drawLine(x, row.top(), x, row.bottom());
        }
    }
    painter->restore();
}

void FrozenTreeView::mousePressEvent(QMouseEvent *event) {
    QTreeView::mousePressEvent(event);
    // The press itself is the view's, so dragging on from here still selects
    // the rows it passes; only the one under it isn't selected by it.
    if (m_beside && event->button() == Qt::LeftButton &&
        !(event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier)) && m_beside(event->position().toPoint()))
        selectionModel()->clearSelection();
}

void FrozenTreeView::mouseDoubleClickEvent(QMouseEvent *event) {
    if (m_beside && event->button() == Qt::LeftButton && m_beside(event->position().toPoint()))
        return;
    QTreeView::mouseDoubleClickEvent(event);
}

void FrozenTreeView::paintEvent(QPaintEvent *event) {
    QTreeView::paintEvent(event);
    const int frozen = frozenWidth();
    if (frozen <= 0)
        return;
    const QRect strip(0, 0, frozen, viewport()->height());
    QPainter painter(viewport());
    if (event->region().intersects(strip)) {
        // The rows again as they are unscrolled, kept to the frozen part.
        // Qt works out which columns to paint from where the list is
        // scrolled, so for this the heading row's offset goes back to 0,
        // with its own painting held so the heading row doesn't move.
        QHeaderView *heading = header();
        const int offset = heading->offset();
        QWidget *headingArea = heading->viewport();
        const bool updates = headingArea->updatesEnabled();
        headingArea->setUpdatesEnabled(false);
        heading->setOffset(0);
        const QRegion region = event->region().intersected(strip);
        painter.setClipRegion(region);
        painter.fillRect(strip, palette().brush(QPalette::Base));
        drawTree(&painter, region);
        heading->setOffset(offset);
        headingArea->setUpdatesEnabled(updates);
        painter.setClipping(false);
    }
    // A line where the scrolled columns go under the frozen one.
    painter.setPen(palette().color(QPalette::Mid));
    painter.drawLine(frozen - 1, 0, frozen - 1, viewport()->height());
}

void FrozenTreeView::scrollContentsBy(int dx, int dy) {
    QTreeView::scrollContentsBy(dx, dy);
    // Scrolling moves the picture already painted, the frozen part too.
    if (dx != 0) {
        viewport()->update();
        header()->viewport()->update();
    }
}

FrozenHeader::FrozenHeader(QTreeView *view) : QHeaderView(Qt::Horizontal, view) {}

int FrozenHeader::frozenWidth() const {
    const auto *view = qobject_cast<const FrozenTreeView *>(parentWidget());
    return view ? view->frozenWidth() : 0;
}

void FrozenHeader::paintEvent(QPaintEvent *event) {
    QHeaderView::paintEvent(event);
    const int frozen = frozenWidth();
    if (frozen <= 0)
        return;
    const int column = logicalIndex(0);
    QPainter painter(viewport());
    // Only as wide as the part that stays put: the style sets a clip of its
    // own, so clipping a wider heading wouldn't hold.
    const QRect strip(0, 0, frozen, viewport()->height());
    painter.fillRect(strip, palette().brush(QPalette::Button));
    paintSection(&painter, strip, column);
}

bool FrozenHeader::forward(QMouseEvent *event, const std::function<void(QMouseEvent *)> &handler) {
    const int frozen = frozenWidth();
    const bool press = event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick;
    if (press)
        m_held = frozen > 0 && event->position().x() < frozen;
    // A press on the frozen heading goes on going there until it's let go,
    // so dragging its edge resizes it.
    const bool inFrozen = m_held || (!press && event->buttons() == Qt::NoButton && frozen > 0 &&
                                   event->position().x() < frozen);
    if (!inFrozen)
        return false;
    if (press || event->buttons() == Qt::NoButton)
        m_shift = sectionViewportPosition(logicalIndex(0));
    QPointF at = event->position();
    at.rx() += m_shift;
    QMouseEvent moved(event->type(), at, event->scenePosition(), event->globalPosition(), event->button(),
                      event->buttons(), event->modifiers(), event->pointingDevice());
    handler(&moved);
    if (event->type() == QEvent::MouseButtonRelease)
        m_held = false;
    event->setAccepted(moved.isAccepted());
    viewport()->update();
    return true;
}

void FrozenHeader::mousePressEvent(QMouseEvent *event) {
    if (!forward(event, [this](QMouseEvent *e) { QHeaderView::mousePressEvent(e); }))
        QHeaderView::mousePressEvent(event);
}

void FrozenHeader::mouseMoveEvent(QMouseEvent *event) {
    m_dragging = event->buttons() & Qt::LeftButton;
    if (!forward(event, [this](QMouseEvent *e) { QHeaderView::mouseMoveEvent(e); }))
        QHeaderView::mouseMoveEvent(event);
    m_dragging = false;
}

void FrozenHeader::mouseReleaseEvent(QMouseEvent *event) {
    if (!forward(event, [this](QMouseEvent *e) { QHeaderView::mouseReleaseEvent(e); }))
        QHeaderView::mouseReleaseEvent(event);
}

void FrozenHeader::mouseDoubleClickEvent(QMouseEvent *event) {
    if (!forward(event, [this](QMouseEvent *e) { QHeaderView::mouseDoubleClickEvent(e); }))
        QHeaderView::mouseDoubleClickEvent(event);
}
