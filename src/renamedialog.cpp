#include "renamedialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrentRun>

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
    for (M mode : {M::Text, M::Wildcards, M::RegularExpression, M::Script, M::List})
        m_mode->addItem(modeTitle(mode), int(mode));
    using C = BatchRename::Case;
    for (C how : {C::Keep, C::Lower, C::Upper, C::FirstWord, C::EveryWord})
        m_case->addItem(caseTitle(how), int(how));
    using E = BatchRename::ExtensionCase;
    for (E how : {E::Keep, E::Lower, E::Upper})
        m_extensionCase->addItem(extensionCaseTitle(how), int(how));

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
    m_preview->setMinimumSize(600, 240);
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
    form->addRow(tr("Find:"), m_find);
    form->addRow(tr("Replace with:"), m_replaceRow);
    form->addRow(QString(), m_numbering);
    form->addRow(tr("Script:"), m_script);
    form->addRow(QString(), m_scriptHelp);
    form->addRow(tr("New names:"), m_list);
    form->addRow(QString(), m_listHelp);
    auto *checks = new QHBoxLayout;
    checks->addWidget(m_matchCase);
    checks->addWidget(m_ignoreExtension);
    checks->addStretch();
    form->addRow(QString(), checks);
    form->addRow(tr("Capitalisation:"), m_case);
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
    for (QLineEdit *field : {m_find, m_replace})
        connect(field, &QLineEdit::textChanged, this, &RenameDialog::updatePreview);
    for (QCheckBox *box : {m_matchCase, m_ignoreExtension, m_applyWithoutMatch, m_numberClashes})
        connect(box, &QCheckBox::toggled, this, &RenameDialog::updatePreview);
    for (QComboBox *box : {m_mode, m_case, m_extensionCase})
        connect(box, &QComboBox::currentIndexChanged, this, &RenameDialog::updatePreview);
    connect(m_inside, &QCheckBox::toggled, this, &RenameDialog::gather);
    connect(m_together, &QCheckBox::toggled, this, &RenameDialog::gather);
    connect(m_kinds, &QComboBox::currentIndexChanged, this, &RenameDialog::chooseKinds);
    for (QSpinBox *box : {m_numberFrom, m_numberStep})
        connect(box, &QSpinBox::valueChanged, this, &RenameDialog::updatePreview);
    const M first = m_steps.first().mode;
    if (first == M::Script)
        m_script->setFocus();
    else if (first == M::List)
        m_list->setFocus();
    else
        m_find->setFocus();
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
    const M mode = M(m_mode->currentData().toInt());
    const bool findReplace = mode == M::Text || mode == M::Wildcards || mode == M::RegularExpression;
    for (QWidget *field : {static_cast<QWidget *>(m_find), m_numbering})
        m_form->setRowVisible(field, findReplace);
    m_form->setRowVisible(m_replaceRow, findReplace);
    for (QWidget *field : {static_cast<QWidget *>(m_script), static_cast<QWidget *>(m_scriptHelp)})
        m_form->setRowVisible(field, mode == M::Script);
    for (QWidget *field : {static_cast<QWidget *>(m_list), m_listHelp})
        m_form->setRowVisible(field, mode == M::List);
    m_matchCase->setEnabled(findReplace);
    switch (mode) {
    case M::Text:
        m_find->setPlaceholderText(tr("Text in the names, or nothing to replace whole names"));
        m_replace->setPlaceholderText(m_find->text().isEmpty() ? tr("A new name for each item, such as Holiday [##]")
                                                               : tr("Nothing, to remove it"));
        m_ignoreExtension->setToolTip(tr("Find, replace and the name's capitalisation leave each file's extension alone"));
        break;
    case M::Wildcards:
        m_find->setPlaceholderText(tr("A pattern for whole names, such as *.jpeg"));
        m_replace->setPlaceholderText(tr("Such as *.jpg: each * takes what one in Find matched"));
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
        r.replace.clear();
        r.find.clear();
        r.earlier.clear();
        m_plan = r.plan(m_items, m_others);
        m_error = why;
    } else {
        m_plan = r.plan(m_items, m_others, &m_error);
    }
    // Only matters when there's something to find and a case to change.
    const BatchRename showing = fields();
    const bool findReplace = showing.mode == BatchRename::Mode::Text || showing.mode == BatchRename::Mode::Wildcards ||
                             showing.mode == BatchRename::Mode::RegularExpression;
    m_applyWithoutMatch->setEnabled(findReplace && !showing.find.isEmpty() && showing.nameCase != BatchRename::Case::Keep);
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
    return tr("%1 of %n items will be renamed.", "", int(m_plan.size())).arg(changing);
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
        if (!r.find.isEmpty() || !r.replace.isEmpty())
            detail = QStringLiteral("%1 → %2").arg(r.find, r.replace);
        break;
    case M::Script:
        detail = r.script.section('\n', 0, 0).trimmed();
        break;
    case M::List:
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
    }
    return {};
}
