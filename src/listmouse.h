#pragma once

#include <QObject>
#include <QPersistentModelIndex>
#include <QPoint>
#include <QString>

class QAbstractItemView;
class QEvent;
class QModelIndex;
class QMouseEvent;
class QTimer;

// SEL-13, SEL-14: what the mouse does in the file list, beyond what Qt's
// views do themselves. The same for every list.
struct ListMouseOptions {
    // What a button does to the item it's pressed on in Power mode, and to
    // those it's then dragged over. Usual is what the button does in the
    // other modes.
    enum class Action { Usual, Toggle, Add, Remove };

    static QString id(Action action);
    static Action action(const QString &id, Action otherwise);

    Action left = Action::Toggle;
    Action middle = Action::Usual;
    Action right = Action::Usual;
    // With single clicks opening: how long the pointer rests on an item
    // before it's selected, in milliseconds, 0 for never; and whether the
    // name under the pointer is underlined.
    int hoverSelect = 0;
    bool hoverUnderline = false;
    // A drag that starts on an item that isn't selected selects more,
    // instead of dragging that item.
    bool lassoNames = false;

    bool operator==(const ListMouseOptions &o) const {
        return left == o.left && middle == o.middle && right == o.right && hoverSelect == o.hoverSelect &&
               hoverUnderline == o.hoverUnderline && lassoNames == o.lassoNames;
    }
};

class ListMouse : public QObject {
    Q_OBJECT

public:
    explicit ListMouse(QObject *parent = nullptr);

    static void setOptions(const ListMouseOptions &options);
    static const ListMouseOptions &options();

    // A mouse event in Power mode, for the view it's about; true if it was
    // dealt with here and the view mustn't see it.
    bool power(QAbstractItemView *view, QEvent *event);
    // Whether the right button last selected something, so its menu
    // shouldn't open.
    bool menuHeld() const { return m_menuHeld; }
    // Selecting what the pointer rests on; every event of the view's, in
    // the modes it works in.
    void hover(QAbstractItemView *view, QEvent *event);

signals:
    void activated(const QModelIndex &index);
    void dragStarted();

private:
    bool press(QAbstractItemView *view, QMouseEvent *event);
    void move(QAbstractItemView *view, QMouseEvent *event);
    void select(QAbstractItemView *view, int from, int to, bool on);
    void rested();

    // The button being held, and whether it's selecting or taking out.
    Qt::MouseButton m_button = Qt::NoButton;
    bool m_on = true;
    // The last row it was over, and where Shift's runs start.
    int m_row = -1;
    QPersistentModelIndex m_anchor;
    // A press on a selected item that may turn out to be a drag.
    bool m_mayDrag = false;
    QPoint m_at;
    bool m_menuHeld = false;

    QTimer *m_rest;
    QAbstractItemView *m_restView = nullptr;
    QPersistentModelIndex m_restIndex;
};
