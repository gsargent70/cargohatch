#include "syncpanel.h"

#include "filemodel.h"
#include "folderpicker.h"
#include "pathcompleter.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QEvent>
#include <QFileIconProvider>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QPushButton>
#include <QSettings>
#include <QSplitter>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

constexpr int IndexRole = Qt::UserRole;

QString shortPath(const QString &path) {
    const QString home = QDir::homePath();
    if (path == home)
        return QStringLiteral("~");
    if (path.startsWith(home + '/'))
        return '~' + path.mid(home.size());
    return path;
}

QString expandPath(QString path) {
    path = path.trimmed();
    if (path == QLatin1String("~"))
        return QDir::homePath();
    if (path.startsWith(QLatin1String("~/")))
        path = QDir::homePath() + path.mid(1);
    return path.isEmpty() ? path : QDir::cleanPath(path);
}

QString actionId(SyncItem::Action action) {
    switch (action) {
    case SyncItem::Action::CopyRight:
        return QStringLiteral("copy right");
    case SyncItem::Action::CopyLeft:
        return QStringLiteral("copy left");
    case SyncItem::Action::DeleteLeft:
        return QStringLiteral("delete left");
    case SyncItem::Action::DeleteRight:
        return QStringLiteral("delete right");
    case SyncItem::Action::Conflict:
        break;
    }
    return QStringLiteral("conflict");
}

} // namespace

SyncPanel::SyncPanel(QSettings *settings, QWidget *parent)
    : QWidget(parent), m_settings(settings), m_sync(new Sync(this)), m_leftLabel(new QLabel(this)),
      m_rightLabel(new QLabel(this)), m_directionLabel(new QLabel(this)), m_excludeLabel(new QLabel(this)),
      m_left(new QLineEdit(this)), m_right(new QLineEdit(this)), m_exclude(new QLineEdit(this)),
      m_browseLeft(new QPushButton(this)), m_browseRight(new QPushButton(this)), m_swap(new QPushButton(this)),
      m_compareButton(new QPushButton(this)), m_syncButton(new QPushButton(this)), m_direction(new QComboBox(this)),
      m_byContents(new QCheckBox(this)), m_subfolders(new QCheckBox(this)), m_hidden(new QCheckBox(this)),
      m_deleteExtras(new QCheckBox(this)), m_ignoreHour(new QCheckBox(this)), m_results(new QTreeWidget(this)),
      m_status(new QLabel(this)), m_statusTimer(new QTimer(this)) {
    setObjectName("syncPanel");
    m_left->setObjectName("syncLeft");
    m_right->setObjectName("syncRight");
    new PathCompleter(m_left);
    new PathCompleter(m_right);
    for (int i = 0; i < 3; ++i)
        m_direction->addItem(QString());
    for (QPushButton *b : {m_browseLeft, m_browseRight, m_swap, m_compareButton, m_syncButton})
        b->setAutoDefault(false);

    auto *form = new QWidget(this);
    auto *grid = new QGridLayout(form);
    grid->setContentsMargins(6, 4, 6, 4);
    grid->setVerticalSpacing(4);
    int row = 0;
    grid->addWidget(m_leftLabel, row, 0);
    auto *leftRow = new QHBoxLayout;
    leftRow->addWidget(m_left, 1);
    leftRow->addWidget(m_browseLeft);
    grid->addLayout(leftRow, row++, 1);
    grid->addWidget(m_rightLabel, row, 0);
    auto *rightRow = new QHBoxLayout;
    rightRow->addWidget(m_right, 1);
    rightRow->addWidget(m_browseRight);
    grid->addLayout(rightRow, row++, 1);
    grid->addWidget(m_directionLabel, row, 0);
    auto *directionRow = new QHBoxLayout;
    directionRow->addWidget(m_direction, 1);
    directionRow->addWidget(m_swap);
    grid->addLayout(directionRow, row++, 1);
    auto *options = new QGridLayout;
    options->addWidget(m_byContents, 0, 0);
    options->addWidget(m_subfolders, 0, 1);
    options->addWidget(m_hidden, 0, 2);
    options->addWidget(m_deleteExtras, 1, 0, 1, 2);
    options->addWidget(m_ignoreHour, 2, 0, 1, 3);
    options->setColumnStretch(3, 1);
    grid->addLayout(options, row++, 1);
    grid->addWidget(m_excludeLabel, row, 0);
    grid->addWidget(m_exclude, row++, 1);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);
    buttons->addWidget(m_compareButton);
    buttons->addWidget(m_syncButton);
    grid->addLayout(buttons, row++, 1);
    grid->setRowStretch(row, 1);

    m_results->setObjectName("syncResults");
    m_results->setColumnCount(4);
    m_results->setRootIsDecorated(false);
    m_results->setUniformRowHeights(true);
    m_results->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_results->setContextMenuPolicy(Qt::CustomContextMenu);
    const int ch = fontMetrics().averageCharWidth();
    m_results->header()->resizeSection(0, ch * 30);
    m_results->header()->resizeSection(1, ch * 22);
    m_results->header()->resizeSection(2, ch * 26);

    auto *right = new QWidget(this);
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 4, 6, 4);
    rightLayout->addWidget(m_results, 1);
    rightLayout->addWidget(m_status);
    m_status->setWordWrap(true);

    auto *split = new QSplitter(Qt::Horizontal, this);
    split->addWidget(form);
    split->addWidget(right);
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);
    split->setChildrenCollapsible(false);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(split);

    connect(m_compareButton, &QPushButton::clicked, this, [this] {
        if (isComparing())
            stop();
        else
            compare();
    });
    connect(m_syncButton, &QPushButton::clicked, this, &SyncPanel::synchronise);
    connect(m_browseLeft, &QPushButton::clicked, this, [this] { browse(m_left); });
    connect(m_browseRight, &QPushButton::clicked, this, [this] { browse(m_right); });
    connect(m_swap, &QPushButton::clicked, this, [this] {
        const QString l = m_left->text();
        m_left->setText(m_right->text());
        m_right->setText(l);
    });
    for (QLineEdit *edit : {m_left, m_right, m_exclude})
        connect(edit, &QLineEdit::returnPressed, this, [this] { compare(); });
    // Extras only make sense when one side is the copy of the other.
    connect(m_direction, &QComboBox::currentIndexChanged, this, [this](int index) {
        m_deleteExtras->setEnabled(index != int(SyncQuery::Direction::BothWays));
    });
    connect(m_results, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *, int column) {
        if (column == 0)
            updateStatus();
    });
    connect(m_results, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *row) {
        const SyncItem &item = m_items.at(row->data(0, IndexRole).toInt());
        emit revealRequested((item.left.exists ? m_compared.left : m_compared.right) + '/' + item.path);
    });
    connect(m_results, &QTreeWidget::customContextMenuRequested, this, &SyncPanel::showMenu);
    connect(m_sync, &Sync::finished, this, [this](const QList<SyncItem> &items, int same, bool stopped) {
        m_stopped = stopped;
        m_statusTimer->stop();
        m_compareButton->setText(tr("Compare"));
        if (!stopped)
            show(items, same);
        updateStatus();
        emit comparisonFinished();
    });
    m_statusTimer->setInterval(250);
    connect(m_statusTimer, &QTimer::timeout, this, &SyncPanel::updateStatus);

    retranslate();
    if (m_settings) {
        m_settings->beginGroup("sync/last");
        setQuery(SyncQuery::load(*m_settings));
        m_settings->endGroup();
    } else {
        setQuery({});
    }
    updateStatus();
}

void SyncPanel::retranslate() {
    m_leftLabel->setText(tr("&Left:"));
    m_leftLabel->setBuddy(m_left);
    m_rightLabel->setText(tr("&Right:"));
    m_rightLabel->setBuddy(m_right);
    m_directionLabel->setText(tr("Copy:"));
    m_direction->setItemText(0, tr("Left to right →"));
    m_direction->setItemText(1, tr("Right to left ←"));
    m_direction->setItemText(2, tr("Both ways ↔"));
    m_direction->setToolTip(tr("Both ways, each side gets what's new or newer on the other"));
    m_swap->setText(tr("Swap"));
    m_browseLeft->setText(tr("Browse…"));
    m_browseRight->setText(tr("Browse…"));
    m_byContents->setText(tr("Compare contents"));
    m_byContents->setToolTip(tr("Reads files of the same size to see whether they differ, rather than going by "
                                "their dates"));
    m_subfolders->setText(tr("Subfolders"));
    m_hidden->setText(tr("Hidden items"));
    m_deleteExtras->setText(tr("Trash what the other side hasn't"));
    m_deleteExtras->setToolTip(tr("One way only: what's in the folder copied to, and not in the other, goes to "
                                  "the trash"));
    m_ignoreHour->setText(tr("Dates an hour apart are the same"));
    m_ignoreHour->setToolTip(tr("Some drives, such as memory cards, keep local time, which summer time moves"));
    m_excludeLabel->setText(tr("Leave &out:"));
    m_excludeLabel->setBuddy(m_exclude);
    m_exclude->setPlaceholderText(tr("Names to skip, like .git; *.tmp"));
    m_compareButton->setText(isComparing() ? tr("Stop") : tr("Compare"));
    m_syncButton->setText(tr("Synchronise"));
    m_results->setHeaderLabels({tr("Item"), tr("Action"), tr("Left"), tr("Right")});
    for (int i = 0; i < m_results->topLevelItemCount(); ++i)
        updateRow(m_results->topLevelItem(i));
    updateStatus();
}

void SyncPanel::changeEvent(QEvent *event) {
    if (event->type() == QEvent::LanguageChange)
        retranslate();
    QWidget::changeEvent(event);
}

SyncQuery SyncPanel::query() const {
    SyncQuery q;
    q.left = expandPath(m_left->text());
    q.right = expandPath(m_right->text());
    q.direction = SyncQuery::Direction(m_direction->currentIndex());
    q.byContents = m_byContents->isChecked();
    q.subfolders = m_subfolders->isChecked();
    q.hidden = m_hidden->isChecked();
    q.deleteExtras = m_deleteExtras->isChecked() && q.direction != SyncQuery::Direction::BothWays;
    q.ignoreHour = m_ignoreHour->isChecked();
    q.exclude = m_exclude->text().trimmed();
    return q;
}

void SyncPanel::setQuery(const SyncQuery &q) {
    setFolders(q.left, q.right);
    m_direction->setCurrentIndex(int(q.direction));
    m_byContents->setChecked(q.byContents);
    m_subfolders->setChecked(q.subfolders);
    m_hidden->setChecked(q.hidden);
    m_deleteExtras->setChecked(q.deleteExtras);
    m_deleteExtras->setEnabled(q.direction != SyncQuery::Direction::BothWays);
    m_ignoreHour->setChecked(q.ignoreHour);
    m_exclude->setText(q.exclude);
}

void SyncPanel::setFolders(const QString &left, const QString &right) {
    m_left->setText(left.isEmpty() ? QString() : shortPath(left));
    m_right->setText(right.isEmpty() ? QString() : shortPath(right));
}

void SyncPanel::focusFolders() {
    m_left->setFocus();
}

void SyncPanel::browse(QLineEdit *edit) {
    PortalFolderPicker portal;
    FolderPicker *picker = m_picker ? m_picker : &portal;
    QString error;
    const QString start = expandPath(edit->text());
    const QString chosen = picker->pickFolder(window(), tr("Choose a Folder"), start.isEmpty() ? QDir::homePath() : start,
                                              &error);
    if (!error.isEmpty()) {
        m_error = error;
        updateStatus();
        m_error.clear();
    } else if (!chosen.isEmpty()) {
        edit->setText(shortPath(chosen));
    }
}

bool SyncPanel::compare() {
    const SyncQuery q = query();
    m_error = q.error();
    if (!m_error.isEmpty()) {
        updateStatus();
        return false;
    }
    if (m_settings) {
        m_settings->beginGroup("sync/last");
        q.save(*m_settings);
        m_settings->endGroup();
    }
    m_compared = q;
    m_results->clear();
    m_items.clear();
    m_comparedOnce = true;
    m_stopped = false;
    m_sync->start(q);
    m_compareButton->setText(tr("Stop"));
    m_statusTimer->start();
    updateStatus();
    return true;
}

void SyncPanel::stop() {
    m_sync->stop();
}

void SyncPanel::show(const QList<SyncItem> &items, int same) {
    m_items = items;
    m_same = same;
    m_results->clear();
    const QIcon folder = QFileIconProvider().icon(QFileIconProvider::Folder);
    const QIcon file = QFileIconProvider().icon(QFileIconProvider::File);
    QList<QTreeWidgetItem *> rows;
    for (int i = 0; i < m_items.size(); ++i) {
        const SyncItem &item = m_items.at(i);
        auto *row = new QTreeWidgetItem;
        row->setData(0, IndexRole, i);
        row->setText(0, item.isDir ? item.path + '/' : item.path);
        row->setIcon(0, item.isDir ? folder : file);
        row->setToolTip(0, item.path);
        row->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
        // A conflict is left alone until the user says what to do.
        row->setCheckState(0, item.action == SyncItem::Action::Conflict ? Qt::Unchecked : Qt::Checked);
        rows << row;
    }
    m_results->blockSignals(true);
    m_results->addTopLevelItems(rows);
    for (QTreeWidgetItem *row : std::as_const(rows))
        updateRow(row);
    m_results->blockSignals(false);
}

QString SyncPanel::actionText(const SyncItem &item) const {
    switch (item.action) {
    case SyncItem::Action::CopyRight:
        return item.right.exists ? tr("Replace on the right →") : tr("Copy to the right →");
    case SyncItem::Action::CopyLeft:
        return item.left.exists ? tr("← Replace on the left") : tr("← Copy to the left");
    case SyncItem::Action::DeleteLeft:
        return tr("Trash on the left");
    case SyncItem::Action::DeleteRight:
        return tr("Trash on the right");
    case SyncItem::Action::Conflict:
        break;
    }
    return tr("Conflict: %1").arg(item.why);
}

QString SyncPanel::sideText(const SyncItem::Side &side) const {
    if (!side.exists)
        return QStringLiteral("—");
    if (side.isDir)
        return tr("Folder");
    return FileModel::sizeText(side.size) + QStringLiteral(" · ") +
           QLocale().toString(side.modified.toLocalTime(), QLocale::ShortFormat);
}

void SyncPanel::updateRow(QTreeWidgetItem *row) {
    const SyncItem &item = m_items.at(row->data(0, IndexRole).toInt());
    row->setText(1, actionText(item));
    row->setText(2, sideText(item.left));
    row->setText(3, sideText(item.right));
}

QStringList SyncPanel::listed() const {
    QStringList list;
    for (int i = 0; i < m_results->topLevelItemCount(); ++i) {
        const QTreeWidgetItem *row = m_results->topLevelItem(i);
        const SyncItem &item = m_items.at(row->data(0, IndexRole).toInt());
        list << item.path + ": " + actionId(item.action) + (row->checkState(0) == Qt::Checked ? "" : " (off)");
    }
    return list;
}

bool SyncPanel::setAction(const QString &path, SyncItem::Action action) {
    for (int i = 0; i < m_results->topLevelItemCount(); ++i) {
        QTreeWidgetItem *row = m_results->topLevelItem(i);
        SyncItem &item = m_items[row->data(0, IndexRole).toInt()];
        if (item.path != path)
            continue;
        // Only what the side has can be copied or trashed from it.
        const bool can = (action == SyncItem::Action::CopyRight || action == SyncItem::Action::DeleteLeft)
                             ? item.left.exists
                         : (action == SyncItem::Action::CopyLeft || action == SyncItem::Action::DeleteRight)
                             ? item.right.exists
                             : true;
        if (!can || (item.left.exists && item.right.exists && item.left.isDir != item.right.isDir &&
                     action != SyncItem::Action::Conflict))
            return false;
        item.action = action;
        m_results->blockSignals(true);
        updateRow(row);
        row->setCheckState(0, action == SyncItem::Action::Conflict ? Qt::Unchecked : Qt::Checked);
        m_results->blockSignals(false);
        updateStatus();
        return true;
    }
    return false;
}

void SyncPanel::setIncluded(const QString &path, bool included) {
    for (int i = 0; i < m_results->topLevelItemCount(); ++i) {
        QTreeWidgetItem *row = m_results->topLevelItem(i);
        if (m_items.at(row->data(0, IndexRole).toInt()).path == path)
            row->setCheckState(0, included ? Qt::Checked : Qt::Unchecked);
    }
}

SyncPanel::Plan SyncPanel::plan() const {
    Plan plan;
    for (int i = 0; i < m_results->topLevelItemCount(); ++i) {
        const QTreeWidgetItem *row = m_results->topLevelItem(i);
        if (row->checkState(0) != Qt::Checked)
            continue;
        const SyncItem &item = m_items.at(row->data(0, IndexRole).toInt());
        const QString left = m_compared.left + '/' + item.path;
        const QString right = m_compared.right + '/' + item.path;
        auto folderOf = [](const QString &path) { return QFileInfo(path).path(); };
        switch (item.action) {
        case SyncItem::Action::CopyRight:
            plan.sources << left;
            plan.targets << folderOf(right);
            break;
        case SyncItem::Action::CopyLeft:
            plan.sources << right;
            plan.targets << folderOf(left);
            break;
        case SyncItem::Action::DeleteLeft:
            plan.trash << left;
            break;
        case SyncItem::Action::DeleteRight:
            plan.trash << right;
            break;
        case SyncItem::Action::Conflict:
            break;
        }
    }
    return plan;
}

bool SyncPanel::synchronise() {
    if (m_syncing || isComparing())
        return false;
    const Plan p = plan();
    if (!m_comparedOnce || p.isEmpty()) {
        m_error = m_comparedOnce ? tr("Nothing is ticked to do.") : tr("Compare the folders first.");
        updateStatus();
        m_error.clear();
        return false;
    }
    // What was compared is what's done, whatever the fields say now.
    m_syncing = true;
    m_syncButton->setEnabled(false);
    m_compareButton->setEnabled(false);
    updateStatus();
    emit syncRequested(p);
    return true;
}

void SyncPanel::synchronised(const QStringList &errors) {
    m_syncing = false;
    m_syncButton->setEnabled(true);
    m_compareButton->setEnabled(true);
    // Compared again, so what's left to do shows.
    setQuery(m_compared);
    compare();
    if (!errors.isEmpty())
        m_error = tr("Not everything could be done: %1").arg(errors.first());
}

QString SyncPanel::statusText() const {
    return m_status->text();
}

void SyncPanel::updateStatus() {
    QString text;
    if (!m_error.isEmpty()) {
        text = m_error;
    } else if (m_syncing) {
        text = tr("Synchronising…");
    } else if (isComparing()) {
        text = m_sync->progress();
    } else if (!m_comparedOnce) {
        text = tr("Choose two folders and which way to copy, then press Compare to see what would be done.");
    } else if (m_stopped) {
        text = tr("Stopped.");
    } else if (m_items.isEmpty()) {
        text = tr("The folders are in line: %n files the same.", nullptr, m_same);
    } else {
        int right = 0, left = 0, trash = 0, conflicts = 0, off = 0;
        for (int i = 0; i < m_results->topLevelItemCount(); ++i) {
            const QTreeWidgetItem *row = m_results->topLevelItem(i);
            const SyncItem &item = m_items.at(row->data(0, IndexRole).toInt());
            if (item.action == SyncItem::Action::Conflict)
                ++conflicts;
            else if (row->checkState(0) != Qt::Checked)
                ++off;
            else if (item.action == SyncItem::Action::CopyRight)
                ++right;
            else if (item.action == SyncItem::Action::CopyLeft)
                ++left;
            else
                ++trash;
        }
        QStringList parts;
        if (right)
            parts << tr("%n to copy right", nullptr, right);
        if (left)
            parts << tr("%n to copy left", nullptr, left);
        if (trash)
            parts << tr("%n to trash", nullptr, trash);
        if (conflicts)
            parts << tr("%n conflicts, left alone unless you choose", nullptr, conflicts);
        if (off)
            parts << tr("%n unticked", nullptr, off);
        if (m_same)
            parts << tr("%n files the same", nullptr, m_same);
        text = parts.join(QStringLiteral(", ")) + '.';
    }
    m_status->setText(text);
    m_syncButton->setEnabled(!m_syncing && !isComparing() && !plan().isEmpty());
}

void SyncPanel::showMenu(const QPoint &position) {
    QTreeWidgetItem *row = m_results->itemAt(position);
    if (!row)
        return;
    QList<QTreeWidgetItem *> rows = m_results->selectedItems();
    if (!rows.contains(row))
        rows = {row};
    QStringList paths;
    for (QTreeWidgetItem *r : std::as_const(rows))
        paths << m_items.at(r->data(0, IndexRole).toInt()).path;
    const SyncItem &item = m_items.at(row->data(0, IndexRole).toInt());
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    auto offer = [&](const QString &text, SyncItem::Action action) {
        menu->addAction(text, this, [this, paths, action] {
            for (const QString &path : paths)
                setAction(path, action);
        });
    };
    offer(tr("Copy to the Right"), SyncItem::Action::CopyRight);
    offer(tr("Copy to the Left"), SyncItem::Action::CopyLeft);
    offer(tr("Trash on the Left"), SyncItem::Action::DeleteLeft);
    offer(tr("Trash on the Right"), SyncItem::Action::DeleteRight);
    menu->addAction(tr("Leave Alone"), this, [this, paths] {
        for (const QString &path : paths)
            setIncluded(path, false);
    });
    menu->addSeparator();
    if (item.left.exists)
        menu->addAction(tr("Show the Left One"), this,
                        [this, item] { emit revealRequested(m_compared.left + '/' + item.path); });
    if (item.right.exists)
        menu->addAction(tr("Show the Right One"), this,
                        [this, item] { emit revealRequested(m_compared.right + '/' + item.path); });
    menu->popup(m_results->viewport()->mapToGlobal(position));
}
