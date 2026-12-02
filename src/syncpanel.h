#pragma once

#include "sync.h"

#include <QWidget>

class FolderPicker;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSettings;
class QTreeWidget;
class QTreeWidgetItem;

// FIND-09: the utility panel's Synchronise page. Two folders and how to
// bring them into line; Compare lists what would be done, each thing with
// a box and an action that can be changed, and Synchronise does it.
class SyncPanel : public QWidget {
    Q_OBJECT

public:
    explicit SyncPanel(QSettings *settings, QWidget *parent = nullptr);

    SyncQuery query() const;
    void setQuery(const SyncQuery &query);
    void setFolders(const QString &left, const QString &right);
    void setFolderPicker(FolderPicker *picker) { m_picker = picker; }
    bool compare();
    void stop();
    bool isComparing() const { return m_sync->isRunning(); }
    void focusFolders();

    // What Synchronise will do: copies, each source with the folder it
    // goes into, then what goes to the trash.
    struct Plan {
        QStringList sources, targets;
        QStringList trash;
        bool isEmpty() const { return sources.isEmpty() && trash.isEmpty(); }
    };
    Plan plan() const;
    // Asks for the plan to be carried out; false, saying why, if there's
    // nothing to do.
    bool synchronise();
    // After it's done, or failed: compares again.
    void synchronised(const QStringList &errors);

    // The items listed, as "path: action", with "(off)" when unticked.
    QStringList listed() const;
    // Changes what's done with one item, or leaves it alone.
    bool setAction(const QString &path, SyncItem::Action action);
    void setIncluded(const QString &path, bool included);
    QString statusText() const;
    QTreeWidget *resultsView() const { return m_results; }

signals:
    void syncRequested(const SyncPanel::Plan &plan);
    void revealRequested(const QString &path);
    void comparisonFinished();

protected:
    void changeEvent(QEvent *event) override;

private:
    void retranslate();
    void updateStatus();
    void show(const QList<SyncItem> &items, int same);
    void updateRow(QTreeWidgetItem *row);
    void showMenu(const QPoint &position);
    QString actionText(const SyncItem &item) const;
    QString sideText(const SyncItem::Side &side) const;
    void browse(QLineEdit *edit);

    QSettings *m_settings;
    Sync *m_sync;
    FolderPicker *m_picker = nullptr;
    QLabel *m_leftLabel, *m_rightLabel, *m_directionLabel, *m_excludeLabel;
    QLineEdit *m_left, *m_right, *m_exclude;
    QPushButton *m_browseLeft, *m_browseRight, *m_swap, *m_compareButton, *m_syncButton;
    QComboBox *m_direction;
    QCheckBox *m_byContents, *m_subfolders, *m_hidden, *m_deleteExtras, *m_ignoreHour;
    QTreeWidget *m_results;
    QLabel *m_status;
    class QTimer *m_statusTimer;
    // What was compared, and what was found.
    SyncQuery m_compared;
    QList<SyncItem> m_items;
    int m_same = 0;
    bool m_comparedOnce = false;
    bool m_stopped = false;
    bool m_syncing = false;
    QString m_error;
};
