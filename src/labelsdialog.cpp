#include "labelsdialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QShortcut>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

// What the label was called when the window opened, and before that.
constexpr int kNameRole = Qt::UserRole;
constexpr int kWasRole = Qt::UserRole + 1;

} // namespace

LabelsDialog::LabelsDialog(const QList<Labels::Label> &labels, QWidget *parent)
    : QDialog(parent), m_list(new QTreeWidget(this)), m_note(new QLabel(this)),
      m_buttons(new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this)), m_remove(new QPushButton(tr("&Remove"), this)),
      m_up(new QPushButton(tr("Move &Up"), this)), m_down(new QPushButton(tr("Move &Down"), this)) {
    setWindowTitle(tr("Labels"));
    auto *layout = new QVBoxLayout(this);
    layout->setSizeConstraint(QLayout::SetFixedSize); // see ChooseFolderDialog
    const int ch = fontMetrics().averageCharWidth();
    auto *about = new QLabel(tr("Double-click a name to change it: files that have the label follow. Files with a label you "
                                "remove keep it, without a colour, until you take it off them."),
                             this);
    about->setWordWrap(true);
    about->setFixedWidth(ch * 64);
    layout->addWidget(about);

    m_list->setColumnCount(2);
    m_list->setHeaderLabels({tr("Name"), tr("Colour")});
    m_list->setRootIsDecorated(false);
    m_list->setColumnWidth(0, ch * 34);
    m_list->setFixedSize(ch * 64, fontMetrics().lineSpacing() * 18);
    m_list->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed | QAbstractItemView::SelectedClicked);
    auto *body = new QHBoxLayout;
    body->addWidget(m_list);
    auto *side = new QVBoxLayout;
    auto *add = new QPushButton(tr("&Add"), this);
    for (QPushButton *b : {add, m_remove, m_up, m_down}) {
        b->setAutoDefault(false);
        side->addWidget(b);
    }
    side->addStretch(1);
    body->addLayout(side);
    layout->addLayout(body);
    m_note->setTextFormat(Qt::PlainText);
    m_note->setWordWrap(true);
    m_note->setFixedWidth(ch * 64);
    layout->addWidget(m_note);
    connect(m_buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(m_buttons);
    connect(add, &QPushButton::clicked, this, [this] {
        addLabel();
        m_list->editItem(m_list->currentItem(), 0);
    });
    connect(m_remove, &QPushButton::clicked, this, &LabelsDialog::removeSelected);
    connect(m_up, &QPushButton::clicked, this, [this] { moveSelected(-1); });
    connect(m_down, &QPushButton::clicked, this, [this] { moveSelected(1); });
    connect(m_list, &QTreeWidget::currentItemChanged, this, &LabelsDialog::updateButtons);
    for (const Labels::Label &label : labels)
        if (label.removed)
            m_removed << label;
        else
            append(label);
    connect(m_list, &QTreeWidget::itemChanged, this, &LabelsDialog::check);
    check();
    m_list->setCurrentItem(m_list->topLevelItem(0));
    updateButtons();
}

QComboBox *LabelsDialog::colorBox(const QString &color) {
    auto *box = new QComboBox;
    for (const QString &name : Labels::colors()) {
        QPixmap swatch(16, 16);
        swatch.fill(Labels::color(name));
        box->addItem(QIcon(swatch), Labels::colorTitle(name), name);
    }
    box->setCurrentIndex(qMax(0, box->findData(color)));
    return box;
}

void LabelsDialog::append(const Labels::Label &label) {
    auto *item = new QTreeWidgetItem(m_list, {label.name});
    item->setFlags(item->flags() | Qt::ItemIsEditable);
    item->setData(0, kNameRole, label.name);
    item->setData(0, kWasRole, label.was);
    m_list->setItemWidget(item, 1, colorBox(label.color));
}

void LabelsDialog::addLabel() {
    QStringList names;
    for (int i = 0; i < m_list->topLevelItemCount(); ++i)
        names << m_list->topLevelItem(i)->text(0);
    QString name = tr("New Label");
    for (int n = 2; names.contains(name); ++n)
        name = tr("New Label %1").arg(n);
    const QStringList colors = Labels::colors();
    append({name, colors.at(m_list->topLevelItemCount() % colors.size()), {}});
    // It hasn't been called this on any file.
    QTreeWidgetItem *item = m_list->topLevelItem(m_list->topLevelItemCount() - 1);
    item->setData(0, kNameRole, QString());
    m_list->setCurrentItem(item);
}

void LabelsDialog::removeSelected() {
    QTreeWidgetItem *item = m_list->currentItem();
    if (!item)
        return;
    const int row = m_list->indexOfTopLevelItem(item);
    Labels::Label label = asWas(item, item->data(0, kNameRole).toString());
    label.removed = true;
    if (!label.name.isEmpty() && !label.was.isEmpty())
        m_removed << label;
    delete item;
    check();
    m_list->setCurrentItem(m_list->topLevelItem(qMin(row, m_list->topLevelItemCount() - 1)));
    updateButtons();
}

void LabelsDialog::moveSelected(int by) {
    QTreeWidgetItem *item = m_list->currentItem();
    const int row = item ? m_list->indexOfTopLevelItem(item) : -1, to = row + by;
    if (!item || to < 0 || to >= m_list->topLevelItemCount())
        return;
    // The colour lives in a widget, which goes when the row is taken out.
    const QString color = static_cast<QComboBox *>(m_list->itemWidget(item, 1))->currentData().toString();
    m_list->takeTopLevelItem(row);
    m_list->insertTopLevelItem(to, item);
    m_list->setItemWidget(item, 1, colorBox(color));
    m_list->setCurrentItem(item);
    updateButtons();
}

QList<Labels::Label> LabelsDialog::labels() const {
    QList<Labels::Label> labels;
    QStringList names;
    for (int i = 0; i < m_list->topLevelItemCount(); ++i) {
        const QTreeWidgetItem *item = m_list->topLevelItem(i);
        const QString before = item->data(0, kNameRole).toString();
        QString name = Labels::cleaned(item->text(0));
        // Emptied by mistake: as it was.
        if (name.isEmpty())
            name = before;
        if (name.isEmpty() || names.contains(name))
            continue;
        names << name;
        Labels::Label label = asWas(item, name);
        // One of those taken off, back again.
        for (const Labels::Label &gone : m_removed)
            if (gone.name == name)
                for (const QString &was : gone.was)
                    if (!label.was.contains(was))
                        label.was << was;
        labels << label;
    }
    for (const Labels::Label &gone : m_removed)
        if (!names.contains(gone.name)) {
            names << gone.name;
            labels << gone;
        }
    // A name in use is only its own label's.
    for (Labels::Label &label : labels)
        label.was.removeIf([&names](const QString &was) { return names.contains(was); });
    labels.removeIf([](const Labels::Label &label) { return label.removed && label.was.isEmpty(); });
    return labels;
}

Labels::Label LabelsDialog::asWas(const QTreeWidgetItem *item, const QString &name) {
    const auto *box = static_cast<QComboBox *>(item->treeWidget()->itemWidget(const_cast<QTreeWidgetItem *>(item), 1));
    Labels::Label label{name, box ? box->currentData().toString() : QStringLiteral("grey"), item->data(0, kWasRole).toStringList()};
    const QString before = item->data(0, kNameRole).toString();
    if (!before.isEmpty() && before != name && !label.was.contains(before))
        label.was << before;
    return label;
}

// Files have a label by its name, so two can't share one, nor can one have
// what files still know another by.
void LabelsDialog::check() {
    QString problem;
    const int count = m_list->topLevelItemCount();
    for (int i = 0; i < count && problem.isEmpty(); ++i) {
        const QString name = Labels::cleaned(m_list->topLevelItem(i)->text(0));
        for (int j = 0; j < count && !name.isEmpty() && problem.isEmpty(); ++j) {
            if (i == j)
                continue;
            const QTreeWidgetItem *other = m_list->topLevelItem(j);
            const QString called = Labels::cleaned(other->text(0));
            if (called == name)
                problem = tr("Two labels can't both be called %1.").arg(name);
            else if (other->data(0, kNameRole).toString() == name || other->data(0, kWasRole).toStringList().contains(name))
                problem = tr("%1 is what %2 used to be called. Files may still have it by that name, so another label can't take it.")
                              .arg(name, called);
        }
    }
    m_note->setText(problem);
    m_note->setVisible(!problem.isEmpty());
    m_buttons->button(QDialogButtonBox::Ok)->setEnabled(problem.isEmpty());
}

void LabelsDialog::updateButtons() {
    QTreeWidgetItem *item = m_list->currentItem();
    const int row = item ? m_list->indexOfTopLevelItem(item) : -1;
    m_remove->setEnabled(item);
    m_up->setEnabled(row > 0);
    m_down->setEnabled(item && row < m_list->topLevelItemCount() - 1);
}

CommentDialog::CommentDialog(const QString &what, const QString &comment, bool differ, QWidget *parent)
    : QDialog(parent), m_text(new QPlainTextEdit(comment, this)), m_note(new QLabel(this)),
      m_buttons(new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this)) {
    setWindowTitle(tr("Comment"));
    auto *layout = new QVBoxLayout(this);
    layout->setSizeConstraint(QLayout::SetFixedSize); // see ChooseFolderDialog
    const int ch = fontMetrics().averageCharWidth();
    auto *about = new QLabel(differ ? tr("Comment on %1. They have different comments now, which this replaces.").arg(what)
                                    : tr("Comment on %1:").arg(what),
                             this);
    about->setTextFormat(Qt::PlainText);
    about->setWordWrap(true);
    about->setFixedWidth(ch * 70);
    m_text->setFixedSize(ch * 70, fontMetrics().lineSpacing() * 7);
    m_text->setTabChangesFocus(true);
    m_text->setAccessibleName(tr("Comment"));
    m_note->setForegroundRole(QPalette::PlaceholderText);
    layout->addWidget(about);
    layout->addWidget(m_text);
    layout->addWidget(m_note);
    layout->addWidget(m_buttons);
    connect(m_buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_text, &QPlainTextEdit::textChanged, this, &CommentDialog::check);
    // Enter starts a new line in the field.
    for (const QKeySequence &key : {QKeySequence(Qt::CTRL | Qt::Key_Return), QKeySequence(Qt::CTRL | Qt::Key_Enter)})
        connect(new QShortcut(key, this), &QShortcut::activated, this, [this] {
            if (m_buttons->button(QDialogButtonBox::Ok)->isEnabled())
                accept();
        });
    m_text->selectAll();
    m_text->setFocus();
    check();
}

QString CommentDialog::comment() const {
    return m_text->toPlainText().trimmed();
}

void CommentDialog::check() {
    const int length = int(comment().size());
    const bool fits = length <= FileNotes::kLongestComment;
    m_note->setText(fits ? tr("Ctrl+Enter saves it. Leave it empty to take the comment away.")
                         : tr("Too long: %1 characters of at most %2.").arg(QLocale().toString(length), QLocale().toString(FileNotes::kLongestComment)));
    m_buttons->button(QDialogButtonBox::Ok)->setEnabled(fits);
}
