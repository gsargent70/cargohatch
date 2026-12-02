#pragma once

#include "foldersize.h"

#include <QDialog>
#include <QHash>
#include <QTimer>

#include <memory>

class QFormLayout;
class QLabel;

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

signals:
    // The count has finished.
    void counted();

private:
    void addLine(const QString &name, const QString &label, const QString &text);
    void setLine(const QString &name, const QString &text);
    void showCount();

    QStringList m_paths;
    bool m_singleFolder = false;
    bool m_local = true;
    QFormLayout *m_form = nullptr;
    QHash<QString, QLabel *> m_values;
    QHash<QString, QString> m_texts;
    int m_valueWidth = 0;
    std::shared_ptr<FolderSize::Count> m_count;
    QTimer m_poll;
};
