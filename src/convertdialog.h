#pragma once

#include <QDialog>
#include <QStringList>

#include "imageconvert.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSettings;
class QSpinBox;

// FCMD-11: how the chosen pictures are converted, and where the new ones go.
class ConvertDialog : public QDialog {
    Q_OBJECT

public:
    // `other` is the folder on the other side, if there is one.
    ConvertDialog(const QStringList &pictures, const QString &other, const ImageConvert::Options &last,
                  QWidget *parent = nullptr);

    ImageConvert::Options options() const;
    // Empty for beside each picture.
    QString destination() const;

    // The choices made last time, but never to replace the originals.
    static ImageConvert::Options load(QSettings &settings);
    static void save(QSettings &settings, const ImageConvert::Options &options);

    QComboBox *formatBox() const { return m_format; }
    QComboBox *sizeBox() const { return m_size; }
    QComboBox *turnBox() const { return m_turn; }
    QComboBox *whereBox() const { return m_where; }
    QSpinBox *qualityField() const { return m_quality; }
    QSpinBox *percentField() const { return m_percent; }
    QSpinBox *widthField() const { return m_width; }
    QSpinBox *heightField() const { return m_height; }
    QCheckBox *neverEnlargeBox() const { return m_neverEnlarge; }
    QCheckBox *detailsBox() const { return m_details; }
    QCheckBox *replaceBox() const { return m_replace; }
    QLineEdit *suffixField() const { return m_suffix; }
    QLabel *exampleLabel() const { return m_example; }
    QPushButton *convertButton() const { return m_convert; }

private:
    void update();

    QStringList m_pictures;
    QSize m_firstSize;
    QComboBox *m_format, *m_size, *m_turn, *m_where;
    QSpinBox *m_quality, *m_percent, *m_width, *m_height;
    QLabel *m_times;
    QCheckBox *m_neverEnlarge, *m_details, *m_date, *m_replace;
    QLineEdit *m_suffix;
    QLabel *m_example;
    QPushButton *m_convert;
};
