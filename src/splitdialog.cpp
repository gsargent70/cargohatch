#include "splitdialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QVBoxLayout>

#include "filemodel.h"
#include "splitjoin.h"

namespace {

// Kinds of size: a number of parts, one's own, or one of these.
constexpr qint64 kParts = -1, kOwn = -2;
// As the lists count them.
constexpr qint64 kMegabyte = 1024 * 1024;

} // namespace

SplitDialog::SplitDialog(const QString &file, qint64 size, QSettings *settings, QWidget *parent)
    : QDialog(parent),
      m_name(QFileInfo(file).fileName()),
      m_bytes(size),
      m_size(new QComboBox(this)),
      m_megabytes(new QDoubleSpinBox(this)),
      m_parts(new QSpinBox(this)),
      m_example(new QLabel(this)) {
    setObjectName("splitDialog");
    setWindowTitle(tr("Split %1").arg(m_name));
    m_size->addItem(tr("A number of parts"), kParts);
    m_size->addItem(tr("A size of my own"), kOwn);
    // Just under what each will take.
    m_size->addItem(tr("25 MB, for e-mail"), qint64(18'000'000));
    m_size->addItem(tr("100 MB"), 100 * kMegabyte);
    m_size->addItem(tr("CD (700 MB)"), 690 * kMegabyte);
    m_size->addItem(tr("1 GB"), 1024 * kMegabyte);
    m_size->addItem(tr("4 GB, for FAT32 sticks and cards"), 4096 * kMegabyte - 1);
    m_size->addItem(tr("DVD (4.7 GB)"), qint64(4'690'000'000));
    m_size->setItemData(2, tr("Parts of 18 MB, as files grow by a third in an e-mail"), Qt::ToolTipRole);
    m_megabytes->setRange(0.001, 10'000'000);
    m_megabytes->setDecimals(3);
    m_megabytes->setSuffix(tr(" MB"));
    m_megabytes->setValue(settings ? settings->value("split/megabytes", 100.0).toDouble() : 100.0);
    m_parts->setRange(2, SplitJoin::kMostParts);
    m_parts->setValue(settings ? settings->value("split/parts", 2).toInt() : 2);
    if (settings)
        m_size->setCurrentIndex(qMax(0, m_size->findData(settings->value("split/size", kParts).toLongLong())));
    m_example->setTextFormat(Qt::PlainText);
    m_example->setWordWrap(true);
    m_example->setForegroundRole(QPalette::PlaceholderText);

    auto *form = new QFormLayout;
    form->addRow(tr("&Parts of:"), m_size);
    form->addRow(tr("&Size of each:"), m_megabytes);
    form->addRow(tr("&How many:"), m_parts);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    m_split = buttons->addButton(tr("Split"), QDialogButtonBox::AcceptRole);
    m_split->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_example);
    layout->addStretch();
    layout->addWidget(buttons);
    connect(m_size, &QComboBox::currentIndexChanged, this, &SplitDialog::update);
    connect(m_megabytes, &QDoubleSpinBox::valueChanged, this, &SplitDialog::update);
    connect(m_parts, &QSpinBox::valueChanged, this, &SplitDialog::update);
    update();
}

qint64 SplitDialog::partBytes() const {
    const qint64 chosen = m_size->currentData().toLongLong();
    if (chosen == kParts)
        return SplitJoin::bytesFor(m_bytes, m_parts->value());
    return chosen == kOwn ? qint64(m_megabytes->value() * kMegabyte + 0.5) : chosen;
}

void SplitDialog::remember(QSettings &settings) const {
    settings.setValue("split/size", m_size->currentData());
    settings.setValue("split/megabytes", m_megabytes->value());
    settings.setValue("split/parts", m_parts->value());
}

void SplitDialog::update() {
    const qint64 chosen = m_size->currentData().toLongLong();
    m_megabytes->setEnabled(chosen == kOwn);
    m_parts->setEnabled(chosen == kParts);
    const qint64 each = partBytes(), parts = SplitJoin::partsFor(m_bytes, each);
    QString text;
    if (parts < 2)
        text = tr("The file is no bigger than one part.");
    else if (parts > SplitJoin::kMostParts)
        text = tr("That would make more than %1 parts.").arg(SplitJoin::kMostParts);
    else
        text = tr("%n parts of up to %1, called %2 to %3.", nullptr, int(parts))
                   .arg(FileModel::sizeText(each), SplitJoin::partName(m_name, 1), SplitJoin::partName(m_name, int(parts)));
    m_example->setText(text);
    m_split->setEnabled(parts >= 2 && parts <= SplitJoin::kMostParts);
}

JoinDialog::JoinDialog(const QStringList &files, QWidget *parent)
    : QDialog(parent), m_list(new QListWidget(this)), m_name(new QLineEdit(SplitJoin::joinedName(files), this)), m_note(new QLabel(this)) {
    setObjectName("joinDialog");
    setWindowTitle(tr("Join Files"));
    for (const QString &file : files) {
        const qint64 size = QFileInfo(file).size();
        auto *item = new QListWidgetItem(QStringLiteral("%1 (%2)").arg(QFileInfo(file).fileName(), FileModel::sizeText(size)), m_list);
        item->setData(Qt::UserRole, file);
        item->setData(Qt::UserRole + 1, size);
    }
    m_list->setCurrentRow(0);
    m_list->setDragDropMode(QAbstractItemView::InternalMove);
    m_list->setAccessibleName(tr("Files in the order they're joined"));
    m_note->setTextFormat(Qt::PlainText);
    m_note->setWordWrap(true);
    m_note->setForegroundRole(QPalette::PlaceholderText);
    m_up = new QPushButton(tr("Move &Up"), this);
    m_down = new QPushButton(tr("Move &Down"), this);

    auto *side = new QVBoxLayout;
    side->addWidget(m_up);
    side->addWidget(m_down);
    side->addStretch();
    auto *middle = new QHBoxLayout;
    middle->addWidget(m_list, 1);
    middle->addLayout(side);
    auto *form = new QFormLayout;
    form->addRow(tr("&Name of the new file:"), m_name);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    m_join = buttons->addButton(tr("Join"), QDialogButtonBox::AcceptRole);
    m_join->setDefault(true);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(new QLabel(tr("They're put together from the top down:"), this));
    layout->addLayout(middle, 1);
    layout->addLayout(form);
    layout->addWidget(m_note);
    layout->addWidget(buttons);
    resize(fontMetrics().averageCharWidth() * 70, fontMetrics().height() * 22);
    connect(m_up, &QPushButton::clicked, this, [this] { move(-1); });
    connect(m_down, &QPushButton::clicked, this, [this] { move(1); });
    connect(m_list, &QListWidget::currentRowChanged, this, &JoinDialog::update);
    connect(m_list->model(), &QAbstractItemModel::rowsMoved, this, &JoinDialog::update);
    connect(m_name, &QLineEdit::textChanged, this, &JoinDialog::update);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    update();
}

QStringList JoinDialog::files() const {
    QStringList files;
    for (int i = 0; i < m_list->count(); ++i)
        files << m_list->item(i)->data(Qt::UserRole).toString();
    return files;
}

QString JoinDialog::name() const {
    return m_name->text();
}

void JoinDialog::move(int by) {
    const int row = m_list->currentRow(), to = row + by;
    if (row < 0 || to < 0 || to >= m_list->count())
        return;
    m_list->insertItem(to, m_list->takeItem(row));
    m_list->setCurrentRow(to);
    update();
}

void JoinDialog::update() {
    const int row = m_list->currentRow(), count = m_list->count();
    m_up->setEnabled(row > 0);
    m_down->setEnabled(row >= 0 && row + 1 < count);
    const QString called = name();
    const bool fits = !called.isEmpty() && called != "." && called != ".." && !called.contains('/') && !called.contains(QChar(0));
    qint64 bytes = 0;
    bool parts = count > 1;
    for (int i = 0; i < count; ++i) {
        bytes += m_list->item(i)->data(Qt::UserRole + 1).toLongLong();
        parts = parts && SplitJoin::isPart(m_list->item(i)->data(Qt::UserRole).toString());
    }
    QString note = !called.isEmpty() && !fits ? tr("That can't be a file's name.")
                                              : tr("The new file will be %1.").arg(FileModel::sizeText(bytes));
    // What's cut into parts of one size nearly always ends with a smaller.
    if (parts && fits && m_list->item(0)->data(Qt::UserRole + 1) == m_list->item(count - 1)->data(Qt::UserRole + 1))
        note += ' ' + tr("The last part is as big as the first, so there may be more that aren't here.");
    m_note->setText(note);
    m_join->setEnabled(fits && count > 1);
}
