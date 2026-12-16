#include "windowstyle.h"

#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QSettings>
#include <QTreeWidget>
#include <QVBoxLayout>

bool WindowStyle::fits(const WindowStyle &s) const {
    if (dual != s.dual || tree != s.tree || viewer != s.viewer || utility != s.utility)
        return false;
    // How the sides lie only shows with two of them, and so on.
    if ((dual && stacked != s.stacked) || (viewer && viewerBelow != s.viewerBelow) ||
        (utility && !s.utilityPage.isEmpty() && utilityPage != s.utilityPage))
        return false;
    return !s.setsLocks || (locked[0] == s.locked[0] && locked[1] == s.locked[1]);
}

QString WindowStyle::describe() const {
    QStringList parts{!dual     ? QCoreApplication::translate("WindowStyle", "One side")
                      : stacked ? QCoreApplication::translate("WindowStyle", "Two sides, stacked")
                                : QCoreApplication::translate("WindowStyle", "Two sides")};
    if (tree)
        parts << QCoreApplication::translate("WindowStyle", "folder tree");
    if (viewer)
        parts << (viewerBelow ? QCoreApplication::translate("WindowStyle", "viewer pane below")
                              : QCoreApplication::translate("WindowStyle", "viewer pane"));
    if (utility)
        parts << QCoreApplication::translate("WindowStyle", "utility panel");
    if (setsLocks && (locked[0] || locked[1]))
        parts << QCoreApplication::translate("WindowStyle", "formats kept");
    return parts.join(QStringLiteral(", "));
}

QString WindowStyle::toString() const {
    QStringList parts{QStringLiteral("sides=%1").arg(!dual ? "one" : stacked ? "stacked" : "two")};
    if (dual && split > 0)
        parts << QStringLiteral("split=%1").arg(split);
    if (tree)
        parts << QStringLiteral("tree=%1").arg(treeWidth);
    if (viewer)
        parts << QStringLiteral("%1=%2").arg(QLatin1String(viewerBelow ? "viewerBelow" : "viewer")).arg(viewerSize);
    if (utility)
        parts << QStringLiteral("utility=%1").arg(utilitySize);
    if (utility && !utilityPage.isEmpty())
        parts << QStringLiteral("page=%1").arg(utilityPage);
    if (setsLocks)
        parts << QStringLiteral("locks=%1").arg(int(locked[0]) + 2 * int(locked[1]));
    return parts.join(';');
}

WindowStyle WindowStyle::fromString(const QString &text, const QString &name) {
    WindowStyle s;
    s.name = name;
    for (const QString &part : text.split(';', Qt::SkipEmptyParts)) {
        const QString key = part.section('=', 0, 0);
        const QString value = part.section('=', 1);
        const int share = qBound(0, value.toInt(), 1000);
        if (key == "sides") {
            s.dual = value == "two" || value == "stacked";
            s.stacked = value == "stacked";
        } else if (key == "split") {
            s.split = share;
        } else if (key == "tree") {
            s.tree = true;
            s.treeWidth = qMax(0, value.toInt());
        } else if (key == "viewer" || key == "viewerBelow") {
            s.viewer = true;
            s.viewerBelow = key == "viewerBelow";
            s.viewerSize = share;
        } else if (key == "utility") {
            s.utility = true;
            s.utilitySize = share;
        } else if (key == "page") {
            s.utilityPage = value;
        } else if (key == "locks") {
            s.setsLocks = true;
            s.locked[0] = value.toInt() & 1;
            s.locked[1] = value.toInt() & 2;
        }
    }
    return s;
}

QList<WindowStyle> WindowStyles::builtIn() {
    return {WindowStyle::fromString("sides=one", QCoreApplication::translate("WindowStyle", "One Side")),
            WindowStyle::fromString("sides=two", QCoreApplication::translate("WindowStyle", "Two Sides")),
            WindowStyle::fromString("sides=one;tree=0", QCoreApplication::translate("WindowStyle", "Tree and Files")),
            WindowStyle::fromString("sides=one;tree=0;viewer=0",
                                    QCoreApplication::translate("WindowStyle", "Tree, Files and Viewer"))};
}

QStringList WindowStyles::names() const {
    QStringList names;
    for (const WindowStyle &s : all())
        names << s.name;
    return names;
}

void WindowStyles::setAll(const QList<WindowStyle> &styles) {
    if (styles == all())
        return;
    own = styles;
    changed = true;
}

void WindowStyles::set(const WindowStyle &style) {
    if (style.name.isEmpty())
        return;
    QList<WindowStyle> styles = all();
    const qsizetype at = names().indexOf(style.name);
    if (at >= 0)
        styles[at] = style;
    else
        styles << style;
    setAll(styles);
}

void WindowStyles::save(QSettings &settings) const {
    if (!changed) {
        settings.remove("window/styles");
        return;
    }
    QStringList texts;
    for (const WindowStyle &s : own)
        texts << s.toString() + '\n' + s.name;
    settings.setValue("window/styles", texts);
}

WindowStyles WindowStyles::load(QSettings &settings) {
    WindowStyles styles;
    // There even when empty, once every style has been deleted.
    styles.changed = settings.contains("window/styles");
    for (const QString &text : settings.value("window/styles").toStringList())
        if (const QString name = text.section('\n', 1); !name.isEmpty())
            styles.own << WindowStyle::fromString(text.section('\n', 0, 0), name);
    return styles;
}

WindowStylesDialog::WindowStylesDialog(const QList<WindowStyle> &styles, QWidget *parent)
    : QDialog(parent),
      m_styles(styles),
      m_list(new QTreeWidget(this)),
      m_rename(new QPushButton(tr("&Rename"), this)),
      m_up(new QPushButton(tr("Move &Up"), this)),
      m_down(new QPushButton(tr("Move Do&wn"), this)),
      m_delete(new QPushButton(tr("&Delete"), this)) {
    setWindowTitle(tr("Window Styles"));
    m_list->setObjectName(QStringLiteral("windowStyles"));
    m_list->setHeaderLabels({tr("Name"), tr("Shows")});
    m_list->setRootIsDecorated(false);
    m_list->setUniformRowHeights(true);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    const int em = fontMetrics().averageCharWidth();
    m_list->setMinimumSize(em * 70, fontMetrics().lineSpacing() * 12);
    m_list->header()->resizeSection(0, em * 28);

    auto *side = new QVBoxLayout;
    for (QPushButton *b : {m_rename, m_up, m_down, m_delete}) {
        b->setAutoDefault(false);
        side->addWidget(b);
    }
    side->addStretch(1);
    auto *middle = new QHBoxLayout;
    middle->addWidget(m_list, 1);
    middle->addLayout(side);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(middle, 1);
    layout->addWidget(buttons);

    connect(m_list, &QTreeWidget::itemSelectionChanged, this, &WindowStylesDialog::updateButtons);
    connect(m_rename, &QPushButton::clicked, this, [this] {
        if (QTreeWidgetItem *item = m_list->currentItem())
            m_list->editItem(item, 0);
    });
    connect(m_list, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *item, int column) {
        const int row = m_list->indexOfTopLevelItem(item);
        if (column != 0 || row < 0)
            return;
        const QString name = item->text(0).trimmed();
        bool taken = name.isEmpty();
        for (const WindowStyle &s : std::as_const(m_styles))
            taken = taken || s.name == name;
        // A name already taken, or none, leaves the old one.
        if (!taken)
            m_styles[row].name = name;
        if (item->text(0) != m_styles.at(row).name)
            item->setText(0, m_styles.at(row).name);
    });
    connect(m_up, &QPushButton::clicked, this, [this] { moveSelected(-1); });
    connect(m_down, &QPushButton::clicked, this, [this] { moveSelected(1); });
    connect(m_delete, &QPushButton::clicked, this, [this] {
        const int row = m_list->indexOfTopLevelItem(m_list->currentItem());
        if (row < 0)
            return;
        m_styles.removeAt(row);
        fill(qMin(row, int(m_styles.size()) - 1));
    });
    fill(0);
}

void WindowStylesDialog::fill(int current) {
    const QSignalBlocker blocker(m_list);
    m_list->clear();
    for (const WindowStyle &s : std::as_const(m_styles)) {
        auto *item = new QTreeWidgetItem(m_list, {s.name, s.describe()});
        item->setFlags(item->flags() | Qt::ItemIsEditable);
        item->setToolTip(1, item->text(1));
    }
    if (current >= 0 && current < m_list->topLevelItemCount())
        m_list->setCurrentItem(m_list->topLevelItem(current));
    updateButtons();
}

void WindowStylesDialog::updateButtons() {
    const int row = m_list->indexOfTopLevelItem(m_list->currentItem());
    m_rename->setEnabled(row >= 0);
    m_delete->setEnabled(row >= 0);
    m_up->setEnabled(row > 0);
    m_down->setEnabled(row >= 0 && row < m_styles.size() - 1);
}

void WindowStylesDialog::moveSelected(int step) {
    const int row = m_list->indexOfTopLevelItem(m_list->currentItem());
    if (row < 0 || row + step < 0 || row + step >= m_styles.size())
        return;
    m_styles.swapItemsAt(row, row + step);
    fill(row + step);
}
