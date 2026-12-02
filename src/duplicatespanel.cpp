#include "duplicatespanel.h"

#include "folderpicker.h"

#include <QCheckBox>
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
#include <QMimeDatabase>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

constexpr int PathRole = Qt::UserRole;
constexpr int ModifiedRole = Qt::UserRole + 1;
constexpr int SizeRole = Qt::UserRole + 2;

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

bool isIn(const QString &path, const QString &folder) {
    return path.startsWith(folder == QLatin1String("/") ? folder : folder + '/');
}

} // namespace

DuplicatesPanel::DuplicatesPanel(QSettings *settings, QWidget *parent)
    : QWidget(parent), m_settings(settings), m_finder(new Duplicates(this)), m_foldersLabel(new QLabel(this)),
      m_sameLabel(new QLabel(this)), m_excludeLabel(new QLabel(this)), m_smallLabel(new QLabel(this)),
      m_folders(new QLineEdit(this)), m_exclude(new QLineEdit(this)), m_browse(new QPushButton(this)),
      m_findButton(new QPushButton(this)), m_byName(new QCheckBox(this)), m_bySize(new QCheckBox(this)),
      m_byDate(new QCheckBox(this)), m_byContents(new QCheckBox(this)), m_subfolders(new QCheckBox(this)),
      m_hidden(new QCheckBox(this)), m_oneDrive(new QCheckBox(this)), m_linksOnce(new QCheckBox(this)),
      m_empty(new QCheckBox(this)), m_minSize(new QSpinBox(this)), m_results(new QTreeWidget(this)),
      m_mark(new QToolButton(this)), m_delete(new QToolButton(this)), m_status(new QLabel(this)),
      m_statusTimer(new QTimer(this)) {
    setObjectName("duplicatesPanel");
    m_folders->setObjectName("duplicateFolders");
    m_exclude->setObjectName("duplicateExclude");
    m_minSize->setRange(0, 100000000);
    m_browse->setAutoDefault(false);
    m_findButton->setAutoDefault(false);

    auto *form = new QWidget(this);
    auto *grid = new QGridLayout(form);
    grid->setContentsMargins(6, 4, 6, 4);
    grid->setVerticalSpacing(4);
    int row = 0;
    grid->addWidget(m_foldersLabel, row, 0);
    auto *folderRow = new QHBoxLayout;
    folderRow->addWidget(m_folders, 1);
    folderRow->addWidget(m_browse);
    grid->addLayout(folderRow, row++, 1);
    grid->addWidget(m_sameLabel, row, 0);
    auto *same = new QHBoxLayout;
    for (QCheckBox *box : {m_byContents, m_byName, m_bySize, m_byDate})
        same->addWidget(box);
    same->addStretch(1);
    grid->addLayout(same, row++, 1);
    auto *where = new QGridLayout;
    where->addWidget(m_subfolders, 0, 0);
    where->addWidget(m_hidden, 0, 1);
    where->addWidget(m_oneDrive, 0, 2);
    where->addWidget(m_linksOnce, 1, 0, 1, 2);
    where->addWidget(m_empty, 1, 2);
    where->setColumnStretch(3, 1);
    grid->addLayout(where, row++, 1);
    grid->addWidget(m_smallLabel, row, 0);
    auto *small = new QHBoxLayout;
    small->addWidget(m_minSize);
    small->addStretch(1);
    grid->addLayout(small, row++, 1);
    grid->addWidget(m_excludeLabel, row, 0);
    grid->addWidget(m_exclude, row++, 1);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);
    buttons->addWidget(m_findButton);
    grid->addLayout(buttons, row++, 1);
    grid->setRowStretch(row, 1);

    m_results->setObjectName("duplicateResults");
    m_results->setColumnCount(4);
    m_results->setUniformRowHeights(true);
    m_results->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_results->setContextMenuPolicy(Qt::CustomContextMenu);
    const int ch = fontMetrics().averageCharWidth();
    m_results->header()->resizeSection(0, ch * 36);
    m_results->header()->resizeSection(1, ch * 30);
    m_results->header()->resizeSection(2, ch * 11);

    auto *markMenu = new QMenu(this);
    m_mark->setMenu(markMenu);
    m_mark->setPopupMode(QToolButton::InstantPopup);
    auto *deleteMenu = new QMenu(this);
    m_delete->setMenu(deleteMenu);
    m_delete->setPopupMode(QToolButton::InstantPopup);
    connect(markMenu, &QMenu::aboutToShow, this, [this, markMenu] {
        markMenu->clear();
        markMenu->addAction(tr("All but the First"), this, [this] { markAllBut(Keep::First); });
        markMenu->addAction(tr("All but the Newest"), this, [this] { markAllBut(Keep::Newest); });
        markMenu->addAction(tr("All but the Oldest"), this, [this] { markAllBut(Keep::Oldest); });
        markMenu->addSeparator();
        markMenu->addAction(tr("Unmark All"), this, &DuplicatesPanel::unmarkAll);
    });
    connect(deleteMenu, &QMenu::aboutToShow, this, [this, deleteMenu] {
        deleteMenu->clear();
        const bool any = !marked().isEmpty();
        deleteMenu->addAction(tr("Move Marked to Trash"), this, [this] { deleteMarked(false); })->setEnabled(any);
        deleteMenu->addAction(tr("Delete Marked Permanently…"), this, [this] { deleteMarked(true); })->setEnabled(any);
    });

    auto *right = new QWidget(this);
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 4, 6, 4);
    rightLayout->addWidget(m_results, 1);
    auto *bottom = new QHBoxLayout;
    bottom->addWidget(m_status, 1);
    bottom->addWidget(m_mark);
    bottom->addWidget(m_delete);
    rightLayout->addLayout(bottom);

    auto *split = new QSplitter(Qt::Horizontal, this);
    split->addWidget(form);
    split->addWidget(right);
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);
    split->setChildrenCollapsible(false);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(split);

    connect(m_findButton, &QPushButton::clicked, this, [this] {
        if (isSearching())
            stop();
        else
            find();
    });
    connect(m_browse, &QPushButton::clicked, this, &DuplicatesPanel::browse);
    for (QLineEdit *edit : {m_folders, m_exclude})
        connect(edit, &QLineEdit::returnPressed, this, [this] { find(); });
    // Size goes with contents, so it can't be turned off then.
    connect(m_byContents, &QCheckBox::toggled, this, [this](bool on) {
        m_bySize->setEnabled(!on);
        if (on)
            m_bySize->setChecked(true);
    });
    connect(m_results, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
        if (item->parent())
            emit openRequested({pathOf(item)});
    });
    connect(m_results, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *item, int column) {
        if (column == 0 && item->parent())
            updateStatus();
    });
    connect(m_results, &QTreeWidget::customContextMenuRequested, this, &DuplicatesPanel::showMenu);
    connect(m_finder, &Duplicates::finished, this, [this](const QList<DuplicateGroup> &groups, bool stopped) {
        m_stopped = stopped;
        m_statusTimer->stop();
        m_findButton->setText(tr("Find"));
        if (!stopped)
            show(groups);
        updateStatus();
        emit searchFinished();
    });
    m_statusTimer->setInterval(250);
    connect(m_statusTimer, &QTimer::timeout, this, &DuplicatesPanel::updateStatus);

    retranslate();
    if (m_settings) {
        m_settings->beginGroup("duplicates/last");
        setQuery(DuplicateQuery::load(*m_settings));
        m_settings->endGroup();
    } else {
        setQuery({});
    }
    updateStatus();
}

void DuplicatesPanel::retranslate() {
    m_foldersLabel->setText(tr("&Look in:"));
    m_foldersLabel->setBuddy(m_folders);
    m_folders->setPlaceholderText(tr("Folders, separated by ;"));
    m_sameLabel->setText(tr("The same:"));
    m_byContents->setText(tr("Contents"));
    m_byName->setText(tr("Name"));
    m_bySize->setText(tr("Size"));
    m_byDate->setText(tr("Date"));
    m_byDate->setToolTip(tr("Modified at the same second"));
    m_subfolders->setText(tr("Subfolders"));
    m_hidden->setText(tr("Hidden items"));
    m_oneDrive->setText(tr("This drive only"));
    m_linksOnce->setText(tr("Hard links count once"));
    m_linksOnce->setToolTip(tr("Hard links to one file take no more room, so they aren't copies"));
    m_empty->setText(tr("Empty files"));
    m_smallLabel->setText(tr("Leave out &under:"));
    m_smallLabel->setBuddy(m_minSize);
    m_minSize->setSuffix(tr(" KB"));
    m_excludeLabel->setText(tr("Leave &out:"));
    m_excludeLabel->setBuddy(m_exclude);
    m_exclude->setPlaceholderText(tr("Names to skip, like .git; *.tmp"));
    m_browse->setText(tr("Add…"));
    m_browse->setToolTip(tr("Add a folder to look in"));
    m_findButton->setText(isSearching() ? tr("Stop") : tr("Find"));
    m_results->setHeaderLabels({tr("Name"), tr("Folder"), tr("Size"), tr("Modified")});
    m_mark->setText(tr("Mark"));
    m_delete->setText(tr("Delete"));
    for (int i = 0; i < m_results->topLevelItemCount(); ++i)
        updateGroupText(m_results->topLevelItem(i));
    updateStatus();
}

void DuplicatesPanel::changeEvent(QEvent *event) {
    if (event->type() == QEvent::LanguageChange)
        retranslate();
    QWidget::changeEvent(event);
}

DuplicateQuery DuplicatesPanel::query() const {
    DuplicateQuery q;
    for (const QString &part : m_folders->text().split(';', Qt::SkipEmptyParts)) {
        const QString folder = expandPath(part);
        if (!folder.isEmpty() && !q.folders.contains(folder))
            q.folders << folder;
    }
    q.subfolders = m_subfolders->isChecked();
    q.hidden = m_hidden->isChecked();
    q.oneDrive = m_oneDrive->isChecked();
    q.exclude = m_exclude->text().trimmed();
    q.byName = m_byName->isChecked();
    q.byContents = m_byContents->isChecked();
    q.bySize = m_bySize->isChecked() || q.byContents;
    q.byDate = m_byDate->isChecked();
    q.minSize = qMax<qint64>(m_empty->isChecked() ? 0 : 1, qint64(m_minSize->value()) * 1024);
    q.linksOnce = m_linksOnce->isChecked();
    return q;
}

void DuplicatesPanel::setQuery(const DuplicateQuery &q) {
    setFolders(q.folders);
    m_subfolders->setChecked(q.subfolders);
    m_hidden->setChecked(q.hidden);
    m_oneDrive->setChecked(q.oneDrive);
    m_exclude->setText(q.exclude);
    m_byName->setChecked(q.byName);
    m_bySize->setChecked(q.bySize || q.byContents);
    m_byDate->setChecked(q.byDate);
    m_byContents->setChecked(q.byContents);
    m_bySize->setEnabled(!q.byContents);
    m_empty->setChecked(q.minSize == 0);
    m_minSize->setValue(int(q.minSize / 1024));
    m_linksOnce->setChecked(q.linksOnce);
}

void DuplicatesPanel::setFolders(const QStringList &folders) {
    QStringList shown;
    for (const QString &folder : folders)
        shown << shortPath(folder);
    m_folders->setText(shown.join(QStringLiteral("; ")));
}

void DuplicatesPanel::focusFolders() {
    m_folders->setFocus();
}

void DuplicatesPanel::browse() {
    PortalFolderPicker portal;
    FolderPicker *picker = m_picker ? m_picker : &portal;
    QString error;
    const QStringList folders = query().folders;
    const QString chosen =
        picker->pickFolder(window(), tr("Look In"), folders.isEmpty() ? QDir::homePath() : folders.last(), &error);
    if (!error.isEmpty()) {
        m_error = error;
        updateStatus();
        m_error.clear();
    } else if (!chosen.isEmpty()) {
        setFolders(folders + QStringList{chosen});
    }
}

bool DuplicatesPanel::find() {
    const DuplicateQuery q = query();
    m_error = q.error();
    for (const QString &folder : q.folders)
        if (m_error.isEmpty() && !QFileInfo(folder).isDir())
            m_error = tr("There's no folder %1.").arg(shortPath(folder));
    if (!m_error.isEmpty()) {
        updateStatus();
        return false;
    }
    if (m_settings) {
        m_settings->beginGroup("duplicates/last");
        q.save(*m_settings);
        m_settings->endGroup();
    }
    m_results->clear();
    m_root = q.folders.size() == 1 ? q.folders.first() : QString();
    m_searched = true;
    m_stopped = false;
    m_finder->start(q);
    m_findButton->setText(tr("Stop"));
    m_statusTimer->start();
    updateStatus();
    return true;
}

void DuplicatesPanel::stop() {
    m_finder->stop();
}

void DuplicatesPanel::show(const QList<DuplicateGroup> &groups) {
    m_results->clear();
    const QMimeDatabase mimes;
    QHash<QString, QIcon> icons;
    QList<QTreeWidgetItem *> items;
    for (const DuplicateGroup &group : groups) {
        auto *top = new QTreeWidgetItem;
        top->setFlags(Qt::ItemIsEnabled);
        QFont bold = font();
        bold.setBold(true);
        top->setFont(0, bold);
        for (const FindResult &file : group.files) {
            auto *item = new QTreeWidgetItem(top);
            item->setText(0, file.entry.name);
            if (!m_root.isEmpty() && file.folder == m_root)
                item->setText(1, QString());
            else if (!m_root.isEmpty() && isIn(file.folder, m_root))
                item->setText(1, file.folder.mid(m_root.size() + (m_root == QLatin1String("/") ? 0 : 1)));
            else
                item->setText(1, shortPath(file.folder));
            item->setText(2, FileModel::sizeText(file.entry.size));
            item->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
            item->setText(3, QLocale().toString(file.entry.modified, QLocale::ShortFormat));
            item->setData(0, PathRole, file.path());
            item->setData(0, ModifiedRole, file.entry.modified);
            item->setData(0, SizeRole, file.entry.size);
            item->setToolTip(0, file.path());
            item->setToolTip(1, file.path());
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
            item->setCheckState(0, Qt::Unchecked);
            auto it = icons.find(file.entry.mimeName);
            if (it == icons.end()) {
                const QMimeType mime = mimes.mimeTypeForName(file.entry.mimeName);
                QIcon icon = QIcon::fromTheme(mime.iconName(), QIcon::fromTheme(mime.genericIconName()));
                if (icon.isNull())
                    icon = QFileIconProvider().icon(QFileIconProvider::File);
                it = icons.insert(file.entry.mimeName, icon);
            }
            item->setIcon(0, *it);
        }
        items << top;
    }
    m_results->addTopLevelItems(items);
    for (int i = 0; i < m_results->topLevelItemCount(); ++i) {
        updateGroupText(m_results->topLevelItem(i));
        m_results->topLevelItem(i)->setFirstColumnSpanned(true);
        m_results->topLevelItem(i)->setExpanded(true);
    }
}

void DuplicatesPanel::updateGroupText(QTreeWidgetItem *group) {
    const QList<QTreeWidgetItem *> copies = files(group);
    if (copies.isEmpty())
        return;
    const int number = m_results->indexOfTopLevelItem(group) + 1;
    group->setText(0, tr("Group %1: %n copies of %2", nullptr, int(copies.size()))
                          .arg(number)
                          .arg(copies.first()->text(2)));
}

QList<QTreeWidgetItem *> DuplicatesPanel::files(QTreeWidgetItem *group) const {
    QList<QTreeWidgetItem *> list;
    for (int i = 0; i < group->childCount(); ++i)
        list << group->child(i);
    return list;
}

QString DuplicatesPanel::pathOf(const QTreeWidgetItem *item) const {
    return item ? item->data(0, PathRole).toString() : QString();
}

QList<QStringList> DuplicatesPanel::groups() const {
    QList<QStringList> list;
    for (int i = 0; i < m_results->topLevelItemCount(); ++i) {
        QStringList paths;
        for (QTreeWidgetItem *item : files(m_results->topLevelItem(i)))
            paths << pathOf(item);
        list << paths;
    }
    return list;
}

QString DuplicatesPanel::statusText() const {
    return m_status->text();
}

void DuplicatesPanel::updateStatus() {
    QString text;
    if (!m_error.isEmpty()) {
        text = m_error;
    } else if (isSearching()) {
        text = m_finder->progress();
    } else if (!m_searched) {
        text = tr("Choose where to look and what makes files the same, then press Find.");
    } else if (m_stopped) {
        text = tr("Stopped.");
    } else if (m_results->topLevelItemCount() == 0) {
        text = tr("No duplicates found.");
    } else {
        qint64 wasted = 0;
        qint64 freed = 0;
        int count = 0;
        for (int i = 0; i < m_results->topLevelItemCount(); ++i) {
            const QList<QTreeWidgetItem *> copies = files(m_results->topLevelItem(i));
            const qint64 size = copies.first()->data(0, SizeRole).toLongLong();
            wasted += size * (copies.size() - 1);
            for (QTreeWidgetItem *item : copies)
                if (item->checkState(0) == Qt::Checked) {
                    ++count;
                    freed += size;
                }
        }
        text = tr("%n groups, taking %1 more than one copy each would.", nullptr, m_results->topLevelItemCount())
                   .arg(FileModel::sizeText(wasted));
        if (count > 0)
            text += ' ' + tr("%n marked, %1.", nullptr, count).arg(FileModel::sizeText(freed));
    }
    m_status->setText(text);
    m_mark->setEnabled(m_results->topLevelItemCount() > 0);
    m_delete->setEnabled(m_results->topLevelItemCount() > 0);
}

// --- Marking (FIND-08) -----------------------------------------------------

void DuplicatesPanel::markAllBut(Keep keep) {
    m_results->blockSignals(true);
    for (int i = 0; i < m_results->topLevelItemCount(); ++i) {
        const QList<QTreeWidgetItem *> copies = files(m_results->topLevelItem(i));
        QTreeWidgetItem *kept = copies.first();
        for (QTreeWidgetItem *item : copies) {
            const QDateTime date = item->data(0, ModifiedRole).toDateTime();
            const QDateTime best = kept->data(0, ModifiedRole).toDateTime();
            if ((keep == Keep::Newest && date > best) || (keep == Keep::Oldest && date < best))
                kept = item;
        }
        for (QTreeWidgetItem *item : copies)
            item->setCheckState(0, item == kept ? Qt::Unchecked : Qt::Checked);
    }
    m_results->blockSignals(false);
    updateStatus();
}

void DuplicatesPanel::markByFolder(const QString &folder, bool keep) {
    m_results->blockSignals(true);
    for (int i = 0; i < m_results->topLevelItemCount(); ++i) {
        const QList<QTreeWidgetItem *> copies = files(m_results->topLevelItem(i));
        QList<QTreeWidgetItem *> inside, outside;
        for (QTreeWidgetItem *item : copies)
            (isIn(pathOf(item), folder) ? inside : outside) << item;
        if (inside.isEmpty())
            continue;
        // Keeping what's here marks the copies elsewhere; otherwise the
        // copies here go, unless they're all there is.
        const QList<QTreeWidgetItem *> &doomed = keep ? outside : inside;
        const QList<QTreeWidgetItem *> &kept = keep ? inside : outside;
        for (QTreeWidgetItem *item : kept)
            item->setCheckState(0, Qt::Unchecked);
        for (QTreeWidgetItem *item : doomed)
            item->setCheckState(0, Qt::Checked);
        if (kept.isEmpty())
            doomed.first()->setCheckState(0, Qt::Unchecked);
    }
    m_results->blockSignals(false);
    updateStatus();
}

void DuplicatesPanel::unmarkAll() {
    m_results->blockSignals(true);
    for (int i = 0; i < m_results->topLevelItemCount(); ++i)
        for (QTreeWidgetItem *item : files(m_results->topLevelItem(i)))
            item->setCheckState(0, Qt::Unchecked);
    m_results->blockSignals(false);
    updateStatus();
}

void DuplicatesPanel::setMarked(const QString &path, bool marked) {
    for (int i = 0; i < m_results->topLevelItemCount(); ++i)
        for (QTreeWidgetItem *item : files(m_results->topLevelItem(i)))
            if (pathOf(item) == path)
                item->setCheckState(0, marked ? Qt::Checked : Qt::Unchecked);
}

QStringList DuplicatesPanel::marked() const {
    QStringList paths;
    for (int i = 0; i < m_results->topLevelItemCount(); ++i)
        for (QTreeWidgetItem *item : files(m_results->topLevelItem(i)))
            if (item->checkState(0) == Qt::Checked)
                paths << pathOf(item);
    return paths;
}

QStringList DuplicatesPanel::wholeGroupsMarked() const {
    QStringList firsts;
    for (int i = 0; i < m_results->topLevelItemCount(); ++i) {
        const QList<QTreeWidgetItem *> copies = files(m_results->topLevelItem(i));
        if (std::all_of(copies.cbegin(), copies.cend(),
                        [](QTreeWidgetItem *item) { return item->checkState(0) == Qt::Checked; }))
            firsts << pathOf(copies.first());
    }
    return firsts;
}

bool DuplicatesPanel::deleteMarked(bool permanently) {
    const QStringList paths = marked();
    if (paths.isEmpty())
        return false;
    const QStringList whole = wholeGroupsMarked();
    if (!whole.isEmpty()) {
        m_error = tr("Every copy of %1 is marked: unmark the one to keep.").arg(shortPath(whole.first()));
        updateStatus();
        m_error.clear();
        return false;
    }
    emit deleteRequested(paths, permanently);
    return true;
}

void DuplicatesPanel::forget(const QStringList &paths) {
    const QSet<QString> gone(paths.cbegin(), paths.cend());
    for (int i = m_results->topLevelItemCount() - 1; i >= 0; --i) {
        QTreeWidgetItem *group = m_results->topLevelItem(i);
        for (QTreeWidgetItem *item : files(group))
            if (gone.contains(pathOf(item)))
                delete item;
        if (group->childCount() < 2)
            delete group;
    }
    for (int i = 0; i < m_results->topLevelItemCount(); ++i)
        updateGroupText(m_results->topLevelItem(i));
    updateStatus();
}

void DuplicatesPanel::showMenu(const QPoint &position) {
    QTreeWidgetItem *item = m_results->itemAt(position);
    if (!item || !item->parent())
        return;
    const QString path = pathOf(item);
    const QString folder = QFileInfo(path).path();
    QStringList selected;
    for (QTreeWidgetItem *s : m_results->selectedItems())
        if (s->parent())
            selected << pathOf(s);
    if (!selected.contains(path))
        selected = {path};
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->addAction(tr("Open"), this, [this, selected] { emit openRequested(selected); });
    menu->addAction(tr("Show in Folder"), this, [this, path] { emit revealRequested(path); });
    menu->addAction(tr("Copy Full Paths"), this, [this, selected] { emit copyPathsRequested(selected); });
    menu->addSeparator();
    QString shown = shortPath(folder);
    shown.replace('&', "&&");
    menu->addAction(tr("Mark the Copies in %1").arg(shown), this, [this, folder] { markByFolder(folder, false); });
    menu->addAction(tr("Keep the Copies in %1").arg(shown), this, [this, folder] { markByFolder(folder, true); });
    menu->popup(m_results->viewport()->mapToGlobal(position));
}
