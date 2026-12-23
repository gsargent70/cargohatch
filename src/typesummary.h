#pragma once

#include <QDialog>
#include <QTimer>

#include <memory>

class QLabel;
class QPushButton;
class QTreeWidget;

// FCMD-18: how many files of each type there are in some files and folders,
// and what they take up: a row for each kind (Pictures, Music and so on),
// with one for each extension inside. The count runs on a worker thread, as
// in Properties; closing the window stops it.
class TypeSummaryDialog : public QDialog {
    Q_OBJECT

public:
    explicit TypeSummaryDialog(const QStringList &paths, QWidget *parent = nullptr);
    ~TypeSummaryDialog() override;

    bool isCounting() const { return m_poll.isActive(); }
    QTreeWidget *list() const { return m_list; }
    // The line above the list: how much there is altogether.
    QString total() const;
    // What Copy puts on the clipboard: a line for each extension, with tabs
    // between the kind, the type, the files and the bytes, for a spreadsheet.
    QString copyText() const;

    // The extension a file counts under, in lower case; empty for none. What
    // follows the dot in "Notes. Final version" isn't one.
    static QString extensionOf(const QString &name);

signals:
    void counted();

private:
    struct Tally;
    void showCount();
    void fill();

    std::shared_ptr<Tally> m_tally;
    QTimer m_poll;
    QLabel *m_total;
    QTreeWidget *m_list;
    QPushButton *m_copy;
};
