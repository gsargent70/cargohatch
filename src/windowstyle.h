#pragma once

#include <QDialog>
#include <QList>
#include <QString>
#include <QStringList>

class QPushButton;
class QSettings;
class QTreeWidget;

// LST-18: how a window is arranged, kept under a name: one side or two, and
// which panels show at what size. Its folders and tabs aren't part of it
// (that's a layout, LST-19), nor is anything every window shares.
struct WindowStyle {
    QString name;
    bool dual = false;
    bool stacked = false; // one side above the other
    bool tree = false;
    bool viewer = false;
    bool viewerBelow = false;
    bool utility = false;
    QString utilityPage;
    // FMT-06, for each side; a style may also leave the locks alone.
    bool setsLocks = false;
    bool locked[2] = {false, false};
    // The first side's, the viewer pane's and the utility panel's share of
    // the window, in thousandths, so a style suits any size of window; and
    // the tree's width. 0 leaves the size as it is.
    int split = 0;
    int viewerSize = 0;
    int utilitySize = 0;
    int treeWidth = 0;

    // Whether a window that looks like this has `style`, sizes aside.
    bool fits(const WindowStyle &style) const;
    // In words, for the list of styles.
    QString describe() const;

    QString toString() const;
    static WindowStyle fromString(const QString &text, const QString &name);
    bool operator==(const WindowStyle &o) const { return name == o.name && toString() == o.toString(); }
};

struct WindowStyles {
    // Until it's changed, the list is the ones CargoHatch comes with.
    bool changed = false;
    QList<WindowStyle> own;

    QList<WindowStyle> all() const { return changed ? own : builtIn(); }
    static QList<WindowStyle> builtIn();
    QStringList names() const;
    // In place of the one with its name, or at the end.
    void set(const WindowStyle &style);
    void setAll(const QList<WindowStyle> &styles);

    bool operator==(const WindowStyles &o) const { return changed == o.changed && own == o.own; }
    bool operator!=(const WindowStyles &o) const { return !(*this == o); }

    void save(QSettings &settings) const;
    static WindowStyles load(QSettings &settings);
};

// View → Window Style → Edit Styles….
class WindowStylesDialog : public QDialog {
    Q_OBJECT

public:
    explicit WindowStylesDialog(const QList<WindowStyle> &styles, QWidget *parent = nullptr);
    QList<WindowStyle> styles() const { return m_styles; }

private:
    void fill(int current);
    void updateButtons();
    void moveSelected(int step);

    QList<WindowStyle> m_styles;
    QTreeWidget *m_list;
    QPushButton *m_rename, *m_up, *m_down, *m_delete;
};
