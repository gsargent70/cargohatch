#include "lookdialogs.h"

#include "theme.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPixmap>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

ColumnLooksDialog::ColumnLooksDialog(const QMap<Column, ColumnLook> &looks, int column, QWidget *parent)
    : QDialog(parent),
      m_looks(looks),
      m_columns(new QListWidget(this)),
      m_title(new QLineEdit(this)),
      m_color(new QComboBox(this)),
      m_bold(new QCheckBox(tr("&Bold"), this)),
      m_italic(new QCheckBox(tr("&Italic"), this)),
      m_align(new QComboBox(this)),
      m_middle(new QCheckBox(tr("Shorten long text in the &middle"), this)),
      m_width(new QSpinBox(this)),
      m_reverse(new QCheckBox(tr("Sort the &other way round first"), this)) {
    setWindowTitle(tr("Column Appearance"));
    m_columns->setObjectName(QStringLiteral("columns"));
    m_title->setObjectName(QStringLiteral("title"));
    m_color->setObjectName(QStringLiteral("color"));
    m_align->setObjectName(QStringLiteral("align"));
    m_width->setObjectName(QStringLiteral("width"));
    auto *layout = new QVBoxLayout(this);
    auto *about = new QLabel(tr("How each column looks in Details and Power, in every tab."), this);
    about->setWordWrap(true);
    layout->addWidget(about);

    for (int c = 0; c < Columns::count(); ++c)
        m_columns->addItem(Columns::title(Column(c)));
    m_columns->setMinimumWidth(fontMetrics().averageCharWidth() * 24);

    m_color->addItem(tr("Usual"), QString());
    for (const QString &name : Theme::hueNames()) {
        QPixmap swatch(16, 16);
        swatch.fill(Theme::hueColor(name));
        m_color->addItem(QIcon(swatch), Theme::hueLabel(name), name);
    }
    m_align->addItem(tr("Usual"), int(ColumnLook::Align::Usual));
    m_align->addItem(tr("Left"), int(ColumnLook::Align::Left));
    m_align->addItem(tr("Centre"), int(ColumnLook::Align::Centre));
    m_align->addItem(tr("Right"), int(ColumnLook::Align::Right));
    // 0 stands for the usual width, which a spin box shows as words.
    m_width->setRange(0, 2000);
    m_width->setSingleStep(10);
    m_width->setSuffix(tr(" px"));
    m_width->setSpecialValueText(tr("Usual"));
    m_width->setToolTip(tr("The width the column has when it's turned on. Dragging its edge changes it in one tab."));
    m_reverse->setToolTip(tr("What the first click on the heading does: names Z to A, or the smallest or oldest first"));

    auto *form = new QFormLayout;
    form->addRow(tr("&Heading:"), m_title);
    form->addRow(tr("&Colour:"), m_color);
    form->addRow(QString(), m_bold);
    form->addRow(QString(), m_italic);
    form->addRow(tr("&Alignment:"), m_align);
    form->addRow(QString(), m_middle);
    form->addRow(tr("&Width to start with:"), m_width);
    form->addRow(QString(), m_reverse);
    auto *reset = new QPushButton(tr("Put &This Column Back"), this);
    reset->setAutoDefault(false);
    form->addRow(QString(), reset);
    auto *body = new QHBoxLayout;
    body->addWidget(m_columns);
    body->addLayout(form, 1);
    layout->addLayout(body, 1);

    auto *buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::RestoreDefaults, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, this, [this] {
        m_looks.clear();
        show(current());
    });
    connect(reset, &QPushButton::clicked, this, [this] {
        m_looks.remove(current());
        show(current());
    });
    layout->addWidget(buttons);

    connect(m_columns, &QListWidget::currentRowChanged, this, [this] { show(current()); });
    connect(m_title, &QLineEdit::textEdited, this, &ColumnLooksDialog::store);
    for (QComboBox *box : {m_color, m_align})
        connect(box, &QComboBox::currentIndexChanged, this, &ColumnLooksDialog::store);
    for (QCheckBox *box : {m_bold, m_italic, m_middle, m_reverse})
        connect(box, &QCheckBox::toggled, this, &ColumnLooksDialog::store);
    connect(m_width, &QSpinBox::valueChanged, this, &ColumnLooksDialog::store);
    m_columns->setCurrentRow(qMax(0, column));
}

Column ColumnLooksDialog::current() const {
    return Column(qMax(0, m_columns->currentRow()));
}

void ColumnLooksDialog::show(Column column) {
    const ColumnLook look = m_looks.value(column);
    m_showing = true;
    m_title->setText(look.title);
    m_title->setPlaceholderText(Columns::title(column));
    m_color->setCurrentIndex(qMax(0, m_color->findData(look.color)));
    m_bold->setChecked(look.bold);
    m_italic->setChecked(look.italic);
    m_align->setCurrentIndex(m_align->findData(int(look.align)));
    m_middle->setChecked(look.middleElide);
    m_width->setValue(look.width);
    m_reverse->setChecked(look.reverseFirst);
    m_showing = false;
}

void ColumnLooksDialog::store() {
    if (m_showing)
        return;
    ColumnLook look;
    look.title = m_title->text().trimmed();
    look.color = m_color->currentData().toString();
    look.bold = m_bold->isChecked();
    look.italic = m_italic->isChecked();
    look.align = ColumnLook::Align(m_align->currentData().toInt());
    look.middleElide = m_middle->isChecked();
    look.width = m_width->value();
    look.reverseFirst = m_reverse->isChecked();
    if (look.isUsual())
        m_looks.remove(current());
    else
        m_looks.insert(current(), look);
}

QMap<Column, ColumnLook> ColumnLooksDialog::looks() const {
    QMap<Column, ColumnLook> looks = m_looks;
    // Too narrow to see is nobody's wish.
    for (ColumnLook &look : looks)
        if (look.width > 0)
            look.width = qMax(20, look.width);
    return looks;
}

DetailFieldsDialog::DetailFieldsDialog(const QString &title, const QString &about,
                                       const QMap<QString, QStringList> &fields, Usual usual, int most, QWidget *parent)
    : QDialog(parent),
      m_fields(fields),
      m_usual(usual),
      m_most(most),
      m_kind(new QComboBox(this)),
      m_list(new QListWidget(this)),
      m_up(new QPushButton(tr("Move &Up"), this)),
      m_down(new QPushButton(tr("Move &Down"), this)) {
    setWindowTitle(title);
    m_kind->setObjectName(QStringLiteral("kind"));
    m_list->setObjectName(QStringLiteral("fields"));
    auto *layout = new QVBoxLayout(this);
    auto *text = new QLabel(about, this);
    text->setWordWrap(true);
    layout->addWidget(text);
    for (const QString &kind : DetailFields::kinds())
        m_kind->addItem(DetailFields::kindTitle(kind), kind);
    auto *form = new QFormLayout;
    form->addRow(tr("&For:"), m_kind);
    layout->addLayout(form);
    m_list->setMinimumSize(fontMetrics().averageCharWidth() * 40, fontMetrics().lineSpacing() * 16);
    auto *side = new QVBoxLayout;
    auto *usualButton = new QPushButton(tr("&Usual Details"), this);
    for (QPushButton *b : {m_up, m_down, usualButton}) {
        b->setAutoDefault(false);
        side->addWidget(b);
    }
    side->addStretch(1);
    auto *body = new QHBoxLayout;
    body->addWidget(m_list, 1);
    body->addLayout(side);
    layout->addLayout(body, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(m_kind, &QComboBox::currentIndexChanged, this, &DetailFieldsDialog::show);
    connect(m_list, &QListWidget::itemChanged, this, &DetailFieldsDialog::store);
    connect(m_up, &QPushButton::clicked, this, [this] { move(-1); });
    connect(m_down, &QPushButton::clicked, this, [this] { move(1); });
    connect(usualButton, &QPushButton::clicked, this, [this] {
        m_fields.remove(kind());
        show();
    });
    show();
}

QString DetailFieldsDialog::kind() const {
    return m_kind->currentData().toString();
}

void DetailFieldsDialog::show() {
    m_showing = true;
    m_list->clear();
    const QStringList chosen = m_fields.contains(kind()) ? m_fields.value(kind()) : m_usual(kind());
    QStringList all = chosen;
    for (const QString &field : DetailFields::all()) {
        // Folders have nothing inside them to read.
        if (!all.contains(field) && !(kind() == QLatin1String("folder") && DetailFields::isFact(field)))
            all << field;
    }
    for (const QString &field : std::as_const(all)) {
        auto *item = new QListWidgetItem(DetailFields::title(field), m_list);
        item->setData(Qt::UserRole, field);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
        item->setCheckState(chosen.contains(field) ? Qt::Checked : Qt::Unchecked);
    }
    m_list->setCurrentRow(0);
    m_showing = false;
    store();
}

void DetailFieldsDialog::store() {
    if (m_showing)
        return;
    QStringList chosen;
    for (int i = 0; i < m_list->count(); ++i)
        if (m_list->item(i)->checkState() == Qt::Checked)
            chosen << m_list->item(i)->data(Qt::UserRole).toString();
    // The rest wait until there's room.
    m_showing = true;
    for (int i = 0; i < m_list->count(); ++i) {
        QListWidgetItem *item = m_list->item(i);
        const bool free = item->checkState() == Qt::Checked || chosen.size() < m_most;
        item->setFlags(free ? item->flags() | Qt::ItemIsEnabled : item->flags() & ~Qt::ItemIsEnabled);
    }
    m_showing = false;
    if (chosen == m_usual(kind()))
        m_fields.remove(kind());
    else
        m_fields.insert(kind(), chosen);
}

void DetailFieldsDialog::move(int by) {
    const int from = m_list->currentRow();
    const int to = from + by;
    if (from < 0 || to < 0 || to >= m_list->count())
        return;
    m_showing = true;
    m_list->insertItem(to, m_list->takeItem(from));
    m_list->setCurrentRow(to);
    m_showing = false;
    store();
}

QMap<QString, QStringList> DetailFieldsDialog::fields() const {
    return m_fields;
}
