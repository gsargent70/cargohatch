#include "listmouse.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QItemSelectionModel>
#include <QMouseEvent>
#include <QTimer>

namespace {

ListMouseOptions current;

constexpr std::pair<ListMouseOptions::Action, const char *> kActions[] = {
    {ListMouseOptions::Action::Usual, "usual"},
    {ListMouseOptions::Action::Toggle, "toggle"},
    {ListMouseOptions::Action::Add, "add"},
    {ListMouseOptions::Action::Remove, "remove"},
};

} // namespace

QString ListMouseOptions::id(Action action) {
    for (const auto &[a, id] : kActions)
        if (a == action)
            return QLatin1String(id);
    return {};
}

ListMouseOptions::Action ListMouseOptions::action(const QString &id, Action otherwise) {
    for (const auto &[a, known] : kActions)
        if (id == QLatin1String(known))
            return a;
    return otherwise;
}

ListMouse::ListMouse(QObject *parent) : QObject(parent), m_rest(new QTimer(this)) {
    m_rest->setSingleShot(true);
    connect(m_rest, &QTimer::timeout, this, &ListMouse::rested);
}

void ListMouse::setOptions(const ListMouseOptions &options) {
    current = options;
}

const ListMouseOptions &ListMouse::options() {
    return current;
}

void ListMouse::select(QAbstractItemView *view, int from, int to, bool on) {
    const QAbstractItemModel *model = view->model();
    view->selectionModel()->select(
        QItemSelection(model->index(qMin(from, to), 0), model->index(qMax(from, to), 0)),
        (on ? QItemSelectionModel::Select : QItemSelectionModel::Deselect) | QItemSelectionModel::Rows);
}

bool ListMouse::press(QAbstractItemView *view, QMouseEvent *event) {
    m_button = Qt::NoButton;
    m_mayDrag = false;
    if (event->button() == Qt::RightButton)
        m_menuHeld = false;
    using Action = ListMouseOptions::Action;
    const Action action = event->button() == Qt::LeftButton     ? current.left
                          : event->button() == Qt::MiddleButton ? current.middle
                          : event->button() == Qt::RightButton  ? current.right
                                                                : Action::Usual;
    const QModelIndex index = view->indexAt(event->position().toPoint()).siblingAtColumn(0);
    if (action == Action::Usual || !index.isValid())
        return false;
    // Ctrl with the other buttons is always what they usually do: the menu,
    // or a new tab.
    const bool left = event->button() == Qt::LeftButton;
    if (!left && event->modifiers() & Qt::ControlModifier)
        return false;
    const bool run = event->modifiers() & Qt::ShiftModifier && m_anchor.isValid();
    const bool wasSelected = view->selectionModel()->isRowSelected(index.row(), QModelIndex());
    // The view adds and removes by itself, and tells a click from a drag.
    if (left && action == Action::Toggle && !run) {
        m_anchor = index;
        return false;
    }
    m_button = event->button();
    m_menuHeld = event->button() == Qt::RightButton;
    m_on = action == Action::Add || (action == Action::Toggle && (run || !wasSelected));
    m_row = index.row();
    m_at = event->position().toPoint();
    m_mayDrag = left && !run && action == Action::Add && wasSelected;
    view->setFocus(Qt::MouseFocusReason);
    view->selectionModel()->setCurrentIndex(index, QItemSelectionModel::NoUpdate);
    select(view, run ? m_anchor.row() : m_row, m_row, m_on);
    // The next run starts from the same place, unless this wasn't one.
    if (!run)
        m_anchor = index;
    return true;
}

void ListMouse::move(QAbstractItemView *view, QMouseEvent *event) {
    if (m_row < 0)
        return;
    const QPoint at = event->position().toPoint();
    if (m_mayDrag) {
        if ((at - m_at).manhattanLength() >= QApplication::startDragDistance()) {
            m_button = Qt::NoButton;
            m_mayDrag = false;
            emit dragStarted();
        }
        return;
    }
    const QModelIndex index = view->indexAt(at);
    if (!index.isValid() || index.row() == m_row)
        return;
    // Every row passed over, however fast the mouse went.
    select(view, m_row, index.row(), m_on);
    m_row = index.row();
    view->selectionModel()->setCurrentIndex(index.siblingAtColumn(0), QItemSelectionModel::NoUpdate);
}

bool ListMouse::power(QAbstractItemView *view, QEvent *event) {
    auto *mouse = static_cast<QMouseEvent *>(event);
    switch (event->type()) {
    case QEvent::MouseButtonPress:
        return press(view, mouse);
    case QEvent::MouseButtonDblClick: {
        // Opens the one clicked, though clicks here leave the others
        // selected. What follows until it's let go is nobody's.
        const QModelIndex index = view->indexAt(mouse->position().toPoint());
        if (mouse->button() == Qt::LeftButton && mouse->modifiers() == Qt::NoModifier && index.isValid() &&
            current.left != ListMouseOptions::Action::Usual) {
            m_button = Qt::LeftButton;
            m_mayDrag = false;
            m_row = -1;
            emit activated(index);
            return true;
        }
        return press(view, mouse);
    }
    case QEvent::MouseMove:
        if (m_button == Qt::NoButton || !(mouse->buttons() & m_button))
            return false;
        move(view, mouse);
        return true;
    case QEvent::MouseButtonRelease:
        if (m_button == Qt::NoButton || mouse->button() != m_button)
            return false;
        m_button = Qt::NoButton;
        m_mayDrag = false;
        return true;
    default:
        return false;
    }
}

void ListMouse::hover(QAbstractItemView *view, QEvent *event) {
    switch (event->type()) {
    case QEvent::MouseMove: {
        auto *mouse = static_cast<QMouseEvent *>(event);
        const QModelIndex index = view->indexAt(mouse->position().toPoint()).siblingAtColumn(0);
        if (mouse->buttons() != Qt::NoButton || !index.isValid()) {
            m_rest->stop();
            m_restIndex = QPersistentModelIndex();
        } else if (m_restIndex != index || m_restView != view) {
            m_restView = view;
            m_restIndex = index;
            m_rest->start(current.hoverSelect);
        }
        break;
    }
    // Not what scrolls under a pointer that's still, nor after a click.
    case QEvent::Leave:
    case QEvent::Wheel:
    case QEvent::MouseButtonPress:
    case QEvent::Hide:
        m_rest->stop();
        break;
    default:
        break;
    }
}

void ListMouse::rested() {
    if (current.hoverSelect <= 0 || !m_restIndex.isValid() || !m_restView->isVisible() ||
        QApplication::mouseButtons() != Qt::NoButton || QApplication::activePopupWidget() ||
        QApplication::activeModalWidget() || !m_restView->isActiveWindow() ||
        // A name being typed, in the list or beside it.
        (QApplication::focusWidget() && QApplication::focusWidget()->inherits("QLineEdit")))
        return;
    QItemSelectionModel *selection = m_restView->selectionModel();
    // Passing over what's selected leaves the rest of the selection alone.
    if (selection->isRowSelected(m_restIndex.row(), QModelIndex()))
        return;
    const Qt::KeyboardModifiers held = QApplication::keyboardModifiers();
    const int from = selection->currentIndex().isValid() ? selection->currentIndex().row() : m_restIndex.row();
    if (!(held & (Qt::ControlModifier | Qt::ShiftModifier)))
        selection->clearSelection();
    select(m_restView, held & Qt::ShiftModifier ? from : m_restIndex.row(), m_restIndex.row(), true);
    selection->setCurrentIndex(m_restIndex, QItemSelectionModel::NoUpdate);
}
