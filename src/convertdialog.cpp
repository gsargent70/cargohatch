#include "convertdialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QVBoxLayout>

#include "fileops.h"
#include "filetags.h"

using ImageConvert::Options;

namespace {

const ImageConvert::Turn kTurns[] = {{false, 0}, {false, 1}, {false, 3}, {false, 2}, {true, 0}, {true, 2}};

} // namespace

ConvertDialog::ConvertDialog(const QStringList &pictures, const QString &other, const Options &last, QWidget *parent)
    : QDialog(parent),
      m_pictures(pictures),
      m_format(new QComboBox(this)),
      m_size(new QComboBox(this)),
      m_turn(new QComboBox(this)),
      m_where(new QComboBox(this)),
      m_quality(new QSpinBox(this)),
      m_percent(new QSpinBox(this)),
      m_width(new QSpinBox(this)),
      m_height(new QSpinBox(this)),
      m_times(new QLabel(QStringLiteral("×"), this)),
      m_neverEnlarge(new QCheckBox(tr("&Never make a picture bigger"), this)),
      m_details(new QCheckBox(tr("&Keep the date taken, camera, place and other details"), this)),
      m_date(new QCheckBox(tr("Keep the file's &date"), this)),
      m_replace(new QCheckBox(tr("&Move the originals to the trash"), this)),
      m_suffix(new QLineEdit(last.suffix, this)),
      m_example(new QLabel(this)) {
    setWindowTitle(pictures.size() == 1 ? tr("Convert %1").arg(QFileInfo(pictures.first()).fileName())
                                        : tr("Convert %n Pictures", nullptr, int(pictures.size())));
    if (!pictures.isEmpty()) {
        QImageReader reader(pictures.first());
        m_firstSize = reader.size();
        if (reader.transformation() & QImageIOHandler::TransformationRotate90)
            m_firstSize.transpose();
    }

    m_format->addItem(tr("Same as the original"), QString());
    for (const ImageConvert::Format &format : ImageConvert::formats())
        if (format.available)
            m_format->addItem(format.title, format.id);
    m_format->setCurrentIndex(qMax(0, m_format->findData(last.format)));
    m_quality->setRange(1, 100);
    m_quality->setValue(last.quality);
    m_quality->setToolTip(tr("Higher looks better and takes more room; 90 is hard to tell from the original"));

    m_size->addItem(tr("As it is"));
    m_size->addItem(tr("Percentage"));
    m_size->addItem(tr("To fit within"));
    m_size->setCurrentIndex(int(last.size));
    m_percent->setRange(1, 1000);
    m_percent->setSuffix(QStringLiteral(" %"));
    m_percent->setValue(last.percent);
    for (QSpinBox *side : {m_width, m_height})
        side->setRange(1, 65500);
    m_width->setAccessibleName(tr("Width"));
    m_height->setAccessibleName(tr("Height"));
    m_width->setValue(last.within.width());
    m_height->setValue(last.within.height());
    m_neverEnlarge->setChecked(last.neverEnlarge);

    m_turn->addItems({tr("Not at all"), tr("To the right"), tr("To the left"), tr("Upside down"), tr("Mirror left to right"),
                      tr("Mirror top to bottom")});
    for (int i = 0; i < int(std::size(kTurns)); ++i)
        if (kTurns[i] == last.turn)
            m_turn->setCurrentIndex(i);

    m_where->addItem(tr("Beside each picture"), QString());
    if (!other.isEmpty())
        m_where->addItem(tr("On the other side: %1").arg(other), other);
    m_suffix->setPlaceholderText(tr("such as -small"));
    m_date->setChecked(last.keepDate);
    m_details->setChecked(last.keepDetails);
    m_replace->setToolTip(tr("Each once its new picture is made. Undo brings them back."));
    m_example->setForegroundRole(QPalette::PlaceholderText);
    m_example->setTextFormat(Qt::PlainText);
    m_example->setWordWrap(true);
    m_example->setMinimumHeight(fontMetrics().lineSpacing() * 2);

    auto *sizes = new QHBoxLayout;
    sizes->addWidget(m_size, 1);
    sizes->addWidget(m_percent);
    sizes->addWidget(m_width);
    sizes->addWidget(m_times);
    sizes->addWidget(m_height);
    auto *form = new QFormLayout;
    form->addRow(tr("&Type:"), m_format);
    form->addRow(tr("&Quality:"), m_quality);
    auto *sizeLabel = new QLabel(tr("&Size:"), this);
    sizeLabel->setBuddy(m_size);
    form->addRow(sizeLabel, sizes);
    form->addRow(QString(), m_neverEnlarge);
    form->addRow(tr("T&urn:"), m_turn);
    form->addRow(tr("&Put them:"), m_where);
    form->addRow(tr("&Add to the names:"), m_suffix);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    m_convert = buttons->addButton(tr("Convert"), QDialogButtonBox::AcceptRole);
    m_convert->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->setSizeConstraint(QLayout::SetFixedSize); // see ChooseFolderDialog
    layout->addLayout(form);
    layout->addWidget(m_details);
    layout->addWidget(m_date);
    layout->addWidget(m_replace);
    layout->addWidget(m_example);
    layout->addWidget(buttons);

    for (QComboBox *box : {m_format, m_size, m_turn, m_where})
        connect(box, &QComboBox::currentIndexChanged, this, [this] { update(); });
    for (QSpinBox *field : {m_quality, m_percent, m_width, m_height})
        connect(field, &QSpinBox::valueChanged, this, [this] { update(); });
    for (QCheckBox *box : {m_neverEnlarge, m_details, m_date, m_replace})
        connect(box, &QCheckBox::toggled, this, [this] { update(); });
    connect(m_suffix, &QLineEdit::textChanged, this, [this] { update(); });
    update();
}

Options ConvertDialog::options() const {
    Options o;
    o.format = m_format->currentData().toString();
    o.quality = m_quality->value();
    o.size = Options::Size(m_size->currentIndex());
    o.percent = m_percent->value();
    o.within = QSize(m_width->value(), m_height->value());
    o.neverEnlarge = m_neverEnlarge->isChecked();
    o.turn = kTurns[m_turn->currentIndex()];
    o.suffix = m_suffix->text();
    // Even where they can't be: then each picture that has some says so, and
    // isn't taken away.
    o.keepDetails = m_details->isChecked();
    o.keepDate = m_date->isChecked();
    o.replace = m_replace->isChecked();
    return o;
}

QString ConvertDialog::destination() const {
    return m_where->currentData().toString();
}

void ConvertDialog::update() {
    const Options o = options();
    const ImageConvert::Format format = ImageConvert::formatOf(o.format);
    m_quality->setEnabled(o.format.isEmpty() || format.lossy);
    m_percent->setVisible(o.size == Options::Size::Percent);
    for (QWidget *field : std::initializer_list<QWidget *>{m_width, m_times, m_height})
        field->setVisible(o.size == Options::Size::Within);
    m_neverEnlarge->setEnabled(o.size != Options::Size::Same);
    const bool tool = FileTags::canRead(FileTags::Kind::Picture);
    m_details->setEnabled(o.format.isEmpty() || format.details);
    m_details->setToolTip(!m_details->isEnabled() ? tr("This kind of picture has no room for them.")
                          : tool                  ? QString()
                                                  : tr("This needs ExifTool (the perl-image-exiftool package)."));

    QString example;
    const bool fits = !o.suffix.contains('/') && !o.suffix.contains(QChar(0));
    if (!fits) {
        example = tr("A name can't have a / in it.");
    } else if (!m_pictures.isEmpty()) {
        const QFileInfo first(m_pictures.first());
        QString name = ImageConvert::nameFor(first.filePath(), o);
        // Kept beside the original, it can't have the same name.
        if (destination().isEmpty() && !m_replace->isChecked() && name.compare(first.fileName(), Qt::CaseInsensitive) == 0)
            name = FileOperation::freeName(first.path(), name);
        example = tr("%1 becomes %2").arg(first.fileName(), name);
        if (m_firstSize.isValid()) {
            const QSize size = ImageConvert::sizeFor(m_firstSize, o);
            example += '\n' + tr("%1 × %2 becomes %3 × %4").arg(m_firstSize.width()).arg(m_firstSize.height()).arg(size.width()).arg(size.height());
        }
    }
    m_example->setText(example);
    m_convert->setEnabled(fits);
}

Options ConvertDialog::load(QSettings &settings) {
    Options o;
    settings.beginGroup(QStringLiteral("convertPictures"));
    o.format = settings.value(QStringLiteral("format"), QStringLiteral("jpeg")).toString();
    o.quality = qBound(1, settings.value(QStringLiteral("quality"), o.quality).toInt(), 100);
    const QString size = settings.value(QStringLiteral("size")).toString();
    o.size = size == QLatin1String("percent") ? Options::Size::Percent
             : size == QLatin1String("within") ? Options::Size::Within
                                               : Options::Size::Same;
    o.percent = qBound(1, settings.value(QStringLiteral("percent"), o.percent).toInt(), 1000);
    o.within = QSize(qBound(1, settings.value(QStringLiteral("width"), o.within.width()).toInt(), 65500),
                     qBound(1, settings.value(QStringLiteral("height"), o.within.height()).toInt(), 65500));
    o.neverEnlarge = settings.value(QStringLiteral("neverEnlarge"), o.neverEnlarge).toBool();
    o.suffix = settings.value(QStringLiteral("suffix")).toString();
    o.keepDetails = settings.value(QStringLiteral("keepDetails"), o.keepDetails).toBool();
    o.keepDate = settings.value(QStringLiteral("keepDate"), o.keepDate).toBool();
    settings.endGroup();
    return o;
}

void ConvertDialog::save(QSettings &settings, const Options &o) {
    settings.beginGroup(QStringLiteral("convertPictures"));
    settings.setValue(QStringLiteral("format"), o.format);
    settings.setValue(QStringLiteral("quality"), o.quality);
    settings.setValue(QStringLiteral("size"), o.size == Options::Size::Percent  ? QStringLiteral("percent")
                                              : o.size == Options::Size::Within ? QStringLiteral("within")
                                                                                : QStringLiteral("same"));
    settings.setValue(QStringLiteral("percent"), o.percent);
    settings.setValue(QStringLiteral("width"), o.within.width());
    settings.setValue(QStringLiteral("height"), o.within.height());
    settings.setValue(QStringLiteral("neverEnlarge"), o.neverEnlarge);
    settings.setValue(QStringLiteral("suffix"), o.suffix);
    // Off for want of ExifTool, or room for them, isn't a choice.
    if (o.keepDetails || (FileTags::canRead(FileTags::Kind::Picture) && (o.format.isEmpty() || ImageConvert::formatOf(o.format).details)))
        settings.setValue(QStringLiteral("keepDetails"), o.keepDetails);
    settings.setValue(QStringLiteral("keepDate"), o.keepDate);
    settings.endGroup();
}
