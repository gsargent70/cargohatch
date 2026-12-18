#include "trashdialog.h"

#include "jobs.h"

#include "filemodel.h"

#include <QDialogButtonBox>
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include <QDir>
#include <QFileIconProvider>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QMimeDatabase>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

std::function<bool(const QString &)> s_confirm;

QString shortPath(const QString &path) {
    const QString home = QDir::homePath();
    return path == home ? QStringLiteral("~") : path.startsWith(home + '/') ? '~' + path.mid(home.size()) : path;
}

// Sorts the dates and sizes by their values, not their text.
class Row : public QTreeWidgetItem {
public:
    using QTreeWidgetItem::QTreeWidgetItem;
    bool operator<(const QTreeWidgetItem &other) const override {
        const int column = treeWidget() ? treeWidget()->sortColumn() : 0;
        if (column == 2)
            return data(2, Qt::UserRole).toDateTime() < other.data(2, Qt::UserRole).toDateTime();
        if (column == 3)
            return data(3, Qt::UserRole).toLongLong() < other.data(3, Qt::UserRole).toLongLong();
        return QString::localeAwareCompare(text(column), other.text(column)) < 0;
    }
};

} // namespace

void TrashDialog::setConfirm(std::function<bool(const QString &)> confirm) {
    s_confirm = std::move(confirm);
}

TrashDialog::TrashDialog(QWidget *parent)
    : QDialog(parent), m_list(new QTreeWidget(this)), m_status(new QLabel(this)),
      m_restore(new QPushButton(tr("&Restore"), this)), m_delete(new QPushButton(tr("&Delete Forever"), this)),
      m_empty(new QPushButton(tr("&Empty Trash"), this)) {
    setWindowTitle(tr("Trash"));
    setAttribute(Qt::WA_DeleteOnClose);
    auto *layout = new QVBoxLayout(this);
    layout->setSizeConstraint(QLayout::SetFixedSize); // see ChooseFolderDialog

    m_list->setColumnCount(4);
    m_list->setHeaderLabels({tr("Name"), tr("From"), tr("Deleted"), tr("Size")});
    m_list->setRootIsDecorated(false);
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_list->setSortingEnabled(true);
    m_list->setUniformRowHeights(true);
    const int ch = fontMetrics().averageCharWidth();
    m_list->setColumnWidth(0, ch * 30);
    m_list->setColumnWidth(1, ch * 34);
    m_list->setColumnWidth(2, ch * 18);
    m_list->setFixedSize(ch * 96, fontMetrics().lineSpacing() * 20);
    layout->addWidget(m_list);
    layout->addWidget(m_status);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    buttons->addButton(m_restore, QDialogButtonBox::ActionRole);
    buttons->addButton(m_delete, QDialogButtonBox::ActionRole);
    buttons->addButton(m_empty, QDialogButtonBox::DestructiveRole);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_restore, &QPushButton::clicked, this, [this] { restoreSelected(); });
    connect(m_delete, &QPushButton::clicked, this, [this] { deleteSelected(); });
    connect(m_empty, &QPushButton::clicked, this, [this] { emptyTrash(); });
    connect(m_list, &QTreeWidget::itemSelectionChanged, this, &TrashDialog::updateButtons);
    layout->addWidget(buttons);
    reload();
}

void TrashDialog::reload() {
    m_items = Trash::items();
    m_list->clear();
    const QMimeDatabase mimes;
    QFileIconProvider icons;
    qint64 total = 0;
    for (int i = 0; i < m_items.size(); ++i) {
        const Trash::Item &item = m_items.at(i);
        auto *row = new Row(m_list);
        row->setText(0, item.name());
        row->setIcon(0, item.isDir ? icons.icon(QFileIconProvider::Folder)
                                   : QIcon::fromTheme(mimes.mimeTypeForFile(item.name(), QMimeDatabase::MatchExtension).iconName(),
                                                      icons.icon(QFileIconProvider::File)));
        row->setText(1, shortPath(QFileInfo(item.originalPath).path()));
        row->setToolTip(1, item.originalPath);
        row->setText(2, QLocale().toString(item.deleted, QLocale::ShortFormat));
        row->setData(2, Qt::UserRole, item.deleted);
        row->setText(3, item.size >= 0 ? FileModel::sizeText(item.size) : QString());
        row->setData(3, Qt::UserRole, item.size);
        row->setTextAlignment(3, Qt::AlignRight | Qt::AlignVCenter);
        row->setData(0, Qt::UserRole, i);
        total += qMax<qint64>(0, item.size);
    }
    m_list->sortByColumn(2, Qt::DescendingOrder);
    m_status->setText(m_items.isEmpty() ? tr("The trash is empty.")
                                        : tr("%n items", "", int(m_items.size())) + tr(", ") +
                                              tr("%1 in files").arg(FileModel::sizeText(total)));
    updateButtons();
}

void TrashDialog::updateButtons() {
    const bool any = !m_list->selectedItems().isEmpty();
    m_restore->setEnabled(any);
    m_delete->setEnabled(any);
    m_empty->setEnabled(!m_items.isEmpty());
}

void TrashDialog::select(const QStringList &originalPaths) {
    m_list->clearSelection();
    for (int i = 0; i < m_list->topLevelItemCount(); ++i) {
        QTreeWidgetItem *row = m_list->topLevelItem(i);
        if (originalPaths.contains(m_items.at(row->data(0, Qt::UserRole).toInt()).originalPath))
            row->setSelected(true);
    }
}

QString TrashDialog::status() const {
    return m_status->text();
}

bool TrashDialog::confirm(const QString &question, const QString &action) {
    if (s_confirm)
        return s_confirm(question);
    QMessageBox box(QMessageBox::Warning, windowTitle(), question, QMessageBox::Cancel, this);
    box.setInformativeText(tr("This can't be undone."));
    QPushButton *yes = box.addButton(action, QMessageBox::DestructiveRole);
    box.setDefaultButton(QMessageBox::Cancel);
    box.exec();
    return box.clickedButton() == yes;
}

QStringList TrashDialog::restoreSelected() {
    QStringList back, errors;
    for (QTreeWidgetItem *row : m_list->selectedItems()) {
        QString to, error;
        if (Trash::restore(m_items.at(row->data(0, Qt::UserRole).toInt()), &to, &error))
            back << to;
        else
            errors << error;
    }
    reload();
    if (!errors.isEmpty())
        m_status->setText(errors.size() == 1 ? errors.first()
                                             : tr("%1 (and %n more problems)", "", int(errors.size() - 1)).arg(errors.first()));
    else if (!back.isEmpty())
        m_status->setText(back.size() == 1 ? tr("Put back in %1.").arg(shortPath(QFileInfo(back.first()).path()))
                                               : tr("%n items put back.", "", int(back.size())));
    if (!back.isEmpty())
        emit restored(back);
    return back;
}

bool TrashDialog::deleteSelected(bool ask) {
    const QList<QTreeWidgetItem *> rows = m_list->selectedItems();
    if (rows.isEmpty())
        return false;
    if (ask && !confirm(tr("Delete %n items for good?", "", int(rows.size())), tr("Delete Forever")))
        return false;
    QStringList errors;
    for (QTreeWidgetItem *row : rows) {
        QString error;
        if (!Trash::remove(m_items.at(row->data(0, Qt::UserRole).toInt()), &error))
            errors << error;
    }
    reload();
    if (!errors.isEmpty())
        m_status->setText(errors.first());
    return errors.isEmpty();
}

bool TrashDialog::emptyTrash(bool ask) {
    if (m_items.isEmpty())
        return false;
    if (ask && !confirm(tr("Delete all %n items in the trash for good?", "", int(m_items.size())), tr("Empty Trash")))
        return false;
    // A big trash takes a while; the window says so and waits.
    for (QPushButton *b : {m_restore, m_delete, m_empty})
        b->setEnabled(false);
    m_list->setEnabled(false);
    m_status->setText(tr("Emptying the trash…"));
    auto *watcher = new QFutureWatcher<QStringList>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QStringList errors = watcher->result();
        Jobs::instance()->otherWorkFinished(!errors.isEmpty());
        m_list->setEnabled(true);
        reload();
        if (!errors.isEmpty())
            m_status->setText(errors.size() == 1 ? errors.first()
                                                 : tr("%1 (and %n more problems)", "", int(errors.size() - 1)).arg(errors.first()));
        emit emptied(errors);
    });
    // CFG-08: sleeping or shutting down waits for it.
    Jobs::instance()->otherWorkStarted();
    watcher->setFuture(QtConcurrent::run([] { return Trash::empty(); }));
    return true;
}
