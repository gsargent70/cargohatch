#include "archivedialog.h"

#include "archives.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QVBoxLayout>

namespace {

// The compression choices, as levels from 0 to 9.
const int kLevels[] = {0, 1, 3, 5, 7, 9};

} // namespace

ArchiveDialog::ArchiveDialog(const QStringList &items, const QString &folder, const ArchiveOptions &last,
                             QWidget *parent)
    : QDialog(parent),
      m_items(items),
      m_folder(folder),
      m_name(new QLineEdit(this)),
      m_extension(new QLabel(this)),
      m_format(new QComboBox(this)),
      m_level(new QComboBox(this)),
      m_password(new QLineEdit(this)),
      m_verify(new QLineEdit(this)),
      m_passwordNote(new QLabel(this)),
      m_hideNames(new QCheckBox(tr("&Hide the names too"), this)),
      m_split(new QCheckBox(tr("&Split into parts of:"), this)),
      m_splitSize(new QComboBox(this)),
      m_eachItem(new QCheckBox(tr("One archive for &each item, named after it"), this)),
      m_withoutFolder(new QCheckBox(tr("Leave out a single &folder, keeping just what's in it"), this)),
      m_fullPaths(new QCheckBox(tr("Keep each item's full &path from /"), this)),
      m_date(new QCheckBox(tr("&Date the archive as the newest file in it"), this)),
      m_problem(new QLabel(this)) {
    setWindowTitle(tr("Create Archive"));
    m_sevenZip = !Archives::sevenZip().isEmpty();
    m_splitSize->setEditable(true);
    m_splitSize->setInsertPolicy(QComboBox::NoInsert);
    // Sizes that fit common places to put the parts.
    m_splitSize->addItems({tr("100 MB"), tr("650 MB (CD)"), tr("700 MB (CD)"), tr("1 GB"),
                           tr("4095 MB (largest file on FAT32)"), tr("4480 MB (DVD)")});
    m_splitSize->setCurrentText(last.splitBytes > 0 ? sizeText(last.splitBytes) : tr("100 MB"));
    m_split->setChecked(last.splitBytes > 0);
    m_hideNames->setChecked(last.hideNames);
    for (const QString &item : items)
        if (QFileInfo(item).isDir() && !QFileInfo(item).isSymLink())
            m_hasFolder = true;

    m_format->addItem(tr("Zip"));
    m_format->addItem(tr("7-Zip"));
    m_format->addItem(tr("Tar"));
    m_format->addItem(tr("Tar, compressed with gzip"));
    m_format->addItem(tr("Tar, compressed with xz"));
    m_format->addItem(tr("Tar, compressed with Zstandard"));
    m_level->addItem(tr("None (stored as it is)"));
    m_level->addItem(tr("Fastest"));
    m_level->addItem(tr("Fast"));
    m_level->addItem(tr("Normal"));
    m_level->addItem(tr("Maximum"));
    m_level->addItem(tr("Ultra (slowest)"));
    m_password->setEchoMode(QLineEdit::Password);
    m_verify->setEchoMode(QLineEdit::Password);
    m_passwordNote->setWordWrap(true);
    m_passwordNote->setForegroundRole(QPalette::PlaceholderText);
    m_problem->setWordWrap(true);
    // Room for it from the start, so nothing shifts when it shows.
    m_problem->setMinimumHeight(fontMetrics().lineSpacing());

    m_format->setCurrentIndex(int(last.format));
    int levelIndex = 3;
    for (int i = 0; i < int(std::size(kLevels)); ++i)
        if (kLevels[i] == last.level)
            levelIndex = i;
    m_level->setCurrentIndex(levelIndex);
    m_eachItem->setChecked(last.eachItem && items.size() > 1);
    m_withoutFolder->setChecked(last.withoutSingleFolder);
    m_fullPaths->setChecked(last.fullPaths);
    m_date->setChecked(last.dateAsNewest);
    m_name->setText(defaultName());

    auto *nameRow = new QHBoxLayout;
    nameRow->addWidget(m_name, 1);
    nameRow->addWidget(m_extension);
    auto *form = new QFormLayout;
    auto *nameLabel = new QLabel(tr("&Name:"), this);
    nameLabel->setBuddy(m_name);
    form->addRow(nameLabel, nameRow);
    form->addRow(tr("&Type:"), m_format);
    form->addRow(tr("C&ompression:"), m_level);
    form->addRow(tr("Pass&word:"), m_password);
    form->addRow(tr("&Verify password:"), m_verify);
    form->addRow(QString(), m_hideNames);
    form->addRow(QString(), m_passwordNote);
    form->addRow(m_split, m_splitSize);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    m_create = buttons->addButton(tr("Create"), QDialogButtonBox::AcceptRole);
    m_create->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->setSizeConstraint(QLayout::SetFixedSize); // see ChooseFolderDialog
    layout->addLayout(form);
    layout->addWidget(m_eachItem);
    layout->addWidget(m_withoutFolder);
    layout->addWidget(m_fullPaths);
    layout->addWidget(m_date);
    layout->addWidget(m_problem);
    layout->addWidget(buttons);

    connect(m_name, &QLineEdit::textEdited, this, [this] {
        m_nameIsDefault = false;
        update();
    });
    auto changed = [this] {
        if (m_nameIsDefault)
            m_name->setText(defaultName());
        update();
    };
    connect(m_format, &QComboBox::currentIndexChanged, this, changed);
    for (QCheckBox *box : {m_eachItem, m_withoutFolder, m_fullPaths, m_date, m_split, m_hideNames})
        connect(box, &QCheckBox::toggled, this, changed);
    for (QLineEdit *field : {m_password, m_verify})
        connect(field, &QLineEdit::textChanged, this, [this] { update(); });
    connect(m_splitSize, &QComboBox::currentTextChanged, this, [this] { update(); });
    update();
    m_name->setFocus();
    m_name->selectAll();
}

QString ArchiveDialog::defaultName() const {
    const QString name = FileOperation::archiveNameFor(m_items);
    const auto format = Archives::Format(m_format->currentIndex());
    const bool split = m_sevenZip && m_split->isChecked() &&
                       (format == Archives::Format::Zip || format == Archives::Format::SevenZip);
    const QString extension = Archives::extensionOf(format) + (split ? QStringLiteral(".001") : QString());
    // A free name, so nothing is in the way unless the user says so.
    return FileOperation::freeArchiveName(m_folder, name, extension);
}

void ArchiveDialog::update() {
    const auto format = Archives::Format(m_format->currentIndex());
    const bool each = m_eachItem->isChecked();
    m_extension->setText(Archives::extensionOf(format));
    m_level->setEnabled(Archives::compresses(format));
    const bool sevenZipFormat = format == Archives::Format::SevenZip;
    const bool password = format == Archives::Format::Zip || (sevenZipFormat && m_sevenZip);
    m_password->setEnabled(password);
    m_verify->setEnabled(password);
    m_hideNames->setEnabled(sevenZipFormat && password && !m_password->text().isEmpty());
    if (format == Archives::Format::Zip)
        m_passwordNote->setText(tr("The contents are protected with AES-256; the names can still be seen. "
                                   "Some older unzip programs can't open these."));
    else if (password)
        m_passwordNote->setText(tr("The contents are protected with AES-256, and the names too if you tick "
                                   "Hide the names."));
    else if (sevenZipFormat)
        m_passwordNote->setText(tr("A 7z can have a password once 7-Zip (the 7zip package) is installed."));
    else
        m_passwordNote->setText(tr("Only zip and 7z archives can have a password."));
    const bool canSplit = m_sevenZip && (format == Archives::Format::Zip || sevenZipFormat);
    m_split->setEnabled(canSplit);
    m_splitSize->setEnabled(canSplit && m_split->isChecked());
    m_extension->setText(Archives::extensionOf(format) +
                         (canSplit && m_split->isChecked() ? QStringLiteral(".001…") : QString()));
    m_split->setToolTip(canSplit ? QString()
                        : m_sevenZip ? tr("Only zip and 7z archives can be split into parts.")
                                     : tr("Splitting into parts needs 7-Zip (the 7zip package)."));
    m_eachItem->setEnabled(m_items.size() > 1);
    m_name->setEnabled(!each);
    m_extension->setEnabled(!each);
    // The folder is only left out when it's alone in its archive.
    m_withoutFolder->setEnabled(!m_fullPaths->isChecked() && m_hasFolder && (m_items.size() == 1 || each));

    QString problem;
    bool blocks = true;
    const QString name = m_name->text().trimmed();
    const QString file = name + Archives::extensionOf(format) +
                         (m_splitSize->isEnabled() ? QStringLiteral(".001") : QString());
    if (!each && name.isEmpty()) {
        problem = tr("The archive needs a name.");
    } else if (!each && (name.contains('/') || name == QLatin1String(".") || name == QLatin1String(".."))) {
        problem = tr("%1 can't be used as a name.").arg(name);
    } else if (password && m_password->text() != m_verify->text()) {
        problem = tr("The passwords don't match.");
    } else if (m_splitSize->isEnabled() && parseSize(m_splitSize->currentText()) == 0) {
        problem = tr("Give the size of each part, such as 100 MB.");
    } else if (!each && QFileInfo::exists(m_folder + '/' + file)) {
        // Not a problem as such: the usual choices come up.
        problem = tr("%1 already exists; you'll be asked what to do.").arg(file);
        blocks = false;
    }
    m_problem->setText(problem);
    m_create->setEnabled(problem.isEmpty() || !blocks);
}

ArchiveOptions ArchiveDialog::options() const {
    ArchiveOptions o;
    o.format = Archives::Format(m_format->currentIndex());
    o.name = m_eachItem->isChecked() ? QString() : m_name->text().trimmed();
    o.level = kLevels[qBound(0, m_level->currentIndex(), int(std::size(kLevels)) - 1)];
    if (m_password->isEnabled())
        o.password = m_password->text();
    o.hideNames = m_hideNames->isEnabled() && m_hideNames->isChecked();
    o.splitBytes = m_splitSize->isEnabled() ? parseSize(m_splitSize->currentText()) : 0;
    o.eachItem = m_eachItem->isChecked() && m_items.size() > 1;
    o.fullPaths = m_fullPaths->isChecked();
    o.withoutSingleFolder = m_withoutFolder->isChecked() && m_withoutFolder->isEnabled();
    o.dateAsNewest = m_date->isChecked();
    return o;
}

void ArchiveDialog::setSevenZipAvailable(bool available) {
    m_sevenZip = available;
    if (m_nameIsDefault)
        m_name->setText(defaultName());
    update();
}

qint64 ArchiveDialog::parseSize(const QString &text) {
    static const QRegularExpression size(QStringLiteral("^\\s*(\\d+(?:[.,]\\d+)?)\\s*([kmg]?)b?\\b"),
                                         QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch m = size.match(text);
    if (!m.hasMatch())
        return 0;
    const double number = QString(m.captured(1)).replace(',', '.').toDouble();
    const QString unit = m.captured(2).toLower();
    const double scale = unit == QLatin1String("k") ? 1024.0 : unit == QLatin1String("g") ? 1024.0 * 1024 * 1024
                                                                                          : 1024.0 * 1024;
    const auto bytes = qint64(number * scale);
    return bytes >= 64 * 1024 ? bytes : 0;
}

QString ArchiveDialog::sizeText(qint64 bytes) {
    const qint64 mb = 1024 * 1024;
    if (bytes % (1024 * mb) == 0)
        return tr("%1 GB").arg(bytes / (1024 * mb));
    if (bytes % mb == 0)
        return tr("%1 MB").arg(bytes / mb);
    return tr("%1 KB").arg(bytes / 1024);
}

ArchiveOptions ArchiveDialog::load(QSettings &settings) {
    ArchiveOptions o;
    settings.beginGroup(QStringLiteral("createArchive"));
    o.format = Archives::formatFromId(settings.value(QStringLiteral("format"), QStringLiteral("zip")).toString());
    o.level = qBound(0, settings.value(QStringLiteral("level"), 5).toInt(), 9);
    o.eachItem = settings.value(QStringLiteral("eachItem"), false).toBool();
    o.fullPaths = settings.value(QStringLiteral("fullPaths"), false).toBool();
    o.withoutSingleFolder = settings.value(QStringLiteral("withoutSingleFolder"), false).toBool();
    o.dateAsNewest = settings.value(QStringLiteral("dateAsNewest"), false).toBool();
    o.hideNames = settings.value(QStringLiteral("hideNames"), false).toBool();
    o.splitBytes = qMax<qint64>(0, settings.value(QStringLiteral("splitBytes"), 0).toLongLong());
    settings.endGroup();
    return o;
}

void ArchiveDialog::save(QSettings &settings, const ArchiveOptions &o) {
    settings.beginGroup(QStringLiteral("createArchive"));
    settings.setValue(QStringLiteral("format"), Archives::idOf(o.format));
    settings.setValue(QStringLiteral("level"), o.level);
    settings.setValue(QStringLiteral("eachItem"), o.eachItem);
    settings.setValue(QStringLiteral("fullPaths"), o.fullPaths);
    settings.setValue(QStringLiteral("withoutSingleFolder"), o.withoutSingleFolder);
    settings.setValue(QStringLiteral("dateAsNewest"), o.dateAsNewest);
    settings.setValue(QStringLiteral("hideNames"), o.hideNames);
    settings.setValue(QStringLiteral("splitBytes"), o.splitBytes);
    settings.endGroup();
}
