#pragma once

#include "updaterule.h"

#include <QDialog>

class QCheckBox;
class QDialogButtonBox;
class QSpinBox;

// Edit > Update Copy… (COPY-04): which files to copy.
class UpdateCopyDialog : public QDialog {
    Q_OBJECT

public:
    // `what` names the items ("“photos”", "3 items"), `where` is the folder
    // they go to.
    UpdateCopyDialog(const QString &what, const QString &where, const UpdateRule &rule, QWidget *parent = nullptr);

    UpdateRule rule() const;
    void setRule(const UpdateRule &rule);

private:
    void update();

    QCheckBox *m_missing, *m_newer, *m_larger, *m_smaller, *m_ignoreHour;
    QSpinBox *m_seconds, *m_kilobytes;
    QDialogButtonBox *m_buttons;
};
