#include "listing.h"

#include "fileclipboard.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGuiApplication>
#include <QLabel>
#include <QLocale>
#include <QPlainTextEdit>
#include <QPrintDialog>
#include <QPrinter>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QTextDocument>
#include <QVBoxLayout>

#include <algorithm>

namespace {

// Rows shown before saving; enough to see what it'll be like.
constexpr int kPreviewRows = 50;

// A tab or a new line inside a name would break the table.
QString onOneLine(QString text) {
    return text.replace('\t', ' ').replace('\n', ' ').replace('\r', ' ');
}

// What a spreadsheet takes for the start of a formula.
QString notAFormula(const QString &text) {
    static const QString starts = QStringLiteral("=+-@\t\r\n");
    return !text.isEmpty() && starts.contains(text.front()) ? '\'' + text : text;
}

QString csvCell(QString text) {
    static const QRegularExpression special(QStringLiteral("[\",\r\n]"));
    return text.contains(special) ? '"' + text.replace('"', QStringLiteral("\"\"")) + '"' : text;
}

// How many places a text takes in a font where each letter takes one:
// Chinese, Japanese and Korean ones take two, and accents on their own none.
qsizetype places(const QString &text) {
    qsizetype count = 0;
    for (const char32_t c : text.toUcs4()) {
        const auto category = QChar::category(c);
        if (category == QChar::Mark_NonSpacing || category == QChar::Mark_Enclosing || category == QChar::Other_Format)
            continue;
        const bool wide = (c >= 0x1100 && c <= 0x115f) || (c >= 0x2e80 && c <= 0xa4cf) || (c >= 0xac00 && c <= 0xd7a3) ||
                          (c >= 0xf900 && c <= 0xfaff) || (c >= 0xfe30 && c <= 0xfe6f) || (c >= 0xff00 && c <= 0xff60) ||
                          (c >= 0xffe0 && c <= 0xffe6) || (c >= 0x1f300 && c <= 0x1faff) || (c >= 0x20000 && c <= 0x3fffd);
        count += wide ? 2 : 1;
    }
    return count;
}

bool hasRightToLeft(const QString &text) {
    return std::any_of(text.cbegin(), text.cend(), [](QChar c) {
        return c.direction() == QChar::DirR || c.direction() == QChar::DirAL;
    });
}

QString inColumns(QList<QStringList> lines, const QList<bool> &right) {
    QList<qsizetype> widths(right.size(), 0);
    bool mixed = false;
    for (QStringList &line : lines)
        for (int c = 0; c < line.size(); ++c) {
            line[c] = onOneLine(line.at(c));
            widths[c] = qMax(widths.at(c), places(line.at(c)));
            mixed = mixed || hasRightToLeft(line.at(c));
        }
    // Arabic or Hebrew in cells side by side would run together and trade
    // places: the line goes from left to right, and each such cell is
    // isolated, to be read its own way.
    const QString mark = mixed ? QString(QChar(0x200e)) : QString();
    QString text;
    for (const QStringList &line : std::as_const(lines)) {
        QString made = mark;
        for (int c = 0; c < line.size(); ++c) {
            const QString cell = hasRightToLeft(line.at(c)) ? QChar(0x2068) + line.at(c) + QChar(0x2069) : line.at(c);
            const QString space(widths.at(c) - places(line.at(c)), ' ');
            // Nothing after the last, unless it's on the right.
            made += right.at(c) ? space + cell : c + 1 < line.size() ? cell + space : cell;
            if (c + 1 < line.size())
                made += QStringLiteral("  ");
        }
        while (made.endsWith(' '))
            made.chop(1);
        text += made + '\n';
    }
    return text;
}

} // namespace

QString Listing::extension(Format format) {
    switch (format) {
    case Format::Text: return QStringLiteral("txt");
    case Format::Tabs: return QStringLiteral("tsv");
    case Format::Csv: return QStringLiteral("csv");
    case Format::WebPage: return QStringLiteral("html");
    case Format::Count: break;
    }
    return {};
}

QString Listing::toText(Format format, bool withHeadings, bool top, bool noFormulas) const {
    const QString date = QLocale().toString(when, QLocale::ShortFormat);
    if (format == Format::WebPage) {
        const bool rtl = QGuiApplication::isRightToLeft();
        QString text = QStringLiteral("<!DOCTYPE html>\n<html dir=\"%1\">\n<head>\n<meta charset=\"utf-8\">\n<title>%2</title>\n"
                                      "</head>\n<body>\n")
                           .arg(rtl ? "rtl" : "ltr", folder.toHtmlEscaped());
        if (top)
            text += "<h3>" + folder.toHtmlEscaped() + "</h3>\n<p>" + date.toHtmlEscaped() + "</p>\n";
        text += QStringLiteral("<table cellspacing=\"0\" cellpadding=\"3\">\n");
        const auto add = [&](const QStringList &cells, const char *tag) {
            text += QStringLiteral("<tr>");
            for (int c = 0; c < cells.size(); ++c)
                text += QStringLiteral("<%1 align=\"%2\">").arg(QLatin1String(tag), right.at(c) != rtl ? "right" : "left") +
                        cells.at(c).toHtmlEscaped() + QStringLiteral("</%1>").arg(QLatin1String(tag));
            text += QStringLiteral("</tr>\n");
        };
        if (withHeadings) {
            text += QStringLiteral("<thead>\n");
            add(headings, "th");
            text += QStringLiteral("</thead>\n");
        }
        for (const QStringList &row : rows)
            add(row, "td");
        return text + QStringLiteral("</table>\n</body>\n</html>\n");
    }

    QList<QStringList> lines;
    if (withHeadings)
        lines << headings;
    lines << rows;
    if (format == Format::Text)
        return (top ? onOneLine(folder) + '\n' + date + QStringLiteral("\n\n") : QString()) + inColumns(lines, right);
    const bool csv = format == Format::Csv;
    QString text;
    for (const QStringList &line : std::as_const(lines)) {
        QStringList cells;
        for (const QString &raw : line) {
            const QString cell = noFormulas ? notAFormula(raw) : raw;
            cells << (csv ? csvCell(cell) : onOneLine(cell));
        }
        text += cells.join(csv ? ',' : '\t') + '\n';
    }
    return text;
}

void Listing::print(QPrinter *printer, bool withHeadings, bool top) const {
    QTextDocument document;
    // Not the size on the screen, which may be large for someone's eyes.
    QFont font = QGuiApplication::font();
    font.setPointSizeF(9);
    document.setDefaultFont(font);
    document.setHtml(toText(Format::WebPage, withHeadings, top));
    printer->setDocName(QFileInfo(folder).fileName());
    document.print(printer);
}

ListingDialog::ListingDialog(const Listing &all, const Listing &selected, const QString &saveIn, QSettings *settings,
                             QWidget *parent)
    : QDialog(parent), m_all(all), m_selected(selected), m_saveIn(saveIn), m_settings(settings),
      m_format(new QComboBox(this)), m_headings(new QCheckBox(tr("Column &headings"), this)),
      m_top(new QCheckBox(tr("The &folder and the date at the top"), this)),
      m_onlySelected(new QCheckBox(tr("Only the &selected items"), this)),
      m_noFormulas(new QCheckBox(tr("Keep a spreadsheet from reading names as formulas"), this)), m_preview(new QPlainTextEdit(this)),
      m_result(new QLabel(this)) {
    setObjectName(QStringLiteral("listingDialog"));
    setWindowTitle(tr("Save or Print List"));
    auto *layout = new QVBoxLayout(this);
    layout->setSizeConstraint(QLayout::SetFixedSize); // see ChooseFolderDialog

    m_format->addItem(tr("Text, lined up in columns"));
    m_format->addItem(tr("Table with tabs, for a spreadsheet"));
    m_format->addItem(tr("CSV"));
    m_format->addItem(tr("Web page"));
    auto *form = new QFormLayout;
    form->addRow(tr("&Type:"), m_format);
    form->addRow(m_headings);
    form->addRow(m_top);
    form->addRow(m_onlySelected);
    form->addRow(m_noFormulas);
    layout->addLayout(form);

    m_preview->setReadOnly(true);
    m_preview->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_preview->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_preview->setFixedSize(fontMetrics().averageCharWidth() * 90, fontMetrics().lineSpacing() * 15);
    layout->addWidget(m_preview);
    m_result->setTextFormat(Qt::PlainText);
    m_result->setWordWrap(true);
    m_result->setMinimumHeight(fontMetrics().lineSpacing() + 4);
    layout->addWidget(m_result);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    QPushButton *save = buttons->addButton(tr("Save…"), QDialogButtonBox::ActionRole);
    QPushButton *print = buttons->addButton(tr("Print…"), QDialogButtonBox::ActionRole);
    QPushButton *copy = buttons->addButton(tr("Copy"), QDialogButtonBox::ActionRole);
    save->setDefault(true);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(save, &QPushButton::clicked, this, &ListingDialog::askToSave);
    connect(print, &QPushButton::clicked, this, &ListingDialog::askToPrint);
    connect(copy, &QPushButton::clicked, this, [this] {
        FileClipboard::instance()->setText(text());
        m_result->setText(tr("Copied."));
    });
    layout->addWidget(buttons);

    m_format->setCurrentIndex(settings ? qBound(0, settings->value("listing/format").toInt(), int(Listing::Format::Count) - 1)
                                       : 0);
    m_headings->setChecked(!settings || settings->value("listing/headings", true).toBool());
    m_top->setChecked(!settings || settings->value("listing/top", true).toBool());
    m_noFormulas->setChecked(settings && settings->value("listing/noFormulas").toBool());
    m_onlySelected->setEnabled(!m_selected.rows.isEmpty());
    // One item is only where the cursor happens to be.
    m_onlySelected->setChecked(m_selected.rows.size() > 1);
    connect(m_format, &QComboBox::currentIndexChanged, this, [this] { update(); });
    for (QCheckBox *box : {m_headings, m_top, m_onlySelected, m_noFormulas})
        connect(box, &QCheckBox::toggled, this, [this] { update(); });
    update();
}

Listing::Format ListingDialog::format() const {
    return Listing::Format(m_format->currentIndex());
}

const Listing &ListingDialog::listing() const {
    return m_onlySelected->isChecked() ? m_selected : m_all;
}

QString ListingDialog::text() const {
    return listing().toText(format(), m_headings->isChecked(), m_top->isChecked(), m_noFormulas->isChecked());
}

void ListingDialog::update() {
    if (m_settings) {
        m_settings->setValue("listing/format", m_format->currentIndex());
        m_settings->setValue("listing/headings", m_headings->isChecked());
        m_settings->setValue("listing/top", m_top->isChecked());
        m_settings->setValue("listing/noFormulas", m_noFormulas->isChecked());
    }
    // Only these two are for a spreadsheet.
    m_noFormulas->setEnabled(format() == Listing::Format::Tabs || format() == Listing::Format::Csv);
    m_result->clear();
    Listing first = listing();
    const qsizetype more = first.rows.size() - kPreviewRows;
    first.rows = first.rows.mid(0, kPreviewRows);
    // A web page looks more like the text than like its own insides.
    const Listing::Format shown = format() == Listing::Format::WebPage ? Listing::Format::Text : format();
    m_preview->setPlainText(first.toText(shown, m_headings->isChecked(), m_top->isChecked(), m_noFormulas->isChecked()) +
                            (more > 0 ? tr("… and %n more", "", int(more)) : QString()));
}

bool ListingDialog::saveTo(const QString &path, QString *error) const {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(text().toUtf8()) < 0 || !file.commit()) {
        *error = file.errorString();
        return false;
    }
    return true;
}

void ListingDialog::askToSave() {
    const QString extension = Listing::extension(format());
    const QString name = tr("List of %1").arg(QFileInfo(m_all.folder).fileName()).trimmed().replace('/', '-');
    const QString path = QFileDialog::getSaveFileName(this, tr("Save List"), m_saveIn + '/' + name + '.' + extension,
                                                      m_format->currentText() + " (*." + extension + ')');
    if (path.isEmpty())
        return;
    QString error;
    m_result->setText(saveTo(path, &error) ? tr("Saved as %1.").arg(QFileInfo(path).fileName())
                                           : tr("Couldn't save the list: %1").arg(error));
}

void ListingDialog::askToPrint() {
    QPrinter printer(QPrinter::HighResolution);
    QPrintDialog dialog(&printer, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    listing().print(&printer, m_headings->isChecked(), m_top->isChecked());
    QGuiApplication::restoreOverrideCursor();
    m_result->setText(printer.printerState() == QPrinter::Error ? tr("It couldn't be printed.") : tr("Sent to the printer."));
}
