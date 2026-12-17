#pragma once

#include <QColor>
#include <QPersistentModelIndex>
#include <QPointer>
#include <QTimer>
#include <QTreeView>
#include <QWidget>

#include <functional>

#include "foldertreemodel.h"
#include "treeoptions.h"

class QLabel;
class QToolButton;

// The tree itself: draws branches in the chosen style, and tells clicks and
// keys apart from changes made by following the file list.
class FolderTreeView : public QTreeView {
    Q_OBJECT

public:
    // TREE-02: a folder open in a tab, or on the way to one.
    struct Spot {
        QColor color; // invalid for a tab without one
        bool here = false;
        bool operator==(const Spot &o) const { return color == o.color && here == o.here; }
    };
    struct Marks {
        bool onTheWay = false; // to the current folder
        QList<Spot> spots;     // one for each colour
    };
    // What to draw beside `index`, asked for as it is painted.
    void setMarks(std::function<Marks(const QModelIndex &index)> marks) { m_marks = std::move(marks); }
    Marks marks(const QModelIndex &index) const { return m_marks ? m_marks(index) : Marks(); }

    explicit FolderTreeView(QWidget *parent = nullptr);
    void setTreeOptions(const TreeOptions &options);
    void relayout() { scheduleDelayedItemsLayout(); }
    // TREE-05: it, or the same folder elsewhere in the tree, is pinned.
    bool isPinned(const QModelIndex &index) const;
    // VIEW-16: takes up the text size (TextSize) after it changes.
    void applyTextSize();

signals:
    // Enter, or the cursor moved by a key and left there a moment.
    void keyOpened(const QModelIndex &index);
    void newTabRequested(const QModelIndex &index);
    void otherSideRequested(const QModelIndex &index);
    void leaveRequested();
    void cutRequested(const QModelIndex &index);
    void copyRequested(const QModelIndex &index);
    void pasteRequested(const QModelIndex &index);
    // TREE-10: F2, F7, Delete and Shift+Delete on a folder.
    void renameRequested(const QModelIndex &index);
    void createFolderRequested(const QModelIndex &index);
    void trashRequested(const QModelIndex &index);
    void deleteRequested(const QModelIndex &index);
    // Ctrl+D and such, which the tree doesn't do.
    void refused();
    void menuRequested(const QModelIndex &index, const QPoint &position);

protected:
    bool event(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void drawBranches(QPainter *painter, const QRect &rect, const QModelIndex &index) const override;
    void drawRow(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;

private:
    std::function<Marks(const QModelIndex &)> m_marks;
    TreeOptions m_options;
    QTimer m_keyTimer;
};

// The folder tree panel (LST-08): a heading and the tree, which follows one
// file display's folder and opens folders there.
class FolderTree : public QWidget {
    Q_OBJECT

public:
    explicit FolderTree(QWidget *parent = nullptr);

    void setOptions(const TreeOptions &options, const GlobalFilter &filter, const QList<Favorite> &favorites = {});
    FolderTreeView *view() const { return m_view; }
    FolderTreeModel *model() const { return m_model; }

    // Shows where `path` is, expanding and collapsing branches as the
    // options say. Nothing happens if it is there already.
    void follow(const QString &path);
    // The folder it has got to.
    QString currentPath() const;
    // TREE-07: locked, it stays as it is instead of following, once it has
    // somewhere to be. Folders can still be opened from it.
    void setLocked(bool locked);
    bool isLocked() const { return m_locked; }
    bool isHolding() const { return m_locked && !m_target.isEmpty(); }

    // TREE-05: how `path` is kept in TreeOptions::pinned.
    QString pinFor(const QString &path) const;

    // The expanded branches, to bring back later with setExpanded().
    QStringList expanded() const;
    void setExpanded(const QStringList &branches);
    void collapseAll();
    // TREE-06: how long files are held over a branch before it opens; 0
    // never. It closes again unless they are dropped inside it.
    void setDragOpenDelay(int ms);
    // Scrolls to the current folder.
    void showCurrent();

    // Which folders are open in tabs, for "except those open in other tabs"
    // and their marks (TREE-02).
    struct OpenTab {
        QString path;
        QColor color;
    };
    void setOpenTabs(std::function<QList<OpenTab>()> tabs) { m_openTabs = std::move(tabs); }

    // How wide it would like to be, when there is room.
    void setPreferredWidth(int width);
    QSize sizeHint() const override;

signals:
    void openRequested(const QString &path);
    void newTabRequested(const QString &path);
    void otherSideRequested(const QString &path);
    // The keyboard should go to the file list.
    void leaveRequested();
    void cutRequested(const QString &path);
    void copyRequested(const QString &path);
    void pasteRequested(const QString &path);
    void renameRequested(const QString &path);
    void createFolderRequested(const QString &path);
    void trashRequested(const QString &path);
    void deleteRequested(const QString &path);
    void refused();
    void menuRequested(const QString &path, const QPoint &position);
    void closeRequested();

protected:
    void changeEvent(QEvent *event) override;

private:
    void open(const QModelIndex &index);
    // Carries on towards the folder being followed, as far as has been read.
    void advance();
    void arrived(const QModelIndex &index);
    FolderTreeView::Marks marksFor(const QModelIndex &index) const;
    void restoreBranches(const QModelIndex &parent);
    // TREE-05: expands the pinned branches that have been read, and the way
    // to those under the top-level item `root`, or under all of them.
    void openPinned(const QString &root = {});
    QString key(const QModelIndex &index) const;
    void retranslate();
    void updateIcons();

    FolderTreeModel *m_model;
    FolderTreeView *m_view;
    QWidget *m_header;
    QLabel *m_title;
    QToolButton *m_close;
    TreeOptions m_options;
    std::function<QList<OpenTab>()> m_openTabs;
    // The folder to get to, and whether it has been reached.
    QString m_target;
    bool m_arrived = false;
    bool m_locked = false;
    // Where in the tree to start looking for it.
    QPersistentModelIndex m_from;
    QPersistentModelIndex m_current;
    // Branches still to be expanded as they are read.
    QSet<QString> m_toExpand;
    // TREE-06: the branches opened by files held over them, and what closes
    // them once the files have gone elsewhere.
    class FileDropTarget *m_drops;
    QList<QPersistentModelIndex> m_sprung;
    QTimer m_springTimer;
    // Except the way to `folder`, where they were dropped.
    void closeSprung(const QString &folder = {});
    int m_preferredWidth = 240;
};
