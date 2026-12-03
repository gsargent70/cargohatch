#pragma once

#include <QDialog>

#include "folderpairs.h"

class FolderPicker;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

// One pair of folders (LST-25).
class FolderPairEditDialog : public QDialog {
    Q_OBJECT

public:
    FolderPairEditDialog(const QString &title, const FolderPairs::Pair &pair, FolderPicker *picker,
                         QWidget *parent = nullptr);
    FolderPairs::Pair pair() const;

private:
    void validate();
    QPushButton *browseButton(QLineEdit *field);

    QLineEdit *m_folder, *m_partner;
    QCheckBox *m_pattern, *m_automatic, *m_turnsOnDual, *m_locks;
    QLabel *m_note;
    QPushButton *m_ok;
    QList<QPushButton *> m_browse;
    FolderPicker *m_picker;
};

// Go → Paired Folders → Edit Paired Folders…
class FolderPairsDialog : public QDialog {
    Q_OBJECT

public:
    FolderPairsDialog(const QList<FolderPairs::Pair> &pairs, FolderPicker *picker, QWidget *parent = nullptr);
    QList<FolderPairs::Pair> pairs() const { return m_pairs; }

private:
    void fill();
    void updateButtons();
    int selected() const;
    void edit(int index, const QString &title, const FolderPairs::Pair &pair);

    QList<FolderPairs::Pair> m_pairs;
    FolderPicker *m_picker;
    QTreeWidget *m_list;
    QPushButton *m_edit, *m_delete;
};
