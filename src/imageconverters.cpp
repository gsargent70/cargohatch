#include "imageconverters.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include "imageformats.h"

ImageConvertersDialog::ImageConvertersDialog(const QStringList &lines, bool useImageMagick, QWidget *parent)
    : QDialog(parent),
      m_lines(new QPlainTextEdit(this)),
      m_magick(new QCheckBox(this)),
      m_problems(new QLabel(this)) {
    setWindowTitle(tr("Image Converters"));
    auto *about = new QLabel(tr("Pictures CargoHatch can't read itself can be shown through another program. "
                                "One converter to a line: the extensions, a colon, then the command, with %f "
                                "where the file goes. The command writes the picture to its output, as PNG or "
                                "any kind CargoHatch reads."),
                             this);
    about->setWordWrap(true);
    m_lines->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_lines->setPlaceholderText(tr("jxl: djxl %f - --output_format png\nheic heif: magick %f png:-"));
    m_lines->setPlainText(lines.join('\n'));
    m_lines->setLineWrapMode(QPlainTextEdit::NoWrap);
    const bool installed = !ImageFormats::imageMagick().isEmpty();
    m_magick->setText(installed ? tr("Use ImageMagick for other pictures CargoHatch can't read")
                                : tr("Use ImageMagick for other pictures CargoHatch can't read (not installed)"));
    m_magick->setChecked(useImageMagick);
    m_problems->setWordWrap(true);
    m_problems->setTextFormat(Qt::PlainText);
    m_problems->setForegroundRole(QPalette::PlaceholderText);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_ok = buttons->button(QDialogButtonBox::Ok);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(about);
    layout->addWidget(m_lines, 1);
    layout->addWidget(m_problems);
    layout->addWidget(m_magick);
    layout->addWidget(buttons);
    connect(m_lines, &QPlainTextEdit::textChanged, this, &ImageConvertersDialog::validate);
    resize(580, 360);
    validate();
}

QStringList ImageConvertersDialog::lines() const {
    QStringList list;
    for (const QString &line : m_lines->toPlainText().split('\n'))
        if (!line.trimmed().isEmpty())
            list << line.trimmed();
    return list;
}

bool ImageConvertersDialog::useImageMagick() const {
    return m_magick->isChecked();
}

void ImageConvertersDialog::validate() {
    QStringList errors;
    ImageFormats::parse(m_lines->toPlainText().split('\n'), &errors);
    m_problems->setText(errors.join('\n'));
    m_problems->setVisible(!errors.isEmpty());
    m_ok->setEnabled(errors.isEmpty());
}
