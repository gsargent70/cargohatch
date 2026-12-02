#include "favoritesbar.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QDrag>
#include <QDragEnterEvent>
#include <QFileInfo>
#include <QFrame>
#include <QMimeData>
#include <QUrl>
#include <QFileIconProvider>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QToolButton>

#include "icons.h"

namespace {

const char *const kIndex = "cargohatchFavorite";
// A favourite being moved along the bar, by its place in the list.
const char *const kMoveMime = "application/x-cargohatch-favorite-index";

// The local folders and files in a drop, as favourites.
QList<Favorite> favoritesIn(const QMimeData *mime) {
    QList<Favorite> found;
    if (!mime || !mime->hasUrls())
        return found;
    for (const QUrl &url : mime->urls()) {
        if (!url.isLocalFile())
            continue;
        const QString path = QFileInfo(url.toLocalFile()).absoluteFilePath();
        Favorite f = Favorite::folder(path);
        if (!QFileInfo(path).isDir())
            f.type = Favorite::Type::File;
        f.name = f.title();
        found << f;
    }
    return found;
}

QString escaped(const QString &text) {
    return QString(text).replace('&', "&&");
}

} // namespace

QIcon FavoriteMenus::icon(const Favorite &f) {
    const QIcon folder = QFileIconProvider().icon(QFileIconProvider::Folder);
    switch (f.type) {
    case Favorite::Type::File: return QIcon::fromTheme("text-x-generic", QFileIconProvider().icon(QFileIconProvider::File));
    case Favorite::Type::Branch: return Icons::star(QGuiApplication::palette());
    default: return folder;
    }
}

void FavoriteMenus::fillBranch(QMenu *menu, const Favorite &branch, Receiver *receiver) {
    fill(menu, branch.children, receiver);
    if (branch.children.isEmpty())
        menu->addAction(FavoritesBar::tr("Empty"))->setEnabled(false);
    int folders = 0;
    for (const Favorite &child : branch.children)
        folders += child.type == Favorite::Type::Folder;
    if (folders < 2)
        return;
    menu->addSeparator();
    const QList<Favorite> children = branch.children;
    QObject::connect(menu->addAction(FavoritesBar::tr("Open All in Tabs")), &QAction::triggered, menu,
                     [receiver, children] { receiver->openAll(children); });
}

QList<QAction *> FavoriteMenus::fill(QMenu *menu, const QList<Favorite> &list, Receiver *receiver) {
    QList<QAction *> added;
    for (const Favorite &f : list) {
        switch (f.type) {
        case Favorite::Type::Separator:
            added << menu->addSeparator();
            break;
        case Favorite::Type::Branch: {
            QMenu *sub = menu->addMenu(icon(f), escaped(f.title()));
            fillBranch(sub, f, receiver);
            added << sub->menuAction();
            break;
        }
        case Favorite::Type::Folder:
        case Favorite::Type::File: {
            QAction *a = menu->addAction(icon(f), escaped(f.title()));
            a->setToolTip(f.path);
            QObject::connect(a, &QAction::triggered, menu, [receiver, f] {
                const Qt::KeyboardModifiers keys = QGuiApplication::keyboardModifiers();
                receiver->openFavorite(f, keys & Qt::ControlModifier, keys & Qt::ShiftModifier);
            });
            added << a;
            break;
        }
        }
    }
    return added;
}

FavoritesBar::FavoritesBar(FavoriteMenus::Receiver *receiver, QWidget *parent) : QToolBar(parent), m_receiver(receiver) {
    setMovable(false);
    setFloatable(false);
    setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    setIconSize(QSize(16, 16));
    setFocusPolicy(Qt::NoFocus);
    setAcceptDrops(true);
    m_marker = new QFrame(this);
    m_marker->setFixedWidth(2);
    m_marker->setAutoFillBackground(true);
    m_marker->setBackgroundRole(QPalette::Highlight);
    m_marker->hide();
}

void FavoritesBar::setFavorites(const QList<Favorite> &list) {
    if (m_built && list == m_list)
        return;
    m_list = list;
    build();
}

void FavoritesBar::build() {
    m_built = true;
    for (QMenu *menu : findChildren<QMenu *>("branch", Qt::FindDirectChildrenOnly))
        menu->deleteLater();
    clear();
    m_buttons.clear();
    if (m_list.isEmpty()) {
        auto *hint = new QLabel(tr("Right-click here to add the current folder."), this);
        hint->setForegroundRole(QPalette::PlaceholderText);
        hint->setContentsMargins(8, 2, 8, 2);
        hint->setAttribute(Qt::WA_TransparentForMouseEvents);
        addWidget(hint);
        return;
    }
    for (int i = 0; i < m_list.size(); ++i) {
        const Favorite &f = m_list.at(i);
        if (f.type == Favorite::Type::Separator) {
            m_buttons << widgetForAction(addSeparator());
            continue;
        }
        const QString title = fontMetrics().elidedText(f.title(), Qt::ElideMiddle, fontMetrics().averageCharWidth() * 24);
        QAction *a = addAction(FavoriteMenus::icon(f), escaped(title));
        // Said outright, since Qt makes one for buttons by taking "…" and
        // such out of the action's text.
        a->setIconText(escaped(title) + (f.type == Favorite::Type::Branch ? QStringLiteral(" \u25BE") : QString()));
        a->setToolTip(f.type == Favorite::Type::Branch ? f.title() : f.path);
        if (f.type == Favorite::Type::Branch) {
            auto *menu = new QMenu(this);
            menu->setObjectName("branch");
            FavoriteMenus::fillBranch(menu, f, m_receiver);
            a->setMenu(menu);
        } else {
            connect(a, &QAction::triggered, this, [this, f] {
                const Qt::KeyboardModifiers keys = QGuiApplication::keyboardModifiers();
                m_receiver->openFavorite(f, keys & Qt::ControlModifier, keys & Qt::ShiftModifier);
            });
        }
        if (auto *button = qobject_cast<QToolButton *>(widgetForAction(a))) {
            button->setFocusPolicy(Qt::NoFocus);
            button->setPopupMode(QToolButton::InstantPopup);
            button->setStyleSheet("QToolButton::menu-indicator { image: none; width: 0; }");
            button->setProperty(kIndex, i);
            button->installEventFilter(this);
        }
        m_buttons << widgetForAction(a);
    }
}

bool FavoritesBar::eventFilter(QObject *watched, QEvent *event) {
    const QVariant index = watched->property(kIndex);
    if (index.isValid() && index.toInt() < m_list.size()) {
        const Favorite f = m_list.at(index.toInt());
        // FAV-06: dragging a favourite moves it along the bar.
        if (event->type() == QEvent::MouseButtonPress && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
            m_pressed = index.toInt();
            m_pressAt = static_cast<QMouseEvent *>(event)->globalPosition().toPoint();
        } else if (event->type() == QEvent::MouseMove && m_pressed == index.toInt() &&
                   (static_cast<QMouseEvent *>(event)->buttons() & Qt::LeftButton) &&
                   (static_cast<QMouseEvent *>(event)->globalPosition().toPoint() - m_pressAt).manhattanLength() >=
                       QApplication::startDragDistance()) {
            auto *drag = new QDrag(this);
            auto *mime = new QMimeData;
            mime->setData(QString::fromLatin1(kMoveMime), QByteArray::number(m_pressed));
            drag->setMimeData(mime);
            if (auto *button = qobject_cast<QWidget *>(watched))
                drag->setPixmap(button->grab());
            m_pressed = -1;
            if (auto *button = qobject_cast<QToolButton *>(watched))
                button->setDown(false);
            drag->exec(Qt::MoveAction);
            return true;
        } else if (event->type() == QEvent::MouseButtonRelease) {
            m_pressed = -1;
        }
        if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonRelease) {
            if (static_cast<QMouseEvent *>(event)->button() == Qt::MiddleButton) {
                if (event->type() == QEvent::MouseButtonRelease && f.type != Favorite::Type::Branch)
                    m_receiver->openFavorite(f, true, false);
                return true;
            }
        } else if (event->type() == QEvent::ContextMenu) {
            emit menuRequested(index.toInt(), static_cast<QContextMenuEvent *>(event)->globalPos());
            return true;
        }
    }
    return QToolBar::eventFilter(watched, event);
}

void FavoritesBar::contextMenuEvent(QContextMenuEvent *event) {
    emit menuRequested(-1, event->globalPos());
    event->accept();
}

void FavoritesBar::paintEvent(QPaintEvent *) {
    // No border: Fusion's stands out far too much on dark themes.
}

void FavoritesBar::changeEvent(QEvent *event) {
    // The stars are in the theme's colour.
    if ((event->type() == QEvent::LanguageChange || event->type() == QEvent::PaletteChange) && m_built)
        build();
    QToolBar::changeEvent(event);
}

int FavoritesBar::insertIndexAt(int x) const {
    for (int i = 0; i < m_buttons.size(); ++i)
        if (m_buttons.at(i) && x < m_buttons.at(i)->geometry().center().x())
            return i;
    return int(m_list.size());
}

void FavoritesBar::showMarker(int index) {
    int x = 4;
    if (index < m_buttons.size() && m_buttons.at(index))
        x = m_buttons.at(index)->geometry().left() - 1;
    else if (!m_buttons.isEmpty() && m_buttons.last())
        x = m_buttons.last()->geometry().right() + 1;
    m_marker->setGeometry(x, 2, 2, height() - 4);
    m_marker->show();
    m_marker->raise();
}

void FavoritesBar::dragEnterEvent(QDragEnterEvent *event) {
    if (event->mimeData()->hasFormat(QString::fromLatin1(kMoveMime)) || !favoritesIn(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
        showMarker(insertIndexAt(event->position().toPoint().x()));
    }
}

void FavoritesBar::dragMoveEvent(QDragMoveEvent *event) {
    if (event->mimeData()->hasFormat(QString::fromLatin1(kMoveMime)) || !favoritesIn(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
        showMarker(insertIndexAt(event->position().toPoint().x()));
    }
}

void FavoritesBar::dragLeaveEvent(QDragLeaveEvent *) {
    m_marker->hide();
}

void FavoritesBar::dropEvent(QDropEvent *event) {
    m_marker->hide();
    int at = insertIndexAt(event->position().toPoint().x());
    QList<Favorite> list = m_list;
    const QMimeData *mime = event->mimeData();
    if (mime->hasFormat(QString::fromLatin1(kMoveMime))) {
        const int from = mime->data(QString::fromLatin1(kMoveMime)).toInt();
        if (from < 0 || from >= list.size())
            return;
        const Favorite moved = list.takeAt(from);
        if (at > from)
            --at;
        list.insert(qBound(0, at, int(list.size())), moved);
    } else {
        const QList<Favorite> dropped = favoritesIn(mime);
        if (dropped.isEmpty())
            return;
        for (int i = 0; i < dropped.size(); ++i)
            list.insert(qBound(0, at + i, int(list.size())), dropped.at(i));
    }
    event->acceptProposedAction();
    if (list != m_list)
        emit changed(list);
}
