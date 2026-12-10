#pragma once

#include "filtereditor.h"

#include "filemodel.h"

#include <QFutureWatcher>

#include <atomic>
#include <memory>

class QButtonGroup;

// A filter window whose OK does the matching first, on another thread, as
// rules about contents read the files. The window stays while it looks;
// Cancel stops that, and goes back to the rules.
class FilterWorkDialog : public FilterDialog {
    Q_OBJECT

public:
    // One item to be looked at, and where it is.
    struct Item {
        FileEntry entry;
        QString path;
    };

    bool isWorking() const { return m_watcher.isRunning(); }

    void accept() override;
    void reject() override;

protected:
    FilterWorkDialog(const FileFilter &filter, QSettings *settings, QWidget *parent);
    ~FilterWorkDialog() override;

    // The work, told when to stop; it runs on another thread, so it must
    // hold everything it needs.
    using Work = std::function<void(const std::atomic<bool> &stop)>;
    virtual Work work(const FileFilter::Matcher &matcher) = 0;
    // Back on this thread, with the work done: whether to close. It can
    // say() why not.
    virtual bool finish() = 0;
    void say(const QString &message);

private:
    QSettings *m_settings;
    std::shared_ptr<std::atomic<bool>> m_stop;
    QFutureWatcher<void> m_watcher;
};

// SEL-03: choosing items in the list with a filter.
class SelectFilterDialog : public FilterWorkDialog {
    Q_OBJECT

public:
    enum class Action {
        // Add the matching items to the selection, or take them out of it.
        Select,
        Deselect,
        // Select them and nothing else.
        SelectOnly,
        // Hide them for now, or hide all the others (SEL-07).
        Hide,
        ShowOnly,
        Count,
    };

    // Starts with the filter and action used last.
    SelectFilterDialog(const QList<Item> &items, QSettings *settings, QWidget *parent = nullptr);

    Action action() const;
    void setAction(Action action);
    // The names that matched, once accepted.
    const QStringList &matched() const { return *m_matched; }

protected:
    Work work(const FileFilter::Matcher &matcher) override;
    bool finish() override;

private:
    QList<Item> m_items;
    QSettings *m_settings;
    QButtonGroup *m_actions;
    std::shared_ptr<QStringList> m_matched = std::make_shared<QStringList>();
};
