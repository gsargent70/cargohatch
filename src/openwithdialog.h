#pragma once

#include "applications.h"

#include <QDialog>

class QCheckBox;
class QLineEdit;
class QListWidget;

// FCMD-19: choosing any application to open files with, those that say
// they open the type first, with a choice to make it the default.
class OpenWithDialog : public QDialog {
    Q_OBJECT

public:
    // `mimeName` is the files' one type, or empty if they're of several,
    // when the default can't be set.
    OpenWithDialog(const QStringList &files, const QString &mimeName, QWidget *parent = nullptr);

    Applications::App chosen() const;
    bool makeDefault() const;
    // For tests.
    QLineEdit *filter() const { return m_filter; }
    QListWidget *list() const { return m_list; }
    QCheckBox *defaultChoice() const { return m_default; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void refilter();

    QList<Applications::App> m_apps;
    QLineEdit *m_filter;
    QListWidget *m_list;
    QCheckBox *m_default = nullptr;
};
