#include "thumbdelegate.h"

#include "filemodel.h"
#include "filesortproxy.h"
#include "listlook.h"

#include <QApplication>
#include <QPainter>

ThumbDelegate::ThumbDelegate(FileSortProxy *proxy, QObject *parent) : RenameDelegate(parent), m_proxy(proxy) {}

const QList<int> &ThumbDelegate::sizes() {
    static const QList<int> list{48, 64, 96, 128, 160, 192, 256, 320, 384, 512};
    return list;
}

int ThumbDelegate::bigger(int size) {
    for (int step : sizes())
        if (step > size)
            return step;
    return sizes().last();
}

int ThumbDelegate::smaller(int size) {
    for (auto it = sizes().crbegin(); it != sizes().crend(); ++it)
        if (*it < size)
            return *it;
    return sizes().first();
}

QSize ThumbDelegate::cell(int size, const QFontMetrics &metrics, bool names) {
    if (!names)
        return {size + 16, size + 16};
    return {qMax(size + 24, metrics.averageCharWidth() * (size < 100 ? 14 : 20)), size + metrics.height() * 2 + 24};
}

QSize ThumbDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const {
    if (!ListLook::current().thumbNames)
        return {m_size + 8, m_size + 8};
    FileModel *model = m_proxy->fileModel();
    model->setMeasuring(true);
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    model->setMeasuring(false);
    // As the picture will be, whatever size the type's icon comes in.
    opt.decorationSize = QSize(m_size, m_size);
    const QStyle *style = opt.widget ? opt.widget->style() : QApplication::style();
    return style->sizeFromContents(QStyle::CT_ItemViewItem, &opt, QSize(), opt.widget);
}

void ThumbDelegate::initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const {
    RenameDelegate::initStyleOption(option, index);
    if (!ListLook::current().thumbNames) {
        option->text.clear();
        option->features &= ~QStyleOptionViewItem::HasDisplay;
    }
}

void ThumbDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const {
    RenameDelegate::paint(painter, option, index);
    const ListLook &look = ListLook::current();
    if (!look.thumbBorders && !look.thumbBadges && !look.thumbDimensions && !look.thumbFilm)
        return;
    const QSizeF covers = index.data(FileModel::PictureRole).toSizeF();
    if (covers.isEmpty())
        return;
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    const QStyle *style = opt.widget ? opt.widget->style() : QApplication::style();
    const QRect square = style->subElementRect(QStyle::SE_ItemViewItemDecoration, &opt, opt.widget);
    // The picture itself, in the middle of its square.
    QRectF picture(0, 0, covers.width() * m_size, covers.height() * m_size);
    picture.moveCenter(QRectF(square).center());
    const int row = m_proxy->mapToSource(index).row();
    const FileModel *model = m_proxy->fileModel();

    painter->save();
    painter->setClipRect(square.adjusted(-2, -2, 2, 2), Qt::IntersectClip);
    if (look.thumbFilm && model->entry(row).mimeName.startsWith(QLatin1String("video/"))) {
        const double wide = qMax(5.0, m_size / 14.0);
        const double hole = wide * 0.5;
        for (const double x : {picture.left(), picture.right() - wide}) {
            painter->fillRect(QRectF(x, picture.top(), wide, picture.height()), QColor(15, 15, 15));
            for (double y = picture.top() + hole / 2; y + hole <= picture.bottom(); y += hole * 2)
                painter->fillRect(QRectF(x + (wide - hole) / 2, y, hole, hole), QColor(225, 225, 225));
        }
    }
    if (look.thumbDimensions) {
        const FileFacts *facts = model->facts(row);
        const QString text = facts ? facts->text(QStringLiteral("dimensions")) : QString();
        QFont font = opt.font;
        font.setUnderline(false);
        if (font.pointSizeF() > 0)
            font.setPointSizeF(font.pointSizeF() * 0.85);
        const QFontMetricsF metrics(font);
        const double width = metrics.horizontalAdvance(text) + 8;
        // Not across a picture too narrow for it.
        if (!text.isEmpty() && width <= m_size) {
            // In the bottom left corner, kept inside the square; under a
            // picture so small it would cover it.
            const double left = qMax(double(square.left()), qMin(picture.left() + 2, double(square.right()) - width));
            double top = picture.bottom() - metrics.height() - 2;
            if (picture.height() < metrics.height() * 3 && picture.bottom() + metrics.height() + 2 <= square.bottom())
                top = picture.bottom() + 2;
            const QRectF strip(left, top, width, metrics.height());
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(0, 0, 0, 170));
            painter->drawRoundedRect(strip, 3, 3);
            painter->setFont(font);
            painter->setPen(Qt::white);
            painter->drawText(strip, Qt::AlignCenter, text);
        }
    }
    if (look.thumbBadges) {
        const int side = qBound(16, m_size / 5, 48);
        // In the top right corner, away from the dimensions; beside a
        // picture too small to share.
        const bool small = picture.width() < side * 2 || picture.height() < side * 2;
        const double right = small ? qMin(picture.right() + side + 2, double(square.right())) : picture.right();
        const QRect corner(int(right) - side - 1, int(picture.top()) + 1, side, side);
        model->typeIcon(row).paint(painter, corner);
    }
    if (look.thumbBorders) {
        QColor line = opt.palette.color(QPalette::Text);
        line.setAlphaF(0.5f);
        painter->setRenderHint(QPainter::Antialiasing, false);
        painter->setPen(QPen(line, 1));
        painter->setBrush(Qt::NoBrush);
        painter->drawRect(picture.adjusted(0, 0, -1, -1));
    }
    painter->restore();
}
