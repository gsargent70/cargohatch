#include "renamedelegate.h"

#include "folderaliases.h"
#include "pathcompleter.h"

#include <QPersistentModelIndex>

#include <QAbstractItemView>
#include <QApplication>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPainter>
#include <QTextLayout>
#include <QTimer>

#include "filemodel.h"
#include "findbar.h"
#include "listlook.h"
#include "theme.h"

#include <cmath>
#include <tuple>

namespace {

const char *const kPartProperty = "cargohatchRenamePart";
const char *const kIndexProperty = "cargohatchRenameIndex";

} // namespace

RenameDelegate::RenameDelegate(QObject *parent) : QStyledItemDelegate(parent) {
}

int RenameDelegate::extensionStart(const QString &name) {
    const int dot = name.lastIndexOf('.');
    return dot > 0 ? dot : -1;
}

void RenameDelegate::select(QLineEdit *editor, const QString &name, Selection part) {
    const int dot = extensionStart(name);
    switch (part) {
    case Selection::Stem:
        editor->setSelection(0, dot < 0 ? int(name.size()) : dot);
        break;
    case Selection::Whole:
        editor->selectAll();
        break;
    case Selection::Extension:
        if (dot < 0)
            editor->setCursorPosition(int(name.size()));
        else
            editor->setSelection(dot + 1, int(name.size()) - dot - 1);
        break;
    case Selection::Start:
        editor->setCursorPosition(0);
        break;
    case Selection::End:
        editor->setCursorPosition(int(name.size()));
        break;
    }
    editor->setProperty(kPartProperty, int(part));
}

void RenameDelegate::initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const {
    QStyledItemDelegate::initStyleOption(option, index);
    if (m_hoverUnderline && option->state & QStyle::State_MouseOver && index.column() == int(Column::Name))
        option->font.setUnderline(true);
    if (index.data(FileModel::CutRole).toBool())
        option->state &= ~QStyle::State_Enabled;
    const ListLook &look = ListLook::current();
    if (hasTick(index)) {
        option->features |= QStyleOptionViewItem::HasCheckIndicator;
        option->checkState = option->state & QStyle::State_Selected ? Qt::Checked : Qt::Unchecked;
    }
    if (!m_detailed)
        return;
    if (!look.fullRow) {
        // The whole item's marks go on its name, whichever cell was clicked.
        if (index.column() != int(Column::Name))
            option->state &= ~(QStyle::State_Selected | QStyle::State_MouseOver | QStyle::State_HasFocus);
        else if (const auto *view = qobject_cast<const QAbstractItemView *>(option->widget);
                 view && view->hasFocus() && view->currentIndex().row() == index.row())
            option->state |= QStyle::State_HasFocus;
    }
    const auto it = look.columns.constFind(Column(index.column()));
    if (it == look.columns.constEnd())
        return;
    if (it->bold)
        option->font.setBold(true);
    if (it->italic)
        option->font.setItalic(true);
    option->fontMetrics = QFontMetrics(option->font);
    if (!it->color.isEmpty())
        option->palette.setColor(QPalette::Text, Theme::hueColor(it->color));
    switch (it->align) {
    case ColumnLook::Align::Usual: break;
    case ColumnLook::Align::Left: option->displayAlignment = Qt::AlignLeft | Qt::AlignVCenter; break;
    case ColumnLook::Align::Centre: option->displayAlignment = Qt::AlignCenter; break;
    case ColumnLook::Align::Right: option->displayAlignment = Qt::AlignRight | Qt::AlignVCenter; break;
    }
    if (it->middleElide)
        option->textElideMode = Qt::ElideMiddle;
}

bool RenameDelegate::hasTick(const QModelIndex &index) {
    // The ".." item can't be selected, so it has nothing to tick.
    return ListLook::current().tickBoxes && index.column() == int(Column::Name) && index.flags() & Qt::ItemIsSelectable;
}

int RenameDelegate::indent(const QStyleOptionViewItem &option, const QModelIndex &index, Tree *tree) const {
    if (!m_tree || index.column() != int(Column::Name))
        return 0;
    const Tree t = m_tree(index);
    if (tree)
        *tree = t;
    if (t.depth < 0)
        return 0;
    const int step = qMax(12, option.fontMetrics.height());
    return (t.depth + 1) * step;
}

QRect RenameDelegate::indented(const QRect &rect, int by, Qt::LayoutDirection direction) {
    return direction == Qt::RightToLeft ? rect.adjusted(0, 0, -by, 0) : rect.adjusted(by, 0, 0, 0);
}

QRect RenameDelegate::arrowRect(const QStyleOptionViewItem &option, const QModelIndex &index) const {
    Tree tree;
    const int by = indent(option, index, &tree);
    if (by == 0 || !tree.folder)
        return {};
    const int step = qMax(12, option.fontMetrics.height());
    const QRect r = option.rect;
    const int start = by - step;
    return option.direction == Qt::RightToLeft ? QRect(r.right() - start - step + 1, r.top(), step, r.height())
                                               : QRect(r.left() + start, r.top(), step, r.height());
}

QRect RenameDelegate::tickRect(const QStyleOptionViewItem &given, const QModelIndex &index) const {
    if (!hasTick(index))
        return {};
    QStyleOptionViewItem option = given;
    option.rect = indented(option.rect, indent(option, index), option.direction);
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    const QStyle *style = opt.widget ? opt.widget->style() : QApplication::style();
    return style->subElementRect(QStyle::SE_ItemViewItemCheckIndicator, &opt, opt.widget);
}

QSize RenameDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const {
    QSize size = QStyledItemDelegate::sizeHint(option, index);
    size.rwidth() += indent(option, index);
    if (option.decorationPosition != QStyleOptionViewItem::Top)
        size.rwidth() += labelRoom(labelsOf(index), option.fontMetrics);
    if (m_maximumWidth > 0)
        size.setWidth(qMin(size.width(), m_maximumWidth));
    return size;
}

void RenameDelegate::drawCursor(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) {
    // Asked of the view: not every view says so in the option.
    const auto *view = qobject_cast<const QAbstractItemView *>(option.widget);
    if (!view || view->currentIndex() != index.siblingAtColumn(view->currentIndex().column()) ||
        !view->hasFocus() || option.state & QStyle::State_Selected || index.column() != int(Column::Name))
        return;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(QPen(option.palette.color(QPalette::Accent), 1.5));
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(QRectF(option.rect).adjusted(1, 1, -1, -1), 3, 3);
    painter->restore();
}

QStringList RenameDelegate::labelsOf(const QModelIndex &index) {
    return index.column() == int(Column::Name) ? index.data(FileModel::LabelsRole).toStringList() : QStringList();
}

namespace {

constexpr int kMostDots = 3;

double dotSize(const QFontMetrics &metrics) {
    return qMax(7.0, std::round(metrics.height() * 0.5));
}

} // namespace

int RenameDelegate::labelRoom(const QStringList &labels, const QFontMetrics &metrics) {
    if (labels.isEmpty())
        return 0;
    const double size = dotSize(metrics);
    return int(std::ceil(size + (qMin<int>(kMostDots, int(labels.size())) - 1) * size * 0.6)) + 8;
}

void RenameDelegate::drawLabels(QPainter *painter, const QPointF &start, const QStringList &labels, const QFontMetrics &metrics,
                                const QColor &edge, double scale) {
    const double size = dotSize(metrics) * scale;
    // The first on top.
    for (int i = qMin<int>(kMostDots, int(labels.size())) - 1; i >= 0; --i)
        Labels::drawDot(painter, QRectF(start.x() + i * size * 0.6, start.y() - size / 2, size, size), Labels::colorOf(labels.at(i)), edge);
}

void RenameDelegate::paintHeading(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const {
    painter->save();
    const QRect r = option.rect;
    const QColor accent = option.palette.color(QPalette::Accent);
    // A band across the row, with a line under it in the accent colour.
    QColor band = option.palette.color(QPalette::Base);
    band = QColor::fromRgbF(band.redF() * 0.88f + accent.redF() * 0.12f, band.greenF() * 0.88f + accent.greenF() * 0.12f,
                            band.blueF() * 0.88f + accent.blueF() * 0.12f);
    painter->fillRect(r, band);
    painter->setPen(accent);
    painter->drawLine(r.bottomLeft(), r.bottomRight());
    if (index.column() == int(Column::Name)) {
        const auto [collapsed, count] = m_groups(index);
        const bool rtl = option.direction == Qt::RightToLeft;
        const QWidget *widget = option.widget;
        QStyle *style = widget ? widget->style() : QApplication::style();
        const int size = qBound(6, r.height() - 8, 12);
        QStyleOption arrow;
        arrow.initFrom(widget);
        arrow.palette = option.palette;
        arrow.rect = QRect(rtl ? r.right() - 4 - size : r.left() + 4, r.center().y() - size / 2, size, size);
        style->drawPrimitive(!collapsed ? QStyle::PE_IndicatorArrowDown
                             : rtl      ? QStyle::PE_IndicatorArrowLeft
                                        : QStyle::PE_IndicatorArrowRight,
                             &arrow, painter, widget);
        QFont bold = option.font;
        bold.setBold(true);
        painter->setFont(bold);
        painter->setPen(option.palette.color(QPalette::Text));
        const QRect text = r.adjusted(rtl ? 4 : size + 10, 0, rtl ? -(size + 10) : -4, 0);
        const QString heading = tr("%1 (%L2)").arg(index.data(Qt::DisplayRole).toString()).arg(count);
        painter->drawText(text, Qt::AlignVCenter | (rtl ? Qt::AlignRight : Qt::AlignLeft),
                          QFontMetrics(bold).elidedText(heading, Qt::ElideRight, text.width()));
    }
    painter->restore();
    drawCursor(painter, option, index);
}

void RenameDelegate::paint(QPainter *painter, const QStyleOptionViewItem &given, const QModelIndex &index) const {
    // VIEW-15: a group's heading.
    if (m_groups && !index.data(FileModel::GroupRole).toString().isEmpty()) {
        paintHeading(painter, given, index);
        return;
    }
    QStyleOptionViewItem option = given;
    const ListLook &look = ListLook::current();
    if (m_detailed && look.graphs && m_graph && !(option.state & QStyle::State_Selected && look.fullRow)) {
        const double part = m_graph(index);
        if (part > 0) {
            QRectF bar = QRectF(option.rect).adjusted(2, 2, -2, -2);
            const double width = qMax(1.0, bar.width() * qMin(part, 1.0));
            if (option.direction == Qt::RightToLeft)
                bar.setLeft(bar.right() - width);
            else
                bar.setWidth(width);
            QColor color = option.palette.color(QPalette::Accent);
            color.setAlphaF(0.22f);
            painter->fillRect(bar, color);
        }
    }
    // VIEW-13: the arrow on a folder, and the name moved over by its depth.
    Tree tree;
    if (const int by = indent(option, index, &tree); by > 0) {
        // A whole row's highlight reaches under the indent too.
        if (look.fullRow && option.state & (QStyle::State_Selected | QStyle::State_MouseOver)) {
            QStyleOptionViewItem gap = option;
            initStyleOption(&gap, index);
            gap.text.clear();
            gap.icon = QIcon();
            gap.features &= ~(QStyleOptionViewItem::HasCheckIndicator | QStyleOptionViewItem::HasDecoration);
            gap.rect = option.direction == Qt::RightToLeft ? QRect(option.rect.right() - by + 1, option.rect.top(), by + 4, option.rect.height())
                                                           : QRect(option.rect.left(), option.rect.top(), by + 4, option.rect.height());
            QStyle *style = option.widget ? option.widget->style() : QApplication::style();
            style->drawPrimitive(QStyle::PE_PanelItemViewItem, &gap, painter, option.widget);
        }
        if (tree.folder) {
            QStyleOption arrow;
            arrow.initFrom(option.widget);
            arrow.palette = option.palette;
            const QRect place = arrowRect(option, index);
            const int size = qBound(6, place.height() - 10, 10);
            arrow.rect = QRect(place.center().x() - size / 2, place.center().y() - size / 2, size, size);
            const bool rtl = option.direction == Qt::RightToLeft;
            QStyle *style = option.widget ? option.widget->style() : QApplication::style();
            style->drawPrimitive(tree.open ? QStyle::PE_IndicatorArrowDown
                                 : rtl     ? QStyle::PE_IndicatorArrowLeft
                                           : QStyle::PE_IndicatorArrowRight,
                                 &arrow, painter, option.widget);
        }
        option.rect = indented(option.rect, by, option.direction);
    }
    // VIEW-07: without full rows only the name itself is marked.
    if (m_detailed && !look.fullRow && index.column() == int(Column::Name)) {
        const int width = qMin(option.rect.width(), sizeHint(option, index).width() - indent(option, index));
        if (option.direction == Qt::RightToLeft)
            option.rect.setLeft(option.rect.right() - width + 1);
        else
            option.rect.setWidth(width);
    }
    const QStringList labels = labelsOf(index);
    int shorterLeft = 0, shorterRight = 0;
    if (labels.isEmpty()) {
        QStyledItemDelegate::paint(painter, option, index);
    } else {
        // As that does, but with the name leaving room for the dots.
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);
        const QWidget *widget = opt.widget;
        QStyle *style = widget ? widget->style() : QApplication::style();
        const bool marked = opt.state & QStyle::State_Selected;
        const QColor edge = opt.palette.color(marked ? QPalette::Highlight : QPalette::Base);
        if (opt.decorationPosition == QStyleOptionViewItem::Top) {
            // In the corner of the picture.
            style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, widget);
            const QRect picture = style->subElementRect(QStyle::SE_ItemViewItemDecoration, &opt, widget);
            drawLabels(painter, QPointF(picture.left() + 1, picture.top() + dotSize(opt.fontMetrics) * 0.65 + 1), labels, opt.fontMetrics, edge, 1.2);
        } else {
            const int margin = style->pixelMetric(QStyle::PM_FocusFrameHMargin, &opt, widget) + 1;
            const QRect whole = style->subElementRect(QStyle::SE_ItemViewItemText, &opt, widget).adjusted(margin, 0, -margin, 0);
            const int room = labelRoom(labels, opt.fontMetrics);
            const QString name = opt.fontMetrics.elidedText(opt.text, opt.textElideMode, qMax(0, whole.width() - room));
            opt.text = name;
            style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, widget);
            const Qt::Alignment way = QStyle::visualAlignment(opt.direction, opt.displayAlignment);
            const int width = opt.fontMetrics.horizontalAdvance(name);
            const QRect text = QStyle::alignedRect(Qt::LeftToRight, way, QSize(width, whole.height()), whole);
            double x = 0;
            if (way & Qt::AlignRight) {
                x = text.left() - room + 4;
                shorterLeft = room;
            } else {
                x = qMin(text.right() + 5, whole.right() + 1 - room + 4);
                const bool middle = way & Qt::AlignHCenter;
                shorterLeft = middle ? room / 2 : 0;
                shorterRight = middle ? room / 2 : room;
            }
            painter->save();
            painter->setClipRect(option.rect, Qt::IntersectClip);
            drawLabels(painter, QPointF(x, whole.center().y() + 0.5), labels, opt.fontMetrics, edge);
            painter->restore();
        }
    }
    drawCursor(painter, option, index);
    if (!m_matcher || index.column() != int(Column::Name))
        return;
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    const QWidget *widget = opt.widget;
    QStyle *style = widget ? widget->style() : QApplication::style();
    const int margin = style->pixelMetric(QStyle::PM_FocusFrameHMargin, &opt, widget) + 1;
    const QRect text = style->subElementRect(QStyle::SE_ItemViewItemText, &opt, widget)
                           .adjusted(margin + shorterLeft, 0, -margin - shorterRight, 0);
    drawMatch(painter, text, index, opt.font, opt.displayAlignment, opt.textElideMode,
              opt.features & QStyleOptionViewItem::WrapText, opt.palette.color(QPalette::Accent));
}

void RenameDelegate::drawMatch(QPainter *painter, const QRect &rect, const QModelIndex &index, const QFont &font,
                               Qt::Alignment alignment, Qt::TextElideMode elide, bool wrap,
                               const QColor &color) const {
    if (!m_matcher)
        return;
    // Found in the real name; marked in what's shown of it (VIEW-18), where
    // the same letters are in the same places unless marks were left out.
    const QString real = index.data(Qt::EditRole).toString();
    const QString name = index.data(Qt::DisplayRole).toString();
    const bool folder = index.data(FileModel::FolderRole).toBool();
    auto [start, length] = m_matcher->match(real, folder);
    if (start >= 0 && !real.startsWith(name, Qt::CaseInsensitive))
        std::tie(start, length) = m_matcher->match(name, folder);
    if (start < 0)
        return;
    // The same lines the style breaks the name into.
    const QFontMetrics metrics(font);
    QTextLayout layout(name, font);
    QTextOption textOption;
    textOption.setWrapMode(wrap ? QTextOption::WordWrap : QTextOption::ManualWrap);
    layout.setTextOption(textOption);
    QList<QPair<int, int>> lines;
    double height = 0;
    layout.beginLayout();
    for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine()) {
        line.setLineWidth(rect.width());
        lines.append({line.textStart(), line.textLength()});
        height += line.height();
    }
    layout.endLayout();

    painter->save();
    painter->setClipRect(rect, Qt::IntersectClip);
    QColor fill = color;
    fill.setAlphaF(0.35f);
    const double lineHeight = height / qMax(1, int(lines.size()));
    double y = alignment & Qt::AlignVCenter ? rect.top() + qMax(0.0, (rect.height() - height) / 2)
               : alignment & Qt::AlignBottom ? rect.bottom() + 1 - height
                                             : rect.top();
    for (const auto &[lineStart, lineLength] : std::as_const(lines)) {
        QString text = name.mid(lineStart, lineLength);
        while (text.endsWith(' '))
            text.chop(1);
        int from = qBound(0, start - lineStart, int(text.size()));
        int to = qBound(0, start + length - lineStart, int(text.size()));
        const bool touches = to > from;
        // A name cut short with "…" shows its start, its end, or both. The
        // parts of the match that are still there are marked.
        const QString shown = metrics.elidedText(text, elide, rect.width());
        QList<QPair<int, int>> ranges;
        if (shown == text) {
            ranges.append({from, to});
        } else {
            const int dots = int(shown.indexOf(QChar(0x2026)));
            const int tail = int(shown.size()) - dots - 1;
            if (from < dots)
                ranges.append({from, qMin(to, dots)});
            if (to > text.size() - tail) {
                const int shift = int(shown.size() - text.size());
                ranges.append({qMax(from + shift, dots + 1), to + shift});
            }
            // The match is all in the part that isn't shown.
            if (touches && ranges.isEmpty())
                ranges.append({dots, dots + 1});
        }
        const int width = metrics.horizontalAdvance(shown);
        const double left = alignment & Qt::AlignHCenter ? rect.left() + (rect.width() - width) / 2.0
                            : alignment & Qt::AlignRight ? rect.right() + 1 - width
                                                         : rect.left();
        for (const auto &[a, b] : std::as_const(ranges)) {
            if (!touches || b <= a)
                continue;
            const double x1 = left + metrics.horizontalAdvance(shown, a);
            const double x2 = left + metrics.horizontalAdvance(shown, b);
            painter->fillRect(QRectF(x1, y, x2 - x1, lineHeight), fill);
            painter->fillRect(QRectF(x1, y + lineHeight - 2, x2 - x1, 2), color);
        }
        y += lineHeight;
    }
    painter->restore();
}

namespace {
bool s_suggests = false;
} // namespace

void RenameDelegate::setSuggests(bool on) {
    s_suggests = on;
}

void RenameDelegate::suggest(QLineEdit *editor, const QModelIndex &index) {
    const int cursor = editor->cursorPosition();
    const QString typed = editor->text().left(cursor), after = editor->text().mid(cursor);
    if (typed.size() < 2 || typed.contains('/'))
        return;
    const QString own = index.data(Qt::EditRole).toString();
    // At the end of the name, or before its extension.
    const int ownDot = extensionStart(own);
    if (!after.isEmpty() && (ownDot < 0 || after != own.mid(ownDot)))
        return;
    // A very long list would hold up the typing.
    const int rows = qMin(index.model()->rowCount(), 20000);
    for (int row = 0; row < rows; ++row) {
        if (row == index.row())
            continue;
        QString name = index.sibling(row, 0).data(Qt::EditRole).toString();
        if (const int dot = extensionStart(name); !after.isEmpty() && dot >= 0)
            name.truncate(dot);
        if (name.size() <= typed.size() || !name.startsWith(typed, Qt::CaseInsensitive))
            continue;
        editor->setText(typed + name.mid(typed.size()) + after);
        // Selected, so typing on replaces it.
        editor->setSelection(int(name.size()), int(typed.size() - name.size()));
        return;
    }
}

QWidget *RenameDelegate::createEditor(QWidget *parent, const QStyleOptionViewItem &, const QModelIndex &index) const {
    auto *editor = new QLineEdit(parent);
    editor->setFrame(true);
    editor->installEventFilter(const_cast<RenameDelegate *>(this));
    if (const QString folder = m_folder ? m_folder(index) : QString(); !folder.isEmpty()) {
        // REN-14: folders are offered once it's a path. This comes before the
        // completer hears of the typing.
        const auto paths = std::make_shared<PathCompleter *>(nullptr);
        connect(editor, &QLineEdit::textEdited, editor, [editor, paths] {
            PathCompleter::Options options;
            options.enabled = editor->text().contains('/');
            (*paths)->setOptions(options);
        });
        *paths = new PathCompleter(editor);
        (*paths)->setBase(folder);
        PathCompleter::Options off;
        off.enabled = false;
        (*paths)->setOptions(off);
    }
    if (s_suggests)
        connect(editor, &QLineEdit::textEdited, editor, [editor, index = QPersistentModelIndex(index)](const QString &text) {
            // Not when it got shorter: that takes a suggestion away.
            const int before = editor->property("typedSize").toInt();
            editor->setProperty("typedSize", editor->cursorPosition());
            Q_UNUSED(text);
            if (index.isValid() && editor->cursorPosition() > before && !editor->property("deleting").toBool())
                suggest(editor, index);
        });
    return editor;
}

void RenameDelegate::setEditorData(QWidget *widget, const QModelIndex &index) const {
    auto *editor = static_cast<QLineEdit *>(widget);
    // Only the first time: the view calls this again when the model
    // changes, which mustn't throw away what is being typed.
    if (editor->property(kPartProperty).isValid())
        return;
    const QString name = index.data(Qt::EditRole).toString();
    editor->setText(name);
    editor->setProperty(kIndexProperty, QVariant::fromValue(QPersistentModelIndex(index)));
    select(editor, name, m_selection);
    // The view selects all of a line edit's text once it has opened it, so
    // choose the part again after that.
    const Selection part = m_selection;
    const int start = m_nextStart, length = m_nextLength;
    m_nextStart = -1;
    QTimer::singleShot(0, editor, [editor, name, part, start, length] {
        if (start < 0) {
            select(editor, name, part);
            return;
        }
        // REN-02: the same characters as in the name before.
        editor->setSelection(qMin<int>(start, int(name.size())), qMin<int>(length, int(name.size()) - qMin<int>(start, int(name.size()))));
        if (length == 0)
            editor->setCursorPosition(qMin<int>(start, int(name.size())));
    });
}

void RenameDelegate::setModelData(QWidget *widget, QAbstractItemModel *, const QModelIndex &index) const {
    // Already renamed by a step to the next item (REN-02).
    if (!widget->property(kIndexProperty).isValid())
        return;
    const QString name = static_cast<QLineEdit *>(widget)->text();
    // REN-14: only Enter moves an item to a path, as this may be half of it.
    if (name.contains('/') && !widget->property("confirmed").toBool())
        return;
    if (m_renamer && (name != index.data(Qt::EditRole).toString() || widget->property("confirmed").toBool()))
        m_renamer(index, name);
}

void RenameDelegate::updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option,
                                          const QModelIndex &index) const {
    QStyleOptionViewItem moved = option;
    moved.rect = indented(option.rect, indent(option, index), option.direction);
    QStyledItemDelegate::updateEditorGeometry(editor, moved, index);
    // Long names need more room than a narrow column or icon label gives.
    QRect r = editor->geometry();
    const int wanted = editor->fontMetrics().horizontalAdvance(index.data(Qt::EditRole).toString()) + 24;
    if (r.width() < wanted && editor->parentWidget())
        r.setWidth(qMin(wanted, editor->parentWidget()->width() - r.left()));
    r.setHeight(qMax(r.height(), editor->sizeHint().height()));
    editor->setGeometry(r);
}

int RenameDelegate::starAt(const QStyleOptionViewItem &option, const QModelIndex &index, const QPoint &point) const {
    if (Column(index.column()) != Column::Rating)
        return 0;
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    if (opt.text.size() != 5)
        return 0;
    const QStyle *style = opt.widget ? opt.widget->style() : QApplication::style();
    const int margin = style->pixelMetric(QStyle::PM_FocusFrameHMargin, &opt, opt.widget) + 1;
    const int width = opt.fontMetrics.horizontalAdvance(opt.text);
    const QRect text = QStyle::alignedRect(opt.direction, opt.displayAlignment, QSize(width, opt.rect.height()),
                                           opt.rect.adjusted(margin, 0, -margin, 0));
    if (width <= 0 || !text.contains(point) || !opt.rect.contains(point))
        return 0;
    // Stars have no direction of their own, so they go the way the cell does.
    const int from = opt.direction == Qt::RightToLeft ? text.right() - point.x() : point.x() - text.left();
    return qBound(1, from * 5 / width + 1, 5);
}

bool RenameDelegate::editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option,
                                 const QModelIndex &index) {
    // Only a plain click: with Ctrl or Shift it's selecting.
    if (event->type() == QEvent::MouseButtonRelease) {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() == Qt::LeftButton && mouse->modifiers() == Qt::NoModifier)
            if (const int star = starAt(option, index, mouse->position().toPoint())) {
                emit starClicked(index, star);
                return true;
            }
    }
    return QStyledItemDelegate::editorEvent(event, model, option, index);
}

bool RenameDelegate::eventFilter(QObject *watched, QEvent *event) {
    auto *editor = qobject_cast<QLineEdit *>(watched);
    // While a name is being typed, keys belong to the editor rather than
    // the window's shortcuts: F2 must cycle the selection here instead of
    // starting the rename again, and keys like F5 or Ctrl+D mustn't act on
    // files mid-rename.
    if (editor && event->type() == QEvent::ShortcutOverride) {
        event->accept();
        return true;
    }
    if (editor && event->type() == QEvent::KeyPress) {
        auto *key = static_cast<QKeyEvent *>(event);
        editor->setProperty("deleting", key->key() == Qt::Key_Backspace || key->key() == Qt::Key_Delete);
        // REN-14: in a path, these are for the folders it offers. The view
        // gives this filter the keys before the completer.
        if (const auto *paths = editor->findChild<PathCompleter *>(); paths && editor->text().contains('/')) {
            const int code = key->key();
            // Nothing to complete: on into the folder, and never on to the
            // next item, as that would move this one.
            if (code == Qt::Key_Backtab)
                return true;
            if (code == Qt::Key_Tab && !paths->isPopupVisible() && m_folder && editor->cursorPosition() == editor->text().size()) {
                const QModelIndex at = editor->property(kIndexProperty).value<QPersistentModelIndex>();
                if (QFileInfo(FolderAliases::expand(editor->text(), m_folder(at))).isDir()) {
                    if (!editor->text().endsWith('/'))
                        editor->insert("/");
                    return true;
                }
            }
            if (code == Qt::Key_Tab || code == Qt::Key_Down || code == Qt::Key_Up || (code == Qt::Key_Escape && paths->isPopupVisible()))
                return false;
        }
        // Enter confirms the name even when it's unchanged, which matters
        // for a new file that opens once named (FCMD-02); leaving the
        // field some other way doesn't.
        if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter)
            editor->setProperty("confirmed", true);
        // REN-02: renames, and goes on to the next item or the one before.
        const auto mods = key->modifiers() & ~Qt::KeypadModifier;
        int step = 0;
        if ((key->key() == Qt::Key_Tab && mods == Qt::NoModifier) || (key->key() == Qt::Key_Down && mods == Qt::NoModifier))
            step = 1;
        else if (key->key() == Qt::Key_Backtab || (key->key() == Qt::Key_Up && mods == Qt::NoModifier))
            step = -1;
        const QPersistentModelIndex index = editor->property(kIndexProperty).value<QPersistentModelIndex>();
        if (step != 0 && index.isValid()) {
            // Found before renaming, as the renamed item may sort elsewhere.
            QString next;
            for (int row = index.row() + step; row >= 0 && row < index.model()->rowCount(); row += step) {
                const QModelIndex there = index.sibling(row, 0);
                if (there.flags() & Qt::ItemIsEditable) {
                    next = there.data(FileModel::NameRole).toString();
                    break;
                }
            }
            const QString name = editor->text();
            if (name != index.data(Qt::EditRole).toString() && m_renamer && !m_renamer(index, name))
                return true; // stays, with the reason shown
            const int start = editor->hasSelectedText() ? editor->selectionStart() : editor->cursorPosition();
            const int length = editor->hasSelectedText() ? int(editor->selectedText().size()) : 0;
            // Closed without being saved again: the name is done.
            editor->setProperty(kIndexProperty, QVariant());
            emit closeEditor(editor, QAbstractItemDelegate::NoHint);
            if (!next.isEmpty())
                emit stepRequested(next, start, length);
            return true;
        }
        if (key->key() == Qt::Key_F2 && key->modifiers() == Qt::NoModifier) {
            // Name, then whole name, then extension, then name again.
            const auto current = Selection(editor->property(kPartProperty).toInt());
            const Selection next = current == Selection::Stem    ? Selection::Whole
                                   : current == Selection::Whole ? Selection::Extension
                                                                 : Selection::Stem;
            select(editor, editor->text(), next);
            return true;
        }
    }
    return QStyledItemDelegate::eventFilter(watched, event);
}
