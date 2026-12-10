#pragma once

#include "renamedelegate.h"

class FileSortProxy;

// Draws an item in Tiles mode (VIEW-01): a large icon with the name, type
// and size beside it.
class TileDelegate : public RenameDelegate {
    Q_OBJECT

public:
    explicit TileDelegate(FileSortProxy *proxy, QObject *parent = nullptr);

    static constexpr int kIconSize = 48;
    // The room a tile takes: for the icon and as many lines of text as the
    // kind of item with the most details (VIEW-12).
    static QSize tileSize(const QFontMetrics &metrics);
    // The lines a tile shows: the name, then its details.
    QStringList lines(int row) const;
    QRect tickRect(const QStyleOptionViewItem &option, const QModelIndex &index) const override;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    // Renaming edits over the name line only.
    void updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option, const QModelIndex &index) const override;

private:
    // A tile without its margins and its box to tick.
    static QRect inside(const QStyleOptionViewItem &option, const QModelIndex &index);

    FileSortProxy *m_proxy;
};
