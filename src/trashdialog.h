#pragma once

#include "trash.h"

#include <QDialog>

#include <functional>

class QLabel;
class QPushButton;
class QTreeWidget;

// DEL-05, DEL-06: what's in the trash, with where each item came from and
// when, to put back or delete for good; and emptying it.
class TrashDialog : public QDialog {
    Q_OBJECT

public:
    explicit TrashDialog(QWidget *parent = nullptr);

    // Reads the trash again.
    void reload();
    QList<Trash::Item> shown() const { return m_items; }
    // Selects the items whose original paths are given; for tests.
    void select(const QStringList &originalPaths);
    // Puts the selected items back; returns where they went.
    QStringList restoreSelected();
    // Deletes the selected items for good; `ask` first.
    bool deleteSelected(bool ask = true);
    // Empties the trash on a worker thread, `ask`ing first; emptied()
    // follows. False if there was nothing to do or the answer was no.
    bool emptyTrash(bool ask = true);
    QString status() const;

    // For tests: answers the "are you sure" questions instead of a window.
    static void setConfirm(std::function<bool(const QString &question)> confirm);

signals:
    // Items have been put back, at these paths.
    void restored(const QStringList &paths);
    // The trash has been emptied; `errors` says what couldn't be deleted.
    void emptied(const QStringList &errors);

private:
    bool confirm(const QString &question, const QString &action);
    void updateButtons();

    QList<Trash::Item> m_items;
    QTreeWidget *m_list;
    QLabel *m_status;
    QPushButton *m_restore;
    QPushButton *m_delete;
    QPushButton *m_empty;
};
