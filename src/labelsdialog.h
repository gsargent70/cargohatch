#pragma once

#include "labels.h"

#include <QDialog>

class QComboBox;
class QDialogButtonBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

// FCMD-05: the labels to choose from, in the order menus have them: their
// names and colours, more of them, or fewer.
class LabelsDialog : public QDialog {
    Q_OBJECT

public:
    explicit LabelsDialog(const QList<Labels::Label> &labels, QWidget *parent = nullptr);

    // Without any that has no name, or another's. One that was renamed keeps
    // what it was called, as files have it by that.
    QList<Labels::Label> labels() const;

    void addLabel();
    void removeSelected();
    void moveSelected(int by);
    QTreeWidget *list() const { return m_list; }

private:
    void append(const Labels::Label &label);
    QComboBox *colorBox(const QString &color);
    void updateButtons();
    void check();
    static Labels::Label asWas(const QTreeWidgetItem *item, const QString &name);

    QTreeWidget *m_list;
    QList<Labels::Label> m_removed; // renamed before that
    QLabel *m_note;
    QDialogButtonBox *m_buttons;
    QPushButton *m_remove, *m_up, *m_down;
};

// FCMD-04: what's noted of a file, or the same for several.
class CommentDialog : public QDialog {
    Q_OBJECT

public:
    // `differ`: they have different comments now, so none is shown.
    CommentDialog(const QString &what, const QString &comment, bool differ, QWidget *parent = nullptr);
    QString comment() const;
    QPlainTextEdit *field() const { return m_text; }

private:
    void check();

    QPlainTextEdit *m_text;
    QLabel *m_note;
    QDialogButtonBox *m_buttons;
};
