#pragma once

#include <QDialog>

class QCheckBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;

// Settings > Viewer Pane > Image Converters… (VWR-08): commands that turn
// pictures CargoHatch can't read into ones it can, and whether ImageMagick
// is used for the rest.
class ImageConvertersDialog : public QDialog {
    Q_OBJECT

public:
    ImageConvertersDialog(const QStringList &lines, bool useImageMagick, QWidget *parent = nullptr);
    // The lines as typed, without blank ones.
    QStringList lines() const;
    bool useImageMagick() const;
    QPlainTextEdit *field() const { return m_lines; }

private:
    void validate();

    QPlainTextEdit *m_lines;
    QCheckBox *m_magick;
    QLabel *m_problems;
    QPushButton *m_ok;
};
