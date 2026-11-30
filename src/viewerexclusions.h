#pragma once

#include <QDialog>

class QCheckBox;
class QPlainTextEdit;

// Settings > Viewer Pane > Folders Without Previews… (VWR-12): where the
// viewer pane shows only a file's details, without opening it.
class ViewerExclusionsDialog : public QDialog {
    Q_OBJECT

public:
    // `current` is the folder Add Current Folder adds.
    ViewerExclusionsDialog(const QStringList &patterns, bool network, const QString &current,
                           QWidget *parent = nullptr);

    // One per line, with blank lines and repeats left out.
    QStringList patterns() const;
    bool network() const;

    QPlainTextEdit *patternField() const { return m_patterns; }
    QCheckBox *networkBox() const { return m_network; }
    void addCurrentFolder();

private:
    QPlainTextEdit *m_patterns;
    QCheckBox *m_network;
    QString m_current;
};
