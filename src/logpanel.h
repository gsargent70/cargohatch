#pragma once

#include <QWidget>

class QLabel;
class QPushButton;
class QTreeWidget;

// FCMD-16: the utility panel's Log page. What file operations did, newest
// first, each with its steps and any problems, and Undo and Redo (FCMD-15).
class LogPanel : public QWidget {
    Q_OBJECT

public:
    explicit LogPanel(QWidget *parent = nullptr);
    QTreeWidget *list() const { return m_list; }
    // The operations listed, newest first, as "title: result".
    QStringList listed() const;

signals:
    void undoRequested();
    void redoRequested();

protected:
    void changeEvent(QEvent *event) override;

private:
    void fill();
    void retranslate();

    QTreeWidget *m_list;
    QPushButton *m_undo, *m_redo, *m_clear;
    QLabel *m_note;
};
