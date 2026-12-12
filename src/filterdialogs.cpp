#include "filterdialogs.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QVBoxLayout>
#include <QtConcurrent>

FilterWorkDialog::FilterWorkDialog(const FileFilter &filter, QSettings *settings, QWidget *parent) :
    FilterDialog(filter, settings, parent), m_settings(settings) {
    connect(&m_watcher, &QFutureWatcher<void>::finished, this, [this] {
        const bool stopped = *m_stop;
        setWorking(false);
        if (!stopped && finish())
            QDialog::accept();
    });
}

FilterWorkDialog::~FilterWorkDialog() {
    if (m_stop)
        *m_stop = true;
    m_watcher.waitForFinished();
}

void FilterWorkDialog::accept() {
    if (isWorking())
        return;
    const FileFilter::Lookup saved = m_settings ? SavedFilters::lookup(*m_settings) : FileFilter::Lookup();
    if (!filter().error(saved).isEmpty())
        return;
    m_stop = std::make_shared<std::atomic<bool>>(false);
    setWorking(true);
    say(tr("Looking…"));
    const Work task = work(FileFilter::Matcher(filter(), saved));
    m_watcher.setFuture(QtConcurrent::run([task, stop = m_stop] { task(*stop); }));
}

void FilterWorkDialog::reject() {
    if (isWorking())
        *m_stop = true;
    else
        QDialog::reject();
}

void FilterWorkDialog::say(const QString &message) {
    setMessage(message);
}

SelectFilterDialog::SelectFilterDialog(const QList<Item> &items, QSettings *settings, QWidget *parent) :
    FilterWorkDialog({}, settings, parent), m_items(items), m_settings(settings), m_actions(new QButtonGroup(this)) {
    setWindowTitle(tr("Select by Filter"));
    const std::pair<Action, QString> actions[] = {
        {Action::SelectOnly, tr("Select only the matching items")},
        {Action::Select, tr("Add matching items to the selection")},
        {Action::Deselect, tr("Take matching items out of the selection")},
        {Action::Hide, tr("Hide the matching items for now")},
        {Action::ShowOnly, tr("Hide everything else for now")},
    };
    for (const auto &[action, title] : actions) {
        auto *button = new QRadioButton(title, this);
        m_actions->addButton(button, int(action));
        optionsLayout()->addWidget(button);
    }
    setAction(Action::SelectOnly);
    if (settings) {
        FileFilter last;
        if (FileFilter::fromText(settings->value("select/filter").toString(), &last) && !last.isEmpty())
            editor()->setFilter(last);
        setAction(Action(qBound(0, settings->value("select/action", int(Action::SelectOnly)).toInt(),
                                int(Action::Count) - 1)));
        editor()->focusFirst();
    }
}

SelectFilterDialog::Action SelectFilterDialog::action() const {
    return Action(m_actions->checkedId());
}

void SelectFilterDialog::setAction(Action action) {
    m_actions->button(int(action))->setChecked(true);
}

FilterWorkDialog::Work SelectFilterDialog::work(const FileFilter::Matcher &matcher) {
    m_matched = std::make_shared<QStringList>();
    return [matcher, items = m_items, matched = m_matched](const std::atomic<bool> &stop) {
        for (const Item &item : items) {
            if (stop)
                return;
            if (matcher.matches(item.entry, item.path, &stop))
                *matched << item.entry.name;
        }
    };
}

bool SelectFilterDialog::finish() {
    if (m_matched->isEmpty()) {
        say(tr("Nothing here matches."));
        return false;
    }
    if (m_settings) {
        m_settings->setValue("select/filter", filter().toText());
        m_settings->setValue("select/action", int(action()));
    }
    return true;
}

FilteredFilesDialog::FilteredFilesDialog(For what, const QStringList &items, const QString &where,
                                         QSettings *settings, QWidget *parent) :
    FilterWorkDialog({}, settings, parent), m_for(what), m_items(items), m_settings(settings),
    m_subfolders(new QCheckBox(tr("Look inside folders"), this)),
    m_flatten(new QCheckBox(tr("Put all the files in one folder, without their own folders"), this)),
    m_exclude(new QLineEdit(this)), m_list(new QListWidget(this)) {
    const QString name = items.size() == 1 ? QStringLiteral("“%1”").arg(QFileInfo(items.first()).fileName())
                                           : tr("%n items", "", int(items.size()));
    QString says;
    switch (what) {
    case For::Copy:
        setWindowTitle(tr("Copy Filtered"));
        says = tr("Files in %1 that pass the filter are copied to %2.").arg(name, where);
        break;
    case For::Move:
        setWindowTitle(tr("Move Filtered"));
        says = tr("Files in %1 that pass the filter are moved to %2.").arg(name, where);
        break;
    case For::Trash:
        setWindowTitle(tr("Delete Filtered"));
        says = tr("Files in %1 that pass the filter go to the trash.").arg(name);
        break;
    case For::Delete:
        setWindowTitle(tr("Delete Filtered"));
        says = tr("Files in %1 that pass the filter are deleted permanently.").arg(name);
        break;
    }
    auto *about = new QLabel(what == For::Copy ? says : says + ' ' + tr("The folders themselves stay where they are."), this);
    about->setTextFormat(Qt::PlainText);
    about->setWordWrap(true);
    static_cast<QVBoxLayout *>(layout())->insertWidget(0, about);

    m_subfolders->setObjectName("filterSubfolders");
    m_flatten->setObjectName("filterFlatten");
    m_flatten->setToolTip(tr("Files with the same name get a number, so none is lost"));
    m_exclude->setObjectName("filterExclude");
    m_exclude->setPlaceholderText(tr("Folders to skip, like node_modules; .git"));
    m_list->setObjectName("filterFound");
    m_list->setUniformItemSizes(true);
    m_list->setTextElideMode(Qt::ElideMiddle);
    m_list->setMinimumHeight(fontMetrics().height() * 6);
    m_list->hide();
    auto *excludeLabel = new QLabel(tr("Skip folders called:"), this);
    excludeLabel->setBuddy(m_exclude);
    m_flatten->setVisible(isCopy());
    optionsLayout()->addWidget(m_subfolders);
    optionsLayout()->addWidget(excludeLabel);
    optionsLayout()->addWidget(m_exclude);
    optionsLayout()->addWidget(m_flatten);
    optionsLayout()->addWidget(m_list);

    setOptions({});
    if (settings) {
        FileFilter last;
        if (FileFilter::fromText(settings->value(key("rules")).toString(), &last) && !last.isEmpty())
            editor()->setFilter(last);
        FilterScan::Options options;
        options.subfolders = settings->value(key("subfolders"), true).toBool();
        options.flatten = isCopy() && settings->value(key("flatten"), false).toBool();
        options.exclude = settings->value(key("exclude")).toString();
        setOptions(options);
    }
    connect(editor(), &FilterEditor::changed, this, &FilteredFilesDialog::startAgain);
    for (QCheckBox *box : {m_subfolders, m_flatten})
        connect(box, &QCheckBox::toggled, this, &FilteredFilesDialog::startAgain);
    connect(m_exclude, &QLineEdit::textChanged, this, &FilteredFilesDialog::startAgain);
    startAgain();
    editor()->focusFirst();
    resize(width(), height() + fontMetrics().height() * 8);
}

QString FilteredFilesDialog::key(const char *name) const {
    return (isCopy() ? QStringLiteral("copyFilter/") : QStringLiteral("deleteFilter/")) + QLatin1String(name);
}

FilterScan::Options FilteredFilesDialog::options() const {
    FilterScan::Options o;
    o.subfolders = m_subfolders->isChecked();
    o.flatten = m_flatten->isChecked() && isCopy();
    o.exclude = m_exclude->text().trimmed();
    o.root = m_root;
    return o;
}

void FilteredFilesDialog::setOptions(const FilterScan::Options &o) {
    m_subfolders->setChecked(o.subfolders);
    m_flatten->setChecked(o.flatten);
    m_exclude->setText(o.exclude);
}

void FilteredFilesDialog::startAgain() {
    m_exclude->setEnabled(m_subfolders->isChecked());
    m_looked = false;
    m_list->hide();
    m_list->clear();
    okButton()->setText(tr("Find the Files"));
    okButton()->setDefault(true);
}

void FilteredFilesDialog::accept() {
    if (m_looked && !isWorking())
        QDialog::accept();
    else
        FilterWorkDialog::accept();
}

FilterWorkDialog::Work FilteredFilesDialog::work(const FileFilter::Matcher &matcher) {
    m_scan = std::make_shared<FilterScan>();
    return [matcher, items = m_items, options = options(), scan = m_scan](const std::atomic<bool> &stop) {
        *scan = FilterScan::of(items, matcher, options, &stop);
    };
}

bool FilteredFilesDialog::finish() {
    const int count = int(m_scan->files.size());
    m_exclude->setEnabled(m_subfolders->isChecked());
    QString unread;
    if (!m_scan->unread.isEmpty())
        unread = ' ' + tr("%n folders couldn't be read.", "", int(m_scan->unread.size()));
    if (count == 0) {
        say(tr("No files pass the filter.") + unread);
        return false;
    }
    if (m_settings) {
        m_settings->setValue(key("rules"), filter().toText());
        m_settings->setValue(key("subfolders"), options().subfolders);
        if (isCopy())
            m_settings->setValue(key("flatten"), options().flatten);
        m_settings->setValue(key("exclude"), options().exclude);
    }
    m_looked = true;
    // Enough to see whether the rules are right; a list of a hundred
    // thousand would only be slow.
    constexpr int kShown = 1000;
    const QString base = m_root.isEmpty() ? QFileInfo(m_items.first()).path() : m_root;
    for (int i = 0; i < qMin(count, kShown); ++i) {
        const FilterScan::File &file = m_scan->files.at(i);
        QString text = base != QLatin1String("/") && file.path.startsWith(base + '/') ? file.path.mid(base.size() + 1)
                                                                                     : file.path;
        if (!file.newName.isEmpty())
            text += QStringLiteral("  →  ") + file.newName;
        auto *item = new QListWidgetItem(text, m_list);
        item->setToolTip(file.path);
    }
    if (count > kShown)
        new QListWidgetItem(tr("and %n more", "", count - kShown), m_list);
    m_list->show();
    say(tr("%n files pass the filter (%1).", "", count).arg(FileModel::sizeText(m_scan->bytes)) + unread);
    switch (m_for) {
    case For::Copy:
        okButton()->setText(tr("Copy %n Files", "", count));
        break;
    case For::Move:
        okButton()->setText(tr("Move %n Files", "", count));
        break;
    case For::Trash:
        okButton()->setText(tr("Move %n Files to the Trash", "", count));
        break;
    case For::Delete:
        okButton()->setText(tr("Delete %n Files Permanently", "", count));
        break;
    }
    // Enter carries on, except with what can't be undone. (The fields were
    // greyed out while it looked, so the keyboard has to go somewhere.)
    QPushButton *next = m_for == For::Delete ? findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Cancel)
                                             : okButton();
    next->setDefault(true);
    next->setFocus();
    return false;
}
