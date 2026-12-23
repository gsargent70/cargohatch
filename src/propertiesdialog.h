#pragma once

#include "foldersize.h"

#include <QDialog>
#include <QHash>
#include <QTimer>

#include <memory>

class QCheckBox;
class QComboBox;
class QDateTimeEdit;
class QFormLayout;
class QLabel;
class QPushButton;
class QSpinBox;

// FCMD-13: what there is to know about the selected items, in a window of
// its own that can stay open beside the list. Folders are added up on a
// worker thread, the numbers growing as it goes; closing the window stops
// the count.
class PropertiesDialog : public QDialog {
    Q_OBJECT

public:
    explicit PropertiesDialog(const QStringList &paths, QWidget *parent = nullptr);
    ~PropertiesDialog() override;

    // The text shown for a line, by its name ("size", "contains", "type",
    // "location", "modified", "permissions"…); empty if it isn't shown.
    // For tests.
    QString value(const QString &line) const;
    bool isCounting() const { return m_poll.isActive(); }

    // The access a set of permission bits gives, in words: "Read and
    // write", "Read only", "No access". Folders say "open" for x.
    static QString accessText(bool read, bool write, bool execute, bool folder);

    // FCMD-03: whether the items can be changed here (the user owns them,
    // and they aren't in an archive), and the controls that change them,
    // for tests: who is 0 owner, 1 group, 2 everyone else; what is 0 read,
    // 1 write, 2 run or open.
    bool canChange() const { return m_apply; }
    QCheckBox *accessBox(int who, int what) const { return m_bits[who][what]; }
    QComboBox *groupChoice() const { return m_group; }
    QCheckBox *dateChoice() const { return m_setDate; }
    QDateTimeEdit *dateEdit() const { return m_date; }
    QCheckBox *insideChoice() const { return m_inside; }
    // Makes the changes chosen, on a worker thread; applied() follows.
    void apply();

signals:
    // The count has finished.
    void counted();
    // The changes have been made; `errors` says what couldn't be.
    void applied(const QStringList &errors);

private:
    void addLine(const QString &name, const QString &label, const QString &text);
    void setLine(const QString &name, const QString &text);
    void showCount();
    void addEditor(class QVBoxLayout *layout, bool anyFolder);
    void readAccess();

    QStringList m_paths;
    bool m_singleFolder = false;
    bool m_local = true;
    QFormLayout *m_form = nullptr;
    QHash<QString, QLabel *> m_values;
    QHash<QString, QString> m_texts;
    int m_valueWidth = 0;
    std::shared_ptr<FolderSize::Count> m_count;
    QTimer m_poll;
    QCheckBox *m_bits[3][3] = {};
    QComboBox *m_group = nullptr;
    QCheckBox *m_setDate = nullptr;
    QDateTimeEdit *m_date = nullptr;
    QComboBox *m_dateHow = nullptr, *m_dateUnit = nullptr;
    QSpinBox *m_dateBy = nullptr;
    QCheckBox *m_inside = nullptr;
    QPushButton *m_apply = nullptr;
    QLabel *m_result = nullptr;
};
