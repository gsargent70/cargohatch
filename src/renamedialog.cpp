#include "renamedialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

RenameDialog::RenameDialog(const BatchRename &rules, const QList<QPair<QString, bool>> &items,
                           const QSet<QString> &others, QWidget *parent)
    : QDialog(parent),
      m_items(items),
      m_others(others),
      m_form(new QFormLayout),
      m_mode(new QComboBox(this)),
      m_find(new QLineEdit(this)),
      m_replace(new QLineEdit(this)),
      m_matchCase(new QCheckBox(tr("Match case"), this)),
      m_ignoreExtension(new QCheckBox(tr("Leave extensions out of it"), this)),
      m_case(new QComboBox(this)),
      m_extensionCase(new QComboBox(this)),
      m_applyWithoutMatch(new QCheckBox(tr("Change capitalisation even where Find doesn't match"), this)),
      m_script(new QPlainTextEdit(this)),
      m_scriptHelp(new QLabel(this)),
      m_scriptPause(new QTimer(this)),
      m_preview(new QTreeWidget(this)),
      m_summary(new QLabel(this)),
      m_buttons(new QDialogButtonBox(QDialogButtonBox::Cancel, this)) {
    setWindowTitle(tr("Rename Several"));
    m_find->setText(rules.find);
    m_replace->setText(rules.replace);
    using M = BatchRename::Mode;
    for (M mode : {M::Text, M::Wildcards, M::RegularExpression, M::Script})
        m_mode->addItem(modeTitle(mode), int(mode));
    m_mode->setCurrentIndex(m_mode->findData(int(rules.mode)));
    m_script->setPlainText(rules.script);
    m_script->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_script->setPlaceholderText(QStringLiteral("stem.replace(/_/g, \" \")"));
    m_script->setTabChangesFocus(true);
    m_script->setFixedHeight(m_script->fontMetrics().lineSpacing() * 5 + 12);
    m_scriptHelp->setWordWrap(true);
    m_scriptHelp->setText(tr("The script gets name, stem, extension, isFolder and number (each item's place "
                             "in the list, from 1), and gives back the new name, or the new stem when "
                             "extensions are left out. Use return when it runs to more than one line."));
    m_scriptHelp->setForegroundRole(QPalette::PlaceholderText);
    // Each change to a script runs it on every name, so wait for a pause.
    m_scriptPause->setSingleShot(true);
    m_scriptPause->setInterval(250);
    connect(m_scriptPause, &QTimer::timeout, this, &RenameDialog::updatePreview);
    connect(m_script, &QPlainTextEdit::textChanged, m_scriptPause, qOverload<>(&QTimer::start));
    m_matchCase->setChecked(rules.matchCase);
    m_ignoreExtension->setChecked(rules.ignoreExtension);
    m_applyWithoutMatch->setChecked(rules.applyWithoutMatch);
    using C = BatchRename::Case;
    for (C how : {C::Keep, C::Lower, C::Upper, C::FirstWord, C::EveryWord})
        m_case->addItem(caseTitle(how), int(how));
    m_case->setCurrentIndex(m_case->findData(int(rules.nameCase)));
    using E = BatchRename::ExtensionCase;
    for (E how : {E::Keep, E::Lower, E::Upper})
        m_extensionCase->addItem(extensionCaseTitle(how), int(how));
    m_extensionCase->setCurrentIndex(m_extensionCase->findData(int(rules.extensionCase)));

    m_preview->setColumnCount(2);
    m_preview->setHeaderLabels({tr("Name"), tr("New Name")});
    m_preview->setRootIsDecorated(false);
    m_preview->setSelectionMode(QAbstractItemView::NoSelection);
    m_preview->setFocusPolicy(Qt::NoFocus);
    m_preview->setMinimumSize(560, 240);
    m_preview->header()->setSectionResizeMode(QHeaderView::Stretch);
    m_summary->setWordWrap(true);

    QPushButton *rename = m_buttons->addButton(tr("Rename"), QDialogButtonBox::AcceptRole);
    rename->setDefault(true);
    connect(m_buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    QFormLayout *form = m_form;
    form->addRow(tr("Rename by:"), m_mode);
    form->addRow(tr("Find:"), m_find);
    form->addRow(tr("Replace with:"), m_replace);
    form->addRow(tr("Script:"), m_script);
    form->addRow(QString(), m_scriptHelp);
    auto *checks = new QHBoxLayout;
    checks->addWidget(m_matchCase);
    checks->addWidget(m_ignoreExtension);
    checks->addStretch();
    form->addRow(QString(), checks);
    form->addRow(tr("Capitalisation:"), m_case);
    form->addRow(tr("Extensions:"), m_extensionCase);
    form->addRow(QString(), m_applyWithoutMatch);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_preview, 1);
    layout->addWidget(m_summary);
    layout->addWidget(m_buttons);
    // Omarchy gives new windows a large size unless they fix their own.
    layout->setSizeConstraint(QLayout::SetFixedSize);

    for (QLineEdit *field : {m_find, m_replace})
        connect(field, &QLineEdit::textChanged, this, &RenameDialog::updatePreview);
    for (QCheckBox *box : {m_matchCase, m_ignoreExtension, m_applyWithoutMatch})
        connect(box, &QCheckBox::toggled, this, &RenameDialog::updatePreview);
    for (QComboBox *box : {m_case, m_extensionCase})
        connect(box, &QComboBox::currentIndexChanged, this, &RenameDialog::updatePreview);
    connect(m_mode, &QComboBox::currentIndexChanged, this, [this] {
        updateMode();
        updatePreview();
    });
    updateMode();
    updatePreview();
    if (rules.mode == BatchRename::Mode::Script)
        m_script->setFocus();
    else
        m_find->setFocus();
}

BatchRename RenameDialog::rules() const {
    BatchRename r;
    r.mode = BatchRename::Mode(m_mode->currentData().toInt());
    r.script = m_script->toPlainText();
    r.find = m_find->text();
    r.replace = m_replace->text();
    r.matchCase = m_matchCase->isChecked();
    r.ignoreExtension = m_ignoreExtension->isChecked();
    r.applyWithoutMatch = m_applyWithoutMatch->isChecked();
    r.nameCase = BatchRename::Case(m_case->currentData().toInt());
    r.extensionCase = BatchRename::ExtensionCase(m_extensionCase->currentData().toInt());
    return r;
}

void RenameDialog::updateMode() {
    using M = BatchRename::Mode;
    const M mode = M(m_mode->currentData().toInt());
    const bool script = mode == M::Script;
    for (QWidget *field : {static_cast<QWidget *>(m_find), static_cast<QWidget *>(m_replace)})
        m_form->setRowVisible(field, !script);
    for (QWidget *field : {static_cast<QWidget *>(m_script), static_cast<QWidget *>(m_scriptHelp)})
        m_form->setRowVisible(field, script);
    m_matchCase->setEnabled(!script);
    switch (mode) {
    case M::Text:
        m_find->setPlaceholderText(tr("Text in the names"));
        m_replace->setPlaceholderText(tr("Nothing, to remove it"));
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
    }
}

void RenameDialog::updatePreview() {
    m_scriptPause->stop();
    const BatchRename r = rules();
    m_plan = r.plan(m_items, m_others, &m_error);
    // Only matters when there's something to find and a case to change.
    m_applyWithoutMatch->setEnabled(r.mode != BatchRename::Mode::Script && !r.find.isEmpty() &&
                                    r.nameCase != BatchRename::Case::Keep);
    m_preview->clear();
    const QColor dim = palette().color(QPalette::PlaceholderText);
    // Red reads on light and dark themes alike.
    const QColor bad(220, 50, 47);
    for (const BatchRename::Item &item : std::as_const(m_plan)) {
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
