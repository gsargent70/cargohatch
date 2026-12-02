#pragma once

#include "duplicates.h"

#include <QWidget>

class FolderPicker;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSettings;
class QSpinBox;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

// FIND-07, FIND-08: the utility panel's Duplicates page. Where to look and
// what makes files the same on the left; the groups of copies found on the
// right, each copy with a box to mark it, and ways to mark all but one.
class DuplicatesPanel : public QWidget {
    Q_OBJECT

public:
    explicit DuplicatesPanel(QSettings *settings, QWidget *parent = nullptr);

    DuplicateQuery query() const;
    void setQuery(const DuplicateQuery &query);
    void setFolders(const QStringList &folders);
    void setFolderPicker(FolderPicker *picker) { m_picker = picker; }
    bool find();
    void stop();
    bool isSearching() const { return m_finder->isRunning(); }
    void focusFolders();

    // The groups found, each as its files' paths, in the order shown.
    QList<QStringList> groups() const;
    QString statusText() const;

    // FIND-08: marking the copies to delete.
    enum class Keep { First, Newest, Oldest };
    // Marks every copy in each group but the one to keep.
    void markAllBut(Keep keep);
    // Marks the copies in `folder` (and below), or with `keep` the copies
    // elsewhere in groups that have one there. A group never has every
    // copy marked by this: one is always left.
    void markByFolder(const QString &folder, bool keep);
    void unmarkAll();
    void setMarked(const QString &path, bool marked);
    QStringList marked() const;
    // Groups whose every copy is marked, by their first file.
    QStringList wholeGroupsMarked() const;
    // Deletes the marked copies (to the trash, or for good), after
    // checking a copy of each is left; false, saying why, if not.
    bool deleteMarked(bool permanently);
    // Takes files out of the groups, after they've been deleted, and the
    // groups left with one.
    void forget(const QStringList &paths);
    QTreeWidget *resultsView() const { return m_results; }

signals:
    void openRequested(const QStringList &paths);
    void revealRequested(const QString &path);
    void copyPathsRequested(const QStringList &paths);
    void deleteRequested(const QStringList &paths, bool permanently);
    void searchFinished();

protected:
    void changeEvent(QEvent *event) override;

private:
    void retranslate();
    void updateStatus();
    void show(const QList<DuplicateGroup> &groups);
    void showMenu(const QPoint &position);
    void browse();
    QList<QTreeWidgetItem *> files(QTreeWidgetItem *group) const;
    QString pathOf(const QTreeWidgetItem *item) const;
    void updateGroupText(QTreeWidgetItem *group);

    QSettings *m_settings;
    Duplicates *m_finder;
    FolderPicker *m_picker = nullptr;
    QLabel *m_foldersLabel, *m_sameLabel, *m_excludeLabel, *m_smallLabel;
    QLineEdit *m_folders, *m_exclude;
    QPushButton *m_browse, *m_findButton;
    QCheckBox *m_byName, *m_bySize, *m_byDate, *m_byContents;
    QCheckBox *m_subfolders, *m_hidden, *m_oneDrive, *m_linksOnce, *m_empty;
    QSpinBox *m_minSize;
    QTreeWidget *m_results;
    QToolButton *m_mark;
    QToolButton *m_delete;
    QLabel *m_status;
    class QTimer *m_statusTimer;
    // Folders are shown from here down, when there's one place to look.
    QString m_root;
    bool m_searched = false;
    bool m_stopped = false;
    QString m_error;
};
