#pragma once

#include <QTabBar>

class QSettings;

// How wide folder tabs are (TAB-03), set under Settings > Tabs > Tab Sizes.
// The defaults are how tabs were sized before there was a choice.
struct TabSizing {
    // Along the top or bottom. Every tab can be the same size: as wide as
    // the widest, or a set width.
    bool sameSize = false;
    bool fixed = false;
    int fixedWidth = 150;
    bool maxOn = true;
    int maxWidth = 220;
    bool minOn = false;
    int minWidth = 80;
    // When the bar is short of room, tabs shrink (to the minimum, or to
    // kShrinkFloor) before it scrolls.
    bool shrinkToFit = true;
    // Down the side: as wide as the widest name up to kMaxVerticalWidth, or
    // a set width.
    bool verticalFixed = false;
    int verticalWidth = 180;

    static constexpr int kSmallest = 40;
    static constexpr int kLargest = 600;
    static constexpr int kMaxVerticalWidth = 240;
    // With no minimum set, a few letters of each name stay readable.
    static constexpr int kShrinkFloor = 130;

    // A horizontal tab's width, given the width its name wants and the
    // widest any tab wants.
    int width(int wanted, int widest) const;
    // How far that tab may shrink to fit. A lone tab, with no set minimum,
    // shrinks as far as kSmallest, shortening its name, rather than leave
    // the bar scrolling to show one tab.
    int shrunk(int width, bool lone = false) const;
    // A vertical tab's width, given the width its name wants.
    int verticalTabWidth(int wanted) const;

    bool operator==(const TabSizing &o) const;
    bool operator!=(const TabSizing &o) const { return !(*this == o); }
    static TabSizing load(QSettings &settings);
    void save(QSettings &settings) const;
};

// The folder tab bar. On the left or right of a display its tabs keep their
// text horizontal, so folder names stay readable, rather than turning them on
// their side as Qt does (TAB-02).
class FolderTabBar : public QTabBar {
    Q_OBJECT

public:
    explicit FolderTabBar(QWidget *parent = nullptr);

    bool isVertical() const;
    // Tabs are as wide as their names within the limits `sizing` sets; past
    // them the name is shortened in the middle.
    static constexpr int kMaxVerticalWidth = TabSizing::kMaxVerticalWidth;
    void setSizing(const TabSizing &sizing);
    TabSizing sizing() const { return m_sizing; }

    // How a name too long for its tab is shortened (TAB-06).
    enum class Shortening { Middle, End, Fade };
    void setShortening(Shortening how);
    Shortening shortening() const { return m_shortening; }

    QSize minimumSizeHint() const override;

    // A tab's colour, drawn as a band along its outer edge (TAB-10). An
    // invalid colour clears it. Stored as tab data, so it moves with the tab.
    void setTabColor(int index, const QColor &color);
    QColor tabColor(int index) const;

protected:
    void paintEvent(QPaintEvent *event) override;
    void changeEvent(QEvent *event) override;
    QSize tabSizeHint(int index) const override;
    QSize minimumTabSizeHint(int index) const override;

private:
    // The size Qt gives the tab, with a vertical tab's turned the right
    // way, before any limits.
    QSize naturalSize(int index) const;

    TabSizing m_sizing;
    Shortening m_shortening = Shortening::Middle;
};
