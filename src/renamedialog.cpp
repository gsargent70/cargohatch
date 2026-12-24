#include "renamedialog.h"

#include "applications.h"
#include "placeedit.h"
#include "renamedelegate.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeDatabase>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QScreen>
#include <QSpinBox>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrentRun>

namespace {

constexpr int kPreviewHeight = 240;

// Chooses how a row of the table is read.
class ModeDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &, const QModelIndex &) const override {
        auto *box = new QComboBox(parent);
        using M = BatchRename::Mode;
        for (const M mode : {M::Text, M::Wildcards, M::RegularExpression})
            box->addItem(title(mode), int(mode));
        return box;
    }
    void setEditorData(QWidget *editor, const QModelIndex &index) const override {
        auto *box = static_cast<QComboBox *>(editor);
        box->setCurrentIndex(qMax(0, box->findData(index.data(Qt::UserRole).toInt())));
    }
    void setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const override {
        auto *box = static_cast<QComboBox *>(editor);
        model->setItemData(index, {{Qt::DisplayRole, box->currentText()}, {Qt::UserRole, box->currentData()}});
    }
    static QString title(BatchRename::Mode mode) {
        return mode == BatchRename::Mode::Text ? RenameDialog::tr("Text") : RenameDialog::modeTitle(mode);
    }
};

} // namespace

RenameDialog::RenameDialog(const BatchRename &rules, const QList<QPair<QString, bool>> &items,
                           const QSet<QString> &others, QWidget *parent)
    : QDialog(parent),
      m_selected(items),
      m_items(items),
      m_given(others),
      m_others(others),
      m_inside(new QCheckBox(tr("Also rename what's in the selected folders"), this)),
      m_together(new QCheckBox(tr("Keep files with one name together"), this)),
      m_kinds(new QComboBox(this)),
      m_steps({BatchRename()}),
      m_stepsRow(new QWidget(this)),
      m_stepsList(new QListWidget(m_stepsRow)),
      m_addStep(new QPushButton(tr("Add Step"), this)),
      m_removeStep(new QPushButton(tr("Remove Step"), m_stepsRow)),
      m_stepUp(new QPushButton(tr("Move Up"), m_stepsRow)),
      m_stepDown(new QPushButton(tr("Move Down"), m_stepsRow)),
      m_insert(new QToolButton(this)),
      m_codesMenu(new QMenu(this)),
      m_form(new QFormLayout),
      m_mode(new QComboBox(this)),
      m_find(new QLineEdit(this)),
      m_replace(new QLineEdit(this)),
      m_numbering(new QWidget(this)),
      m_numberFrom(new QSpinBox(this)),
      m_numberStep(new QSpinBox(this)),
      m_script(new QPlainTextEdit(this)),
      m_scriptHelp(new QLabel(this)),
      m_list(new QPlainTextEdit(this)),
      m_listHelp(new QWidget(this)),
      m_matchCase(new QCheckBox(tr("Match case"), this)),
      m_ignoreExtension(new QCheckBox(tr("Leave extensions out of it"), this)),
      m_case(new QComboBox(this)),
      m_extensionCase(new QComboBox(this)),
      m_applyWithoutMatch(new QCheckBox(tr("Change capitalisation even where Find doesn't match"), this)),
      m_numberClashes(new QCheckBox(tr("Add (2), (3)… to names that are taken"), this)),
      m_typingPause(new QTimer(this)),
      m_preview(new QTreeWidget(this)),
      m_summary(new QLabel(this)),
      m_presetsButton(new QPushButton(tr("Presets"), this)),
      m_presetsMenu(new QMenu(this)),
      m_buttons(new QDialogButtonBox(QDialogButtonBox::Cancel, this)) {
    setWindowTitle(tr("Rename Several"));

    using M = BatchRename::Mode;
    for (M mode : {M::Text, M::Wildcards, M::Pieces, M::RegularExpression, M::Remove, M::Add, M::Table, M::Extension, M::Script, M::List})
        m_mode->addItem(modeTitle(mode), int(mode));
    using C = BatchRename::Case;
    for (C how : {C::Keep, C::Lower, C::Upper, C::FirstWord, C::Sentences, C::EveryWord, C::Title})
        m_case->addItem(caseTitle(how), int(how));
    using E = BatchRename::ExtensionCase;
    for (E how : {E::Keep, E::Lower, E::Upper, E::FirstLetter})
        m_extensionCase->addItem(extensionCaseTitle(how), int(how));

    makeStepFields();

    // "[#] in Replace with counts from 1 by 1".
    m_numberFrom->setRange(-999999, 999999);
    m_numberStep->setRange(-9999, 9999);
    auto *numbering = new QHBoxLayout(m_numbering);
    numbering->setContentsMargins(0, 0, 0, 0);
    numbering->addWidget(new QLabel(tr("[#] in Replace with counts from"), m_numbering));
    numbering->addWidget(m_numberFrom);
    numbering->addWidget(new QLabel(tr("by"), m_numbering));
    numbering->addWidget(m_numberStep);
    numbering->addStretch();
    m_numbering->setToolTip(tr("Each item Find matches takes the next number. [###] gives the number three "
                               "digits, as 001."));

    m_insert->setText(tr("Insert"));
    m_insert->setToolTip(tr("Puts in what each file says about itself, such as its artist or the date taken"));
    m_insert->setPopupMode(QToolButton::InstantPopup);
    m_insert->setMenu(m_codesMenu);
    for (const QString &code : NameCodes::all())
        m_codesMenu->addAction(QString("%1\t{%2}").arg(NameCodes::title(code), code), this, [this, code] {
            m_replace->insert('{' + code + '}');
            m_replace->setFocus();
        });
    m_codesMenu->addAction(tr("Number") + "\t[#]", this, [this] {
        m_replace->insert("[#]");
        m_replace->setFocus();
    });
    m_replaceRow = new QHBoxLayout;
    m_replaceRow->addWidget(m_replace, 1);
    m_replaceRow->addWidget(m_insert);

    const QFont fixed = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    m_script->setFont(fixed);
    m_script->setPlaceholderText(QStringLiteral("stem.replace(/_/g, \" \")"));
    m_script->setTabChangesFocus(true);
    m_script->setFixedHeight(m_script->fontMetrics().lineSpacing() * 5 + 12);
    m_scriptHelp->setWordWrap(true);
    m_scriptHelp->setText(tr("The script gets name, stem, extension, isFolder and number (each item's place "
                             "in the list, from 1), and gives back the new name, or the new stem when "
                             "extensions are left out. Use return when it runs to more than one line."));
    m_scriptHelp->setForegroundRole(QPalette::PlaceholderText);

    m_scope.items = items;
    m_scope.others = others;
    m_together->setToolTip(tr("Files that differ only in their extensions, such as a photo's .jpg, .cr2 and .xmp, get the "
                              "same new name, even those that aren't selected"));
    m_kinds->addItem(tr("Files and folders"));
    m_kinds->addItem(tr("Only files"));
    m_kinds->addItem(tr("Only folders"));
    const auto currentNames = [this] {
        QStringList names;
        for (const auto &item : std::as_const(m_items))
            names << item.first.mid(item.first.lastIndexOf('/') + 1);
        return names.join('\n');
    };
    m_list->setPlainText(currentNames());
    m_list->setTabChangesFocus(true);
    m_list->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_list->setFixedHeight(m_list->fontMetrics().lineSpacing() * 7 + 12);
    auto *listHelp = new QHBoxLayout(m_listHelp);
    listHelp->setContentsMargins(0, 0, 0, 0);
    auto *listText = new QLabel(tr("Each line is the new name for the item in the same place in the list; an "
                                   "empty line leaves its name as it is."),
                                m_listHelp);
    listText->setWordWrap(true);
    listText->setForegroundRole(QPalette::PlaceholderText);
    auto *paste = new QPushButton(tr("Paste Names"), m_listHelp);
    auto *copy = new QPushButton(tr("Copy Current Names"), m_listHelp);
    paste->setToolTip(tr("Replaces the list with the names on the clipboard, one per line"));
    copy->setToolTip(tr("Copies the names as they are now, to edit somewhere else and paste back"));
    connect(paste, &QPushButton::clicked, this, &RenameDialog::pasteNames);
    connect(copy, &QPushButton::clicked, this, [currentNames] { QApplication::clipboard()->setText(currentNames()); });
    listHelp->addWidget(listText, 1);
    listHelp->addWidget(paste);
    listHelp->addWidget(copy);

    // Each change to a script or list works out every name, so wait for a
    // pause in the typing.
    m_typingPause->setSingleShot(true);
    m_typingPause->setInterval(250);
    connect(m_typingPause, &QTimer::timeout, this, &RenameDialog::updatePreview);
    for (QPlainTextEdit *field : {m_script, m_list})
        connect(field, &QPlainTextEdit::textChanged, m_typingPause, qOverload<>(&QTimer::start));
    connect(m_list, &QPlainTextEdit::textChanged, this, [this] { m_listTouched = true; });

    m_preview->setColumnCount(2);
    m_preview->setHeaderLabels({tr("Name"), tr("New Name")});
    m_preview->setRootIsDecorated(false);
    m_preview->setSelectionMode(QAbstractItemView::NoSelection);
    m_preview->setFocusPolicy(Qt::NoFocus);
    m_preview->setMinimumWidth(600);
    m_preview->setFixedHeight(kPreviewHeight);
    m_preview->header()->setSectionResizeMode(QHeaderView::Stretch);
    m_summary->setWordWrap(true);

    m_presetsButton->setMenu(m_presetsMenu);
    connect(m_presetsMenu, &QMenu::aboutToShow, this, &RenameDialog::fillPresetsMenu);
    QPushButton *rename = m_buttons->addButton(tr("Rename"), QDialogButtonBox::AcceptRole);
    rename->setDefault(true);
    connect(m_buttons, &QDialogButtonBox::accepted, this, [this] {
        // What was typed a moment ago counts too.
        if (m_typingPause->isActive()) {
            m_typingPause->stop();
            updatePreview();
            if (!canRename())
                return;
        }
        accept();
    });
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    m_stepsList->setFixedHeight(m_stepsList->fontMetrics().lineSpacing() * 6 + 12);
    m_stepsList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_stepsList->setTextElideMode(Qt::ElideRight);
    m_stepsList->setToolTip(tr("Each step works on the names the one before it made. The choices below are the highlighted step's"));
    auto *steps = new QHBoxLayout(m_stepsRow);
    steps->setContentsMargins(0, 0, 0, 0);
    steps->addWidget(m_stepsList, 1);
    auto *stepButtons = new QVBoxLayout;
    for (QPushButton *button : {m_removeStep, m_stepUp, m_stepDown}) {
        button->setAutoDefault(false);
        stepButtons->addWidget(button);
    }
    stepButtons->addStretch();
    steps->addLayout(stepButtons);
    m_addStep->setAutoDefault(false);
    m_addStep->setToolTip(tr("Another change to make to the names these choices give, in the same go"));
    connect(m_addStep, &QPushButton::clicked, this, &RenameDialog::addStep);
    connect(m_removeStep, &QPushButton::clicked, this, &RenameDialog::removeStep);
    connect(m_stepUp, &QPushButton::clicked, this, [this] { moveStep(-1); });
    connect(m_stepDown, &QPushButton::clicked, this, [this] { moveStep(1); });
    connect(m_stepsList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0 || row == m_step || m_loading)
            return;
        m_steps[m_step] = fields();
        showStep(row);
    });

    QFormLayout *form = m_form;
    form->addRow(tr("Steps:"), m_stepsRow);
    form->addRow(tr("Rename by:"), m_mode);
    form->addRow(tr("Remove:"), m_remove);
    form->addRow(tr("Add:"), m_add);
    form->addRow(tr("Extension:"), m_extensionChange);
    form->addRow(tr("Replacements:"), m_tableRow);
    form->addRow(tr("How many:"), m_count);
    form->addRow(tr("From:"), m_from);
    form->addRow(tr("To:"), m_to);
    form->addRow(QString(), m_everyRange);
    form->addRow(tr("Find:"), m_find);
    form->addRow(tr("Which:"), m_which);
    form->addRow(tr("Replace with:"), m_replaceRow);
    form->addRow(tr("Put it:"), m_at);
    form->addRow(QString(), m_numbering);
    form->addRow(tr("Script:"), m_script);
    form->addRow(QString(), m_scriptHelp);
    form->addRow(tr("New names:"), m_list);
    form->addRow(QString(), m_listHelp);
    auto *checks = new QHBoxLayout;
    checks->addWidget(m_matchCase);
    checks->addWidget(m_ignoreExtension);
    checks->addWidget(m_anywhere);
    checks->addStretch();
    form->addRow(QString(), checks);
    form->addRow(QString(), m_onlyPart);
    form->addRow(tr("Part from:"), m_partFrom);
    form->addRow(tr("Part to:"), m_partTo);
    form->addRow(tr("Capitalisation:"), m_case);
    form->addRow(QString(), m_capitalChecks);
    form->addRow(tr("Small words:"), m_smallWords);
    form->addRow(tr("Always written:"), m_ownWords);
    form->addRow(tr("Extensions:"), m_extensionCase);
    form->addRow(QString(), m_applyWithoutMatch);
    form->addRow(QString(), m_numberClashes);
    form->addRow(QString(), m_together);
    form->addRow(QString(), m_inside);
    form->addRow(tr("Rename:"), m_kinds);
    const bool folders = std::any_of(items.cbegin(), items.cend(), [](const auto &item) { return item.second; });
    m_form->setRowVisible(m_inside, false);
    m_form->setRowVisible(m_kinds, folders && std::any_of(items.cbegin(), items.cend(), [](const auto &item) { return !item.second; }));

    auto *bottom = new QHBoxLayout;
    bottom->addWidget(m_presetsButton);
    bottom->addWidget(m_addStep);
    bottom->addStretch();
    bottom->addWidget(m_buttons);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_preview, 1);
    layout->addWidget(m_summary);
    layout->addLayout(bottom);
    // Omarchy gives new windows a large size unless they fix their own.
    layout->setSizeConstraint(QLayout::SetFixedSize);

    loadRules(rules);
    for (QLineEdit *field : {m_find, m_replace, m_smallWords, m_ownWords})
        connect(field, &QLineEdit::textChanged, this, &RenameDialog::updatePreview);
    for (QCheckBox *box : {m_matchCase, m_ignoreExtension, m_applyWithoutMatch, m_numberClashes, m_anywhere, m_everyRange, m_onlyPart, m_keepCapitals, m_romanCapitals})
        connect(box, &QCheckBox::toggled, this, &RenameDialog::updatePreview);
    for (QComboBox *box : {m_mode, m_case, m_extensionCase, m_which, m_remove, m_add, m_extensionChange})
        connect(box, &QComboBox::currentIndexChanged, this, &RenameDialog::updatePreview);
    connect(m_inside, &QCheckBox::toggled, this, &RenameDialog::gather);
    connect(m_together, &QCheckBox::toggled, this, &RenameDialog::gather);
    connect(m_kinds, &QComboBox::currentIndexChanged, this, &RenameDialog::chooseKinds);
    for (PlaceEdit *place : {m_from, m_to, m_at, m_partFrom, m_partTo})
        connect(place, &PlaceEdit::changed, this, &RenameDialog::updatePreview);
    connect(m_table, &QTableWidget::cellChanged, this, [this] {
        if (m_loading)
            return;
        growTable();
        updatePreview();
    });
    for (QSpinBox *box : {m_numberFrom, m_numberStep, m_count})
        connect(box, &QSpinBox::valueChanged, this, &RenameDialog::updatePreview);
    const QList<QPair<QWidget *, const char *>> names{
        {m_mode, "renameBy"},           {m_find, "renameFind"},     {m_replace, "renameReplace"},   {m_which, "renameWhich"},
        {m_remove, "renameRemove"},     {m_count, "renameCount"},   {m_from, "renameFrom"},         {m_to, "renameTo"},
        {m_add, "renameAdd"},           {m_at, "renameAt"},         {m_table, "renameTable"},       {m_extensionChange, "renameExtension"},
        {m_onlyPart, "renameOnlyPart"}, {m_partFrom, "renamePartFrom"}, {m_partTo, "renamePartTo"}, {m_case, "renameCase"},
        {m_everyRange, "renameEvery"},  {m_preview, "renamePreview"},   {m_summary, "renameSummary"}, {m_ownWords, "renameOwnWords"}};
    for (const auto &[widget, name] : names)
        widget->setObjectName(QLatin1String(name));

    // Down the window, whatever order they were made in.
    QList<QWidget *> order{m_stepsList, m_removeStep, m_stepUp, m_stepDown, m_mode, m_remove, m_add, m_extensionChange, m_table};
    const auto addButtons = [&order](const QWidget *row) {
        for (QPushButton *button : row->findChildren<QPushButton *>())
            order << button;
    };
    addButtons(m_tableRow);
    order << m_count << m_from->parts() << m_to->parts() << m_everyRange << m_find
          << m_which << m_replace << m_insert << m_at->parts() << m_numberFrom << m_numberStep << m_script << m_list;
    addButtons(m_listHelp);
    order << m_matchCase << m_ignoreExtension << m_anywhere << m_onlyPart
          << m_partFrom->parts() << m_partTo->parts() << m_case << m_keepCapitals << m_romanCapitals << m_smallWords << m_ownWords
          << m_extensionCase << m_applyWithoutMatch << m_numberClashes << m_together << m_inside << m_kinds << m_presetsButton
          << m_addStep;
    for (int i = 1; i < order.size(); ++i)
        setTabOrder(order.at(i - 1), order.at(i));

    const M first = m_steps.first().mode;
    if (first == M::Script)
        m_script->setFocus();
    else if (first == M::List)
        m_list->setFocus();
    else
        m_find->setFocus();
}

void RenameDialog::makeStepFields() {
    m_which = new QComboBox(this);
    m_which->addItem(tr("Every one"), NameParts::kEvery);
    PlaceEdit::addWhich(m_which);
    m_which->addItem(tr("Only at the start"), NameParts::kAtStart);
    m_which->addItem(tr("Only at the end"), NameParts::kAtEnd);
    m_anywhere = new QCheckBox(tr("Find it anywhere in the name"), this);

    using R = BatchRename::Remove;
    m_remove = new QComboBox(this);
    for (const R what : {R::First, R::Last, R::Range, R::Before, R::After, R::Characters, R::Words, R::Digits, R::Letters, R::Symbols,
                         R::Emoji, R::Spaces, R::Dots, R::Accents})
        m_remove->addItem(removeTitle(what), int(what));
    m_remove->setMaxVisibleItems(m_remove->count());
    m_count = new QSpinBox(this);
    m_count->setRange(1, 255);
    m_from = new PlaceEdit(this);
    m_to = new PlaceEdit(this);
    m_everyRange = new QCheckBox(tr("Every time they come up"), this);

    using A = BatchRename::Add;
    m_add = new QComboBox(this);
    for (const A what : {A::Text, A::Move, A::Copy, A::Removed, A::Spaces})
        m_add->addItem(addTitle(what), int(what));
    m_at = new PlaceEdit(this);

    using X = BatchRename::ExtensionChange;
    m_extensionChange = new QComboBox(this);
    for (const X how : {X::Replace, X::Add, X::Remove})
        m_extensionChange->addItem(extensionChangeTitle(how), int(how));

    m_tableRow = new QWidget(this);
    m_table = new QTableWidget(0, 3, m_tableRow);
    m_table->setHorizontalHeaderLabels({tr("Find"), tr("Replace with"), tr("Read as")});
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->setItemDelegateForColumn(2, new ModeDelegate(m_table));
    m_table->setTabKeyNavigation(false);
    m_table->setEditTriggers(QAbstractItemView::AllEditTriggers);
    m_table->setFixedHeight(m_table->fontMetrics().lineSpacing() * 9);
    m_table->setToolTip(tr("They're all replaced in one go, so what one puts in isn't changed by another"));
    auto *open = new QPushButton(tr("Open List…"), m_tableRow);
    auto *save = new QPushButton(tr("Save List…"), m_tableRow);
    auto *remove = new QPushButton(tr("Remove Row"), m_tableRow);
    open->setToolTip(tr("A text file with a line for each: what to find, a tab, and what to replace it with"));
    auto *buttons = new QVBoxLayout;
    for (QPushButton *button : {open, save, remove}) {
        button->setAutoDefault(false);
        buttons->addWidget(button);
    }
    buttons->addStretch();
    auto *row = new QHBoxLayout(m_tableRow);
    row->setContentsMargins(0, 0, 0, 0);
    row->addWidget(m_table, 1);
    row->addLayout(buttons);
    const QString files = QStringLiteral("*.txt *.tsv;;*");
    connect(open, &QPushButton::clicked, this, [this, files] {
        const QString path = QFileDialog::getOpenFileName(this, tr("List of replacements"), {}, files);
        if (path.isEmpty())
            return;
        if (const QString why = loadTable(path); !why.isEmpty())
            QMessageBox::warning(this, tr("List of replacements"), why);
    });
    connect(save, &QPushButton::clicked, this, [this, files] {
        const QString path = QFileDialog::getSaveFileName(this, tr("List of replacements"), QStringLiteral("replacements.txt"), files);
        if (path.isEmpty())
            return;
        if (const QString why = saveTable(path); !why.isEmpty())
            QMessageBox::warning(this, tr("List of replacements"), why);
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        if (m_table->currentRow() < 0)
            return;
        m_table->removeRow(m_table->currentRow());
        growTable();
        updatePreview();
    });

    m_onlyPart = new QCheckBox(tr("Change only part of the name"), this);
    m_partFrom = new PlaceEdit(this);
    m_partTo = new PlaceEdit(this);

    m_capitalChecks = new QWidget(this);
    m_keepCapitals = new QCheckBox(tr("Leave words in capitals, such as NASA"), m_capitalChecks);
    m_romanCapitals = new QCheckBox(tr("Roman numerals in capitals"), m_capitalChecks);
    auto *checks = new QHBoxLayout(m_capitalChecks);
    checks->setContentsMargins(0, 0, 0, 0);
    checks->addWidget(m_keepCapitals);
    checks->addWidget(m_romanCapitals);
    checks->addStretch();
    m_smallWords = new QLineEdit(this);
    m_smallWords->setToolTip(tr("These get no capital, but for the first and last word of the title"));
    m_ownWords = new QLineEdit(this);
    m_ownWords->setPlaceholderText(QStringLiteral("iPhone NASA PDF"));
}

void RenameDialog::setRowLabel(QWidget *field, const QString &text) {
    QWidget *label = field == m_replace ? m_form->labelForField(m_replaceRow) : m_form->labelForField(field);
    if (auto *own = qobject_cast<QLabel *>(label))
        own->setText(text);
}

QList<BatchRename::Pair> RenameDialog::table() const {
    QList<BatchRename::Pair> table;
    const auto text = [this](int row, int column) {
        const QTableWidgetItem *item = m_table->item(row, column);
        return item ? item->text() : QString();
    };
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QTableWidgetItem *mode = m_table->item(row, 2);
        if (const QString find = text(row, 0); !find.isEmpty())
            table << BatchRename::Pair{find, text(row, 1), BatchRename::Mode(mode ? mode->data(Qt::UserRole).toInt() : 0)};
    }
    return table;
}

void RenameDialog::setTable(const QList<BatchRename::Pair> &table) {
    const bool loading = m_loading;
    m_loading = true;
    m_table->setRowCount(0);
    m_table->setRowCount(int(table.size()));
    for (int row = 0; row < table.size(); ++row) {
        const BatchRename::Pair &pair = table.at(row);
        m_table->setItem(row, 0, new QTableWidgetItem(pair.find));
        m_table->setItem(row, 1, new QTableWidgetItem(pair.replace));
        auto *mode = new QTableWidgetItem(ModeDelegate::title(pair.mode));
        mode->setData(Qt::UserRole, int(pair.mode));
        m_table->setItem(row, 2, mode);
    }
    growTable();
    m_loading = loading;
}

void RenameDialog::growTable() {
    const int last = m_table->rowCount() - 1;
    const auto isEmpty = [this, last](int column) { return !m_table->item(last, column) || m_table->item(last, column)->text().isEmpty(); };
    if ((last >= 0 && isEmpty(0) && isEmpty(1)) || last + 1 >= BatchRename::kMostPairs)
        return;
    const QSignalBlocker quiet(m_table);
    m_table->insertRow(last + 1);
    m_table->setItem(last + 1, 2, new QTableWidgetItem(ModeDelegate::title(BatchRename::Mode::Text)));
}

QString RenameDialog::loadTable(const QString &path) {
    QFile file(path);
    // Nobody types this many; it's some other file.
    constexpr qint64 kMost = 4 << 20;
    if (!file.open(QIODevice::ReadOnly) || file.size() > kMost)
        return tr("%1 can't be read.").arg(path);
    const QList<BatchRename::Pair> table = BatchRename::tableFrom(QString::fromUtf8(file.readAll()).remove(QChar(0xfeff)));
    if (table.isEmpty())
        return tr("%1 can't be read.").arg(path);
    setTable(table);
    updatePreview();
    return {};
}

QString RenameDialog::saveTable(const QString &path) const {
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(BatchRename::tableText(table()).toUtf8());
        if (file.commit())
            return {};
    }
    return tr("Couldn't write %1: %2").arg(path, file.errorString());
}

void RenameDialog::loadRules(const BatchRename &r) {
    m_steps = r.earlier;
    m_steps << r;
    m_steps.last().earlier.clear();
    m_loading = true;
    m_numberClashes->setChecked(r.numberClashes);
    m_together->setChecked(r.together);
    m_loading = false;
    showStep(0);
}

void RenameDialog::showStep(int index) {
    m_step = index;
    showFields(m_steps.at(index));
}

void RenameDialog::addStep() {
    if (m_steps.size() >= BatchRename::kMostSteps)
        return;
    m_steps[m_step] = fields();
    BatchRename next;
    next.matchCase = m_steps.at(m_step).matchCase;
    next.ignoreExtension = m_steps.at(m_step).ignoreExtension;
    next.smallWords = m_steps.at(m_step).smallWords;
    next.ownWords = m_steps.at(m_step).ownWords;
    m_steps.insert(m_step + 1, next);
    showStep(m_step + 1);
    m_find->setFocus();
}

void RenameDialog::removeStep() {
    if (m_steps.size() < 2)
        return;
    m_steps.removeAt(m_step);
    showStep(qMin(m_step, int(m_steps.size()) - 1));
}

void RenameDialog::moveStep(int by) {
    const int to = m_step + by;
    if (to < 0 || to >= m_steps.size())
        return;
    m_steps[m_step] = fields();
    m_steps.move(m_step, to);
    showStep(to);
}

void RenameDialog::updateSteps() {
    const bool several = m_steps.size() > 1;
    m_loading = true;
    while (m_stepsList->count() > m_steps.size())
        delete m_stepsList->takeItem(m_stepsList->count() - 1);
    for (int i = 0; i < m_steps.size(); ++i) {
        if (i >= m_stepsList->count())
            m_stepsList->addItem(QString());
        m_stepsList->item(i)->setText(QStringLiteral("%1. %2").arg(i + 1).arg(describe(i == m_step ? fields() : m_steps.at(i))));
    }
    m_stepsList->setCurrentRow(m_step);
    m_loading = false;
    m_form->setRowVisible(m_stepsRow, several);
    m_addStep->setEnabled(m_steps.size() < BatchRename::kMostSteps);
    m_stepUp->setEnabled(m_step > 0);
    m_stepDown->setEnabled(m_step + 1 < m_steps.size());
}

void RenameDialog::showFields(const BatchRename &r) {
    m_loading = true;
    m_mode->setCurrentIndex(m_mode->findData(int(r.mode)));
    m_find->setText(r.find);
    m_replace->setText(r.replace);
    m_numberFrom->setValue(r.numberFrom);
    m_numberStep->setValue(r.numberStep);
    m_script->setPlainText(r.script);
    m_matchCase->setChecked(r.matchCase);
    m_ignoreExtension->setChecked(r.ignoreExtension);
    m_applyWithoutMatch->setChecked(r.applyWithoutMatch);
    m_case->setCurrentIndex(m_case->findData(int(r.nameCase)));
    m_extensionCase->setCurrentIndex(m_extensionCase->findData(int(r.extensionCase)));
    PlaceEdit::chooseWhich(m_which, r.which);
    m_anywhere->setChecked(r.anywhere);
    m_remove->setCurrentIndex(m_remove->findData(int(r.remove)));
    m_count->setValue(r.count);
    m_from->setPlace(r.from);
    m_to->setPlace(r.to);
    m_everyRange->setChecked(r.everyRange);
    m_add->setCurrentIndex(m_add->findData(int(r.add)));
    m_at->setPlace(r.at);
    setTable(r.table);
    m_extensionChange->setCurrentIndex(m_extensionChange->findData(int(r.extensionChange)));
    m_onlyPart->setChecked(r.onlyPart);
    m_partFrom->setPlace(r.partFrom);
    m_partTo->setPlace(r.partTo);
    m_keepCapitals->setChecked(r.keepCapitals);
    m_romanCapitals->setChecked(r.romanCapitals);
    m_smallWords->setText(r.smallWords.isNull() ? BatchRename::usualSmallWords() : r.smallWords);
    m_ownWords->setText(r.ownWords);
    m_loading = false;
    updatePreview();
}

BatchRename RenameDialog::rules() const {
    QList<BatchRename> steps = m_steps;
    steps[m_step] = fields();
    // There's one list of names, whichever step uses it.
    for (BatchRename &step : steps)
        step.names = m_list->toPlainText().split('\n');
    BatchRename r = steps.takeLast();
    r.earlier = steps;
    r.details = m_details;
    r.numberClashes = m_numberClashes->isChecked();
    r.together = m_together->isChecked();
    return r;
}

BatchRename RenameDialog::fields() const {
    BatchRename r;
    r.mode = BatchRename::Mode(m_mode->currentData().toInt());
    r.script = m_script->toPlainText();
    r.find = m_find->text();
    r.replace = m_replace->text();
    r.numberFrom = m_numberFrom->value();
    r.numberStep = m_numberStep->value();
    r.matchCase = m_matchCase->isChecked();
    r.ignoreExtension = m_ignoreExtension->isChecked();
    r.applyWithoutMatch = m_applyWithoutMatch->isChecked();
    r.nameCase = BatchRename::Case(m_case->currentData().toInt());
    r.extensionCase = BatchRename::ExtensionCase(m_extensionCase->currentData().toInt());
    r.which = m_which->currentData().toInt();
    r.anywhere = m_anywhere->isChecked();
    r.remove = BatchRename::Remove(m_remove->currentData().toInt());
    r.count = m_count->value();
    r.from = m_from->place();
    r.to = m_to->place();
    r.everyRange = m_everyRange->isChecked();
    r.add = BatchRename::Add(m_add->currentData().toInt());
    r.at = m_at->place();
    r.table = table();
    r.extensionChange = BatchRename::ExtensionChange(m_extensionChange->currentData().toInt());
    r.onlyPart = m_onlyPart->isChecked();
    r.partFrom = m_partFrom->place();
    r.partTo = m_partTo->place();
    r.keepCapitals = m_keepCapitals->isChecked();
    r.romanCapitals = m_romanCapitals->isChecked();
    // The usual ones follow the language.
    if (const QString words = m_smallWords->text(); words != BatchRename::usualSmallWords())
        r.smallWords = words.isNull() ? QStringLiteral("") : words;
    r.ownWords = m_ownWords->text();
    return r;
}

void RenameDialog::savePreset(const QString &name) {
    BatchRename r = rules();
    r.names.clear();
    for (BatchRename &step : r.earlier)
        step.names.clear();
    r.details.clear();
    m_presets.insert(name, r);
}

void RenameDialog::deletePreset(const QString &name) {
    m_presets.remove(name);
}

void RenameDialog::pasteNames() {
    QString text = QApplication::clipboard()->text();
    if (text.isEmpty())
        return;
    text.remove('\r');
    if (text.endsWith('\n'))
        text.chop(1);
    m_list->setPlainText(text);
    updatePreview();
}

void RenameDialog::fillPresetsMenu() {
    m_presetsMenu->clear();
    for (auto it = m_presets.cbegin(); it != m_presets.cend(); ++it) {
        const BatchRename preset = it.value();
        QAction *load = m_presetsMenu->addAction(it.key(), this, [this, preset] { loadRules(preset); });
        load->setToolTip(describe(preset));
    }
    if (m_presets.isEmpty())
        m_presetsMenu->addAction(tr("No presets yet"))->setEnabled(false);
    QMenu *recent = m_presetsMenu->addMenu(tr("Recent"));
    for (const BatchRename &rules : std::as_const(m_recent))
        recent->addAction(describe(rules), this, [this, rules] { loadRules(rules); });
    recent->setEnabled(!m_recent.isEmpty());
    m_presetsMenu->addSeparator();
    m_presetsMenu->addAction(tr("Save as Preset…"), this, [this] {
        bool ok = false;
        const QString name = QInputDialog::getText(this, tr("Save as Preset"), tr("Name for these choices:"),
                                                   QLineEdit::Normal, QString(), &ok)
                                 .trimmed();
        if (ok && !name.isEmpty())
            savePreset(name);
    });
    QMenu *remove = m_presetsMenu->addMenu(tr("Delete Preset"));
    for (const QString &name : m_presets.keys())
        remove->addAction(name, this, [this, name] { deletePreset(name); });
    remove->setEnabled(!m_presets.isEmpty());
}

void RenameDialog::updateMode() {
    using M = BatchRename::Mode;
    using R = BatchRename::Remove;
    using A = BatchRename::Add;
    const BatchRename r = fields();
    const M mode = r.mode;
    const bool findReplace = mode == M::Text || mode == M::Wildcards || mode == M::RegularExpression || mode == M::Pieces;
    const bool removing = mode == M::Remove, adding = mode == M::Add, extension = mode == M::Extension;
    const bool words = removing && (r.remove == R::Characters || r.remove == R::Words);
    const bool piece = adding && (r.add == A::Move || r.add == A::Copy);
    const bool replaces = findReplace || (adding && r.add != A::Spaces);
    const bool newExtension = extension && r.extensionChange != BatchRename::ExtensionChange::Remove;
    const bool range = removing && r.remove == R::Range, side = removing && (r.remove == R::Before || r.remove == R::After);
    const bool changesCase = r.nameCase != BatchRename::Case::Keep;
    const bool part = BatchRename::takesPart(mode);
    m_form->setRowVisible(m_remove, removing);
    m_form->setRowVisible(m_add, adding);
    m_form->setRowVisible(m_extensionChange, extension);
    m_form->setRowVisible(m_tableRow, mode == M::Table);
    m_form->setRowVisible(m_count, removing && (r.remove == R::First || r.remove == R::Last));
    m_form->setRowVisible(m_from, range || side || piece);
    m_form->setRowVisible(m_to, range || piece);
    m_form->setRowVisible(m_everyRange, range && r.from.isText());
    m_form->setRowVisible(m_find, findReplace || words || extension);
    m_form->setRowVisible(m_which, mode == M::Text || mode == M::RegularExpression || (mode == M::Wildcards && r.anywhere));
    m_form->setRowVisible(m_replaceRow, replaces || newExtension);
    m_form->setRowVisible(m_at, adding && r.add != A::Spaces);
    m_form->setRowVisible(m_numbering, replaces);
    m_insert->setVisible(replaces);
    m_anywhere->setVisible(mode == M::Wildcards);
    m_form->setRowVisible(m_onlyPart, part);
    m_form->setRowVisible(m_partFrom, part && r.onlyPart);
    m_form->setRowVisible(m_partTo, part && r.onlyPart);
    m_form->setRowVisible(m_capitalChecks, changesCase && r.nameCase != BatchRename::Case::Upper);
    m_form->setRowVisible(m_smallWords, r.nameCase == BatchRename::Case::Title);
    m_form->setRowVisible(m_ownWords, changesCase);
    setRowLabel(m_from, side ? tr("Place:") : tr("From:"));
    setRowLabel(m_find, words ? (r.remove == R::Words ? tr("Words:") : tr("Characters:")) : extension ? tr("Only these:") : tr("Find:"));
    setRowLabel(m_replace, extension                          ? tr("New extension:")
                           : adding && r.add == A::Text       ? tr("Text:")
                           : adding                           ? tr("Separator:")
                                                              : tr("Replace with:"));
    for (QWidget *field : {static_cast<QWidget *>(m_script), static_cast<QWidget *>(m_scriptHelp)})
        m_form->setRowVisible(field, mode == M::Script);
    for (QWidget *field : {static_cast<QWidget *>(m_list), m_listHelp})
        m_form->setRowVisible(field, mode == M::List);
    m_matchCase->setEnabled(findReplace || mode == M::Table || words || (part && (r.onlyPart || range || side || adding)));
    switch (mode) {
    case M::Text:
        m_find->setPlaceholderText(tr("Text in the names, or nothing to replace whole names"));
        m_replace->setPlaceholderText(m_find->text().isEmpty() ? tr("A new name for each item, such as Holiday [##]")
                                                               : tr("Nothing, to remove it"));
        m_ignoreExtension->setToolTip(tr("Find, replace and the name's capitalisation leave each file's extension alone"));
        break;
    case M::Wildcards:
        m_replace->setPlaceholderText(tr("Such as *.jpg: each * takes what one in Find matched"));
        if (r.anywhere || r.onlyPart) {
            m_find->setPlaceholderText(QStringLiteral("(*)"));
            m_ignoreExtension->setToolTip(tr("Find, replace and the name's capitalisation leave each file's extension alone"));
            break;
        }
        m_find->setPlaceholderText(tr("A pattern for whole names, such as *.jpeg"));
        m_ignoreExtension->setToolTip(tr("Patterns cover whole names; this leaves extensions out of the capitalisation"));
        break;
    case M::RegularExpression:
        m_find->setPlaceholderText(tr("A regular expression, such as (\\d+)"));
        m_replace->setPlaceholderText(tr("Such as #\\1, where \\1 is what the first group matched"));
        m_ignoreExtension->setToolTip(tr("Find, replace and the name's capitalisation leave each file's extension alone"));
        break;
    case M::Script:
        m_ignoreExtension->setToolTip(tr("The script gives back the stem, and each file keeps its extension"));
        break;
    case M::List:
        m_ignoreExtension->setToolTip(tr("Each line is the new stem, and each file keeps its extension"));
        break;
    case M::Pieces:
        m_find->setPlaceholderText(QStringLiteral("%1 - %2"));
        m_replace->setPlaceholderText(QStringLiteral("%2 - %1"));
        m_ignoreExtension->setToolTip(tr("Find, replace and the name's capitalisation leave each file's extension alone"));
        break;
    case M::Extension:
        m_find->setPlaceholderText(QStringLiteral("jpeg jpe"));
        m_replace->setPlaceholderText(QStringLiteral("jpg"));
        m_ignoreExtension->setToolTip(QString());
        break;
    case M::Remove:
    case M::Add:
    case M::Table:
        m_find->setPlaceholderText(r.remove == R::Words ? tr("With spaces between, or commas to have spaces in them")
                                                        : QStringLiteral("_-() a-f"));
        m_replace->setPlaceholderText(QString());
        m_ignoreExtension->setToolTip(tr("Find, replace and the name's capitalisation leave each file's extension alone"));
        break;
    }
    // With every choice showing, a small screen has less room for the names.
    m_preview->setFixedHeight(kPreviewHeight);
    if (const QScreen *on = screen()) {
        const int over = layout()->totalSizeHint().height() - (on->availableGeometry().height() - 48);
        if (over > 0)
            m_preview->setFixedHeight(qMax(kPreviewHeight - over, 90));
    }
}

void RenameDialog::updatePreview() {
    if (m_loading)
        return;
    m_typingPause->stop();
    updateMode();
    updateSteps();
    BatchRename r = rules();
    if (m_scope.tooMany || !m_scope.unread.isEmpty()) {
        m_plan.clear();
        m_error = m_scope.tooMany ? tr("There are more than %1 items, too many to rename in one go.").arg(QLocale().toString(RenameScope::kMost))
                                  : tr("%1 can't be read.").arg(m_scope.unread);
    } else if (m_gathering || !haveDetails(r)) {
        // Nothing changes until they're read.
        const QString why = m_reading || m_gathering ? tr("Reading the files…") : tr("Files in an archive can't be asked for this.");
        m_plan = BatchRename().plan(m_items, m_others);
        m_error = why;
    } else {
        m_plan = r.plan(m_items, m_others, &m_error);
    }
    // Only matters when there's something to find and a case to change.
    const BatchRename showing = fields();
    using M = BatchRename::Mode;
    const bool finds = showing.mode == M::Text || showing.mode == M::Wildcards || showing.mode == M::RegularExpression || showing.mode == M::Pieces;
    m_applyWithoutMatch->setEnabled(showing.nameCase != BatchRename::Case::Keep && showing.mode != M::Script && showing.mode != M::List &&
                                    (!finds || !showing.find.isEmpty() || showing.onlyPart));
    m_preview->clear();
    const QColor dim = palette().color(QPalette::PlaceholderText);
    // Red reads on light and dark themes alike.
    const QColor bad(220, 50, 47);
    // More rows than anyone reads would make each letter typed slow; the
    // line under the list says what's wrong with any of them.
    constexpr int kRows = 1000;
    int rows = 0;
    for (const BatchRename::Item &item : std::as_const(m_plan)) {
        if (++rows > kRows) {
            auto *more = new QTreeWidgetItem(m_preview, {tr("And %n more", "", int(m_plan.size()) - kRows)});
            more->setForeground(0, dim);
            break;
        }
        auto *row = new QTreeWidgetItem(m_preview, {item.oldName, item.changes() ? item.newName : QString()});
        if (!item.problem.isEmpty() && !item.changes()) {
            row->setText(1, tr("(can't rename)"));
            row->setForeground(1, bad);
            row->setToolTip(1, item.problem);
        } else if (!item.changes()) {
            row->setForeground(0, dim);
            row->setText(1, tr("(unchanged)"));
            row->setForeground(1, dim);
        } else if (!item.problem.isEmpty()) {
            row->setForeground(1, bad);
            row->setToolTip(1, item.problem);
        }
    }
    for (QAbstractButton *b : m_buttons->buttons())
        if (m_buttons->buttonRole(b) == QDialogButtonBox::AcceptRole)
            b->setEnabled(canRename());
    m_summary->setText(summary());
}

void RenameDialog::setFolder(const QString &folder, bool hidden) {
    m_folder = folder;
    m_hidden = hidden;
    m_form->setRowVisible(m_inside, std::any_of(m_selected.cbegin(), m_selected.cend(), [](const auto &item) { return item.second; }));
    gather();
}

void RenameDialog::gather() {
    const bool inside = m_inside->isChecked(), together = m_together->isChecked();
    const bool wanted = !m_folder.isEmpty() &&
                        (inside || together || std::any_of(m_selected.cbegin(), m_selected.cend(), [](const auto &item) { return item.first.contains('/'); }));
    const int request = ++m_request;
    const auto use = [this, wanted](const RenameScope &scope) {
        m_scope = scope;
        m_gathered = wanted;
        m_gathering = false;
        // Other items may be there, of which nothing is known.
        m_details.clear();
        m_known.clear();
        chooseKinds();
    };
    if (!wanted) {
        RenameScope given;
        given.items = m_selected;
        given.others = m_given;
        use(given);
        return;
    }
    m_gathering = true;
    updatePreview();
    auto *watcher = new QFutureWatcher<RenameScope>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, request, use] {
        watcher->deleteLater();
        if (request == m_request)
            use(watcher->result());
    });
    watcher->setFuture(QtConcurrent::run(&RenameScope::gather, m_folder, m_selected, inside, together, m_hidden));
}

void RenameDialog::chooseKinds() {
    bool files = false, folders = false;
    for (const auto &item : std::as_const(m_scope.items))
        (item.second ? folders : files) = true;
    m_form->setRowVisible(m_kinds, files && folders);
    const int kinds = files && folders ? m_kinds->currentIndex() : 0;
    m_items.clear();
    m_others = m_scope.others;
    for (const auto &item : std::as_const(m_scope.items))
        if (kinds == 0 || (kinds == 2) == item.second)
            m_items << item;
        else
            m_others.insert(item.first);
    if (!m_listTouched) {
        QStringList names;
        for (const auto &item : std::as_const(m_items))
            names << item.first.mid(item.first.lastIndexOf('/') + 1);
        m_list->setPlainText(names.join('\n'));
        m_listTouched = false;
    }
    updatePreview();
}

bool RenameDialog::haveDetails(const BatchRename &r) {
    QStringList missing;
    for (const QString &code : r.codes())
        if (!m_known.contains(code))
            missing << code;
    if (missing.isEmpty())
        return true;
    if (m_reading || m_folder.isEmpty())
        return false;
    // One read at a time; when it ends the preview asks again, for what was
    // typed meanwhile.
    m_reading = true;
    QStringList paths;
    for (const auto &item : std::as_const(m_scope.items))
        paths << m_folder + '/' + item.first;
    using Found = QHash<QString, NameCodes::Values>;
    auto *watcher = new QFutureWatcher<Found>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, missing, request = m_request] {
        m_reading = false;
        // Other items by now: the preview asks for theirs.
        if (request == m_request) {
            const Found found = watcher->result();
            for (auto it = found.cbegin(); it != found.cend(); ++it)
                m_details[it.key().mid(m_folder.size() + 1)].insert(it.value());
            m_known += missing;
        }
        watcher->deleteLater();
        updatePreview();
    });
    watcher->setFuture(QtConcurrent::run(NameCodes::read, paths, missing));
    return false;
}

bool RenameDialog::canRename() const {
    if (!m_error.isEmpty())
        return false;
    bool any = false;
    for (const BatchRename::Item &item : m_plan) {
        if (!item.problem.isEmpty())
            return false;
        any = any || item.changes();
    }
    return any;
}

QString RenameDialog::summary() const {
    if (!m_error.isEmpty())
        return m_error;
    int changing = 0;
    for (const BatchRename::Item &item : m_plan) {
        if (!item.problem.isEmpty())
            return item.problem;
        if (item.changes())
            ++changing;
    }
    if (changing == 0)
        return tr("No names change yet.");
    QString text = tr("%1 of %n items will be renamed.", "", int(m_plan.size())).arg(changing);
    if (const QString name = openedElsewhere(); !name.isEmpty())
        text += ' ' + tr("With its new extension, %1 would open in something else.").arg(name);
    return text;
}

QString RenameDialog::openedElsewhere() const {
    for (const BatchRename::Item &item : m_plan) {
        if (item.isDir || !item.changes())
            continue;
        const auto extension = [](const QString &path) {
            const QString name = path.mid(path.lastIndexOf('/') + 1);
            const int dot = RenameDelegate::extensionStart(name);
            return dot >= 0 ? name.mid(dot).toLower() : QString();
        };
        const QString from = extension(item.oldName), to = extension(item.newName);
        if (from == to || from.isEmpty())
            continue;
        const QString key = from + '/' + to;
        auto known = m_opensElsewhere.constFind(key);
        if (known == m_opensElsewhere.cend()) {
            const auto opener = [](const QString &ending) {
                return Applications::defaultFor(QMimeDatabase().mimeTypeForFile("a" + ending, QMimeDatabase::MatchExtension).name()).id;
            };
            const QString before = opener(from);
            known = m_opensElsewhere.insert(key, !before.isEmpty() && opener(to) != before);
        }
        if (*known)
            return item.newName;
    }
    return {};
}

QString RenameDialog::describe(const BatchRename &rules) {
    if (!rules.earlier.isEmpty()) {
        QStringList steps;
        for (const BatchRename &step : rules.earlier)
            steps << describe(step);
        BatchRename last = rules;
        last.earlier.clear();
        steps << describe(last);
        const QString all = steps.join(QStringLiteral("; "));
        return all.size() > 120 ? all.left(119) + QChar(0x2026) : all;
    }
    const BatchRename &r = rules;
    using M = BatchRename::Mode;
    QString detail;
    switch (r.mode) {
    case M::Text:
    case M::Wildcards:
    case M::RegularExpression:
    case M::Pieces:
        if (!r.find.isEmpty() || !r.replace.isEmpty())
            detail = QStringLiteral("%1 → %2").arg(r.find, r.replace);
        break;
    case M::Script:
        detail = r.script.section('\n', 0, 0).trimmed();
        break;
    case M::List:
        break;
    case M::Remove:
        detail = removeTitle(r.remove);
        if (r.remove == BatchRename::Remove::First || r.remove == BatchRename::Remove::Last)
            detail += QStringLiteral(" (%1)").arg(r.count);
        else if ((r.remove == BatchRename::Remove::Characters || r.remove == BatchRename::Remove::Words) && !r.find.isEmpty())
            detail += QStringLiteral(" (%1)").arg(r.find);
        break;
    case M::Add:
        detail = r.add == BatchRename::Add::Text ? r.replace : addTitle(r.add);
        break;
    case M::Table:
        if (!r.table.isEmpty())
            detail = QStringLiteral("%1 → %2").arg(r.table.first().find, r.table.first().replace) + (r.table.size() > 1 ? QStringLiteral(" …") : QString());
        break;
    case M::Extension:
        detail = extensionChangeTitle(r.extensionChange);
        if (r.extensionChange != BatchRename::ExtensionChange::Remove && !r.replace.isEmpty())
            detail += QStringLiteral(" (%1)").arg(r.replace);
        break;
    }
    if (detail.size() > 50)
        detail = detail.left(49) + QChar(0x2026);
    QStringList parts{modeTitle(r.mode)};
    if (!detail.isEmpty())
        parts.last() += ": " + detail;
    if (r.nameCase != BatchRename::Case::Keep)
        parts << caseTitle(r.nameCase);
    if (r.extensionCase != BatchRename::ExtensionCase::Keep)
        parts << tr("extensions %1").arg(extensionCaseTitle(r.extensionCase));
    return parts.join(QStringLiteral(", "));
}

QString RenameDialog::modeTitle(BatchRename::Mode mode) {
    switch (mode) {
    case BatchRename::Mode::Text:
        return tr("Finding text");
    case BatchRename::Mode::Wildcards:
        return tr("Wildcards");
    case BatchRename::Mode::RegularExpression:
        return tr("Regular expression");
    case BatchRename::Mode::Script:
        return tr("Script");
    case BatchRename::Mode::List:
        return tr("List of names");
    case BatchRename::Mode::Remove:
        return tr("Removing parts");
    case BatchRename::Mode::Add:
        return tr("Adding and moving text");
    case BatchRename::Mode::Table:
        return tr("List of replacements");
    case BatchRename::Mode::Extension:
        return tr("Extensions");
    case BatchRename::Mode::Pieces:
        return tr("Pieces of the name");
    }
    return {};
}

QString RenameDialog::caseTitle(BatchRename::Case how) {
    switch (how) {
    case BatchRename::Case::Keep:
        return tr("Leave as it is");
    case BatchRename::Case::Lower:
        return tr("lower case");
    case BatchRename::Case::Upper:
        return tr("UPPER CASE");
    case BatchRename::Case::FirstWord:
        return tr("First word capitalised");
    case BatchRename::Case::EveryWord:
        return tr("Every Word Capitalised");
    case BatchRename::Case::Sentences:
        return tr("Capital after each full stop");
    case BatchRename::Case::Title:
        return tr("Title with Small Words in lower case");
    }
    return {};
}

QString RenameDialog::extensionCaseTitle(BatchRename::ExtensionCase how) {
    switch (how) {
    case BatchRename::ExtensionCase::Keep:
        return tr("Leave as they are");
    case BatchRename::ExtensionCase::Lower:
        return tr("lower case");
    case BatchRename::ExtensionCase::Upper:
        return tr("UPPER CASE");
    case BatchRename::ExtensionCase::FirstLetter:
        return tr("First letter a capital");
    }
    return {};
}

QString RenameDialog::removeTitle(BatchRename::Remove what) {
    using R = BatchRename::Remove;
    switch (what) {
    case R::First: return tr("The first characters");
    case R::Last: return tr("The last characters");
    case R::Range: return tr("From one place to another");
    case R::Before: return tr("Everything before a place");
    case R::After: return tr("Everything after a place");
    case R::Characters: return tr("Characters you choose");
    case R::Words: return tr("Words you choose");
    case R::Digits: return tr("Digits");
    case R::Letters: return tr("Letters");
    case R::Symbols: return tr("Symbols and punctuation");
    case R::Emoji: return tr("Emoji");
    case R::Spaces: return tr("Spaces at the ends, and doubled ones");
    case R::Dots: return tr("Dots at the start");
    case R::Accents: return tr("Accents (é to e)");
    }
    return {};
}

QString RenameDialog::addTitle(BatchRename::Add what) {
    using A = BatchRename::Add;
    switch (what) {
    case A::Text: return tr("Text");
    case A::Move: return tr("A piece of the name, moved");
    case A::Copy: return tr("A piece of the name, copied");
    case A::Removed: return tr("What earlier steps removed");
    case A::Spaces: return tr("A space before each capital");
    }
    return {};
}

QString RenameDialog::extensionChangeTitle(BatchRename::ExtensionChange how) {
    using X = BatchRename::ExtensionChange;
    switch (how) {
    case X::Replace: return tr("Replace it");
    case X::Add: return tr("Add another");
    case X::Remove: return tr("Remove it");
    }
    return {};
}
