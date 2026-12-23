#include "fileiconsdialog.h"

#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace {
constexpr int IconRole = Qt::UserRole;
constexpr int KindRole = Qt::UserRole + 1;
constexpr int kPreview = 64;
} // namespace

FileIconsDialog::FileIconsDialog(const QList<FileIcons::Rule> &rules, const QString &kind, QWidget *parent)
    : QDialog(parent),
      m_list(new QListWidget(this)),
      m_kind(new QLineEdit(this)),
      m_preview(new QLabel(this)),
      m_note(new QLabel(this)),
      m_themed(new QPushButton(tr("&Theme Icon…"), this)),
      m_picture(new QPushButton(tr("&Picture…"), this)),
      m_remove(new QPushButton(tr("&Remove"), this)) {
    setWindowTitle(tr("Icons for Kinds of Files"));
    m_list->setObjectName(QStringLiteral("kinds"));
    m_kind->setObjectName(QStringLiteral("kind"));
    m_preview->setObjectName(QStringLiteral("preview"));
    m_note->setObjectName(QStringLiteral("note"));
    m_themed->setObjectName(QStringLiteral("themed"));
    m_picture->setObjectName(QStringLiteral("picture"));
    m_remove->setObjectName(QStringLiteral("remove"));

    auto *layout = new QVBoxLayout(this);
    auto *about = new QLabel(tr("Files of these kinds show the icon you choose, everywhere in CargoHatch."), this);
    about->setWordWrap(true);
    layout->addWidget(about);

    m_list->setIconSize(QSize(32, 32));
    m_list->setMinimumWidth(fontMetrics().averageCharWidth() * 28);
    auto *add = new QPushButton(tr("&Add"), this);
    add->setObjectName(QStringLiteral("add"));
    auto *listButtons = new QHBoxLayout;
    listButtons->addWidget(add);
    listButtons->addWidget(m_remove);
    listButtons->addStretch(1);
    auto *left = new QVBoxLayout;
    left->addWidget(m_list, 1);
    left->addLayout(listButtons);

    auto *label = new QLabel(tr("&Extensions, such as .d64 .d71, or a file type:"), this);
    label->setBuddy(m_kind);
    m_preview->setFixedSize(kPreview, kPreview);
    m_preview->setAlignment(Qt::AlignCenter);
    m_note->setWordWrap(true);
    auto *iconButtons = new QVBoxLayout;
    iconButtons->addWidget(m_themed);
    iconButtons->addWidget(m_picture);
    auto *iconRow = new QHBoxLayout;
    iconRow->addWidget(m_preview);
    iconRow->addSpacing(12);
    iconRow->addLayout(iconButtons);
    iconRow->addStretch(1);
    auto *right = new QVBoxLayout;
    right->addWidget(label);
    right->addWidget(m_kind);
    right->addSpacing(8);
    right->addLayout(iconRow);
    right->addWidget(m_note);
    right->addStretch(1);

    auto *body = new QHBoxLayout;
    body->addLayout(left, 1);
    body->addSpacing(8);
    body->addLayout(right, 1);
    layout->addLayout(body, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    for (QPushButton *b : {add, m_remove, m_themed, m_picture})
        b->setAutoDefault(false);

    int at = -1;
    for (const FileIcons::Rule &rule : rules) {
        addRow(rule);
        if (at < 0 && !kind.isEmpty() && FileIcons::kinds(rule.kind).contains(FileIcons::kinds(kind).value(0)))
            at = m_list->count() - 1;
    }
    if (at < 0 && !kind.isEmpty()) {
        addRow({kind, QString()});
        at = m_list->count() - 1;
    }

    connect(m_list, &QListWidget::currentRowChanged, this, [this] { show(); });
    connect(m_kind, &QLineEdit::textEdited, this, [this](const QString &text) {
        if (QListWidgetItem *item = m_list->currentItem()) {
            item->setText(text.trimmed());
            item->setData(KindRole, text.trimmed());
        }
    });
    connect(add, &QPushButton::clicked, this, &FileIconsDialog::addKind);
    connect(m_remove, &QPushButton::clicked, this, &FileIconsDialog::removeKind);
    connect(m_themed, &QPushButton::clicked, this, &FileIconsDialog::chooseThemed);
    connect(m_picture, &QPushButton::clicked, this, &FileIconsDialog::choosePicture);
    m_list->setCurrentRow(qMax(0, at));
    show();
}

QListWidgetItem *FileIconsDialog::addRow(const FileIcons::Rule &rule) {
    auto *item = new QListWidgetItem(FileIcons::own(rule.icon), rule.kind, m_list);
    item->setData(IconRole, rule.icon);
    item->setData(KindRole, rule.kind);
    return item;
}

QList<FileIcons::Rule> FileIconsDialog::rules() const {
    QList<FileIcons::Rule> rules;
    for (int i = 0; i < m_list->count(); ++i) {
        const QListWidgetItem *item = m_list->item(i);
        const FileIcons::Rule rule{item->data(KindRole).toString(), item->data(IconRole).toString()};
        if (!FileIcons::kinds(rule.kind).isEmpty() && !rule.icon.isEmpty())
            rules << rule;
    }
    return rules;
}

void FileIconsDialog::show() {
    const QListWidgetItem *item = m_list->currentItem();
    for (QWidget *w : {static_cast<QWidget *>(m_kind), static_cast<QWidget *>(m_themed), static_cast<QWidget *>(m_picture),
                       static_cast<QWidget *>(m_remove)})
        w->setEnabled(item);
    m_kind->setText(item ? item->data(KindRole).toString() : QString());
    const QString icon = item ? item->data(IconRole).toString() : QString();
    m_preview->setPixmap(FileIcons::own(icon).pixmap(kPreview, kPreview));
    m_note->setText(item && icon.isEmpty() ? tr("No icon chosen yet.") : QString());
}

void FileIconsDialog::setIcon(const QString &icon) {
    QListWidgetItem *item = m_list->currentItem();
    if (!item)
        return;
    item->setData(IconRole, icon);
    item->setIcon(FileIcons::own(icon));
    show();
}

bool FileIconsDialog::setPicture(const QString &path) {
    QString error;
    const QString icon = FileIcons::keepPicture(path, &error);
    if (icon.isEmpty()) {
        m_note->setText(error);
        return false;
    }
    setIcon(icon);
    return true;
}

void FileIconsDialog::addKind() {
    m_list->setCurrentItem(addRow({}));
    m_kind->setFocus();
}

void FileIconsDialog::removeKind() {
    delete m_list->takeItem(m_list->currentRow());
    show();
}

void FileIconsDialog::chooseThemed() {
    ThemeIconDialog dialog(this);
    if (dialog.exec() == QDialog::Accepted && !dialog.chosen().isEmpty())
        setIcon(dialog.chosen());
}

void FileIconsDialog::choosePicture() {
    QStringList patterns;
    for (const QByteArray &format : QImageReader::supportedImageFormats())
        patterns << "*." + QString::fromLatin1(format);
    const QString path =
        QFileDialog::getOpenFileName(this, tr("Choose a Picture"), {}, tr("Pictures") + " (" + patterns.join(' ') + ')');
    if (!path.isEmpty())
        setPicture(path);
}

ThemeIconDialog::ThemeIconDialog(QWidget *parent) : QDialog(parent), m_list(new QListWidget(this)) {
    setWindowTitle(tr("Theme Icons"));
    m_list->setObjectName(QStringLiteral("icons"));
    auto *search = new QLineEdit(this);
    search->setObjectName(QStringLiteral("search"));
    search->setPlaceholderText(tr("Search"));
    search->setClearButtonEnabled(true);
    m_list->setViewMode(QListView::IconMode);
    m_list->setResizeMode(QListView::Adjust);
    m_list->setMovement(QListView::Static);
    m_list->setIconSize(QSize(48, 48));
    m_list->setGridSize(QSize(fontMetrics().averageCharWidth() * 25, 48 + fontMetrics().lineSpacing() + 18));
    m_list->setTextElideMode(Qt::ElideMiddle);
    m_list->setUniformItemSizes(true);
    const auto add = [this](const QString &name, const QString &choice) {
        const QIcon icon = FileIcons::own(choice);
        if (icon.isNull())
            return;
        auto *item = new QListWidgetItem(icon, name, m_list);
        item->setToolTip(name);
        item->setData(IconRole, choice);
    };
    // Those for retro computers' files (LOOK-11) first: they're few.
    for (const QString &name : FileIcons::retroNames())
        add(name, "retro:" + name);
    for (const QString &name : FileIcons::themeNames())
        add(name, name);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_ok = buttons->button(QDialogButtonBox::Ok);
    m_ok->setEnabled(false);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(search, &QLineEdit::textChanged, this, &ThemeIconDialog::narrow);
    connect(m_list, &QListWidget::itemSelectionChanged, this, [this] { m_ok->setEnabled(!chosen().isEmpty()); });
    connect(m_list, &QListWidget::itemDoubleClicked, this, &QDialog::accept);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(search);
    layout->addWidget(m_list, 1);
    layout->addWidget(buttons);
    resize(fontMetrics().averageCharWidth() * 108, fontMetrics().lineSpacing() * 26);
}

QString ThemeIconDialog::chosen() const {
    const QList<QListWidgetItem *> selected = m_list->selectedItems();
    return selected.isEmpty() || selected.first()->isHidden() ? QString() : selected.first()->data(IconRole).toString();
}

void ThemeIconDialog::narrow(const QString &text) {
    for (int i = 0; i < m_list->count(); ++i)
        m_list->item(i)->setHidden(!m_list->item(i)->text().contains(text.trimmed(), Qt::CaseInsensitive));
    m_ok->setEnabled(!chosen().isEmpty());
}
