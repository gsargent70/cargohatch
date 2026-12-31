#pragma once

#include "finder.h"

#include <QAbstractTableModel>
#include <QWidget>

class FolderPicker;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QMenu;
class QPushButton;
class QSettings;
class QSortFilterProxyModel;
class QToolButton;
class QTreeView;

// The items a search has found, as a list.
class FindResultsModel : public QAbstractTableModel {
    Q_OBJECT

public:
    enum Column { Name, Folder, Size, Modified, ColumnCount };
    // Values that sort as they should: numbers and dates as such.
    static constexpr int SortRole = Qt::UserRole + 10;
    static constexpr int PathRole = Qt::UserRole + 11;

    using QAbstractTableModel::QAbstractTableModel;
    // Folders are shown from here down, when inside it.
    void clear(const QString &root = {});
    void add(const QList<FindResult> &results);
    void remove(const QStringList &paths);
    const FindResult &result(int row) const { return m_results.at(row); }
    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QStringList mimeTypes() const override;
    QMimeData *mimeData(const QModelIndexList &indexes) const override;

private:
    QList<FindResult> m_results;
    QString m_root;
    mutable QIcon m_folderIcon;
};

// FIND-01, FIND-03, FIND-06: the utility panel's Find page. A name, text
// inside, where to look and what to leave out; the results list beside it,
// where items can be opened, shown in their folders, copied or deleted.
class FindPanel : public QWidget {
    Q_OBJECT

public:
    // `settings` keeps the last search, the names typed and the presets;
    // it may be null.
    explicit FindPanel(QSettings *settings, QWidget *parent = nullptr);

    FindQuery query() const;
    void setQuery(const FindQuery &query);
    // Where to look, when the panel is opened for a folder.
    void setFolder(const QString &folder);
    void setFolderPicker(FolderPicker *picker) { m_picker = picker; }
    // Starts the search on the page; false, saying why, if it can't.
    bool find();
    void stop();
    bool isSearching() const { return m_finder->isRunning(); }
    // Puts the keyboard in the name.
    void focusName();

    // FIND-06: searches saved by name.
    QStringList presets() const;
    // FIND-02: the rules of the search, with a window to change them in.
    void setFilter(const FileFilter &filter);
    void editFilter();
    void savePreset(const QString &name);
    bool loadPreset(const QString &name);
    QString presetGroup(const QString &name) const;
    void deletePreset(const QString &name);

    // The results: their full paths, in the order shown, and those selected.
    QStringList resultPaths() const;
    QStringList selectedPaths() const;
    QTreeView *resultsView() const { return m_results; }
    QString statusText() const;
    // Takes items out of the list, after they've been deleted say.
    void forget(const QStringList &paths);
    // At most this many items are listed; the search stops there.
    static constexpr int kMaxResults = 100000;

signals:
    void openRequested(const QStringList &paths);
    // Show the item in its folder, in the active tab.
    void revealRequested(const QString &path);
    void copyRequested(const QStringList &paths, bool cut);
    void copyPathsRequested(const QStringList &paths);
    void propertiesRequested(const QStringList &paths);
    // `reverse` is Shift held: for good rather than to the trash.
    void deleteRequested(const QStringList &paths, bool reverse);
    // FIND-04: the results (or the selected ones) to show in a tab, or to
    // add to the collection folder `folder`, a new one if empty.
    void showInTabRequested(const QStringList &paths);
    void addToCollectionRequested(const QString &folder, const QStringList &paths);
    void searchFinished();

protected:
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void retranslate();
    void updateStatus();
    void showResultsMenu(const QPoint &position);
    void fillSendMenu(QMenu *menu);
    // The selected results, or all of them when none are selected.
    QStringList chosenPaths() const;
    void fillPresetsMenu();
    void rememberName(const QString &name);
    void browse();

    QSettings *m_settings;
    Finder *m_finder;
    FolderPicker *m_picker = nullptr;
    FindResultsModel *m_model;
    QSortFilterProxyModel *m_sorted;
    QLabel *m_nameLabel, *m_textLabel, *m_folderLabel, *m_excludeLabel, *m_rulesLabel, *m_rules;
    QComboBox *m_name, *m_nameMode, *m_kind;
    QCheckBox *m_nameCase, *m_ignoreAccents;
    QLineEdit *m_text, *m_folder, *m_exclude;
    QToolButton *m_textOptions;
    QAction *m_textRegex, *m_textCase, *m_textWholeWords, *m_textAnyWord;
    FileFilter m_filter;
    QPushButton *m_editRules, *m_clearRules;
    QPushButton *m_browse, *m_findButton;
    QToolButton *m_presets;
    QToolButton *m_send;
    QMenu *m_presetsMenu;
    QCheckBox *m_subfolders, *m_archives, *m_hidden, *m_oneDrive, *m_useIndex;
    QTreeView *m_results;
    QLabel *m_status;
    class QTimer *m_statusTimer;
    qint64 m_started = 0;
    qint64 m_took = 0;
    bool m_stopped = false;
    bool m_full = false;
    QString m_error;
};
