#include "findpanel.h"

#include "archives.h"
#include "collections.h"
#include "fileicons.h"
#include "filtereditor.h"
#include "folderpicker.h"
#include "pathcompleter.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QDateTime>
#include <QDir>
#include <QEvent>
#include <QFontMetrics>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMimeData>
#include <QMimeDatabase>
#include <QPushButton>
#include <QSettings>
#include <QSortFilterProxyModel>
#include <QSplitter>
#include <QTimer>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>

namespace {

constexpr int kRememberedNames = 15;

// As the user would write it, with ~ for home.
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

} // namespace

// --- The results -----------------------------------------------------------

void FindResultsModel::clear(const QString &root) {
    beginResetModel();
    m_results.clear();
    m_root = root;
    endResetModel();
}

void FindResultsModel::add(const QList<FindResult> &results) {
    if (results.isEmpty())
        return;
    beginInsertRows({}, int(m_results.size()), int(m_results.size() + results.size() - 1));
    m_results << results;
    endInsertRows();
}

void FindResultsModel::remove(const QStringList &paths) {
    const QSet<QString> gone(paths.cbegin(), paths.cend());
    for (int row = int(m_results.size()) - 1; row >= 0; --row)
        if (gone.contains(m_results.at(row).path())) {
            beginRemoveRows({}, row, row);
            m_results.removeAt(row);
            endRemoveRows();
        }
}

int FindResultsModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : int(m_results.size());
}

int FindResultsModel::columnCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : ColumnCount;
}

QVariant FindResultsModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_results.size())
        return {};
    const FindResult &r = m_results.at(index.row());
    const FileEntry &e = r.entry;
    if (role == PathRole)
        return r.path();
    if (role == Qt::DisplayRole || role == SortRole) {
        const bool sorting = role == SortRole;
        switch (index.column()) {
        case Name:
            return sorting ? QVariant(e.name.toLower()) : QVariant(e.name);
        case Folder:
            if (sorting)
                return r.folder.toLower();
            // The search's own folder is left blank, and those below it
            // are shown from there.
            if (!m_root.isEmpty() && r.folder == m_root)
                return QString();
            if (!m_root.isEmpty() && r.folder.startsWith(m_root + '/'))
                return r.folder.mid(m_root.size() + 1);
            return shortPath(r.folder);
        case Size:
            if (sorting)
                return e.isDir ? qint64(-1) : e.size;
            return e.isDir ? QString() : FileModel::sizeText(e.size);
        case Modified:
            if (sorting)
                return e.modified;
            return e.modified.isValid() ? QLocale().toString(e.modified, QLocale::ShortFormat) : QString();
        }
    }
    if (role == Qt::TextAlignmentRole && index.column() == Size)
        return QVariant::fromValue(Qt::AlignRight | Qt::AlignVCenter);
    if (role == Qt::ToolTipRole && index.column() <= Folder)
        return r.path();
    if (role == Qt::DecorationRole && index.column() == Name) {
        if (!e.isDir)
            return FileIcons::forFile(e.name, e.mimeName, e.size);
        if (m_folderIcon.isNull())
            m_folderIcon = FileIcons::folder();
        return m_folderIcon;
    }
    return {};
}

QVariant FindResultsModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    switch (section) {
    case Name:
        return tr("Name");
    case Folder:
        return tr("Folder");
    case Size:
        return tr("Size");
    case Modified:
        return tr("Modified");
    }
    return {};
}

Qt::ItemFlags FindResultsModel::flags(const QModelIndex &index) const {
    return QAbstractTableModel::flags(index) | (index.isValid() ? Qt::ItemIsDragEnabled : Qt::NoItemFlags);
}

QStringList FindResultsModel::mimeTypes() const {
    return {QStringLiteral("text/uri-list")};
}

QMimeData *FindResultsModel::mimeData(const QModelIndexList &indexes) const {
    QList<QUrl> urls;
    QSet<int> rows;
    for (const QModelIndex &index : indexes) {
        if (rows.contains(index.row()))
            continue;
        rows.insert(index.row());
        const QString path = m_results.at(index.row()).path();
        // Items inside archives aren't files another program could take.
        if (!Archives::isInside(path))
            urls << QUrl::fromLocalFile(path);
    }
    if (urls.isEmpty())
        return nullptr;
    auto *mime = new QMimeData;
    mime->setUrls(urls);
    return mime;
}

// --- The page --------------------------------------------------------------

FindPanel::FindPanel(QSettings *settings, QWidget *parent)
    : QWidget(parent), m_settings(settings), m_finder(new Finder(this)), m_model(new FindResultsModel(this)),
      m_sorted(new QSortFilterProxyModel(this)), m_nameLabel(new QLabel(this)), m_textLabel(new QLabel(this)),
      m_folderLabel(new QLabel(this)), m_excludeLabel(new QLabel(this)), m_rulesLabel(new QLabel(this)), m_rules(new QLabel(this)), m_name(new QComboBox(this)),
      m_nameMode(new QComboBox(this)), m_kind(new QComboBox(this)), m_nameCase(new QCheckBox(this)),
      m_ignoreAccents(new QCheckBox(this)), m_text(new QLineEdit(this)), m_folder(new QLineEdit(this)),
      m_exclude(new QLineEdit(this)), m_textOptions(new QToolButton(this)), m_editRules(new QPushButton(this)), m_clearRules(new QPushButton(this)), m_browse(new QPushButton(this)),
      m_findButton(new QPushButton(this)), m_presets(new QToolButton(this)), m_send(new QToolButton(this)),
      m_presetsMenu(new QMenu(this)),
      m_subfolders(new QCheckBox(this)), m_archives(new QCheckBox(this)), m_hidden(new QCheckBox(this)),
      m_oneDrive(new QCheckBox(this)), m_useIndex(new QCheckBox(this)), m_results(new QTreeView(this)), m_status(new QLabel(this)),
      m_statusTimer(new QTimer(this)) {
    setObjectName("findPanel");
    m_name->setEditable(true);
    m_name->setInsertPolicy(QComboBox::NoInsert);
    // Earlier entries are offered in a list as you type rather than filled
    // in, so typing a shorter one and pressing Enter uses what was typed.
    m_name->completer()->setCompletionMode(QCompleter::PopupCompletion);
    m_name->setMinimumContentsLength(18);
    m_name->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_name->setObjectName("findName");
    for (int i = 0; i < 4; ++i)
        m_nameMode->addItem(QString());
    for (int i = 0; i < 5; ++i)
        m_kind->addItem(QString());
    m_text->setObjectName("findText");
    m_folder->setObjectName("findFolder");
    new PathCompleter(m_folder);
    m_exclude->setObjectName("findExclude");

    auto *textMenu = new QMenu(this);
    m_textRegex = textMenu->addAction(QString());
    m_textCase = textMenu->addAction(QString());
    m_textWholeWords = textMenu->addAction(QString());
    m_textAnyWord = textMenu->addAction(QString());
    for (QAction *a : {m_textRegex, m_textCase, m_textWholeWords, m_textAnyWord})
        a->setCheckable(true);
    m_textOptions->setMenu(textMenu);
    m_textOptions->setPopupMode(QToolButton::InstantPopup);
    m_presets->setMenu(m_presetsMenu);
    m_presets->setPopupMode(QToolButton::InstantPopup);
    connect(m_presetsMenu, &QMenu::aboutToShow, this, &FindPanel::fillPresetsMenu);
    m_editRules->setObjectName("findRules");
    m_rules->setObjectName("findRulesText");
    for (QPushButton *button : {m_editRules, m_clearRules})
        button->setAutoDefault(false);
    connect(m_editRules, &QPushButton::clicked, this, &FindPanel::editFilter);
    connect(m_clearRules, &QPushButton::clicked, this, [this] { setFilter({}); });
    m_browse->setAutoDefault(false);
    m_findButton->setAutoDefault(false);

    // The search on the left, what it found on the right.
    auto *form = new QWidget(this);
    auto *grid = new QGridLayout(form);
    grid->setContentsMargins(6, 4, 6, 4);
    grid->setVerticalSpacing(4);
    int row = 0;
    grid->addWidget(m_nameLabel, row, 0);
    auto *nameRow = new QHBoxLayout;
    nameRow->addWidget(m_name, 1);
    nameRow->addWidget(m_nameMode);
    grid->addLayout(nameRow, row++, 1);
    auto *nameOptions = new QHBoxLayout;
    nameOptions->addWidget(m_nameCase);
    nameOptions->addWidget(m_ignoreAccents);
    nameOptions->addStretch(1);
    nameOptions->addWidget(m_kind);
    grid->addLayout(nameOptions, row++, 1);
    grid->addWidget(m_textLabel, row, 0);
    auto *textRow = new QHBoxLayout;
    textRow->addWidget(m_text, 1);
    textRow->addWidget(m_textOptions);
    grid->addLayout(textRow, row++, 1);
    grid->addWidget(m_rulesLabel, row, 0);
    auto *rulesRow = new QHBoxLayout;
    rulesRow->addWidget(m_rules, 1);
    rulesRow->addWidget(m_clearRules);
    rulesRow->addWidget(m_editRules);
    grid->addLayout(rulesRow, row++, 1);
    grid->addWidget(m_folderLabel, row, 0);
    auto *folderRow = new QHBoxLayout;
    folderRow->addWidget(m_folder, 1);
    folderRow->addWidget(m_browse);
    grid->addLayout(folderRow, row++, 1);
    auto *where = new QGridLayout;
    where->addWidget(m_subfolders, 0, 0);
    where->addWidget(m_archives, 0, 1);
    where->addWidget(m_hidden, 0, 2);
    where->addWidget(m_oneDrive, 1, 0);
    where->addWidget(m_useIndex, 1, 1, 1, 2);
    where->setColumnStretch(3, 1);
    // The index knows nothing of what's inside archives.
    connect(m_useIndex, &QCheckBox::toggled, this, [this](bool on) { m_archives->setEnabled(!on); });
    grid->addLayout(where, row++, 1);
    grid->addWidget(m_excludeLabel, row, 0);
    grid->addWidget(m_exclude, row++, 1);
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(m_presets);
    buttons->addStretch(1);
    buttons->addWidget(m_findButton);
    grid->addLayout(buttons, row++, 1);
    grid->setRowStretch(row, 1);

    m_sorted->setSourceModel(m_model);
    m_sorted->setSortRole(FindResultsModel::SortRole);
    m_sorted->setSortCaseSensitivity(Qt::CaseInsensitive);
    m_results->setModel(m_sorted);
    m_results->setRootIsDecorated(false);
    m_results->setUniformRowHeights(true);
    m_results->setSortingEnabled(true);
    m_results->sortByColumn(-1, Qt::AscendingOrder);
    m_results->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_results->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_results->setDragEnabled(true);
    m_results->setDragDropMode(QAbstractItemView::DragOnly);
    m_results->setContextMenuPolicy(Qt::CustomContextMenu);
    m_results->setObjectName("findResults");
    const int ch = fontMetrics().averageCharWidth();
    m_results->header()->resizeSection(FindResultsModel::Name, ch * 32);
    m_results->header()->resizeSection(FindResultsModel::Folder, ch * 28);
    m_results->header()->resizeSection(FindResultsModel::Size, ch * 11);
    m_results->installEventFilter(this);
    m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_status->setObjectName("findStatus");

    auto *right = new QWidget(this);
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 4, 6, 4);
    rightLayout->addWidget(m_results, 1);
    auto *bottom = new QHBoxLayout;
    bottom->addWidget(m_status, 1);
    bottom->addWidget(m_send);
    rightLayout->addLayout(bottom);
    auto *sendMenu = new QMenu(this);
    m_send->setMenu(sendMenu);
    m_send->setPopupMode(QToolButton::InstantPopup);
    connect(sendMenu, &QMenu::aboutToShow, this, [this, sendMenu] { fillSendMenu(sendMenu); });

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
    connect(m_browse, &QPushButton::clicked, this, &FindPanel::browse);
    for (QLineEdit *edit : {m_name->lineEdit(), m_text, m_folder, m_exclude})
        connect(edit, &QLineEdit::returnPressed, this, [this] { find(); });
    connect(m_results, &QTreeView::doubleClicked, this, [this] {
        const QStringList paths = selectedPaths();
        if (!paths.isEmpty())
            emit openRequested(paths);
    });
    connect(m_results, &QTreeView::customContextMenuRequested, this, &FindPanel::showResultsMenu);
    connect(m_finder, &Finder::found, this, [this](const QList<FindResult> &results) {
        const int room = kMaxResults - m_model->rowCount();
        m_model->add(room >= results.size() ? results : results.mid(0, room));
        if (m_model->rowCount() >= kMaxResults) {
            m_full = true;
            stop();
        }
    });
    connect(m_finder, &Finder::finished, this, [this](bool stopped) {
        m_stopped = stopped;
        m_took = QDateTime::currentMSecsSinceEpoch() - m_started;
        m_statusTimer->stop();
        m_findButton->setText(tr("Find"));
        updateStatus();
        emit searchFinished();
    });
    m_useIndex->setEnabled(Finder::hasIndex());
    m_statusTimer->setInterval(250);
    connect(m_statusTimer, &QTimer::timeout, this, &FindPanel::updateStatus);

    retranslate();
    if (m_settings) {
        m_name->addItems(m_settings->value("find/names").toStringList());
        m_settings->beginGroup("find/last");
        setQuery(FindQuery::load(*m_settings));
        m_settings->endGroup();
    } else {
        setQuery({});
    }
    updateStatus();
}

void FindPanel::retranslate() {
    m_nameLabel->setText(tr("&Name:"));
    m_nameLabel->setBuddy(m_name);
    m_textLabel->setText(tr("&Containing:"));
    m_textLabel->setBuddy(m_text);
    m_folderLabel->setText(tr("&Look in:"));
    m_folderLabel->setBuddy(m_folder);
    m_excludeLabel->setText(tr("Leave &out:"));
    m_excludeLabel->setBuddy(m_exclude);
    m_name->lineEdit()->setPlaceholderText(tr("Any name"));
    m_nameMode->setItemText(0, tr("Has all the words"));
    m_nameMode->setItemText(1, tr("Has any of the words"));
    m_nameMode->setItemText(2, tr("Matches wildcards"));
    m_nameMode->setItemText(3, tr("Regular expression"));
    m_nameMode->setToolTip(tr("Wildcards match the whole name: * for any characters, ? for one; "
                              "several separated by ;"));
    m_kind->setItemText(0, tr("Files and folders"));
    m_kind->setItemText(1, tr("Files only"));
    m_kind->setItemText(2, tr("Folders only"));
    m_kind->setItemText(3, tr("Empty folders"));
    m_kind->setItemText(4, tr("Folders with no data"));
    m_kind->setItemData(4, tr("Folders holding nothing but empty files and folders"), Qt::ToolTipRole);
    m_nameCase->setText(tr("Match case"));
    m_ignoreAccents->setText(tr("Ignore accents"));
    m_text->setPlaceholderText(tr("Any contents"));
    m_textOptions->setText(tr("Options"));
    m_textRegex->setText(tr("Regular Expression"));
    m_textCase->setText(tr("Match Case"));
    m_textWholeWords->setText(tr("Whole Words Only"));
    m_textAnyWord->setText(tr("Any of the Words"));
    m_rulesLabel->setText(tr("Rules:"));
    m_editRules->setText(tr("Rules…"));
    m_editRules->setToolTip(tr("More to look for: size, dates, type and so on, in any combination"));
    m_editRules->setAccessibleName(tr("Rules…"));
    m_clearRules->setText(tr("Clear"));
    setFilter(m_filter);
    m_browse->setText(tr("Browse…"));
    m_subfolders->setText(tr("Subfolders"));
    m_archives->setText(tr("Inside archives"));
    m_hidden->setText(tr("Hidden items"));
    m_oneDrive->setText(tr("This drive only"));
    m_oneDrive->setToolTip(tr("Doesn't go into other drives mounted inside the folder, such as network drives"));
    m_useIndex->setText(tr("Quick (from the index)"));
    m_useIndex->setToolTip(Finder::hasIndex()
                               ? tr("Reads the index plocate keeps of the disk instead of the folders: much quicker, "
                                    "but it's only as new as the index (updated once a day), and doesn't look inside "
                                    "archives")
                               : tr("Needs the plocate package, which keeps an index of the disk"));
    m_exclude->setPlaceholderText(tr("Names to skip, like node_modules; *.tmp"));
    m_presets->setText(tr("Saved Searches"));
    m_send->setText(tr("Results"));
    m_send->setToolTip(tr("Show the results in a tab, or add them to a collection"));
    m_findButton->setText(isSearching() ? tr("Stop") : tr("Find"));
    updateStatus();
}

void FindPanel::changeEvent(QEvent *event) {
    if (event->type() == QEvent::LanguageChange)
        retranslate();
    QWidget::changeEvent(event);
}

FindQuery FindPanel::query() const {
    FindQuery q;
    q.name = m_name->currentText().trimmed();
    q.nameMode = FindQuery::NameMode(m_nameMode->currentIndex());
    q.nameCase = m_nameCase->isChecked();
    q.ignoreAccents = m_ignoreAccents->isChecked();
    q.kind = FindQuery::Kind(m_kind->currentIndex());
    q.text = m_text->text();
    q.textRegex = m_textRegex->isChecked();
    q.textCase = m_textCase->isChecked();
    q.textWholeWords = m_textWholeWords->isChecked();
    q.textAnyWord = m_textAnyWord->isChecked();
    const QString folder = expandPath(m_folder->text());
    if (!folder.isEmpty())
        q.folders << folder;
    q.subfolders = m_subfolders->isChecked();
    q.archives = m_archives->isChecked();
    q.hidden = m_hidden->isChecked();
    q.oneDrive = m_oneDrive->isChecked();
    q.useIndex = m_useIndex->isChecked() && m_useIndex->isEnabled();
    q.exclude = m_exclude->text().trimmed();
    q.filter = m_filter;
    return q;
}

void FindPanel::setQuery(const FindQuery &q) {
    m_name->setCurrentText(q.name);
    m_nameMode->setCurrentIndex(int(q.nameMode));
    m_nameCase->setChecked(q.nameCase);
    m_ignoreAccents->setChecked(q.ignoreAccents);
    m_kind->setCurrentIndex(int(q.kind));
    m_text->setText(q.text);
    m_textRegex->setChecked(q.textRegex);
    m_textCase->setChecked(q.textCase);
    m_textWholeWords->setChecked(q.textWholeWords);
    m_textAnyWord->setChecked(q.textAnyWord);
    if (!q.folders.isEmpty())
        m_folder->setText(shortPath(q.folders.first()));
    m_subfolders->setChecked(q.subfolders);
    m_archives->setChecked(q.archives);
    m_hidden->setChecked(q.hidden);
    m_oneDrive->setChecked(q.oneDrive);
    m_useIndex->setChecked(q.useIndex);
    m_exclude->setText(q.exclude);
    setFilter(q.filter);
}

void FindPanel::setFilter(const FileFilter &filter) {
    m_filter = filter;
    const int count = filter.ruleCount();
    m_rules->setText(count == 0 ? tr("None") : tr("%n rules", nullptr, count));
    m_clearRules->setVisible(!filter.isEmpty());
}

void FindPanel::editFilter() {
    FilterDialog dialog(m_filter, m_settings, this);
    if (dialog.exec() == QDialog::Accepted)
        setFilter(dialog.filter());
}

void FindPanel::setFolder(const QString &folder) {
    m_folder->setText(shortPath(folder));
}

void FindPanel::focusName() {
    m_name->setFocus();
    m_name->lineEdit()->selectAll();
}

bool FindPanel::find() {
    FindQuery q = query();
    const FileFilter::Lookup saved = m_settings ? SavedFilters::lookup(*m_settings) : FileFilter::Lookup();
    m_error = q.filter.error(saved);
    // What's searched for has the saved filters written out; what's
    // remembered still names them, so it follows any change to them.
    FindQuery search = q;
    if (m_error.isEmpty()) {
        search.filter = q.filter.expanded(saved);
        m_error = search.error();
    }
    if (m_error.isEmpty() && !QFileInfo(q.folders.first()).exists())
        m_error = tr("There's no folder %1.").arg(shortPath(q.folders.first()));
    if (!m_error.isEmpty()) {
        updateStatus();
        return false;
    }
    rememberName(q.name);
    if (m_settings) {
        m_settings->beginGroup("find/last");
        q.save(*m_settings);
        m_settings->endGroup();
    }
    m_model->clear(q.folders.first());
    m_stopped = m_full = false;
    m_started = QDateTime::currentMSecsSinceEpoch();
    m_finder->start(search);
    m_findButton->setText(tr("Stop"));
    m_statusTimer->start();
    updateStatus();
    return true;
}

void FindPanel::stop() {
    m_finder->stop();
}

void FindPanel::rememberName(const QString &name) {
    if (name.isEmpty())
        return;
    QStringList names;
    for (int i = 0; i < m_name->count(); ++i)
        names << m_name->itemText(i);
    names.removeAll(name);
    names.prepend(name);
    while (names.size() > kRememberedNames)
        names.removeLast();
    m_name->blockSignals(true);
    m_name->clear();
    m_name->addItems(names);
    m_name->setCurrentText(name);
    m_name->blockSignals(false);
    if (m_settings)
        m_settings->setValue("find/names", names);
}

void FindPanel::updateStatus() {
    const int count = m_model->rowCount();
    QString text;
    if (!m_error.isEmpty()) {
        text = m_error;
    } else if (isSearching()) {
        const QString folder = shortPath(m_finder->searching());
        if (folder.isEmpty()) {
            text = tr("Looking… %n found", nullptr, count);
        } else {
            // The folder gives way (shortened in the middle), so a deep one
            // doesn't push the count out of sight.
            const QString rest = tr("Looking in %1… %n found", nullptr, count);
            const QFontMetrics metrics(m_status->font());
            const int room = m_status->width() - metrics.horizontalAdvance(QString(rest).replace("%1", QString()));
            text = rest.arg(metrics.elidedText(folder, Qt::ElideMiddle, qMax(room, 80)));
        }
    } else if (m_started == 0) {
        text = tr("Type a name or some text to look for, then press Enter.");
    } else if (m_full) {
        text = tr("Stopped at %n items: narrow the search to see the rest.", nullptr, count);
    } else if (m_stopped) {
        text = tr("Stopped: %n found.", nullptr, count);
    } else if (count == 0) {
        text = tr("Nothing found.");
    } else {
        text = tr("%n found in %1 seconds.", nullptr, count).arg(QLocale().toString(m_took / 1000.0, 'f', 1));
    }
    m_status->setText(text);
}

QString FindPanel::statusText() const {
    return m_status->text();
}

QStringList FindPanel::resultPaths() const {
    QStringList paths;
    for (int row = 0; row < m_sorted->rowCount(); ++row)
        paths << m_sorted->index(row, 0).data(FindResultsModel::PathRole).toString();
    return paths;
}

QStringList FindPanel::selectedPaths() const {
    QModelIndexList rows = m_results->selectionModel()->selectedRows();
    // In the order shown.
    std::sort(rows.begin(), rows.end(), [](const QModelIndex &a, const QModelIndex &b) { return a.row() < b.row(); });
    QStringList paths;
    for (const QModelIndex &index : std::as_const(rows))
        paths << index.data(FindResultsModel::PathRole).toString();
    return paths;
}

void FindPanel::forget(const QStringList &paths) {
    m_model->remove(paths);
    updateStatus();
}

void FindPanel::browse() {
    PortalFolderPicker portal;
    FolderPicker *picker = m_picker ? m_picker : &portal;
    QString error;
    const QString chosen = picker->pickFolder(window(), tr("Look In"), expandPath(m_folder->text()), &error);
    if (!error.isEmpty()) {
        m_error = error;
        updateStatus();
        m_error.clear();
    } else if (!chosen.isEmpty()) {
        setFolder(chosen);
    }
}

bool FindPanel::eventFilter(QObject *watched, QEvent *event) {
    if (watched != m_results || (event->type() != QEvent::ShortcutOverride && event->type() != QEvent::KeyPress))
        return QWidget::eventFilter(watched, event);
    auto *key = static_cast<QKeyEvent *>(event);
    const Qt::KeyboardModifiers mods = key->modifiers() & ~Qt::KeypadModifier;
    const bool enter = key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter;
    // The window's own keys would act on the files in the tab.
    const bool ours = enter || key->key() == Qt::Key_Delete || key->matches(QKeySequence::Copy) ||
                      key->matches(QKeySequence::Cut) || key->matches(QKeySequence::SelectAll) ||
                      (key->key() == Qt::Key_C && mods == (Qt::ControlModifier | Qt::ShiftModifier));
    if (!ours)
        return QWidget::eventFilter(watched, event);
    if (event->type() == QEvent::ShortcutOverride) {
        event->accept();
        return true;
    }
    const QStringList paths = selectedPaths();
    if (key->matches(QKeySequence::SelectAll)) {
        m_results->selectAll();
        return true;
    }
    if (paths.isEmpty())
        return true;
    if (enter && mods == Qt::AltModifier)
        emit propertiesRequested(paths);
    else if (enter && mods == Qt::ControlModifier)
        emit revealRequested(paths.first());
    else if (enter)
        emit openRequested(paths);
    else if (key->key() == Qt::Key_Delete)
        emit deleteRequested(paths, mods & Qt::ShiftModifier);
    else if (key->key() == Qt::Key_C && mods == (Qt::ControlModifier | Qt::ShiftModifier))
        emit copyPathsRequested(paths);
    else if (key->matches(QKeySequence::Copy))
        emit copyRequested(paths, false);
    else if (key->matches(QKeySequence::Cut))
        emit copyRequested(paths, true);
    return true;
}

void FindPanel::showResultsMenu(const QPoint &position) {
    const QStringList paths = selectedPaths();
    if (paths.isEmpty())
        return;
    const bool inArchive = std::any_of(paths.cbegin(), paths.cend(), [](const QString &p) { return Archives::isInside(p); });
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    QAction *open = menu->addAction(tr("Open"), this, [this, paths] { emit openRequested(paths); });
    open->setShortcut(QKeySequence(Qt::Key_Return));
    QAction *reveal = menu->addAction(tr("Show in Folder"), this, [this, paths] { emit revealRequested(paths.first()); });
    reveal->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Return));
    menu->addSeparator();
    menu->addAction(tr("Copy"), this, [this, paths] { emit copyRequested(paths, false); })
        ->setShortcut(QKeySequence::Copy);
    if (!inArchive)
        menu->addAction(tr("Cut"), this, [this, paths] { emit copyRequested(paths, true); })
            ->setShortcut(QKeySequence::Cut);
    menu->addAction(tr("Copy Full Paths"), this, [this, paths] { emit copyPathsRequested(paths); })
        ->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C));
    menu->addSeparator();
    if (!inArchive) {
        menu->addAction(tr("Move to Trash"), this, [this, paths] { emit deleteRequested(paths, false); })
            ->setShortcut(QKeySequence(Qt::Key_Delete));
        menu->addAction(tr("Delete Permanently…"), this, [this, paths] { emit deleteRequested(paths, true); })
            ->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_Delete));
    }
    menu->addAction(tr("Remove from the List"), this, [this, paths] { forget(paths); });
    menu->addSeparator();
    menu->addAction(tr("Properties"), this, [this, paths] { emit propertiesRequested(paths); })
        ->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Return));
    menu->popup(m_results->viewport()->mapToGlobal(position));
}

QStringList FindPanel::chosenPaths() const {
    const QStringList selected = selectedPaths();
    return selected.isEmpty() ? resultPaths() : selected;
}

void FindPanel::fillSendMenu(QMenu *menu) {
    menu->clear();
    // Collections hold files on the disk, not things inside archives.
    QStringList paths;
    for (const QString &path : chosenPaths())
        if (!Archives::isInside(path))
            paths << path;
    const bool any = !paths.isEmpty();
    menu->addAction(tr("Show in a Tab"), this, [this, paths] { emit showInTabRequested(paths); })->setEnabled(any);
    QMenu *add = menu->addMenu(tr("Add to Collection"));
    add->setEnabled(any);
    for (const QString &name : Collections::names()) {
        QString text = name;
        add->addAction(text.replace('&', "&&"), this,
                       [this, name, paths] { emit addToCollectionRequested(Collections::folderOf(name), paths); });
    }
    add->addSeparator();
    add->addAction(tr("New Collection…"), this, [this, paths] { emit addToCollectionRequested({}, paths); });
}

// --- Saved searches (FIND-06) ----------------------------------------------

namespace {

// The name of the search saved in `group`. Those saved before names were
// encoded have them as they are, "%" and all.
QString presetName(const QString &group) {
    const QString name = QUrl::fromPercentEncoding(group.toUtf8());
    return QString::fromLatin1(QUrl::toPercentEncoding(name)) == group ? name : group;
}

} // namespace

QStringList FindPanel::presets() const {
    if (!m_settings)
        return {};
    m_settings->beginGroup("findPresets");
    QStringList names;
    for (const QString &group : m_settings->childGroups())
        names << presetName(group);
    m_settings->endGroup();
    names.removeDuplicates();
    std::sort(names.begin(), names.end(), [](const QString &a, const QString &b) {
        return QString::localeAwareCompare(a, b) < 0;
    });
    return names;
}

// The group a search is saved in, within "findPresets": its name with "/"
// and the like encoded, as a "/" would make a group inside another. Those
// saved before that was done are found under their plain names.
QString FindPanel::presetGroup(const QString &name) const {
    m_settings->beginGroup("findPresets");
    const QStringList groups = m_settings->childGroups();
    m_settings->endGroup();
    const QString encoded = QString::fromLatin1(QUrl::toPercentEncoding(name));
    if (!groups.contains(encoded))
        for (const QString &group : groups)
            if (presetName(group) == name)
                return group;
    return encoded;
}

void FindPanel::savePreset(const QString &name) {
    if (!m_settings || name.trimmed().isEmpty())
        return;
    const QString group = presetGroup(name.trimmed());
    m_settings->beginGroup("findPresets");
    m_settings->remove(group);
    m_settings->beginGroup(group);
    query().save(*m_settings);
    m_settings->endGroup();
    m_settings->endGroup();
}

bool FindPanel::loadPreset(const QString &name) {
    if (!m_settings || !presets().contains(name))
        return false;
    const QString group = presetGroup(name);
    m_settings->beginGroup("findPresets");
    m_settings->beginGroup(group);
    setQuery(FindQuery::load(*m_settings));
    m_settings->endGroup();
    m_settings->endGroup();
    return true;
}

void FindPanel::deletePreset(const QString &name) {
    if (!m_settings)
        return;
    const QString group = presetGroup(name);
    m_settings->beginGroup("findPresets");
    m_settings->remove(group);
    m_settings->endGroup();
}

void FindPanel::fillPresetsMenu() {
    m_presetsMenu->clear();
    const QStringList names = presets();
    for (const QString &name : names) {
        QString text = name;
        m_presetsMenu->addAction(text.replace('&', "&&"), this, [this, name] { loadPreset(name); });
    }
    if (names.isEmpty())
        m_presetsMenu->addAction(tr("None yet"))->setEnabled(false);
    m_presetsMenu->addSeparator();
    QAction *save = m_presetsMenu->addAction(tr("Save This Search…"), this, [this] {
        bool ok = false;
        const QString name = QInputDialog::getText(this, tr("Save This Search"), tr("Name:"), QLineEdit::Normal,
                                                   m_name->currentText(), &ok);
        if (ok && !name.trimmed().isEmpty())
            savePreset(name);
    });
    save->setEnabled(m_settings);
    QMenu *remove = m_presetsMenu->addMenu(tr("Delete"));
    for (const QString &name : names) {
        QString text = name;
        remove->addAction(text.replace('&', "&&"), this, [this, name] { deletePreset(name); });
    }
    remove->setEnabled(!names.isEmpty());
}
