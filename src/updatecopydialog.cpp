#include "updatecopydialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

UpdateCopyDialog::UpdateCopyDialog(const QString &what, const QString &where, const UpdateRule &rule, QWidget *parent)
    : QDialog(parent),
      m_missing(new QCheckBox(tr("&Not there yet"), this)),
      m_newer(new QCheckBox(tr("N&ewer than the one there"), this)),
      m_larger(new QCheckBox(tr("&Larger than the one there"), this)),
      m_smaller(new QCheckBox(tr("&Smaller than the one there"), this)),
      m_ignoreHour(new QCheckBox(tr("Dates an &hour apart are the same"), this)),
      m_seconds(new QSpinBox(this)),
      m_kilobytes(new QSpinBox(this)),
      m_buttons(new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this)) {
    setWindowTitle(tr("Update Copy"));
    m_missing->setObjectName("updateMissing");
    m_newer->setObjectName("updateNewer");
    m_larger->setObjectName("updateLarger");
    m_smaller->setObjectName("updateSmaller");
    m_ignoreHour->setObjectName("updateIgnoreHour");
    m_seconds->setObjectName("updateSeconds");
    m_kilobytes->setObjectName("updateKilobytes");
    m_ignoreHour->setToolTip(tr("Some drives, such as memory cards, keep local time, which summer time moves"));
    m_seconds->setRange(0, UpdateRule::kMostSeconds);
    m_seconds->setSuffix(tr(" s"));
    m_seconds->setToolTip(tr("USB sticks keep dates to two seconds, so a copy there can look a little older"));
    m_kilobytes->setRange(0, UpdateRule::kMostKilobytes);
    m_kilobytes->setSuffix(tr(" KB"));

    const int width = fontMetrics().averageCharWidth() * 60;
    auto *intro = new QLabel(this);
    QString folder = where;
    if (folder == QDir::homePath() || folder.startsWith(QDir::homePath() + '/'))
        folder = '~' + folder.mid(QDir::homePath().size());
    intro->setText(tr("Copy %1 to %2, taking only the files that need it.")
                       .arg(what, fontMetrics().elidedText(folder, Qt::ElideMiddle, width)));
    intro->setTextFormat(Qt::PlainText);
    intro->setWordWrap(true);
    intro->setFixedWidth(width);

    auto *take = new QGroupBox(tr("Copy files that are"), this);
    auto *list = new QVBoxLayout(take);
    for (QCheckBox *box : {m_missing, m_newer, m_larger, m_smaller})
        list->addWidget(box);

    auto *same = new QGroupBox(tr("What counts as the same"), this);
    auto *grid = new QGridLayout(same);
    auto *dates = new QLabel(tr("&Dates no further apart than:"), this);
    dates->setBuddy(m_seconds);
    auto *sizes = new QLabel(tr("S&izes no further apart than:"), this);
    sizes->setBuddy(m_kilobytes);
    grid->addWidget(dates, 0, 0);
    grid->addWidget(m_seconds, 0, 1);
    grid->addWidget(sizes, 1, 0);
    grid->addWidget(m_kilobytes, 1, 1);
    grid->addWidget(m_ignoreHour, 2, 0, 1, 3);
    grid->setColumnStretch(2, 1);

    auto *note = new QLabel(tr("The files it picks replace those there without asking. The rest are left alone, and nothing is "
                               "deleted."),
                            this);
    note->setWordWrap(true);
    note->setFixedWidth(width);
    note->setForegroundRole(QPalette::PlaceholderText);

    m_buttons->button(QDialogButtonBox::Ok)->setText(tr("&Copy"));
    connect(m_buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->setSizeConstraint(QLayout::SetFixedSize); // see ChooseFolderDialog
    layout->addWidget(intro);
    layout->addWidget(take);
    layout->addWidget(same);
    layout->addWidget(note);
    layout->addWidget(m_buttons);

    for (QCheckBox *box : {m_missing, m_newer, m_larger, m_smaller})
        connect(box, &QCheckBox::toggled, this, &UpdateCopyDialog::update);
    setRule(rule);
    m_buttons->button(QDialogButtonBox::Ok)->setFocus();
}

UpdateRule UpdateCopyDialog::rule() const {
    UpdateRule r;
    r.missing = m_missing->isChecked();
    r.newer = m_newer->isChecked();
    r.larger = m_larger->isChecked();
    r.smaller = m_smaller->isChecked();
    r.seconds = m_seconds->value();
    r.ignoreHour = m_ignoreHour->isChecked();
    r.kilobytes = m_kilobytes->value();
    return r;
}

void UpdateCopyDialog::setRule(const UpdateRule &r) {
    m_missing->setChecked(r.missing);
    m_newer->setChecked(r.newer);
    m_larger->setChecked(r.larger);
    m_smaller->setChecked(r.smaller);
    m_seconds->setValue(r.seconds);
    m_ignoreHour->setChecked(r.ignoreHour);
    m_kilobytes->setValue(r.kilobytes);
    update();
}

void UpdateCopyDialog::update() {
    m_seconds->setEnabled(m_newer->isChecked());
    m_ignoreHour->setEnabled(m_newer->isChecked());
    m_kilobytes->setEnabled(m_larger->isChecked() || m_smaller->isChecked());
    // With nothing ticked there's nothing to copy.
    m_buttons->button(QDialogButtonBox::Ok)->setEnabled(!rule().isEmpty());
}
