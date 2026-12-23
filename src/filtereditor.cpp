#include "filtereditor.h"

#include <QAction>
#include <QComboBox>
#include <QDateEdit>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QSettings>
#include <QToolButton>
#include <QVBoxLayout>

#include "labels.h"

using What = FileFilter::What;
using Op = FileFilter::Op;

namespace FilterEditorParts {

QString tr(const char *text) {
    return FilterEditor::tr(text);
}

// What both kinds of row need from the editor.
struct Context {
    std::function<void()> changed;
    std::function<QStringList()> savedNames;
};

// One thing an op box offers: the op, and whether it's turned round.
int packed(Op op, bool negate) {
    return int(op) * 2 + (negate ? 1 : 0);
}

QToolButton *removeButton(QWidget *parent, const QString &tip) {
    auto *button = new QToolButton(parent);
    button->setObjectName("filterRemove");
    button->setAutoRaise(true);
    button->setText(QStringLiteral("✕"));
    button->setToolTip(tip);
    button->setAccessibleName(tip);
    return button;
}

// What a row of either kind is to the group holding it.
class Row : public QWidget {
public:
    using QWidget::QWidget;
    virtual FileFilter filter() const = 0;
    virtual void focusFirst() = 0;
    std::function<void()> removed;
};

class RuleRow : public Row {
public:
    RuleRow(const FileFilter &rule, const Context &context, QWidget *parent) :
        Row(parent), m_context(context), m_what(new QComboBox(this)), m_op(new QComboBox(this)),
        m_text(new QLineEdit(this)), m_choice(new QComboBox(this)), m_number(new QDoubleSpinBox(this)),
        m_unit(new QComboBox(this)), m_date(new QDateEdit(this)), m_options(new QToolButton(this)) {
        setObjectName("filterRule");
        m_what->setObjectName("filterWhat");
        m_op->setObjectName("filterOp");
        m_text->setObjectName("filterText");
        m_choice->setObjectName("filterChoice");
        m_number->setObjectName("filterNumber");
        m_unit->setObjectName("filterUnit");
        m_date->setObjectName("filterDate");
        m_what->setAccessibleName(tr("What the rule looks at"));
        m_op->setAccessibleName(tr("How it's compared"));
        const std::pair<What, QString> whats[] = {
            {What::Name, tr("Name")},
            {What::Kind, tr("Item")},
            {What::Type, tr("Type")},
            {What::Size, tr("Size")},
            {What::Modified, tr("Date modified")},
            {What::Created, tr("Date created")},
            {What::Accessed, tr("Date opened")},
            {What::Attribute, tr("Attribute")},
            {What::Content, tr("Contents")},
            {What::Label, tr("Label")},
            {What::Comment, tr("Comment")},
            {What::Saved, tr("Saved filter")},
        };
        for (const auto &[what, title] : whats)
            m_what->addItem(title, int(what));
        m_date->setCalendarPopup(true);
        m_date->setDate(QDate::currentDate());
        auto *menu = new QMenu(this);
        m_matchCase = menu->addAction(tr("Match Case"));
        m_wholeWords = menu->addAction(tr("Whole Words Only"));
        for (QAction *a : {m_matchCase, m_wholeWords})
            a->setCheckable(true);
        m_options->setText(tr("Options"));
        m_options->setMenu(menu);
        m_options->setPopupMode(QToolButton::InstantPopup);
        QToolButton *remove = removeButton(this, tr("Remove this rule"));

        auto *layout = new QHBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(m_what);
        layout->addWidget(m_op);
        layout->addWidget(m_text, 1);
        layout->addWidget(m_number);
        layout->addWidget(m_unit);
        layout->addWidget(m_date);
        layout->addWidget(m_choice);
        layout->addWidget(m_options);
        layout->addStretch(0);
        layout->addWidget(remove);

        m_what->setCurrentIndex(m_what->findData(int(rule.what)));
        fill(rule);

        connect(m_what, &QComboBox::currentIndexChanged, this, [this] {
            FileFilter fresh;
            fresh.what = What(m_what->currentData().toInt());
            fresh.op = opsFor(fresh.what).first().first;
            // What was typed for a name is likely meant for the contents too.
            fresh.text = usesText(fresh.what) ? m_text->text() : QString();
            fresh.number = fresh.what == What::Size ? 1 << 20 : 7;
            fresh.date = QDate::currentDate();
            fill(fresh);
            m_context.changed();
        });
        connect(m_op, &QComboBox::currentIndexChanged, this, [this] {
            if (m_filling)
                return;
            showValues();
            m_context.changed();
        });
        connect(m_text, &QLineEdit::textChanged, this, [this] { m_context.changed(); });
        connect(m_choice, &QComboBox::currentIndexChanged, this, [this] { m_context.changed(); });
        connect(m_number, &QDoubleSpinBox::valueChanged, this, [this] { m_context.changed(); });
        connect(m_unit, &QComboBox::currentIndexChanged, this, [this] { m_context.changed(); });
        connect(m_date, &QDateEdit::dateChanged, this, [this] { m_context.changed(); });
        connect(menu, &QMenu::triggered, this, [this] { m_context.changed(); });
        // Removing deletes this row, so not from inside its own signal.
        connect(remove, &QToolButton::clicked, this, [this] { removed(); }, Qt::QueuedConnection);
    }

    FileFilter filter() const override {
        FileFilter rule;
        rule.what = What(m_what->currentData().toInt());
        const int op = m_op->currentData().toInt();
        rule.op = Op(op / 2);
        rule.negate = op % 2;
        if (usesText(rule.what)) {
            rule.text = m_text->text();
            rule.matchCase = m_matchCase->isChecked();
            rule.wholeWords = rule.what != What::Name && m_wholeWords->isChecked();
        } else if (usesChoice(rule.what)) {
            rule.text = m_choice->currentData().toString();
        } else if (rule.what == What::Size) {
            rule.number = qRound64(m_number->value() * double(m_unit->currentData().toLongLong()));
        } else if (rule.op == Op::InTheLast) {
            rule.number = qRound64(m_number->value());
            rule.unit = FileFilter::Unit(m_unit->currentData().toInt());
        } else {
            rule.date = m_date->date();
        }
        return rule;
    }

    void focusFirst() override {
        for (QWidget *w : std::initializer_list<QWidget *>{m_text, m_choice, m_number, m_date})
            if (!w->isHidden()) {
                w->setFocus();
                return;
            }
    }

private:
    static bool usesText(What what) { return what == What::Name || what == What::Content || what == What::Comment; }
    static bool usesChoice(What what) {
        return what == What::Kind || what == What::Type || what == What::Attribute || what == What::Saved ||
               what == What::Label;
    }

    static QList<std::pair<Op, QPair<bool, QString>>> opsFor(What what) {
        switch (what) {
        case What::Name:
            return {{Op::Wildcards, {false, tr("matches")}},
                    {Op::Wildcards, {true, tr("doesn't match")}},
                    {Op::Contains, {false, tr("contains")}},
                    {Op::Contains, {true, tr("doesn't contain")}},
                    {Op::Regex, {false, tr("matches the regular expression")}},
                    {Op::Regex, {true, tr("doesn't match the regular expression")}}};
        case What::Content:
        case What::Comment:
            return {{Op::Contains, {false, tr("contains")}},
                    {Op::Contains, {true, tr("doesn't contain")}},
                    {Op::Regex, {false, tr("matches the regular expression")}},
                    {Op::Regex, {true, tr("doesn't match the regular expression")}}};
        case What::Size:
            return {{Op::AtLeast, {false, tr("is at least")}},
                    {Op::AtMost, {false, tr("is at most")}},
                    {Op::Exactly, {false, tr("is exactly")}},
                    {Op::Exactly, {true, tr("isn't exactly")}}};
        case What::Modified:
        case What::Created:
        case What::Accessed:
            return {{Op::InTheLast, {false, tr("is in the last")}},
                    {Op::InTheLast, {true, tr("isn't in the last")}},
                    {Op::On, {false, tr("is on")}},
                    {Op::Before, {false, tr("is before")}},
                    {Op::After, {false, tr("is after")}}};
        default:
            return {{Op::Is, {false, tr("is")}}, {Op::Is, {true, tr("isn't")}}};
        }
    }

    // Fills every box for `rule`, whose kind is already chosen.
    void fill(const FileFilter &rule) {
        m_filling = true;
        m_op->clear();
        for (const auto &[op, words] : opsFor(rule.what))
            m_op->addItem(words.second, packed(op, words.first));
        int at = m_op->findData(packed(rule.op, rule.negate));
        if (at < 0) {
            // Turned round in a way the list doesn't offer, as a shared
            // file can have: kept, and shown, as it is.
            at = m_op->findData(packed(rule.op, false));
            m_op->addItem(tr("not: %1").arg(m_op->itemText(at)), packed(rule.op, true));
            at = m_op->count() - 1;
        }
        m_op->setCurrentIndex(at);

        m_text->setText(usesText(rule.what) ? rule.text : QString());
        m_text->setPlaceholderText(rule.what == What::Name      ? tr("*.jpg;*.png")
                                   : rule.what == What::Comment ? tr("Text in the comment")
                                                                : tr("Text in the file"));
        m_matchCase->setChecked(rule.matchCase);
        m_wholeWords->setChecked(rule.wholeWords);
        m_wholeWords->setVisible(rule.what == What::Content || rule.what == What::Comment);

        const QSignalBlocker blockChoice(m_choice), blockUnit(m_unit), blockNumber(m_number), blockDate(m_date);
        m_choice->clear();
        if (rule.what == What::Kind) {
            m_choice->addItem(tr("a file"), "file");
            m_choice->addItem(tr("a folder"), "folder");
            m_choice->addItem(tr("a link"), "link");
        } else if (rule.what == What::Type) {
            for (const QString &id : FileTypes::ids())
                m_choice->addItem(FileTypes::title(id), id);
        } else if (rule.what == What::Attribute) {
            m_choice->addItem(tr("hidden"), "hidden");
            m_choice->addItem(tr("read-only"), "readonly");
            m_choice->addItem(tr("executable"), "executable");
            m_choice->addItem(tr("empty"), "empty");
            m_choice->addItem(tr("a broken link"), "broken");
        } else if (rule.what == What::Label) {
            m_choice->addItem(tr("any label"), "");
            QStringList names;
            for (const Labels::Label &label : Labels::all())
                names << label.name;
            // One that isn't in the list any more can still be on files.
            if (!rule.text.isEmpty() && !names.contains(Labels::nameNow(rule.text)))
                names << rule.text;
            for (const QString &name : std::as_const(names))
                m_choice->addItem(Labels::icon(name), name, name);
        } else if (rule.what == What::Saved) {
            QStringList names = m_context.savedNames();
            // One that's gone stays in the list, so it's clear what's wrong.
            if (!rule.text.isEmpty() && !names.contains(rule.text))
                names << rule.text;
            for (const QString &name : std::as_const(names))
                m_choice->addItem(name, name);
        }
        if (const int chosen = m_choice->findData(rule.what == What::Label ? Labels::nameNow(rule.text) : rule.text); chosen >= 0)
            m_choice->setCurrentIndex(chosen);

        m_unit->clear();
        if (rule.what == What::Size) {
            const std::pair<qint64, QString> units[] = {
                {1, tr("bytes")}, {1 << 10, tr("KB")}, {1 << 20, tr("MB")}, {1 << 30, tr("GB")}};
            for (const auto &[bytes, title] : units)
                m_unit->addItem(title, bytes);
            m_number->setDecimals(2);
            m_number->setRange(0, 1e15);
            // In the biggest unit that says it exactly.
            int unit = 0;
            for (int i = 1; i < 4; ++i) {
                const double value = double(rule.number) / double(units[i].first);
                if (value >= 1 && value * 100 == double(qRound64(value * 100)))
                    unit = i;
            }
            if (rule.number == 0)
                unit = 2;
            m_unit->setCurrentIndex(unit);
            m_number->setValue(double(rule.number) / double(units[unit].first));
        } else {
            const QString units[] = {tr("minutes"), tr("hours"), tr("days"), tr("weeks"), tr("months"), tr("years")};
            for (int i = 0; i < int(FileFilter::Unit::Count); ++i)
                m_unit->addItem(units[i], i);
            m_unit->setCurrentIndex(int(rule.unit));
            m_number->setDecimals(0);
            m_number->setRange(0, 100000);
            m_number->setValue(double(rule.op == Op::InTheLast ? rule.number : 7));
        }
        m_date->setDate(rule.date.isValid() ? rule.date : QDate::currentDate());
        m_filling = false;
        showValues();
    }

    // Only the boxes this rule uses.
    void showValues() {
        const FileFilter rule = filter();
        const bool dated = rule.what == What::Modified || rule.what == What::Created || rule.what == What::Accessed;
        m_text->setVisible(usesText(rule.what));
        m_options->setVisible(usesText(rule.what));
        m_choice->setVisible(usesChoice(rule.what));
        m_number->setVisible(rule.what == What::Size || (dated && rule.op == Op::InTheLast));
        m_unit->setVisible(!m_number->isHidden());
        m_date->setVisible(dated && rule.op != Op::InTheLast);
    }

    Context m_context;
    QComboBox *m_what, *m_op;
    QLineEdit *m_text;
    QComboBox *m_choice;
    QDoubleSpinBox *m_number;
    QComboBox *m_unit;
    QDateEdit *m_date;
    QToolButton *m_options;
    QAction *m_matchCase, *m_wholeWords;
    bool m_filling = false;
};

class GroupRow : public Row {
public:
    GroupRow(const FileFilter &group, const Context &context, bool top, QWidget *parent) :
        Row(parent), m_context(context), m_how(new QComboBox(this)), m_rules(new QVBoxLayout) {
        setObjectName("filterGroup");
        m_how->setObjectName("filterHow");
        m_how->setAccessibleName(tr("How the rules are put together"));
        m_how->addItem(tr("All of these are true"), packed(Op::All, false));
        m_how->addItem(tr("Any of these is true"), packed(Op::Any, false));
        m_how->addItem(tr("None of these is true"), packed(Op::Any, true));
        m_how->addItem(tr("Not all of these are true"), packed(Op::All, true));
        m_how->setCurrentIndex(m_how->findData(packed(group.op, group.negate)));
        auto *addRule = new QPushButton(tr("Add Rule"), this);
        addRule->setObjectName("filterAddRule");
        auto *addGroup = new QPushButton(tr("Add Group"), this);
        addGroup->setObjectName("filterAddGroup");
        addGroup->setToolTip(tr("Rules of their own inside this one, such as “any of these”"));
        for (QPushButton *button : {addRule, addGroup})
            button->setAutoDefault(false);

        auto *head = new QHBoxLayout;
        head->addWidget(m_how);
        head->addStretch(1);
        head->addWidget(addRule);
        head->addWidget(addGroup);
        if (!top) {
            QToolButton *remove = removeButton(this, tr("Remove this group"));
            head->addWidget(remove);
            connect(remove, &QToolButton::clicked, this, [this] { removed(); }, Qt::QueuedConnection);
        }
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addLayout(head);
        // The rules of a group are set in, with a line down their side.
        auto *inset = new QHBoxLayout;
        if (!top) {
            auto *line = new QFrame(this);
            line->setFrameShape(QFrame::VLine);
            line->setFrameShadow(QFrame::Sunken);
            inset->addSpacing(6);
            inset->addWidget(line);
        }
        inset->addLayout(m_rules, 1);
        layout->addLayout(inset);
        for (const FileFilter &rule : group.rules)
            add(rule);

        connect(m_how, &QComboBox::currentIndexChanged, this, [this] { m_context.changed(); });
        connect(addRule, &QPushButton::clicked, this, [this] {
            add(blankRule())->focusFirst();
            m_context.changed();
        });
        connect(addGroup, &QPushButton::clicked, this, [this] {
            FileFilter group;
            group.op = Op::Any;
            group.rules << blankRule();
            add(group)->focusFirst();
            m_context.changed();
        });
    }

    static FileFilter blankRule() {
        FileFilter rule;
        rule.what = What::Name;
        rule.op = Op::Wildcards;
        return rule;
    }

    FileFilter filter() const override {
        FileFilter group;
        const int how = m_how->currentData().toInt();
        group.op = Op(how / 2);
        group.negate = how % 2;
        for (const Row *row : m_rows)
            group.rules << row->filter();
        return group;
    }

    void focusFirst() override {
        if (m_rows.isEmpty())
            m_how->setFocus();
        else
            m_rows.first()->focusFirst();
    }

private:
    Row *add(const FileFilter &rule) {
        Row *row = rule.what == What::Group ? static_cast<Row *>(new GroupRow(rule, m_context, false, this))
                                            : new RuleRow(rule, m_context, this);
        row->removed = [this, row] {
            m_rows.removeOne(row);
            delete row;
            m_context.changed();
        };
        m_rows << row;
        m_rules->addWidget(row);
        // Now rather than when the layout gets to it, so it can take the
        // keyboard.
        row->show();
        return row;
    }

    Context m_context;
    QComboBox *m_how;
    QVBoxLayout *m_rules;
    QList<Row *> m_rows;
};

} // namespace FilterEditorParts

using FilterEditorParts::GroupRow;

FilterEditor::FilterEditor(QSettings *settings, QWidget *parent) :
    QWidget(parent), m_settings(settings), m_saved(new QToolButton(this)), m_name(new QLabel(this)),
    m_menu(new QMenu(this)), m_scroll(new QScrollArea(this)) {
    setObjectName("filterEditor");
    m_saved->setObjectName("filterSaved");
    m_saved->setMenu(m_menu);
    m_saved->setPopupMode(QToolButton::InstantPopup);
    m_saved->setVisible(settings);
    m_name->setTextFormat(Qt::PlainText);
    connect(m_menu, &QMenu::aboutToShow, this, &FilterEditor::fillMenu);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    auto *top = new QHBoxLayout;
    top->addWidget(m_saved);
    top->addWidget(m_name, 1);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addLayout(top);
    layout->addWidget(m_scroll, 1);
    retranslate();
    FileFilter blank;
    blank.rules << GroupRow::blankRule();
    setFilter(blank);
}

FileFilter FilterEditor::filter() const {
    return m_root->filter();
}

void FilterEditor::setFilter(const FileFilter &filter) {
    // The top is always a group, so a rule on its own goes in one.
    FileFilter top = filter;
    if (top.what != What::Group) {
        top = {};
        top.rules << filter;
    }
    auto *holder = new QWidget;
    auto *layout = new QVBoxLayout(holder);
    layout->setContentsMargins(0, 0, 4, 0);
    m_root = new GroupRow(top,
                          {[this] { emit changed(); }, [this] { return savedNames(); }}, true, holder);
    layout->addWidget(m_root);
    layout->addStretch(1);
    m_scroll->setWidget(holder);
    emit changed();
}

QString FilterEditor::error() const {
    return filter().error(m_settings ? SavedFilters::lookup(*m_settings) : FileFilter::Lookup());
}

void FilterEditor::focusFirst() {
    m_root->focusFirst();
}

QStringList FilterEditor::savedNames() const {
    return m_settings ? SavedFilters::names(*m_settings) : QStringList();
}

bool FilterEditor::saveAs(const QString &name, QString *error) {
    const QString called = name.trimmed();
    if (!m_settings || called.isEmpty())
        return false;
    // Looked up as it will be, so a filter that would come to use itself is
    // found before it's saved.
    const FileFilter mine = filter();
    const FileFilter::Lookup saved = SavedFilters::lookup(*m_settings);
    FileFilter use;
    use.what = What::Saved;
    use.op = Op::Is;
    use.text = called;
    const QString wrong = use.error([&](const QString &n, FileFilter *f) {
        if (n != called)
            return saved(n, f);
        *f = mine;
        return true;
    });
    if (!wrong.isEmpty()) {
        if (error)
            *error = wrong;
        return false;
    }
    SavedFilters::save(*m_settings, called, mine);
    m_current = called;
    m_name->setText(called);
    return true;
}

bool FilterEditor::removeSaved(const QString &name, QString *error) {
    if (!m_settings)
        return false;
    for (const QString &other : savedNames()) {
        FileFilter filter;
        if (other != name && SavedFilters::load(*m_settings, other, &filter) && filter.savedNames().contains(name)) {
            if (error)
                *error = tr("“%1” is used by the saved filter “%2”.").arg(name, other);
            return false;
        }
    }
    SavedFilters::remove(*m_settings, name);
    if (m_current == name) {
        m_current.clear();
        m_name->clear();
    }
    emit changed();
    return true;
}

bool FilterEditor::loadSaved(const QString &name) {
    FileFilter filter;
    if (!m_settings || !SavedFilters::load(*m_settings, name, &filter))
        return false;
    m_current = name;
    m_name->setText(name);
    setFilter(filter);
    return true;
}

bool FilterEditor::exportTo(const QString &path, QString *error) const {
    QSaveFile file(path);
    if (m_settings && file.open(QIODevice::WriteOnly)) {
        file.write(SavedFilters::exported(*m_settings, savedNames()));
        if (file.commit())
            return true;
    }
    if (error)
        *error = tr("%1 couldn't be written: %2").arg(path, file.errorString());
    return false;
}

bool FilterEditor::importFrom(const QString &path, QString *error) {
    QFile file(path);
    QString wrong;
    if (!m_settings)
        return false;
    if (!file.open(QIODevice::ReadOnly)) {
        wrong = tr("%1 couldn't be read: %2").arg(path, file.errorString());
    } else {
        const QStringList added = SavedFilters::import(*m_settings, file.read(4 << 20), &wrong);
        if (!added.isEmpty()) {
            loadSaved(added.first());
            return true;
        }
    }
    if (error)
        *error = wrong;
    return false;
}

void FilterEditor::fillMenu() {
    m_menu->clear();
    const QStringList names = savedNames();
    // An "&" in a name would be taken for a menu letter.
    const auto title = [](QString name) { return name.replace('&', "&&"); };
    for (const QString &name : names)
        m_menu->addAction(title(name), this, [this, name] {
            if (!loadSaved(name))
                complain(tr("“%1” has a rule that isn't understood. It may come from a newer CargoHatch.").arg(name));
        });
    if (!names.isEmpty())
        m_menu->addSeparator();
    m_menu->addAction(tr("Save As…"), this, &FilterEditor::askToSave);
    if (!names.isEmpty()) {
        QMenu *remove = m_menu->addMenu(tr("Delete"));
        for (const QString &name : names)
            remove->addAction(title(name), this, [this, name] {
                QString wrong;
                if (!removeSaved(name, &wrong))
                    complain(wrong);
            });
    }
    m_menu->addSeparator();
    m_menu->addAction(tr("Import…"), this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, tr("Import Filters"), {},
                                                          tr("Filters") + " (*.json)");
        QString wrong;
        if (!path.isEmpty() && !importFrom(path, &wrong))
            complain(wrong);
    });
    if (!names.isEmpty())
        m_menu->addAction(tr("Export All…"), this, [this] {
            QString path = QFileDialog::getSaveFileName(this, tr("Export Filters"), "cargohatch-filters.json",
                                                        tr("Filters") + " (*.json)");
            QString wrong;
            if (!path.isEmpty() && !exportTo(path, &wrong))
                complain(wrong);
        });
}

void FilterEditor::askToSave() {
    const QString wrong = error();
    if (!wrong.isEmpty()) {
        complain(wrong);
        return;
    }
    bool ok = false;
    const QString name =
        QInputDialog::getText(this, tr("Save Filter"), tr("Name:"), QLineEdit::Normal, m_current, &ok).trimmed();
    if (!ok || name.isEmpty())
        return;
    if (name != m_current && savedNames().contains(name) &&
        QMessageBox::question(this, tr("Save Filter"), tr("Replace the saved filter “%1”?").arg(name)) !=
            QMessageBox::Yes)
        return;
    QString problem;
    if (!saveAs(name, &problem))
        complain(problem);
}

void FilterEditor::complain(const QString &message) {
    QMessageBox::warning(this, tr("Filters"), message);
}

void FilterEditor::retranslate() {
    m_saved->setText(tr("Saved Filters"));
}

void FilterEditor::changeEvent(QEvent *event) {
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
        setFilter(filter());
    }
    QWidget::changeEvent(event);
}

FilterDialog::FilterDialog(const FileFilter &filter, QSettings *settings, QWidget *parent) :
    QDialog(parent), m_editor(new FilterEditor(settings, this)), m_options(new QVBoxLayout), m_error(new QLabel(this)) {
    setWindowTitle(tr("Filter"));
    setObjectName("filterDialog");
    if (!filter.isEmpty())
        m_editor->setFilter(filter);
    m_error->setObjectName("filterError");
    m_error->setWordWrap(true);
    m_error->setForegroundRole(QPalette::PlaceholderText);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_ok = buttons->button(QDialogButtonBox::Ok);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_editor, 1);
    layout->addLayout(m_options);
    layout->addWidget(m_error);
    layout->addWidget(buttons);
    connect(m_editor, &FilterEditor::changed, this, &FilterDialog::validate);
    validate();
    m_editor->focusFirst();
    resize(fontMetrics().averageCharWidth() * 95, fontMetrics().height() * 22);
}

FileFilter FilterDialog::filter() const {
    return m_editor->filter();
}

void FilterDialog::setMessage(const QString &message) {
    m_error->setText(message);
}

void FilterDialog::setWorking(bool working) {
    m_editor->setEnabled(!working);
    for (int i = 0; i < m_options->count(); ++i)
        if (QWidget *w = m_options->itemAt(i)->widget())
            w->setEnabled(!working);
    if (working)
        m_ok->setEnabled(false);
    else
        validate();
}

void FilterDialog::validate() {
    const QString wrong = m_editor->error();
    m_error->setText(wrong);
    m_ok->setEnabled(wrong.isEmpty());
}
