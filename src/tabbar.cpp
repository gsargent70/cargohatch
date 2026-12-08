#include "tabbar.h"

#include <QEvent>
#include <QLinearGradient>
#include <QPainter>
#include <QProxyStyle>
#include <QSettings>
#include <QStyleOptionTab>
#include <QTimer>

namespace {

bool verticalShape(QTabBar::Shape shape) {
    return shape == QTabBar::RoundedWest || shape == QTabBar::RoundedEast || shape == QTabBar::TriangularWest ||
           shape == QTabBar::TriangularEast;
}

// Lays out and draws the inside of a vertical tab as if the tab were on top:
// text left to right, buttons at the right-hand end. The tab's outline is
// still drawn for its real side.
//
// Names on a vertical tab start at the left, so they line up like a list.
// It also fades out the end of a name too long for its tab, when asked to
// (TAB-06), rather than cutting it short with "…".
class HorizontalLabelStyle : public QProxyStyle {
public:
    void drawControl(ControlElement element, const QStyleOption *option, QPainter *painter,
                     const QWidget *widget) const override {
        if (element == CE_TabBarTabLabel) {
            if (const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(option)) {
                QStyleOptionTab flat(*tab);
                if (verticalShape(tab->shape))
                    flat.shape = QTabBar::RoundedNorth;
                const auto *bar = qobject_cast<const FolderTabBar *>(widget);
                const bool fade = bar && bar->shortening() == FolderTabBar::Shortening::Fade;
                // Down the side, names line up at the left like a list.
                const bool left = verticalShape(tab->shape);
                if (!(fade || left) || !drawOwnText(flat, painter, widget, fade, left))
                    QProxyStyle::drawControl(element, &flat, painter, widget);
                return;
            }
        }
        QProxyStyle::drawControl(element, option, painter, widget);
    }

    // Draws the label's text at the left of its space, rather than centred,
    // when `left`; and with the end fading away if `fade` and the name is
    // too long to fit. False if neither applies, for the style to draw it.
    bool drawOwnText(const QStyleOptionTab &tab, QPainter *painter, const QWidget *widget, bool fade,
                     bool left) const {
        const QRect textRect = subElementRect(SE_TabBarTabText, &tab, widget);
        QString plain = tab.text;
        plain.replace(QLatin1String("&&"), QLatin1String("&"));
        if (textRect.width() <= 0)
            return false;
        fade = fade && tab.fontMetrics.horizontalAdvance(plain) > textRect.width();
        if (!fade && !left)
            return false;
        // The icon and anything else, without the text.
        QStyleOptionTab bare(tab);
        bare.text.clear();
        QProxyStyle::drawControl(CE_TabBarTabLabel, &bare, painter, widget);

        const qreal ratio = painter->device()->devicePixelRatioF();
        QImage text(textRect.size() * ratio, QImage::Format_ARGB32_Premultiplied);
        text.setDevicePixelRatio(ratio);
        text.fill(Qt::transparent);
        QPainter p(&text);
        p.setFont(painter->font());
        const QRect area(QPoint(), textRect.size());
        proxy()->drawItemText(&p, area, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextShowMnemonic, tab.palette,
                              tab.state & State_Enabled, tab.text, QPalette::WindowText);
        if (fade) {
            const int band = qMin(area.width() / 2, 3 * tab.fontMetrics.averageCharWidth());
            QLinearGradient gradient(area.right() - band, 0, area.right(), 0);
            gradient.setColorAt(0, Qt::black);
            gradient.setColorAt(1, Qt::transparent);
            p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
            p.fillRect(QRect(area.right() - band, 0, band + 1, area.height()), gradient);
        }
        p.end();
        painter->drawImage(textRect.topLeft(), text);
        return true;
    }

    QRect subElementRect(SubElement element, const QStyleOption *option, const QWidget *widget) const override {
        if (element == SE_TabBarTabText || element == SE_TabBarTabLeftButton ||
            element == SE_TabBarTabRightButton) {
            if (const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(option);
                tab && verticalShape(tab->shape)) {
                QStyleOptionTab flat(*tab);
                flat.shape = QTabBar::RoundedNorth;
                return QProxyStyle::subElementRect(element, &flat, widget);
            }
        }
        return QProxyStyle::subElementRect(element, option, widget);
    }
};

} // namespace

int TabSizing::width(int wanted, int widest) const {
    if (sameSize && fixed)
        return fixedWidth;
    int w = sameSize ? qMax(wanted, widest) : wanted;
    if (maxOn)
        w = qMin(w, maxWidth);
    if (minOn)
        w = qMax(w, minWidth);
    return w;
}

int TabSizing::shrunk(int width, bool lone) const {
    if (!shrinkToFit)
        return width;
    if (minOn && !(sameSize && fixed))
        return qMin(width, minWidth);
    return qMin(width, lone ? kSmallest : kShrinkFloor);
}

int TabSizing::verticalTabWidth(int wanted) const {
    return verticalFixed ? verticalWidth : qMin(wanted, kMaxVerticalWidth);
}

bool TabSizing::operator==(const TabSizing &o) const {
    return sameSize == o.sameSize && fixed == o.fixed && fixedWidth == o.fixedWidth && maxOn == o.maxOn &&
           maxWidth == o.maxWidth && minOn == o.minOn && minWidth == o.minWidth && shrinkToFit == o.shrinkToFit &&
           verticalFixed == o.verticalFixed && verticalWidth == o.verticalWidth;
}

TabSizing TabSizing::load(QSettings &settings) {
    TabSizing s;
    auto size = [&settings](const char *key, int fallback) {
        return qBound(kSmallest, settings.value(key, fallback).toInt(), kLargest);
    };
    s.sameSize = settings.value("tabs/sameSize", s.sameSize).toBool();
    s.fixed = settings.value("tabs/fixedSize", s.fixed).toBool();
    s.fixedWidth = size("tabs/fixedWidth", s.fixedWidth);
    s.maxOn = settings.value("tabs/maxWidthOn", s.maxOn).toBool();
    s.maxWidth = size("tabs/maxWidth", s.maxWidth);
    s.minOn = settings.value("tabs/minWidthOn", s.minOn).toBool();
    s.minWidth = size("tabs/minWidth", s.minWidth);
    s.shrinkToFit = settings.value("tabs/shrinkToFit", s.shrinkToFit).toBool();
    s.verticalFixed = settings.value("tabs/verticalFixed", s.verticalFixed).toBool();
    s.verticalWidth = size("tabs/verticalWidth", s.verticalWidth);
    return s;
}

void TabSizing::save(QSettings &settings) const {
    settings.setValue("tabs/sameSize", sameSize);
    settings.setValue("tabs/fixedSize", fixed);
    settings.setValue("tabs/fixedWidth", fixedWidth);
    settings.setValue("tabs/maxWidthOn", maxOn);
    settings.setValue("tabs/maxWidth", maxWidth);
    settings.setValue("tabs/minWidthOn", minOn);
    settings.setValue("tabs/minWidth", minWidth);
    settings.setValue("tabs/shrinkToFit", shrinkToFit);
    settings.setValue("tabs/verticalFixed", verticalFixed);
    settings.setValue("tabs/verticalWidth", verticalWidth);
}

void FolderTabBar::setShortening(Shortening how) {
    m_shortening = how;
    setElideMode(how == Shortening::Middle ? Qt::ElideMiddle
                 : how == Shortening::End  ? Qt::ElideRight
                                           : Qt::ElideNone);
    update();
}

FolderTabBar::FolderTabBar(QWidget *parent) : QTabBar(parent) {
    auto *style = new HorizontalLabelStyle;
    style->setParent(this);
    setStyle(style);
}

bool FolderTabBar::isVertical() const {
    return verticalShape(shape());
}

void FolderTabBar::setSizing(const TabSizing &sizing) {
    if (sizing == m_sizing)
        return;
    m_sizing = sizing;
    // Setting the elide mode is the one public call that makes QTabBar lay
    // its tabs out again.
    setElideMode(elideMode());
    updateGeometry();
}

void FolderTabBar::setTabColor(int index, const QColor &color) {
    if (tabColor(index) == color)
        return;
    setTabData(index, color);
    update();
}

QColor FolderTabBar::tabColor(int index) const {
    return tabData(index).value<QColor>();
}

void FolderTabBar::paintEvent(QPaintEvent *event) {
    QTabBar::paintEvent(event);
    QPainter painter(this);
    constexpr int band = 3;
    for (int i = 0; i < count(); ++i) {
        const QColor color = tabColor(i);
        if (!color.isValid())
            continue;
        // Along the edge away from the folder, so it reads like a tab's
        // coloured top.
        const QRect r = tabRect(i).adjusted(1, 1, -1, -1);
        QRect edge;
        switch (shape()) {
        case RoundedSouth:
        case TriangularSouth:
            edge = QRect(r.left(), r.bottom() - band + 1, r.width(), band);
            break;
        case RoundedWest:
        case TriangularWest:
            edge = QRect(r.left(), r.top(), band, r.height());
            break;
        case RoundedEast:
        case TriangularEast:
            edge = QRect(r.right() - band + 1, r.top(), band, r.height());
            break;
        default:
            edge = QRect(r.left(), r.top(), r.width(), band);
            break;
        }
        painter.fillRect(edge, color);
    }
}

QSize FolderTabBar::minimumSizeHint() const {
    // Room for the scroll buttons is only needed when the tabs don't fit;
    // a short row of tabs shouldn't ask for more than itself.
    QSize size = QTabBar::minimumSizeHint();
    const QSize wanted = sizeHint();
    if (isVertical())
        size.setHeight(qMin(size.height(), wanted.height()));
    else
        size.setWidth(qMin(size.width(), wanted.width()));
    return size;
}

QSize FolderTabBar::naturalSize(int index) const {
    QSize size = QTabBar::tabSizeHint(index);
    // Qt sizes a vertical tab for turned text: its length along the bar is
    // the text width. With the text level, that is the tab's width.
    if (isVertical())
        size.transpose();
    return size;
}

QSize FolderTabBar::tabSizeHint(int index) const {
    QSize size = naturalSize(index);
    if (isVertical()) {
        size.setWidth(m_sizing.verticalTabWidth(size.width()));
        return size;
    }
    int widest = 0;
    if (m_sizing.sameSize && !m_sizing.fixed)
        for (int i = 0; i < count(); ++i)
            widest = qMax(widest, naturalSize(i).width());
    size.setWidth(m_sizing.width(size.width(), widest));
    return size;
}

QSize FolderTabBar::minimumTabSizeHint(int index) const {
    const QSize full = tabSizeHint(index);
    if (isVertical())
        return full;
    return QSize(m_sizing.shrunk(full.width(), count() == 1), full.height());
}

void FolderTabBar::changeEvent(QEvent *event) {
    QTabBar::changeEvent(event);
    // QTabBar leaves its tabs and close buttons where they were when the
    // language turns the window round; setting a tab's text lays them out
    // again. Afterwards, as Qt is still telling the other widgets.
    if (event->type() == QEvent::LayoutDirectionChange)
        QTimer::singleShot(0, this, [this] {
            for (int i = 0; i < count(); ++i)
                setTabText(i, tabText(i));
        });
}
