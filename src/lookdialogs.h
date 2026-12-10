#pragma once

#include <QDialog>
#include <QMap>
#include <QStringList>

#include "listlook.h"

class QCheckBox;
class QComboBox;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;

// Column Appearance (VIEW-03): how each column looks in Details and Power.
class ColumnLooksDialog : public QDialog {
    Q_OBJECT

public:
    // Opens at `column`, or the first.
    ColumnLooksDialog(const QMap<Column, ColumnLook> &looks, int column, QWidget *parent = nullptr);
    QMap<Column, ColumnLook> looks() const;

private:
    Column current() const;
    void show(Column column);
    void store();

    QMap<Column, ColumnLook> m_looks;
    QListWidget *m_columns;
    QLineEdit *m_title;
    QComboBox *m_color;
    QCheckBox *m_bold;
    QCheckBox *m_italic;
    QComboBox *m_align;
    QCheckBox *m_middle;
    QSpinBox *m_width;
    QCheckBox *m_reverse;
    bool m_showing = false;
};

// Which details each kind of item shows, in order: for tiles (VIEW-12) and
// for tips (VIEW-20).
class DetailFieldsDialog : public QDialog {
    Q_OBJECT

public:
    using Usual = QStringList (*)(const QString &kind);
    DetailFieldsDialog(const QString &title, const QString &about, const QMap<QString, QStringList> &fields, Usual usual,
                       int most, QWidget *parent = nullptr);
    // Only the kinds that differ from the usual.
    QMap<QString, QStringList> fields() const;

private:
    QString kind() const;
    void show();
    void store();
    void move(int by);

    QMap<QString, QStringList> m_fields;
    Usual m_usual;
    // How many fit.
    int m_most;
    QComboBox *m_kind;
    QListWidget *m_list;
    QPushButton *m_up;
    QPushButton *m_down;
    bool m_showing = false;
};
