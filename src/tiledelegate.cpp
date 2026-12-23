#include "tiledelegate.h"

#include <QApplication>
#include <QPainter>

#include "filemodel.h"
#include "filesortproxy.h"
#include "listlook.h"

TileDelegate::TileDelegate(FileSortProxy *proxy, QObject *parent) : RenameDelegate(parent), m_proxy(proxy) {}

namespace {

constexpr int kTickRoom = 22;

int mostLines() {
    qsizetype most = 0;
    for (const QString &kind : DetailFields::kinds())
        most = qMax(most, DetailFields::tile(ListLook::current(), kind).size());
    return 1 + int(most);
}

} // namespace

QSize TileDelegate::tileSize(const QFontMetrics &metrics) {
    return QSize(kIconSize + 8 + metrics.averageCharWidth() * 26 + (ListLook::current().tickBoxes ? kTickRoom : 0),
                 qMax(kIconSize + 12, metrics.height() * mostLines() + 12));
}

QStringList TileDelegate::lines(int row) const {
    const FileModel *model = m_proxy->fileModel();
    const FileEntry &e = model->entry(row);
    QStringList lines{model->shownName(row)};
    for (const QString &field : DetailFields::tile(ListLook::current(), DetailFields::kindOf(e.isDir, e.mimeName))) {
        const QString text = model->fieldText(row, field);
        // A detail the file doesn't have leaves no gap.
        if (!text.isEmpty())
            lines << text;
    }
    return lines;
}

QRect TileDelegate::inside(const QStyleOptionViewItem &option, const QModelIndex &index) {
    QRect r = option.rect.adjusted(6, 6, -6, -6);
    if (hasTick(index))
        r.setLeft(r.left() + kTickRoom);
    return r;
}

QRect TileDelegate::tickRect(const QStyleOptionViewItem &option, const QModelIndex &index) const {
    if (!hasTick(index))
        return {};
    const QStyle *style = option.widget ? option.widget->style() : QApplication::style();
    const int side = style->pixelMetric(QStyle::PM_IndicatorWidth, &option, option.widget);
    return QRect(option.rect.left() + 6, option.rect.center().y() - side / 2, side, side);
}

QSize TileDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const {
    return tileSize(option.fontMetrics);
}

void TileDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const {
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    const QWidget *widget = opt.widget;
    QStyle *style = widget ? widget->style() : QApplication::style();
    // The selection and hover background, as the style draws it.
    opt.text.clear();
    opt.icon = QIcon();
    opt.features &= ~QStyleOptionViewItem::HasCheckIndicator;
    style->drawPrimitive(QStyle::PE_PanelItemViewItem, &opt, painter, widget);

    if (hasTick(index)) {
        QStyleOptionViewItem box = opt;
        box.rect = tickRect(option, index);
        box.state &= ~(QStyle::State_HasFocus | QStyle::State_On | QStyle::State_Off);
        box.state |= opt.state & QStyle::State_Selected ? QStyle::State_On : QStyle::State_Off;
        style->drawPrimitive(QStyle::PE_IndicatorItemViewItemCheck, &box, painter, widget);
    }
    const QRect r = inside(option, index);
    const QIcon icon = index.data(Qt::DecorationRole).value<QIcon>();
    const QRect iconRect(r.left(), r.top() + (r.height() - kIconSize) / 2, kIconSize, kIconSize);
    icon.paint(painter, iconRect, Qt::AlignCenter,
               opt.state & QStyle::State_Enabled ? QIcon::Normal : QIcon::Disabled);

    const QStringList lines = this->lines(m_proxy->mapToSource(index).row());
    const bool selected = opt.state & QStyle::State_Selected;
    const QPalette::ColorGroup group = opt.state & QStyle::State_Enabled ? QPalette::Active : QPalette::Disabled;
    const QColor main = option.palette.color(group, selected ? QPalette::HighlightedText : QPalette::Text);
    const QColor dim = selected || group == QPalette::Disabled ? main : option.palette.color(group, QPalette::PlaceholderText);

    QRect text(iconRect.right() + 8, r.top(), r.right() - iconRect.right() - 8, r.height());
    const int lineHeight = option.fontMetrics.height();
    int y = text.top() + (text.height() - lineHeight * int(lines.size())) / 2;
    const QStringList labels = labelsOf(index);
    painter->save();
    for (int i = 0; i < lines.size(); ++i) {
        QFont font = option.font;
        font.setBold(i == 0);
        font.setUnderline(i == 0 && opt.font.underline());
        painter->setFont(font);
        painter->setPen(i == 0 ? main : dim);
        const int room = i == 0 ? labelRoom(labels, option.fontMetrics) : 0;
        const QString shown = QFontMetrics(font).elidedText(lines.at(i), Qt::ElideMiddle, text.width() - room);
        const QRect line(text.left(), y, text.width() - room, lineHeight);
        if (room)
            drawLabels(painter, QPointF(text.left() + QFontMetrics(font).horizontalAdvance(shown) + 5, line.center().y() + 0.5), labels,
                       option.fontMetrics, option.palette.color(selected ? QPalette::Highlight : QPalette::Base));
        painter->drawText(line, Qt::AlignLeft | Qt::AlignVCenter, shown);
        if (i == 0)
            drawMatch(painter, line, index, font, Qt::AlignLeft | Qt::AlignVCenter, Qt::ElideMiddle, false,
                      option.palette.color(QPalette::Accent));
        y += lineHeight;
    }
    painter->restore();
    drawCursor(painter, option, index);
}

void TileDelegate::updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option, const QModelIndex &index) const {
    // The same layout as paint(): the name is the first line beside the icon.
    const QRect r = inside(option, index);
    const int left = r.left() + kIconSize + 8;
    const int lineHeight = option.fontMetrics.height();
    const int count = int(lines(m_proxy->mapToSource(index).row()).size());
    const int nameMiddle = r.top() + (r.height() - lineHeight * count) / 2 + lineHeight / 2;
    const int height = editor->sizeHint().height();
    editor->setGeometry(left - 3, nameMiddle - height / 2, r.right() - left + 3, height);
}
