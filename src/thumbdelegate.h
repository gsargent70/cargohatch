#pragma once

#include "renamedelegate.h"

class FileSortProxy;

// Draws an item in Thumbnails mode (VIEW-08): the picture with its name
// under it, as the plain icons are, and what ListLook adds: a border round
// the picture, its dimensions, film edges on videos and the type's icon in
// the corner.
class ThumbDelegate : public RenameDelegate {
    Q_OBJECT

public:
    explicit ThumbDelegate(FileSortProxy *proxy, QObject *parent = nullptr);

    // The sizes the pictures step through, smallest first.
    static const QList<int> &sizes();
    static int bigger(int size);
    static int smaller(int size);
    // The room one item takes, with its name or without.
    static QSize cell(int size, const QFontMetrics &metrics, bool names);

    void setThumbnailSize(int size) { m_size = size; }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;

protected:
    void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override;

private:
    FileSortProxy *m_proxy;
    int m_size = 128;
};
