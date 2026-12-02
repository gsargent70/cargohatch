#include "tabcolorsdialog.h"

#include "theme.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPixmap>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

// Written with ~ where it fits, as the user would.
QString withTilde(const QString &path) {
    const QString home = QDir::homePath();
    return path == home || path.startsWith(home + '/') ? '~' + path.mid(home.size()) : path;
}

} // namespace

TabColorsDialog::TabColorsDialog(const QList<TabOptions::ColorRule> &rules, const QString &current, QWidget *parent)
    : QDialog(parent), m_list(new QTreeWidget(this)), m_addCurrent(new QPushButton(tr("Add &Current Folder"), this)),
      m_remove(new QPushButton(tr("&Remove"), this)), m_up(new QPushButton(tr("Move &Up"), this)),
      m_down(new QPushButton(tr("Move &Down"), this)), m_current(current) {
    setWindowTitle(tr("Tab Colour Rules"));
    auto *layout = new QVBoxLayout(this);
    layout->setSizeConstraint(QLayout::SetFixedSize); // see ChooseFolderDialog

    auto *about = new QLabel(tr("A tab showing one of these folders, or a folder inside it, takes its colour. "
                                "The first rule that matches counts. * and ? stand for any characters, and ~ "
                                "for your home folder. A colour picked for one tab comes first."),
                             this);
    about->setWordWrap(true);
    const int ch = fontMetrics().averageCharWidth();
    about->setFixedWidth(ch * 80);
    layout->addWidget(about);

    m_list->setColumnCount(2);
    m_list->setHeaderLabels({tr("Folder"), tr("Colour")});
    m_list->setRootIsDecorated(false);
    m_list->setUniformRowHeights(false);
    m_list->setColumnWidth(0, ch * 54);
    m_list->setFixedSize(ch * 80, fontMetrics().lineSpacing() * 14);
    m_list->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed |
                            QAbstractItemView::SelectedClicked);

    auto *body = new QHBoxLayout;
    body->addWidget(m_list);
    auto *side = new QVBoxLayout;
    auto *add = new QPushButton(tr("&Add"), this);
    for (QPushButton *b : {add, m_addCurrent, m_remove, m_up, m_down}) {
        b->setAutoDefault(false);
        side->addWidget(b);
    }
    side->addStretch(1);
    body->addLayout(side);
    layout->addLayout(body);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(add, &QPushButton::clicked, this, [this] {
        addRule(QStringLiteral("~/"));
        m_list->editItem(m_list->currentItem(), 0);
    });
    connect(m_addCurrent, &QPushButton::clicked, this, &TabColorsDialog::addCurrentFolder);
    connect(m_remove, &QPushButton::clicked, this, &TabColorsDialog::removeSelected);
    connect(m_up, &QPushButton::clicked, this, [this] { moveSelected(-1); });
    connect(m_down, &QPushButton::clicked, this, [this] { moveSelected(1); });
    connect(m_list, &QTreeWidget::currentItemChanged, this, &TabColorsDialog::updateButtons);

    for (const TabOptions::ColorRule &rule : rules)
        addRule(rule.pattern, rule.color);
    m_list->setCurrentItem(m_list->topLevelItem(0));
    updateButtons();
}

QComboBox *TabColorsDialog::colorBox(const QString &color) {
    auto *box = new QComboBox;
    for (const QString &name : Theme::hueNames()) {
        QPixmap swatch(16, 16);
        swatch.fill(Theme::hueColor(name));
        box->addItem(QIcon(swatch), Theme::hueLabel(name), name);
    }
    box->setCurrentIndex(qMax(0, box->findData(color)));
    return box;
}

void TabColorsDialog::addRule(const QString &pattern, const QString &color) {
    auto *item = new QTreeWidgetItem(m_list, {pattern});
    item->setFlags(item->flags() | Qt::ItemIsEditable);
    // A new rule takes the next colour round, so neighbours differ.
    QString hue = color;
    if (hue.isEmpty()) {
        const QStringList hues = Theme::hueNames();
        hue = hues.at((m_list->topLevelItemCount() - 1) % hues.size());
    }
    m_list->setItemWidget(item, 1, colorBox(hue));
    m_list->setCurrentItem(item);
    updateButtons();
}

void TabColorsDialog::addCurrentFolder() {
    if (m_current.isEmpty())
        return;
    const QString folder = withTilde(m_current);
    for (int i = 0; i < m_list->topLevelItemCount(); ++i)
        if (m_list->topLevelItem(i)->text(0) == folder) {
            m_list->setCurrentItem(m_list->topLevelItem(i));
            return;
        }
    addRule(folder);
}

void TabColorsDialog::removeSelected() {
    QTreeWidgetItem *item = m_list->currentItem();
    if (!item)
        return;
    const int row = m_list->indexOfTopLevelItem(item);
    delete item;
    m_list->setCurrentItem(m_list->topLevelItem(qMin(row, m_list->topLevelItemCount() - 1)));
    updateButtons();
}

void TabColorsDialog::moveSelected(int by) {
    QTreeWidgetItem *item = m_list->currentItem();
    if (!item)
        return;
    const int row = m_list->indexOfTopLevelItem(item);
    const int to = row + by;
    if (to < 0 || to >= m_list->topLevelItemCount())
        return;
    // The colour lives in a widget, which goes when the row is taken out.
    const QString color = static_cast<QComboBox *>(m_list->itemWidget(item, 1))->currentData().toString();
    m_list->takeTopLevelItem(row);
    m_list->insertTopLevelItem(to, item);
    m_list->setItemWidget(item, 1, colorBox(color));
    m_list->setCurrentItem(item);
    updateButtons();
}

QList<TabOptions::ColorRule> TabColorsDialog::rules() const {
    QList<TabOptions::ColorRule> list;
    for (int i = 0; i < m_list->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = m_list->topLevelItem(i);
        const QString pattern = item->text(0).trimmed();
        const auto *box = static_cast<QComboBox *>(m_list->itemWidget(item, 1));
        if (!pattern.isEmpty() && box)
            list.append({pattern, box->currentData().toString()});
    }
    return list;
}

void TabColorsDialog::updateButtons() {
    QTreeWidgetItem *item = m_list->currentItem();
    const int row = item ? m_list->indexOfTopLevelItem(item) : -1;
    m_addCurrent->setEnabled(!m_current.isEmpty());
    m_remove->setEnabled(item);
    m_up->setEnabled(row > 0);
    m_down->setEnabled(item && row < m_list->topLevelItemCount() - 1);
}
