#pragma once

#include <QHeaderView>
#include <QTreeView>

#include <functional>

// VIEW-25: a list whose first column (Name) stays put while the others
// scroll sideways. Nothing is copied: while the list is scrolled, the first
// column's cells and heading are painted again at the left edge, and clicks,
// hit tests and the rename editor there go to that column, so everything
// that works on the list works on the frozen part too.
class FrozenTreeView : public QTreeView {
    Q_OBJECT

public:
    explicit FrozenTreeView(QWidget *parent = nullptr);

    // How wide the frozen part is now: the first column's width while the
    // list is scrolled sideways, otherwise 0.
    int frozenWidth() const;
    // The column that stays put: the one shown first.
    int frozenColumn() const;

    QModelIndex indexAt(const QPoint &point) const override;
    QRect visualRect(const QModelIndex &index) const override;

    // VIEW-07: whether a place is part of no item, though it's on a row: a
    // click there selects nothing.
    void setBeside(std::function<bool(const QPoint &)> beside) { m_beside = std::move(beside); }

protected:
    // Lines between rows and columns (VIEW-06).
    void drawRow(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void scrollContentsBy(int dx, int dy) override;
    QRegion visualRegionForSelection(const QItemSelection &selection) const override;

private:
    std::function<bool(const QPoint &)> m_beside;
};

// The heading row to go with it: the first heading stays at the left edge,
// and presses on it (sorting, resizing, the menu) go to that heading.
class FrozenHeader : public QHeaderView {
    Q_OBJECT

public:
    explicit FrozenHeader(QTreeView *view);
    int frozenWidth() const;
    // While the mouse is sizing (or moving) a heading, as against a size
    // set by the program or a double-click.
    bool isDragging() const { return m_dragging; }

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
    // `event` moved from the frozen heading to where that heading really is.
    bool forward(QMouseEvent *event, const std::function<void(QMouseEvent *)> &handler);
    // Where the frozen heading really is, from the press on it, and whether
    // a button pressed there is still down.
    int m_shift = 0;
    bool m_held = false;
    bool m_dragging = false;
};
