#pragma once

#include "taboptions.h"

#include <QDialog>

class QComboBox;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

// TAB-22: the rules that colour tabs by their folder (TAB-10), in order:
// the first that matches a tab's folder gives it its colour. Rules are also
// made from a tab's Colour menu; here they can be seen, changed, reordered
// and removed.
class TabColorsDialog : public QDialog {
    Q_OBJECT

public:
    // `current` is the folder Add Current Folder adds.
    TabColorsDialog(const QList<TabOptions::ColorRule> &rules, const QString &current, QWidget *parent = nullptr);

    // The rules as they stand, leaving out any without a folder.
    QList<TabOptions::ColorRule> rules() const;

    // What the buttons do, for tests.
    void addRule(const QString &pattern, const QString &color = {});
    void addCurrentFolder();
    void removeSelected();
    void moveSelected(int by);
    QTreeWidget *list() const { return m_list; }

private:
    QComboBox *colorBox(const QString &color);
    void updateButtons();

    QTreeWidget *m_list;
    QPushButton *m_addCurrent, *m_remove, *m_up, *m_down;
    QString m_current;
};
