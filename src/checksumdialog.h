#pragma once

#include "checksums.h"

#include <QDialog>

#include <memory>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

// FCMD-09: the checksums of the selected files, worked out one file after
// another on a worker thread, with a box to paste the checksum a website
// gives and see which file, if any, it matches. Choosing another kind of
// checksum starts again; closing the window stops it.
class ChecksumDialog : public QDialog {
    Q_OBJECT

public:
    explicit ChecksumDialog(const QStringList &files, QWidget *parent = nullptr);
    ~ChecksumDialog() override;

    void setAlgorithm(Checksums::Algorithm algorithm);
    Checksums::Algorithm algorithm() const;
    // The checksum worked out for a file, empty until it's done.
    QString checksum(const QString &file) const;
    bool isWorking() const { return m_pending > 0; }
    // Pastes into the box to compare with; for tests.
    void compareWith(const QString &text);
    // What the comparison says: "Matches report.pdf." and so on.
    QString comparison() const;
    // The text Copy puts on the clipboard: one "checksum  name" line for
    // each file, as sha256sum writes them, or the checksum alone for one.
    QString copyText() const;

    // The kind chosen last, for the next window.
    static Checksums::Algorithm lastAlgorithm();

signals:
    // Every file's checksum is done.
    void finished();

private:
    void start();
    void compare();

    QStringList m_files;
    QComboBox *m_algorithm;
    QTreeWidget *m_list;
    QLineEdit *m_compare;
    QLabel *m_result;
    QPushButton *m_copy;
    QStringList m_sums;
    int m_pending = 0;
    std::shared_ptr<std::atomic<bool>> m_cancel;
};
