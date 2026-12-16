#include "formatfilter.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

#include "filemodel.h"
#include "globalfilter.h"
#include "selectpattern.h"

namespace {

using Attribute = FormatFilter::Attribute;
using Want = FormatFilter::Want;

constexpr const char *kAttributes[] = {"link", "readonly", "executable", "empty"};

struct NamedPattern {
    const char *id;
    FormatFilter::Pattern FormatFilter::*pattern;
};
// In the order of the window's rows.
constexpr NamedPattern kPatterns[] = {{"showFiles", &FormatFilter::showFiles},
                                      {"hideFiles", &FormatFilter::hideFiles},
                                      {"showFolders", &FormatFilter::showFolders},
                                      {"hideFolders", &FormatFilter::hideFolders}};

QList<QRegularExpression> compile(const FormatFilter::Pattern &pattern) {
    SelectPattern p;
    p.text = pattern.text;
    p.regex = pattern.regex;
    return p.error().isEmpty() ? p.expressions() : QList<QRegularExpression>();
}

bool matches(const QList<QRegularExpression> &expressions, const QString &name) {
    return std::any_of(expressions.cbegin(), expressions.cend(),
                       [&name](const QRegularExpression &re) { return re.match(name).hasMatch(); });
}

bool has(const FileEntry &e, Attribute attribute, bool inArchive) {
    switch (attribute) {
    case Attribute::Link:
        return e.isLink;
    case Attribute::ReadOnly:
        // As FileFilter has it: a link to nothing has no permissions to ask
        // about, and what's in an archive belongs to no one here.
        return (!e.isLink || e.permissions) && !(e.permissions & (inArchive ? QFile::WriteOwner : QFile::WriteUser));
    case Attribute::Executable:
        return e.permissions & (QFile::ExeOwner | QFile::ExeGroup | QFile::ExeOther);
    case Attribute::Empty:
        return e.size == 0;
    case Attribute::Count:
        break;
    }
    return false;
}

} // namespace

QString FormatFilter::toString() const {
    QString text;
    for (const NamedPattern &p : kPatterns)
        if (const Pattern &pattern = this->*p.pattern; pattern != Pattern())
            text += QStringLiteral(";%1=%2").arg(QLatin1String(p.id), QLatin1String(pattern.regex ? "r:" : "w:")) +
                    QString::fromLatin1(QUrl::toPercentEncoding(pattern.text));
    QStringList only, hidden;
    for (size_t i = 0; i < attributes.size(); ++i) {
        if (attributes[i] == Want::Only)
            only << kAttributes[i];
        else if (attributes[i] == Want::Hidden)
            hidden << kAttributes[i];
    }
    if (!only.isEmpty())
        text += ";onlyFiles=" + only.join(',');
    if (!hidden.isEmpty())
        text += ";noFiles=" + hidden.join(',');
    return text;
}

bool FormatFilter::read(const QString &key, const QString &value) {
    for (const NamedPattern &p : kPatterns)
        if (key == QLatin1String(p.id)) {
            this->*p.pattern = {QUrl::fromPercentEncoding(value.mid(2).toLatin1()), value.startsWith(QLatin1String("r:"))};
            return true;
        }
    if (key != QLatin1String("onlyFiles") && key != QLatin1String("noFiles"))
        return false;
    const QStringList ids = value.split(',', Qt::SkipEmptyParts);
    for (size_t i = 0; i < attributes.size(); ++i)
        if (ids.contains(QLatin1String(kAttributes[i])))
            attributes[i] = key == QLatin1String("onlyFiles") ? Want::Only : Want::Hidden;
    return true;
}

FormatFilter::Matcher::Matcher(const FormatFilter &f)
    : m_active(f.isActive()),
      m_attributes(f.attributes),
      m_showFiles(compile(f.showFiles)),
      m_hideFiles(compile(f.hideFiles)),
      m_showFolders(compile(f.showFolders)),
      m_hideFolders(compile(f.hideFolders)) {}

bool FormatFilter::Matcher::folderHidden(const QString &name, bool direct) const {
    if (matches(m_hideFolders, name))
        return true;
    // The folders to show are the ones in the folder itself: what's in them
    // is there with them, whatever it's called.
    return direct && !m_showFolders.isEmpty() && !matches(m_showFolders, name);
}

bool FormatFilter::Matcher::hides(const FileEntry &e, bool inArchive) const {
    if (!m_active || !e.isItem())
        return false;
    const QStringList parts = e.name.split('/');
    for (qsizetype i = 0; i + 1 < parts.size(); ++i)
        if (folderHidden(parts.at(i), i == 0))
            return true;
    const QString &name = parts.last();
    if (e.isDir)
        return folderHidden(name, parts.size() == 1);
    if (matches(m_hideFiles, name) || (!m_showFiles.isEmpty() && !matches(m_showFiles, name)))
        return true;
    for (size_t i = 0; i < m_attributes.size(); ++i)
        if (m_attributes[i] != Want::Shown && has(e, Attribute(i), inArchive) == (m_attributes[i] == Want::Hidden))
            return true;
    return false;
}

FormatFilter::Pattern FormatFilterDialog::Row::pattern() const {
    const QString trimmed = text->text().trimmed();
    return trimmed.isEmpty() ? FormatFilter::Pattern() : FormatFilter::Pattern{trimmed, regex->isChecked()};
}

FormatFilterDialog::FormatFilterDialog(const FormatFilter &f, QWidget *parent)
    : QDialog(parent), m_note(new QLabel(this)) {
    setWindowTitle(tr("Filters of This Format"));
    auto *grid = new QGridLayout;
    const QString labels[] = {tr("Show only these &files:"), tr("&Hide these files:"), tr("Show only these f&olders:"),
                              tr("Hide these fol&ders:")};
    const QString examples[] = {tr("*.jpg;*.png"), tr("*.bak;*~"), tr("Photos*"), tr("__pycache__;node_modules")};
    for (int i = 0; i < int(m_rows.size()); ++i) {
        const FormatFilter::Pattern &pattern = f.*kPatterns[i].pattern;
        Row &row = m_rows[i];
        row.text = new QLineEdit(pattern.text, this);
        row.text->setObjectName(QLatin1String(kPatterns[i].id));
        row.text->setPlaceholderText(examples[i]);
        row.text->setMinimumWidth(fontMetrics().averageCharWidth() * 36);
        row.regex = new QCheckBox(tr("Regular expression"), this);
        row.regex->setChecked(pattern.regex);
        auto *label = new QLabel(labels[i], this);
        label->setBuddy(row.text);
        grid->addWidget(label, i, 0);
        grid->addWidget(row.text, i, 1);
        grid->addWidget(row.regex, i, 2);
        connect(row.text, &QLineEdit::textChanged, this, &FormatFilterDialog::validate);
        connect(row.regex, &QCheckBox::toggled, this, &FormatFilterDialog::validate);
    }
    const QString kinds[] = {tr("&Links to files:"), tr("&Read-only files:"), tr("Files that can be r&un:"),
                             tr("&Empty files:")};
    for (int i = 0; i < int(m_attributes.size()); ++i) {
        QComboBox *box = m_attributes[i] = new QComboBox(this);
        box->setObjectName(QLatin1String(kAttributes[i]));
        box->addItems({tr("Shown"), tr("Hidden"), tr("The only files shown")});
        box->setCurrentIndex(int(f.attributes[i]));
        auto *label = new QLabel(kinds[i], this);
        label->setBuddy(box);
        const int at = int(m_rows.size()) + i;
        grid->addWidget(label, at, 0);
        grid->addWidget(box, at, 1, Qt::AlignLeft);
    }
    auto *info = new QLabel(tr("These are part of the format: save it for the folder to keep them. Otherwise they last "
                               "until you leave the folder."),
                            this);
    info->setWordWrap(true);
    m_note->setWordWrap(true);
    m_note->setForegroundRole(QPalette::PlaceholderText);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_ok = buttons->button(QDialogButtonBox::Ok);
    QPushButton *clear = buttons->addButton(tr("&Clear All"), QDialogButtonBox::ResetRole);
    clear->setAutoDefault(false);
    connect(clear, &QPushButton::clicked, this, [this] {
        for (const Row &row : m_rows) {
            row.text->clear();
            row.regex->setChecked(false);
        }
        for (QComboBox *box : m_attributes)
            box->setCurrentIndex(0);
    });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(grid);
    layout->addWidget(m_note);
    layout->addWidget(info);
    layout->addStretch(1);
    layout->addWidget(buttons);
    validate();
}

FormatFilter FormatFilterDialog::filter() const {
    FormatFilter f;
    for (size_t i = 0; i < m_rows.size(); ++i)
        f.*kPatterns[i].pattern = m_rows[i].pattern();
    for (size_t i = 0; i < m_attributes.size(); ++i)
        f.attributes[i] = Want(m_attributes[i]->currentIndex());
    return f;
}

void FormatFilterDialog::validate() {
    QString error;
    for (const Row &row : m_rows)
        if (error.isEmpty())
            error = GlobalFilter::patternError(row.text->text(), row.regex->isChecked());
    m_note->setText(!error.isEmpty() ? error : tr("Separate several patterns with ;"));
    m_ok->setEnabled(error.isEmpty());
}
