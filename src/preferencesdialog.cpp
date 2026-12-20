#include "preferencesdialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace {

// A label and its control side by side, or the control below the label where
// a language's words are too long for both (IDEA-49).
QWidget *labelled(QLabel *label, QWidget *control) {
    auto *widget = new QWidget;
    auto *form = new QFormLayout(widget);
    form->setContentsMargins(0, 0, 0, 0);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    form->setLabelAlignment(Qt::AlignLeading | Qt::AlignVCenter);
    form->setFormAlignment(Qt::AlignLeading | Qt::AlignTop);
    form->addRow(label, control);
    return widget;
}

} // namespace

PreferencesDialog::PreferencesDialog(Builder build, QWidget *parent)
    : QDialog(parent), m_build(std::move(build)), m_search(new QLineEdit(this)), m_pageList(new QListWidget(this)),
      m_stack(new QStackedWidget(this)), m_nothing(new QLabel(this)) {
    setAttribute(Qt::WA_DeleteOnClose);
    auto *layout = new QVBoxLayout(this);
    layout->setSizeConstraint(QLayout::SetFixedSize); // see ChooseFolderDialog

    const int ch = fontMetrics().averageCharWidth();
    const int line = fontMetrics().lineSpacing();
    auto *body = new QHBoxLayout;
    auto *left = new QVBoxLayout;
    m_search->setClearButtonEnabled(true);
    m_search->setFixedWidth(ch * 26);
    m_pageList->setFixedWidth(ch * 26);
    m_pageList->setFixedHeight(line * 30);
    left->addWidget(m_search);
    left->addWidget(m_pageList);
    body->addLayout(left);
    m_stack->setFixedSize(ch * 72, line * 30 + m_search->sizeHint().height() + left->spacing());
    body->addWidget(m_stack);
    layout->addLayout(body);
    m_nothing->setAlignment(Qt::AlignCenter);
    m_nothing->setWordWrap(true);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(m_search, &QLineEdit::textChanged, this, &PreferencesDialog::applySearch);
    connect(m_pageList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row >= 0 && row < m_pages.size() && m_stack->currentWidget() != m_nothing)
            m_stack->setCurrentIndex(row);
    });
    rebuild();
    m_search->setFocus();
}

void PreferencesDialog::rebuild() {
    const QString page = currentPage();
    while (m_stack->count())
        m_stack->removeWidget(m_stack->widget(0));
    for (const Page &p : std::as_const(m_pages))
        p.content->parentWidget()->parentWidget()->deleteLater(); // the scroll area
    m_pages.clear();
    m_rows.clear();
    m_groups.clear();
    m_pageList->clear();

    setWindowTitle(tr("Preferences"));
    m_search->setPlaceholderText(tr("Search settings"));
    if (m_build)
        m_build(this);
    for (const Page &p : std::as_const(m_pages))
        p.layout->addStretch(1);
    m_stack->addWidget(m_nothing);
    refresh();
    applySearch();
    if (!page.isEmpty())
        showPage(page);
}

void PreferencesDialog::addPage(const QString &title, const QString &guide) {
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    scroll->setWidget(content);
    // Insert ahead of the "nothing matches" page when rebuilding.
    m_stack->addWidget(scroll);
    m_pages.append({title, content, layout, guide});
    m_pageList->addItem(title);
    if (m_pageList->currentRow() < 0)
        m_pageList->setCurrentRow(0);
}

void PreferencesDialog::addGroup(const QString &title) {
    if (m_pages.isEmpty())
        addPage(QString());
    auto *group = new QGroupBox(title);
    new QVBoxLayout(group);
    m_pages.last().layout->addWidget(group);
    m_groups.append({group, title});
}

PreferencesDialog::Row &PreferencesDialog::addRow(QWidget *widget, QWidget *control, const QString &text,
                                                  const QString &tip) {
    if (m_groups.isEmpty() || m_pages.isEmpty())
        addGroup(QString());
    QGroupBox *group = m_groups.last().first;
    group->layout()->addWidget(widget);
    if (!tip.isEmpty())
        widget->setToolTip(tip);
    m_rows.append({widget, control, text, simplified(text + ' ' + tip), int(m_pages.size() - 1), group, {}, {}});
    return m_rows.last();
}

int PreferencesDialog::rowWidth() const {
    // The page without its scroll bar and the frame round a group.
    const int ch = fontMetrics().averageCharWidth();
    return m_stack->width() - style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, this) - ch * 5;
}

// A tick box can't wrap its own text, so a long one is broken at a space.
QString PreferencesDialog::broken(const QString &text) const {
    const int room = rowWidth() - style()->pixelMetric(QStyle::PM_IndicatorWidth, nullptr, this) -
                     style()->pixelMetric(QStyle::PM_CheckBoxLabelSpacing, nullptr, this);
    QString out, line;
    for (const QString &word : text.split(' ')) {
        const QString longer = line.isEmpty() ? word : line + ' ' + word;
        if (!line.isEmpty() && fontMetrics().horizontalAdvance(longer) > room) {
            out += line + '\n';
            line = word;
        } else {
            line = longer;
        }
    }
    return out + line;
}

QCheckBox *PreferencesDialog::addCheck(const QString &text, std::function<bool()> get, std::function<void(bool)> set,
                                       const QString &tip) {
    auto *box = new QCheckBox(broken(text));
    Row &row = addRow(box, box, text, tip);
    row.read = [box, get] { box->setChecked(get()); };
    connect(box, &QCheckBox::toggled, this, [this, set](bool on) {
        if (!m_reading)
            set(on);
        refresh();
    });
    return box;
}

QComboBox *PreferencesDialog::addChoice(const QString &text, std::function<Items()> items,
                                        std::function<QVariant()> get, std::function<void(const QVariant &)> set,
                                        const QString &tip) {
    auto *label = new QLabel(text);
    auto *box = new QComboBox;
    label->setBuddy(box);
    box->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    box->setMaximumWidth(rowWidth()); // a layout's name can be any length
    QWidget *widget = labelled(label, box);
    Row &row = addRow(widget, box, text, tip);
    row.read = [box, items, get] {
        const Items list = items();
        bool same = box->count() == list.size();
        for (int i = 0; same && i < list.size(); ++i)
            same = box->itemText(i) == list.at(i).first && box->itemData(i) == list.at(i).second;
        if (!same) {
            box->clear();
            for (const auto &[name, value] : list)
                box->addItem(name, value);
        }
        box->setCurrentIndex(box->findData(get()));
    };
    connect(box, &QComboBox::activated, this, [this, box, set](int index) {
        if (!m_reading && index >= 0)
            set(box->itemData(index));
        refresh();
    });
    return box;
}

QSpinBox *PreferencesDialog::addNumber(const QString &text, int min, int max, const QString &suffix,
                                       std::function<int()> get, std::function<void(int)> set) {
    auto *label = new QLabel(text);
    auto *box = new QSpinBox;
    box->setRange(min, max);
    box->setSuffix(suffix);
    label->setBuddy(box);
    QWidget *widget = labelled(label, box);
    Row &row = addRow(widget, box, text, {});
    row.read = [box, get] { box->setValue(get()); };
    connect(box, &QSpinBox::valueChanged, this, [this, set](int value) {
        if (!m_reading)
            set(value);
    });
    return box;
}

QLineEdit *PreferencesDialog::addText(const QString &text, std::function<QString()> get,
                                      std::function<void(const QString &)> set, const QString &tip) {
    auto *widget = new QWidget;
    auto *line = new QHBoxLayout(widget);
    line->setContentsMargins(0, 0, 0, 0);
    auto *label = new QLabel(text);
    auto *field = new QLineEdit;
    label->setBuddy(field);
    line->addWidget(label);
    line->addWidget(field, 1);
    Row &row = addRow(widget, field, text, tip);
    // Not while it's being typed in.
    row.read = [field, get] {
        if (!field->hasFocus())
            field->setText(get());
    };
    connect(field, &QLineEdit::editingFinished, this, [this, field, set] {
        if (!m_reading)
            set(field->text());
    });
    return field;
}

QLabel *PreferencesDialog::addNote(std::function<QString()> text, const QString &words) {
    auto *label = new QLabel;
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    Row &row = addRow(label, label, text(), {});
    row.words += ' ' + simplified(words);
    row.read = [label, text] { label->setText(text()); };
    return label;
}

QPushButton *PreferencesDialog::addButton(const QString &text, std::function<void()> run, const QString &tip) {
    auto *widget = new QWidget;
    auto *line = new QHBoxLayout(widget);
    line->setContentsMargins(0, 0, 0, 0);
    auto *button = new QPushButton(text);
    button->setAutoDefault(false);
    line->addWidget(button);
    line->addStretch(1);
    addRow(widget, button, text, tip);
    connect(button, &QPushButton::clicked, this, [this, run] {
        run();
        refresh();
    });
    return button;
}

void PreferencesDialog::enableWhen(std::function<bool()> when) {
    if (!m_rows.isEmpty())
        m_rows.last().enabled = std::move(when);
}

void PreferencesDialog::addKeywords(const char *english) {
    if (m_rows.isEmpty())
        return;
    const QString words = QString::fromUtf8(english);
    const QString translated = QCoreApplication::translate("PreferencesDialog", english);
    m_rows.last().words += ' ' + simplified(words);
    if (translated != words)
        m_rows.last().words += ' ' + simplified(translated);
}

void PreferencesDialog::refresh() {
    if (m_reading)
        return;
    m_reading = true;
    for (const Row &row : std::as_const(m_rows)) {
        if (row.read) {
            const QSignalBlocker block(row.control);
            row.read();
        }
        if (row.enabled)
            row.widget->setEnabled(row.enabled());
    }
    m_reading = false;
}

QString PreferencesDialog::simplified(const QString &text) {
    QString out;
    for (const QChar c : text.normalized(QString::NormalizationForm_KD))
        if (c.category() != QChar::Mark_NonSpacing && c != '&' && c != QChar(0x2026))
            out += c;
    return out.toCaseFolded();
}

void PreferencesDialog::applySearch() {
    const QStringList words = simplified(m_search->text()).split(' ', Qt::SkipEmptyParts);
    QList<int> matches(m_pages.size(), 0);
    for (const Row &row : std::as_const(m_rows)) {
        const QString &page = m_pages.at(row.page).title;
        QString group;
        for (const auto &[box, title] : std::as_const(m_groups))
            if (box == row.group)
                group = title;
        const QString haystack = row.words + ' ' + simplified(group + ' ' + page);
        bool hit = true;
        for (const QString &word : words)
            hit = hit && haystack.contains(word);
        row.widget->setVisible(hit);
        if (hit)
            ++matches[row.page];
    }
    // A group with nothing left in it goes too.
    for (const auto &[box, title] : std::as_const(m_groups)) {
        bool any = false;
        for (const Row &row : std::as_const(m_rows))
            any = any || (row.group == box && !row.widget->isHidden());
        box->setVisible(any);
    }
    int first = -1;
    for (int i = 0; i < m_pages.size(); ++i) {
        m_pageList->item(i)->setHidden(matches.at(i) == 0);
        if (matches.at(i) && first < 0)
            first = i;
    }
    if (first < 0) {
        m_nothing->setText(tr("No setting matches “%1”.").arg(m_search->text().trimmed()));
        m_stack->setCurrentWidget(m_nothing);
        return;
    }
    int row = m_pageList->currentRow();
    if (row < 0 || row >= m_pages.size() || m_pageList->item(row)->isHidden())
        row = first;
    m_stack->setCurrentIndex(row);
    m_pageList->setCurrentRow(row);
}

void PreferencesDialog::setSearch(const QString &text) {
    m_search->setText(text);
}

QString PreferencesDialog::search() const {
    return m_search->text();
}

QStringList PreferencesDialog::pages() const {
    QStringList list;
    for (int i = 0; i < m_pages.size(); ++i)
        if (!m_pageList->item(i)->isHidden())
            list << m_pages.at(i).title;
    return list;
}

QString PreferencesDialog::currentPage() const {
    const int row = m_pageList->currentRow();
    if (row < 0 || row >= m_pages.size() || m_stack->currentWidget() == m_nothing)
        return {};
    return m_pages.at(row).title;
}

QString PreferencesDialog::guideHeading() const {
    const int row = m_pageList->currentRow();
    if (row < 0 || row >= m_pages.size() || m_stack->currentWidget() == m_nothing)
        return {};
    return m_pages.at(row).guide;
}

bool PreferencesDialog::showPage(const QString &title) {
    for (int i = 0; i < m_pages.size(); ++i)
        if (m_pages.at(i).title == title && !m_pageList->item(i)->isHidden()) {
            m_pageList->setCurrentRow(i);
            m_stack->setCurrentIndex(i);
            return true;
        }
    return false;
}

QStringList PreferencesDialog::shownSettings() const {
    QStringList list;
    const int page = m_pageList->currentRow();
    if (m_stack->currentWidget() == m_nothing)
        return list;
    for (const Row &row : std::as_const(m_rows))
        if (row.page == page && !row.widget->isHidden())
            list << row.text;
    return list;
}

QWidget *PreferencesDialog::control(const QString &text) const {
    for (const Row &row : std::as_const(m_rows))
        if (row.text == text)
            return row.control;
    return nullptr;
}

void PreferencesDialog::changeEvent(QEvent *event) {
    QDialog::changeEvent(event);
    if (event->type() == QEvent::LanguageChange)
        QTimer::singleShot(0, this, &PreferencesDialog::rebuild);
    else if (event->type() == QEvent::ActivationChange && isActiveWindow())
        refresh(); // settings changed from the menus while it was behind
}
