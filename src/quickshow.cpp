#include "quickshow.h"

#include <QApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QScreen>
#include <QVBoxLayout>

#include "viewerpane.h"

QuickShow::QuickShow(QWidget *parent) : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint), m_pane(new ViewerPane(this)) {
    setObjectName("quickShow");
    m_pane->setLockable(false);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(1, 1, 1, 1);
    layout->addWidget(m_pane);
    setFocusPolicy(Qt::StrongFocus);
    connect(m_pane, &ViewerPane::previousRequested, this, &QuickShow::previousRequested);
    connect(m_pane, &ViewerPane::nextRequested, this, &QuickShow::nextRequested);
}

void QuickShow::open(const QString &path, QWidget *window, bool byKey) {
    m_pane->showPath(path, true);
    // Most of the screen the window is on, centred on the window.
    const QScreen *screen = window->screen() ? window->screen() : QApplication::primaryScreen();
    const QRect area = screen->availableGeometry();
    QRect box(0, 0, area.width() * 4 / 5, area.height() * 4 / 5);
    box.moveCenter(window->frameGeometry().center());
    box.moveLeft(qBound(area.left(), box.left(), area.right() - box.width()));
    box.moveTop(qBound(area.top(), box.top(), area.bottom() - box.height()));
    setGeometry(box);
    m_spaceHeld = byKey;
    m_opened.start();
    show();
    activateWindow();
    setFocus();
    // The keys belong to the popup, not to whatever the pane shows.
    for (QWidget *child : findChildren<QWidget *>())
        child->setFocusPolicy(Qt::NoFocus);
}

void QuickShow::keyPressEvent(QKeyEvent *event) {
    const bool plain = (event->modifiers() & ~Qt::KeypadModifier) == Qt::NoModifier;
    switch (event->key()) {
    case Qt::Key_Space:
        // A held key repeats; only a fresh press closes.
        if (!event->isAutoRepeat())
            close();
        return;
    case Qt::Key_Escape:
    case Qt::Key_Return:
    case Qt::Key_Enter:
        close();
        return;
    case Qt::Key_Left:
    case Qt::Key_Up:
        if (plain)
            emit previousRequested();
        return;
    case Qt::Key_Right:
    case Qt::Key_Down:
        if (plain)
            emit nextRequested();
        return;
    case Qt::Key_Plus:
    case Qt::Key_Equal:
        m_pane->zoomBy(1.25);
        return;
    case Qt::Key_Minus:
        m_pane->zoomBy(0.8);
        return;
    case Qt::Key_PageUp:
    case Qt::Key_PageDown:
    case Qt::Key_Home:
    case Qt::Key_End:
        // Scrolls text.
        if (auto *text = m_pane->findChild<QPlainTextEdit *>(); text && text->isVisible()) {
            QKeyEvent copy(event->type(), event->key(), Qt::ControlModifier);
            QApplication::sendEvent(text, &copy);
        }
        return;
    default:
        QWidget::keyPressEvent(event);
    }
}

void QuickShow::keyReleaseEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Space && !event->isAutoRepeat() && m_spaceHeld) {
        m_spaceHeld = false;
        if (m_opened.elapsed() >= kHoldMs) {
            close();
            return;
        }
    }
    QWidget::keyReleaseEvent(event);
}

void QuickShow::hideEvent(QHideEvent *event) {
    // Nothing goes on playing or being watched once it's gone.
    m_pane->showPath({}, true);
    QWidget::hideEvent(event);
    emit closed();
}

void QuickShow::paintEvent(QPaintEvent *) {
    // A thin edge in the accent, so it stands out from the window behind.
    QPainter painter(this);
    painter.fillRect(rect(), palette().color(QPalette::Window));
    painter.setPen(palette().color(QPalette::Highlight));
    painter.drawRect(rect().adjusted(0, 0, -1, -1));
}
