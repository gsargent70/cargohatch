#include "tabsizedialog.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace {

QSpinBox *widthBox(int value, QWidget *parent) {
    auto *box = new QSpinBox(parent);
    box->setRange(TabSizing::kSmallest, TabSizing::kLargest);
    box->setSingleStep(10);
    box->setSuffix(QObject::tr(" px"));
    box->setValue(value);
    return box;
}

} // namespace

TabSizeDialog::TabSizeDialog(const TabSizing &s, QWidget *parent)
    : QDialog(parent),
      m_sameSize(new QCheckBox(tr("Make every tab the same size"), this)),
      m_widest(new QRadioButton(tr("As wide as the widest"), this)),
      m_fixed(new QRadioButton(tr("Width:"), this)),
      m_fixedWidth(widthBox(s.fixedWidth, this)),
      m_maxOn(new QCheckBox(tr("No wider than:"), this)),
      m_maxWidth(widthBox(s.maxWidth, this)),
      m_minOn(new QCheckBox(tr("No narrower than:"), this)),
      m_minWidth(widthBox(s.minWidth, this)),
      m_shrink(new QCheckBox(tr("Shrink tabs to fit before scrolling"), this)),
      m_verticalAuto(new QRadioButton(tr("As wide as the widest name, up to %1 px")
                                          .arg(TabSizing::kMaxVerticalWidth), this)),
      m_verticalFixed(new QRadioButton(tr("Width:"), this)),
      m_verticalWidth(widthBox(s.verticalWidth, this)) {
    setWindowTitle(tr("Tab Sizes"));
    m_sameSize->setChecked(s.sameSize);
    (s.fixed ? m_fixed : m_widest)->setChecked(true);
    m_maxOn->setChecked(s.maxOn);
    m_minOn->setChecked(s.minOn);
    m_shrink->setChecked(s.shrinkToFit);
    (s.verticalFixed ? m_verticalFixed : m_verticalAuto)->setChecked(true);
    m_shrink->setToolTip(tr("When there's no room for every tab, they get narrower, down to the smallest size "
                            "allowed, before the bar scrolls."));

    // The two pairs of radio buttons are separate choices.
    auto *across = new QButtonGroup(this);
    across->addButton(m_widest);
    across->addButton(m_fixed);
    auto *down = new QButtonGroup(this);
    down->addButton(m_verticalAuto);
    down->addButton(m_verticalFixed);

    auto *horizontal = new QGroupBox(tr("Tabs along the top or bottom"), this);
    auto *grid = new QGridLayout(horizontal);
    grid->setColumnMinimumWidth(0, 20);
    grid->addWidget(m_sameSize, 0, 0, 1, 3);
    grid->addWidget(m_widest, 1, 1, 1, 2);
    grid->addWidget(m_fixed, 2, 1);
    grid->addWidget(m_fixedWidth, 2, 2);
    grid->addWidget(m_maxOn, 3, 0, 1, 2);
    grid->addWidget(m_maxWidth, 3, 2);
    grid->addWidget(m_minOn, 4, 0, 1, 2);
    grid->addWidget(m_minWidth, 4, 2);
    grid->addWidget(m_shrink, 5, 0, 1, 3);
    grid->setColumnStretch(3, 1);

    auto *vertical = new QGroupBox(tr("Tabs down the side"), this);
    auto *side = new QGridLayout(vertical);
    side->addWidget(m_verticalAuto, 0, 0, 1, 2);
    side->addWidget(m_verticalFixed, 1, 0);
    side->addWidget(m_verticalWidth, 1, 1);
    side->setColumnStretch(2, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel |
                                             QDialogButtonBox::RestoreDefaults, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, this, [this] {
        const TabSizing d;
        {
        // One change for the lot, not one for each control.
        const QSignalBlocker block(this);
        m_sameSize->setChecked(d.sameSize);
        (d.fixed ? m_fixed : m_widest)->setChecked(true);
        m_fixedWidth->setValue(d.fixedWidth);
        m_maxOn->setChecked(d.maxOn);
        m_maxWidth->setValue(d.maxWidth);
        m_minOn->setChecked(d.minOn);
        m_minWidth->setValue(d.minWidth);
        m_shrink->setChecked(d.shrinkToFit);
        (d.verticalFixed ? m_verticalFixed : m_verticalAuto)->setChecked(true);
        m_verticalWidth->setValue(d.verticalWidth);
        }
        update();
    });

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(horizontal);
    layout->addWidget(vertical);
    layout->addWidget(buttons);

    for (QCheckBox *box : {m_sameSize, m_maxOn, m_minOn, m_shrink})
        connect(box, &QCheckBox::toggled, this, &TabSizeDialog::update);
    for (QRadioButton *button : {m_widest, m_fixed, m_verticalAuto, m_verticalFixed})
        connect(button, &QRadioButton::toggled, this, &TabSizeDialog::update);
    // The minimum and maximum can't cross: moving one past the other takes
    // the other with it.
    connect(m_maxWidth, &QSpinBox::valueChanged, this, [this](int value) {
        if (m_minOn->isChecked() && m_minWidth->value() > value)
            m_minWidth->setValue(value);
        update();
    });
    connect(m_minWidth, &QSpinBox::valueChanged, this, [this](int value) {
        if (m_maxOn->isChecked() && m_maxWidth->value() < value)
            m_maxWidth->setValue(value);
        update();
    });
    for (QSpinBox *box : {m_fixedWidth, m_verticalWidth})
        connect(box, &QSpinBox::valueChanged, this, &TabSizeDialog::update);
    update();
}

TabSizing TabSizeDialog::sizing() const {
    TabSizing s;
    s.sameSize = m_sameSize->isChecked();
    s.fixed = m_fixed->isChecked();
    s.fixedWidth = m_fixedWidth->value();
    s.maxOn = m_maxOn->isChecked();
    s.maxWidth = m_maxWidth->value();
    s.minOn = m_minOn->isChecked();
    s.minWidth = m_minWidth->value();
    s.shrinkToFit = m_shrink->isChecked();
    s.verticalFixed = m_verticalFixed->isChecked();
    s.verticalWidth = m_verticalWidth->value();
    return s;
}

void TabSizeDialog::update() {
    const bool same = m_sameSize->isChecked();
    m_widest->setEnabled(same);
    m_fixed->setEnabled(same);
    m_fixedWidth->setEnabled(same && m_fixed->isChecked());
    // A set width is exact, so limits don't apply to it.
    const bool limits = !(same && m_fixed->isChecked());
    m_maxOn->setEnabled(limits);
    m_maxWidth->setEnabled(limits && m_maxOn->isChecked());
    m_minOn->setEnabled(limits);
    m_minWidth->setEnabled(limits && m_minOn->isChecked());
    m_verticalWidth->setEnabled(m_verticalFixed->isChecked());
    if (!signalsBlocked())
        emit changed(sizing());
}
