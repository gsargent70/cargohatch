#pragma once

#include <QStyledItemDelegate>

#include <functional>
#include <memory>

class FindMatcher;

class QLineEdit;

// Edits a file's name in place (REN-01). The editor starts with part of the
// name selected, by default the name without its extension; pressing F2
// again moves on to the next part: whole name, extension, name only.
// The rename itself is left to a callback, which reports any error.
class RenameDelegate : public QStyledItemDelegate {
    Q_OBJECT

public:
    enum class Selection { Stem, Whole, Extension, Start, End };

    explicit RenameDelegate(QObject *parent = nullptr);

    void setSelection(Selection selection) { m_selection = selection; }
    Selection selection() const { return m_selection; }
    // Called with the item's index (in the view's model) and the new name;
    // false if it couldn't be renamed.
    void setRenamer(std::function<bool(const QModelIndex &, const QString &)> renamer) { m_renamer = std::move(renamer); }
    // REN-14: the folder an item is in, which a path typed over its name
    // starts from; empty where there are no paths to go to.
    void setFolder(std::function<QString(const QModelIndex &)> folder) { m_folder = std::move(folder); }
    // Offers the rest of a name in the list that starts like the one typed.
    static void setSuggests(bool on);
    // REN-02: the next editor opened selects these characters, once,
    // instead of the usual part.
    void setNextRange(int start, int length) { m_nextStart = start; m_nextLength = length; }

    // Marks the part of each name this finds (SEL-11); null for none.
    void setFindMatcher(std::shared_ptr<const FindMatcher> matcher) { m_matcher = std::move(matcher); }

    // SEL-14: underlines the name under the pointer.
    void setHoverUnderline(bool on) { m_hoverUnderline = on; }

    // For Details and Power: the columns' colours and the like (VIEW-03), and
    // how far the bar behind a cell reaches, from 0 to 1, or less for none
    // (VIEW-04).
    void setDetailed(std::function<double(const QModelIndex &)> graph) {
        m_detailed = true;
        m_graph = std::move(graph);
    }
    // VIEW-15: whether a group is folded away, and how many items it has,
    // for its heading.
    void setGroups(std::function<std::pair<bool, int>(const QModelIndex &)> groups) { m_groups = std::move(groups); }
    // VIEW-13: how deep an item is in folders open in place, and whether it
    // is a folder that can open and is open; depth -1 for no arrows.
    struct Tree {
        int depth = -1;
        bool folder = false;
        bool open = false;
    };
    void setTree(std::function<Tree(const QModelIndex &)> tree) { m_tree = std::move(tree); }
    // Where a folder's arrow is, on its Name cell drawn with `option`; empty
    // for anything else.
    QRect arrowRect(const QStyleOptionViewItem &option, const QModelIndex &index) const;
    // VIEW-07: where the box to tick is, for an item drawn with `option`;
    // empty when there are none.
    virtual QRect tickRect(const QStyleOptionViewItem &option, const QModelIndex &index) const;
    static bool hasTick(const QModelIndex &index);
    // VIEW-24: which star of a Rating cell drawn with `option` is at `point`,
    // 1 to 5, or 0.
    int starAt(const QStyleOptionViewItem &option, const QModelIndex &index, const QPoint &point) const;

    // Items are no wider than this, so a long name is cut short rather than
    // running into the next one; 0 for no limit.
    void setMaximumWidth(int width) { m_maximumWidth = width; }
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;

    // Selects `part` of `name` in `editor`.
    static void select(QLineEdit *editor, const QString &name, Selection part);
    // Where the extension starts, or -1: "photo.jpg" 5, ".bashrc" -1.
    static int extensionStart(const QString &name);

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void setEditorData(QWidget *editor, const QModelIndex &index) const override;
    void setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const override;
    void updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option, const QModelIndex &index) const override;

    // Frames the cursor's item when it isn't selected, so it can be seen where
    // the style draws nothing for it (NAV-08).
    static void drawCursor(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index);

signals:
    // REN-02: Tab or Down (step 1), Shift+Tab or Up (-1) renamed the item;
    // renaming goes on with `next`, the name that came after (or before)
    // it, with the same characters selected.
    void stepRequested(const QString &next, int start, int length);
    void starClicked(const QModelIndex &index, int star);

protected:
    // Dims items that have been cut (CLIP-01).
    void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override;
    // Draws the mark for the match in `index`, if there is one, over a name
    // that was drawn with these settings in `rect`.
    void drawMatch(QPainter *painter, const QRect &rect, const QModelIndex &index, const QFont &font,
                   Qt::Alignment alignment, Qt::TextElideMode elide, bool wrap, const QColor &color) const;
    bool eventFilter(QObject *watched, QEvent *event) override;
    bool editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option,
                     const QModelIndex &index) override;

private:
    Selection m_selection = Selection::Stem;
    std::shared_ptr<const FindMatcher> m_matcher;
    bool m_hoverUnderline = false;
    bool m_detailed = false;
    std::function<double(const QModelIndex &)> m_graph;
    std::function<std::pair<bool, int>(const QModelIndex &)> m_groups;
    std::function<Tree(const QModelIndex &)> m_tree;
    // How far the name moves over for arrows and depth (VIEW-13).
    int indent(const QStyleOptionViewItem &option, const QModelIndex &index, Tree *tree = nullptr) const;
    // `rect` with the indent taken off its start.
    static QRect indented(const QRect &rect, int by, Qt::LayoutDirection direction);
    void paintHeading(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const;
    int m_maximumWidth = 0;
    std::function<bool(const QModelIndex &, const QString &)> m_renamer;
    std::function<QString(const QModelIndex &)> m_folder;
    static void suggest(QLineEdit *editor, const QModelIndex &index);

protected:
    // FCMD-05: the dots of the item's labels: how much room they take beside
    // its name, none without any; and drawing them, from `start` on, in the
    // middle of a line. At most three, overlapping a little.
    static QStringList labelsOf(const QModelIndex &index);
    static int labelRoom(const QStringList &labels, const QFontMetrics &metrics);
    static void drawLabels(QPainter *painter, const QPointF &start, const QStringList &labels, const QFontMetrics &metrics,
                           const QColor &edge, double scale = 1);

private:
    mutable int m_nextStart = -1;
    mutable int m_nextLength = 0;
};
