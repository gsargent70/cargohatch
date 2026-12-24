#pragma once

#include "nameparts.h"

#include <QWidget>

class QComboBox;
class QLineEdit;
class QSpinBox;

// Chooses a place in a name (REN-15, REN-16, REN-25): so many characters from
// the start or the end, or just before or after some text.
class PlaceEdit : public QWidget {
    Q_OBJECT

public:
    explicit PlaceEdit(QWidget *parent = nullptr);

    NameParts::Place place() const;
    void setPlace(const NameParts::Place &place);

    // "the first", "the last"… for NameParts' ways of saying which one.
    static void addWhich(QComboBox *box);
    // Chooses `which`, adding it to the list if it isn't one of those.
    static void chooseWhich(QComboBox *box, int which);

    // In order, for the Tab key.
    QList<QWidget *> parts() const;

signals:
    void changed();

private:
    void updateParts();

    QComboBox *m_by;
    QSpinBox *m_count;
    QLineEdit *m_text;
    QComboBox *m_which;
};
