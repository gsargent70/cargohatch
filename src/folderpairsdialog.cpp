#include "folderpairsdialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "folderaliases.h"
#include "folderpicker.h"
#include "pathcompleter.h"

FolderPairEditDialog::FolderPairEditDialog(const QString &title, const FolderPairs::Pair &pair, FolderPicker *picker,
                                           QWidget *parent)
    : QDialog(parent),
      m_folder(new QLineEdit(pair.folder, this)),
      m_partner(new QLineEdit(pair.partner, this)),
      m_pattern(new QCheckBox(tr("Match the first as a pa&ttern"), this)),
      m_automatic(new QCheckBox(tr("Going into either one shows the other on the other &side"), this)),
      m_turnsOnDual(new QCheckBox(tr("Turning on the &dual display if need be"), this)),
      m_locks(new QCheckBox(tr("And turning on the &Navigation Lock"), this)),
      m_note(new QLabel(this)),
      m_picker(picker) {
    setWindowTitle(title);
    const int width = fontMetrics().averageCharWidth() * 50;
    m_folder->setMinimumWidth(width);
    m_folder->setPlaceholderText(tr("~/projects/site"));
    m_partner->setPlaceholderText(tr("/mnt/backup/site"));
    for (QLineEdit *field : {m_folder, m_partner})
        new PathCompleter(field);
    m_pattern->setChecked(pair.pattern);
    m_pattern->setToolTip(tr("A regular expression for the whole path, such as ^/home/me/(.*)$; in the other "
                             "folder, \\1 stands for what the first brackets matched."));
    m_automatic->setChecked(pair.automatic);
    m_turnsOnDual->setChecked(pair.turnsOnDual);
    m_locks->setChecked(pair.locks);
    m_note->setWordWrap(true);
    m_note->setTextFormat(Qt::PlainText);
    m_note->setForegroundRole(QPalette::PlaceholderText);
    m_note->setMinimumHeight(fontMetrics().lineSpacing() * 2);
    m_note->setAlignment(Qt::AlignLeft | Qt::AlignTop);

    auto row = [this](QLineEdit *field) {
        auto *box = new QHBoxLayout;
        box->addWidget(field, 1);
        box->addWidget(browseButton(field));
        return box;
    };
    auto *form = new QFormLayout;
    auto *folderLabel = new QLabel(tr("&Folder:"), this);
    folderLabel->setBuddy(m_folder);
    form->addRow(folderLabel, row(m_folder));
    auto *partnerLabel = new QLabel(tr("&Pairs with:"), this);
    partnerLabel->setBuddy(m_partner);
    form->addRow(partnerLabel, row(m_partner));
    auto *indented = new QVBoxLayout;
    indented->setContentsMargins(fontMetrics().averageCharWidth() * 3, 0, 0, 0);
    indented->addWidget(m_turnsOnDual);
    indented->addWidget(m_locks);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_ok = buttons->button(QDialogButtonBox::Ok);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->setSizeConstraint(QLayout::SetFixedSize); // see ChooseFolderDialog
    layout->addLayout(form);
    layout->addWidget(m_pattern);
    layout->addWidget(m_automatic);
    layout->addLayout(indented);
    layout->addWidget(m_note);
    layout->addWidget(buttons);
    for (QLineEdit *field : {m_folder, m_partner})
        connect(field, &QLineEdit::textChanged, this, &FolderPairEditDialog::validate);
    for (QCheckBox *box : {m_pattern, m_automatic})
        connect(box, &QCheckBox::toggled, this, &FolderPairEditDialog::validate);
    validate();
}

QPushButton *FolderPairEditDialog::browseButton(QLineEdit *field) {
    auto *browse = new QPushButton(tr("Browse…"), this);
    browse->setVisible(m_picker);
    browse->setAutoDefault(false);
    m_browse << browse;
    connect(browse, &QPushButton::clicked, this, [this, field] {
        QString error;
        const QString chosen =
            m_picker->pickFolder(this, windowTitle(), FolderAliases::expand(field->text()), &error);
        if (!chosen.isEmpty())
            field->setText(chosen);
        else if (!error.isEmpty())
            m_note->setText(error);
    });
    return browse;
}

FolderPairs::Pair FolderPairEditDialog::pair() const {
    FolderPairs::Pair p;
    p.pattern = m_pattern->isChecked();
    auto tidy = [](QString path) {
        path = path.trimmed();
        while (path.size() > 1 && path.endsWith('/'))
            path.chop(1);
        return path;
    };
    p.folder = p.pattern ? m_folder->text() : tidy(m_folder->text());
    p.partner = tidy(m_partner->text());
    p.automatic = m_automatic->isChecked();
    p.turnsOnDual = m_turnsOnDual->isChecked();
    p.locks = m_locks->isChecked();
    return p;
}

void FolderPairEditDialog::validate() {
    const FolderPairs::Pair p = pair();
    m_turnsOnDual->setEnabled(p.automatic);
    m_locks->setEnabled(p.automatic);
    // A pattern isn't a folder to browse for.
    m_browse.first()->setEnabled(!p.pattern);
    m_automatic->setText(p.pattern ? tr("Going into a matching folder shows the other on the other &side")
                                   : tr("Going into either one shows the other on the other &side"));
    const QString problem = FolderPairs::error(p);
    QString note = problem;
    if (note.isEmpty() && p.pattern)
        note = tr("Folders whose whole path matches pair with the second, where \\1 to \\9 stand for what "
                  "the pattern's brackets matched. Pattern pairs work one way.");
    if (note.isEmpty() && !QFileInfo(FolderAliases::expand(p.folder)).isDir())
        note = tr("The first folder doesn't exist at the moment.");
    if (note.isEmpty() && !QFileInfo(FolderAliases::expand(p.partner)).isDir())
        note = tr("The second folder doesn't exist at the moment.");
    if (note.isEmpty())
        note = tr("The folders inside pair up too: a folder in one pairs with the same folder in the other.");
    m_note->setText(note);
    m_ok->setEnabled(problem.isEmpty());
}

FolderPairsDialog::FolderPairsDialog(const QList<FolderPairs::Pair> &pairs, FolderPicker *picker, QWidget *parent)
    : QDialog(parent),
      m_pairs(pairs),
      m_picker(picker),
      m_list(new QTreeWidget(this)),
      m_edit(new QPushButton(tr("&Edit…"), this)),
      m_delete(new QPushButton(tr("&Delete"), this)) {
    setWindowTitle(tr("Paired Folders"));
    m_list->setHeaderLabels({tr("Folder"), tr("Pairs With"), tr("Shows by Itself")});
    m_list->setRootIsDecorated(false);
    m_list->setUniformRowHeights(true);
    m_list->setTextElideMode(Qt::ElideMiddle);
    const int em = fontMetrics().averageCharWidth();
    m_list->setFixedSize(em * 80, fontMetrics().lineSpacing() * 14);
    m_list->header()->resizeSection(0, em * 30);
    m_list->header()->resizeSection(1, em * 30);
    m_list->header()->setStretchLastSection(true);

    auto *add = new QPushButton(tr("&Add…"), this);
    auto *side = new QVBoxLayout;
    for (QPushButton *b : {add, m_edit, m_delete}) {
        b->setAutoDefault(false);
        side->addWidget(b);
    }
    side->addStretch(1);
    auto *middle = new QHBoxLayout;
    middle->addWidget(m_list);
    middle->addLayout(side);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->setSizeConstraint(QLayout::SetFixedSize); // see ChooseFolderDialog
    layout->addLayout(middle);
    layout->addWidget(buttons);

    connect(m_list, &QTreeWidget::itemSelectionChanged, this, &FolderPairsDialog::updateButtons);
    connect(m_list, &QTreeWidget::itemDoubleClicked, this, [this] { m_edit->click(); });
    connect(add, &QPushButton::clicked, this, [this] { edit(-1, tr("Add Paired Folders"), {}); });
    connect(m_edit, &QPushButton::clicked, this, [this] {
        if (selected() >= 0)
            edit(selected(), tr("Edit Paired Folders"), m_pairs.at(selected()));
    });
    connect(m_delete, &QPushButton::clicked, this, [this] {
        if (selected() >= 0)
            m_pairs.removeAt(selected());
        fill();
    });
    fill();
}

int FolderPairsDialog::selected() const {
    const QTreeWidgetItem *item = m_list->selectedItems().value(0);
    return item ? item->data(0, Qt::UserRole).toInt() : -1;
}

void FolderPairsDialog::edit(int index, const QString &title, const FolderPairs::Pair &pair) {
    FolderPairEditDialog dialog(title, pair, m_picker, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    if (index < 0) {
        m_pairs << dialog.pair();
        index = int(m_pairs.size()) - 1;
    } else {
        m_pairs[index] = dialog.pair();
    }
    fill();
    m_list->setCurrentItem(m_list->topLevelItem(index));
}

void FolderPairsDialog::fill() {
    m_list->clear();
    for (int i = 0; i < m_pairs.size(); ++i) {
        const FolderPairs::Pair &p = m_pairs.at(i);
        QString shows = p.automatic ? tr("Yes") : tr("No");
        if (p.automatic && p.locks)
            shows = tr("Yes, locked");
        auto *item = new QTreeWidgetItem(m_list, {p.folder, p.partner, shows});
        item->setData(0, Qt::UserRole, i);
        item->setToolTip(0, p.pattern ? tr("A pattern") : p.folder);
        item->setToolTip(1, p.partner);
    }
    updateButtons();
}

void FolderPairsDialog::updateButtons() {
    m_edit->setEnabled(selected() >= 0);
    m_delete->setEnabled(selected() >= 0);
}
