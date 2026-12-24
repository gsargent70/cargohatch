#include "placeedit.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QSpinBox>

using NameParts::Place;

PlaceEdit::PlaceEdit(QWidget *parent)
    : QWidget(parent), m_by(new QComboBox(this)), m_count(new QSpinBox(this)), m_text(new QLineEdit(this)), m_which(new QComboBox(this)) {
    m_by->addItem(tr("Characters from the start"), int(Place::By::Start));
    m_by->addItem(tr("Characters from the end"), int(Place::By::End));
    m_by->addItem(tr("Before this text"), int(Place::By::Before));
    m_by->addItem(tr("After this text"), int(Place::By::After));
    m_count->setRange(0, 255);
    m_text->setPlaceholderText(QStringLiteral("("));
    addWhich(m_which);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_by);
    layout->addWidget(m_count);
    layout->addWidget(m_text, 1);
    layout->addWidget(m_which);
    layout->addStretch();
    setFocusProxy(m_by);
    updateParts();
    connect(m_by, &QComboBox::currentIndexChanged, this, [this] {
        updateParts();
        emit changed();
    });
    connect(m_count, &QSpinBox::valueChanged, this, &PlaceEdit::changed);
    connect(m_text, &QLineEdit::textChanged, this, &PlaceEdit::changed);
    connect(m_which, &QComboBox::currentIndexChanged, this, &PlaceEdit::changed);
}

void PlaceEdit::updateParts() {
    const auto by = Place::By(m_by->currentData().toInt());
    const bool text = by == Place::By::Before || by == Place::By::After;
    m_count->setVisible(!text);
    m_text->setVisible(text);
    m_which->setVisible(text);
}

Place PlaceEdit::place() const {
    Place place;
    place.by = Place::By(m_by->currentData().toInt());
    place.count = m_count->value();
    place.text = m_text->text();
    place.which = m_which->currentData().toInt();
    return place;
}

void PlaceEdit::setPlace(const Place &place) {
    const QSignalBlocker quiet(this);
    m_by->setCurrentIndex(m_by->findData(int(place.by)));
    m_count->setValue(place.count);
    m_text->setText(place.text);
    chooseWhich(m_which, place.which);
}

void PlaceEdit::addWhich(QComboBox *box) {
    box->addItem(tr("the first"), 1);
    box->addItem(tr("the second"), 2);
    box->addItem(tr("the third"), 3);
    box->addItem(tr("the fourth"), 4);
    box->addItem(tr("the fifth"), 5);
    box->addItem(tr("the last"), -1);
    box->addItem(tr("the second to last"), -2);
}

void PlaceEdit::chooseWhich(QComboBox *box, int which) {
    if (box->findData(which) < 0)
        box->addItem(QString::number(which), which);
    box->setCurrentIndex(box->findData(which));
}

QList<QWidget *> PlaceEdit::parts() const {
    return {m_by, m_count, m_text, m_which};
}
