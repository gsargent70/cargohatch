#include "typesummary.h"

#include "fileclipboard.h"
#include "filefilter.h"
#include "filemodel.h"
#include "foldersize.h"

#include <QDialogButtonBox>
#include <QFileInfo>
#include <QHash>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMimeDatabase>
#include <QMutex>
#include <QPushButton>
#include <QThreadPool>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <map>

namespace {

enum { Type, Files, Size, Share, ColumnCount };
// The number a cell sorts by.
constexpr int SortRole = Qt::UserRole;

struct Amount {
    qint64 files = 0;
    qint64 bytes = 0;
};

class Row : public QTreeWidgetItem {
public:
    using QTreeWidgetItem::QTreeWidgetItem;
    bool operator<(const QTreeWidgetItem &other) const override {
        const int column = treeWidget() ? treeWidget()->sortColumn() : int(Type);
        if (column != Type) {
            const qint64 a = data(column, SortRole).toLongLong(), b = other.data(column, SortRole).toLongLong();
            if (a != b)
                return a < b;
        }
        return QString::localeAwareCompare(text(Type), other.text(Type)) < 0;
    }
    void setAmount(const Amount &amount, qint64 allBytes) {
        setText(Files, QLocale().toString(amount.files));
        setData(Files, SortRole, amount.files);
        setText(Size, FileModel::sizeText(amount.bytes));
        setData(Size, SortRole, amount.bytes);
        if (allBytes > 0)
            setText(Share, QLocale().toString(100.0 * double(amount.bytes) / double(allBytes), 'f', 1) + QLocale().percent());
        setData(Share, SortRole, amount.bytes);
        for (int column = Files; column < ColumnCount; ++column)
            setTextAlignment(column, Qt::AlignRight | Qt::AlignVCenter);
    }
};

} // namespace

struct TypeSummaryDialog::Tally {
    FolderSize::Count count;
    QMutex mutex;
    // By extension.
    QHash<QString, Amount> types;
};

TypeSummaryDialog::TypeSummaryDialog(const QStringList &paths, QWidget *parent)
    : QDialog(parent), m_tally(std::make_shared<Tally>()), m_total(new QLabel(this)), m_list(new QTreeWidget(this)),
      m_copy(new QPushButton(tr("Copy"), this)) {
    setAttribute(Qt::WA_DeleteOnClose);
    setObjectName(QStringLiteral("typeSummary"));
    setWindowTitle(paths.size() == 1 ? tr("File Types in %1").arg(QFileInfo(paths.first()).fileName()) : tr("File Types"));
    auto *layout = new QVBoxLayout(this);
    layout->setSizeConstraint(QLayout::SetFixedSize); // see ChooseFolderDialog
    m_total->setTextFormat(Qt::PlainText);
    layout->addWidget(m_total);

    m_list->setColumnCount(ColumnCount);
    m_list->setHeaderLabels({tr("Type"), tr("Files"), tr("Size"), tr("Share")});
    for (int column = Files; column < ColumnCount; ++column)
        m_list->headerItem()->setTextAlignment(column, Qt::AlignRight | Qt::AlignVCenter);
    m_list->setUniformRowHeights(true);
    m_list->header()->setStretchLastSection(false);
    m_list->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_list->header()->setSectionResizeMode(Type, QHeaderView::Stretch);
    m_list->setFixedSize(fontMetrics().averageCharWidth() * 84, (fontMetrics().lineSpacing() + 6) * 17);
    m_list->sortByColumn(Size, Qt::DescendingOrder);
    layout->addWidget(m_list);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    buttons->addButton(m_copy, QDialogButtonBox::ActionRole);
    m_copy->setEnabled(false);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_copy, &QPushButton::clicked, this, [this] { FileClipboard::instance()->setText(copyText()); });
    layout->addWidget(buttons);

    m_poll.setInterval(150);
    connect(&m_poll, &QTimer::timeout, this, &TypeSummaryDialog::showCount);
    m_poll.start();
    showCount();
    QThreadPool::globalInstance()->start([tally = m_tally, paths] {
        FolderSize::add(paths, tally->count, [&tally](const QString &name, qint64 bytes) {
            const QMutexLocker lock(&tally->mutex);
            Amount &amount = tally->types[extensionOf(name)];
            ++amount.files;
            amount.bytes += bytes;
        });
    });
}

TypeSummaryDialog::~TypeSummaryDialog() {
    // The count keeps its own reference, so it can finish on its own.
    m_tally->count.cancel = true;
}

QString TypeSummaryDialog::extensionOf(const QString &name) {
    const qsizetype dot = name.lastIndexOf('.');
    if (dot <= 0)
        return {};
    const QString extension = name.mid(dot + 1).toLower();
    return extension.size() > 16 || extension.contains(' ') ? QString() : extension;
}

QString TypeSummaryDialog::total() const {
    return m_total->text();
}

void TypeSummaryDialog::showCount() {
    const FolderSize::Count &count = m_tally->count;
    const bool done = count.done;
    const QString size = FileModel::sizeText(count.bytes);
    QString text = tr("%n files", "", int(count.files)) + tr(", ") + (done ? size : tr("%1 so far…").arg(size));
    if (count.unreadable)
        text += '\n' + tr("%n folders couldn't be read, so there's more", "", int(count.unreadable));
    m_total->setText(text);
    if (!done)
        return;
    m_poll.stop();
    fill();
    m_copy->setEnabled(m_list->topLevelItemCount() > 0);
    emit counted();
}

void TypeSummaryDialog::fill() {
    const QMutexLocker lock(&m_tally->mutex);
    const QMimeDatabase mimes;
    const qint64 all = m_tally->count.bytes;
    struct Kind {
        Amount amount;
        QList<QTreeWidgetItem *> rows;
    };
    std::map<QString, Kind> kinds;
    for (auto it = m_tally->types.cbegin(); it != m_tally->types.cend(); ++it) {
        const QMimeType mime = mimes.mimeTypeForFile("x." + it.key(), QMimeDatabase::MatchExtension);
        const bool known = !it.key().isEmpty() && !mime.isDefault();
        QString id;
        if (known)
            for (const QString &candidate : FileTypes::ids())
                if (id.isEmpty() && FileTypes::matches(candidate, mime.name()))
                    id = candidate;
        auto *row = new Row;
        row->setText(Type, it.key().isEmpty() ? tr("No extension")
                           : known            ? QStringLiteral("%1 (.%2)").arg(mime.comment(), it.key())
                                              : '.' + it.key());
        row->setAmount(it.value(), all);
        Kind &kind = kinds[id];
        kind.amount.files += it->files;
        kind.amount.bytes += it->bytes;
        kind.rows << row;
    }
    for (const auto &[id, kind] : kinds) {
        auto *top = new Row(m_list);
        top->setText(Type, id.isEmpty() ? tr("Other") : FileTypes::title(id));
        top->setAmount(kind.amount, all);
        top->addChildren(kind.rows);
    }
    // Set now, as rows are only put in order once they're in the list.
    m_list->setSortingEnabled(true);
    // A short list is shown whole.
    if (m_tally->types.size() + qsizetype(kinds.size()) <= 15)
        m_list->expandAll();
}

QString TypeSummaryDialog::copyText() const {
    QString text = QStringList{tr("Kind"), tr("Type"), tr("Files"), tr("Bytes")}.join('\t') + '\n';
    for (int i = 0; i < m_list->topLevelItemCount(); ++i) {
        const QTreeWidgetItem *kind = m_list->topLevelItem(i);
        for (int j = 0; j < kind->childCount(); ++j) {
            const QTreeWidgetItem *row = kind->child(j);
            text += QStringList{kind->text(Type), row->text(Type), row->data(Files, SortRole).toString(),
                                row->data(Size, SortRole).toString()}
                        .join('\t') +
                    '\n';
        }
    }
    return text;
}
