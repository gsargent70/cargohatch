#pragma once

#include "tabbar.h"

#include <QDialog>

class QCheckBox;
class QRadioButton;
class QSpinBox;

// Settings > Tabs > Tab Sizes… (TAB-03). The window's tabs change as the
// choices do, so the effect shows before OK; Cancel puts them back.
class TabSizeDialog : public QDialog {
    Q_OBJECT

public:
    explicit TabSizeDialog(const TabSizing &sizing, QWidget *parent = nullptr);
    TabSizing sizing() const;

    // For tests.
    QCheckBox *sameSizeBox() const { return m_sameSize; }
    QRadioButton *fixedButton() const { return m_fixed; }
    QSpinBox *fixedWidthBox() const { return m_fixedWidth; }
    QCheckBox *maxBox() const { return m_maxOn; }
    QSpinBox *maxWidthBox() const { return m_maxWidth; }
    QCheckBox *minBox() const { return m_minOn; }
    QSpinBox *minWidthBox() const { return m_minWidth; }
    QCheckBox *shrinkBox() const { return m_shrink; }
    QRadioButton *verticalFixedButton() const { return m_verticalFixed; }
    QSpinBox *verticalWidthBox() const { return m_verticalWidth; }

signals:
    void changed(const TabSizing &sizing);

private:
    void update();

    QCheckBox *m_sameSize;
    QRadioButton *m_widest, *m_fixed;
    QSpinBox *m_fixedWidth;
    QCheckBox *m_maxOn;
    QSpinBox *m_maxWidth;
    QCheckBox *m_minOn;
    QSpinBox *m_minWidth;
    QCheckBox *m_shrink;
    QRadioButton *m_verticalAuto, *m_verticalFixed;
    QSpinBox *m_verticalWidth;
};
