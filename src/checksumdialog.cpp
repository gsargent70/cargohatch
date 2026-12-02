#include "checksumdialog.h"

#include "fileclipboard.h"
#include "filemodel.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QThreadPool>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

Checksums::Algorithm s_last = Checksums::Algorithm::Sha256;

} // namespace

ChecksumDialog::ChecksumDialog(const QStringList &files, QWidget *parent)
    : QDialog(parent), m_files(files), m_algorithm(new QComboBox(this)), m_list(new QTreeWidget(this)),
      m_compare(new QLineEdit(this)), m_result(new QLabel(this)), m_copy(new QPushButton(tr("Copy"), this)) {
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(m_files.size() == 1 ? tr("Checksum of %1").arg(QFileInfo(m_files.first()).fileName())
                                       : tr("Checksums"));
    auto *layout = new QVBoxLayout(this);
    layout->setSizeConstraint(QLayout::SetFixedSize); // see ChooseFolderDialog

    for (int i = 0; i < int(Checksums::Algorithm::Count); ++i)
        m_algorithm->addItem(Checksums::name(Checksums::Algorithm(i)));
    m_algorithm->setCurrentIndex(int(s_last));
    auto *top = new QFormLayout;
    top->addRow(tr("&Kind:"), m_algorithm);
    layout->addLayout(top);

    m_list->setColumnCount(2);
    m_list->setHeaderLabels({tr("File"), tr("Checksum")});
    m_list->setRootIsDecorated(false);
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_list->setFocusPolicy(Qt::NoFocus);
    const QFont fixed = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    const int digits = QFontMetrics(fixed).horizontalAdvance(QString(64, '0'));
    for (const QString &file : std::as_const(m_files)) {
        auto *item = new QTreeWidgetItem(m_list, {QFileInfo(file).fileName(), QString()});
        item->setToolTip(0, file);
        item->setFont(1, fixed);
    }
    m_list->header()->setStretchLastSection(true);
    m_list->setColumnWidth(0, fontMetrics().averageCharWidth() * 28);
    m_list->setFixedWidth(fontMetrics().averageCharWidth() * 30 + digits + 24);
    const int rows = qBound(1, int(m_files.size()), 10);
    m_list->setFixedHeight(m_list->header()->sizeHint().height() + rows * (fontMetrics().lineSpacing() + 8) + 6);
    layout->addWidget(m_list);

    m_compare->setPlaceholderText(tr("Paste a checksum to compare with"));
    m_compare->setClearButtonEnabled(true);
    auto *compareForm = new QFormLayout;
    compareForm->addRow(tr("Compare &with:"), m_compare);
    layout->addLayout(compareForm);
    m_result->setMinimumHeight(fontMetrics().lineSpacing() + 4);
    layout->addWidget(m_result);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    buttons->addButton(m_copy, QDialogButtonBox::ActionRole);
    m_copy->setEnabled(false);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_copy, &QPushButton::clicked, this, [this] {
        FileClipboard::instance()->setText(copyText());
        m_result->setText(tr("Copied."));
    });
    layout->addWidget(buttons);

    connect(m_algorithm, &QComboBox::currentIndexChanged, this, [this](int index) {
        s_last = Checksums::Algorithm(index);
        start();
    });
    connect(m_compare, &QLineEdit::textChanged, this, [this](const QString &text) {
        // A pasted checksum of another kind switches to that kind.
        const Checksums::Algorithm guessed = Checksums::guess(Checksums::pasted(text));
        if (guessed != Checksums::Algorithm::Count && Checksums::pasted(text).size() !=
                                                         Checksums::ofData({}, algorithm()).size())
            setAlgorithm(guessed);
        compare();
    });
    start();
}

ChecksumDialog::~ChecksumDialog() {
    if (m_cancel)
        *m_cancel = true;
}

Checksums::Algorithm ChecksumDialog::lastAlgorithm() {
    return s_last;
}

void ChecksumDialog::setAlgorithm(Checksums::Algorithm algorithm) {
    m_algorithm->setCurrentIndex(int(algorithm));
}

Checksums::Algorithm ChecksumDialog::algorithm() const {
    return Checksums::Algorithm(m_algorithm->currentIndex());
}

QString ChecksumDialog::checksum(const QString &file) const {
    const int i = m_files.indexOf(file);
    return i >= 0 ? m_sums.value(i) : QString();
}

void ChecksumDialog::compareWith(const QString &text) {
    m_compare->setText(text);
}

QString ChecksumDialog::comparison() const {
    return m_result->text();
}

QString ChecksumDialog::copyText() const {
    if (m_files.size() == 1)
        return m_sums.value(0);
    QStringList lines;
    for (int i = 0; i < m_files.size(); ++i)
        if (!m_sums.value(i).isEmpty())
            lines << m_sums.at(i) + QStringLiteral("  ") + QFileInfo(m_files.at(i)).fileName();
    return lines.join('\n') + '\n';
}

void ChecksumDialog::start() {
    if (m_cancel)
        *m_cancel = true;
    m_cancel = std::make_shared<std::atomic<bool>>(false);
    m_sums = QStringList(m_files.size(), QString());
    m_pending = int(m_files.size());
    m_copy->setEnabled(false);
    for (int i = 0; i < m_list->topLevelItemCount(); ++i) {
        m_list->topLevelItem(i)->setText(1, tr("Waiting…"));
        m_list->topLevelItem(i)->setForeground(1, palette().placeholderText());
    }
    compare();
    QPointer<ChecksumDialog> self = this;
    QThreadPool::globalInstance()->start([self, cancel = m_cancel, files = m_files, algorithm = algorithm()] {
        for (int i = 0; i < files.size(); ++i) {
            if (*cancel)
                return;
            const qint64 size = QFileInfo(files.at(i)).size();
            int shown = -1;
            QString error;
            const QString sum = Checksums::ofFile(files.at(i), algorithm, &error, cancel.get(), [&](qint64 done) {
                const int percent = size > 0 ? int(done * 100 / size) : 100;
                if (percent == shown)
                    return;
                shown = percent;
                QMetaObject::invokeMethod(qApp, [self, cancel, i, percent] {
                    if (self && !*cancel && self->m_sums.value(i).isEmpty())
                        self->m_list->topLevelItem(i)->setText(1, tr("Reading… %1%").arg(percent));
                }, Qt::QueuedConnection);
            });
            if (*cancel)
                return;
            QMetaObject::invokeMethod(qApp, [self, cancel, i, sum, error] {
                if (!self || *cancel)
                    return;
                QTreeWidgetItem *item = self->m_list->topLevelItem(i);
                self->m_sums[i] = sum;
                item->setText(1, sum.isEmpty() ? error : sum);
                item->setForeground(1, self->palette().text());
                if (--self->m_pending == 0) {
                    self->m_copy->setEnabled(true);
                    emit self->finished();
                }
                self->compare();
            }, Qt::QueuedConnection);
        }
    });
}

void ChecksumDialog::compare() {
    const QString wanted = Checksums::pasted(m_compare->text());
    for (int i = 0; i < m_list->topLevelItemCount(); ++i) {
        QFont font = m_list->topLevelItem(i)->font(1);
        font.setBold(!wanted.isEmpty() && m_sums.value(i) == wanted);
        m_list->topLevelItem(i)->setFont(1, font);
    }
    if (m_compare->text().trimmed().isEmpty()) {
        m_result->clear();
        return;
    }
    if (wanted.isEmpty()) {
        m_result->setText(tr("That doesn't look like a checksum."));
        return;
    }
    const int match = m_sums.indexOf(wanted);
    if (match >= 0) {
        m_result->setText(tr("✔ Matches %1.").arg(QFileInfo(m_files.at(match)).fileName()));
        return;
    }
    m_result->setText(m_pending > 0 ? tr("Working out the checksums…")
                      : m_files.size() == 1 ? tr("✘ Doesn't match: the file isn't the one the checksum is for.")
                                            : tr("✘ Doesn't match any of these files."));
}
