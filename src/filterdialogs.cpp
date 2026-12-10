#include "filterdialogs.h"

#include <QButtonGroup>
#include <QDialogButtonBox>
#include <QLabel>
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
