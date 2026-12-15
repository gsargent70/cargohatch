#include "folderformats.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

#include "selectpattern.h"
#include "viewformat.h"

namespace {

// Whether `path` is somewhere inside `folder`.
bool isInside(const QString &path, const QString &folder) {
    return path != folder && path.startsWith(folder.endsWith('/') ? folder : folder + '/');
}

// Which row of the dialog an item stands for.
constexpr int kIndexRole = Qt::UserRole;
constexpr int kKindRole = Qt::UserRole + 1;

// Takes the entries in and under `oldPath` along to `newPath`.
void followIn(QList<FolderFormats::Entry> &entries, const QString &oldPath, const QString &newPath) {
    const auto moves = [&](const QString &path) { return path == oldPath || isInside(path, oldPath); };
    QList<FolderFormats::Entry> moved;
    for (const FolderFormats::Entry &e : std::as_const(entries))
        if (moves(e.path)) {
            moved << e;
            moved.last().path = newPath + e.path.mid(oldPath.size());
        }
    if (moved.isEmpty())
        return;
    // One left behind by an earlier folder of the new name gives way.
    entries.removeIf([&](const FolderFormats::Entry &e) {
        return !moves(e.path) && std::any_of(moved.cbegin(), moved.cend(), [&e](const FolderFormats::Entry &m) {
            return m.path == e.path && m.subfolders == e.subfolders;
        });
    });
    for (FolderFormats::Entry &e : entries)
        if (moves(e.path))
            e.path = newPath + e.path.mid(oldPath.size());
}

} // namespace

const FolderFormats::Entry *FolderFormats::find(const QString &path) const {
    if (remember)
        for (const Entry &e : remembered)
            if (e.path == path)
                return &e;
    return findSaved(path);
}

const FolderFormats::Entry *FolderFormats::findSaved(const QString &path) const {
    const Entry *best = nullptr;
    for (const Entry &e : folders) {
        if (e.path == path) {
            // The folder's own comes before the one for its sub-folders too.
            if (!e.subfolders)
                return &e;
            best = &e;
        } else if (e.subfolders && isInside(path, e.path) && (!best || best->path.size() < e.path.size())) {
            best = &e;
        }
    }
    if (best && best->path == path)
        return best;
    for (const Entry &e : patterns)
        if (fits(path, e.path, e.regex))
            return &e;
    return best;
}

bool FolderFormats::fits(const QString &path, const QString &pattern, bool regex) {
    if (path.isEmpty() || !patternError(pattern, regex).isEmpty())
        return false;
    SelectPattern p;
    p.regex = regex;
    if (regex) {
        p.text = pattern;
        return p.matches(path);
    }
    // A wildcard's * stops at a slash, so what's compared has none.
    const auto flat = [](QString text) { return text.replace('/', QChar(0x1f)); };
    const QString name = path.section('/', -1);
    for (const QString &part : pattern.split(';', Qt::SkipEmptyParts)) {
        QString one = part.trimmed();
        // Typed with a slash at the end, as folders often are.
        while (one.size() > 1 && one.endsWith('/'))
            one.chop(1);
        if (one == "~" || one.startsWith("~/")) {
            // As it's spelled, whatever signs it has.
            const QString home = QDir::homePath();
            if (one == "~") {
                if (path == home)
                    return true;
                continue;
            }
            if (!path.startsWith(home + '/'))
                continue;
            p.text = flat(one.mid(1));
            if (p.matches(flat(path.mid(home.size()))))
                return true;
            continue;
        }
        p.text = flat(one);
        if (p.matches(one.contains('/') ? flat(path) : name))
            return true;
    }
    return false;
}

QString FolderFormats::patternError(const QString &pattern, bool regex) {
    if (pattern.trimmed().isEmpty())
        return QCoreApplication::translate("FolderFormats", "Type a pattern, like */Photos*");
    SelectPattern p;
    p.text = pattern;
    p.regex = regex;
    return p.error();
}

void FolderFormats::set(const QString &path, bool subfolders, const QString &format) {
    if (path.isEmpty())
        return;
    for (Entry &e : folders)
        if (e.path == path && e.subfolders == subfolders) {
            e.format = format;
            return;
        }
    folders << Entry{path, subfolders, format};
}

void FolderFormats::remove(const QString &path, bool subfolders) {
    folders.removeIf([&](const Entry &e) { return e.path == path && e.subfolders == subfolders; });
}

void FolderFormats::setPattern(const QString &pattern, bool regex, const QString &format) {
    if (!patternError(pattern, regex).isEmpty())
        return;
    for (Entry &e : patterns)
        if (e.path == pattern && e.regex == regex) {
            e.format = format;
            return;
        }
    patterns.prepend(Entry{pattern, false, format, Kind::Pattern, regex});
}

void FolderFormats::rememberFor(const QString &path, const QString &format) {
    remembered.removeIf([&](const Entry &e) { return e.path == path; });
    if (path.isEmpty() || format.isEmpty())
        return;
    remembered.prepend(Entry{path, false, format, Kind::Remembered});
    if (remembered.size() > kMaxRemembered)
        remembered.resize(kMaxRemembered);
}

void FolderFormats::forget(const Entry &entry) {
    switch (entry.kind) {
    case Kind::Folder:
        remove(entry.path, entry.subfolders);
        break;
    case Kind::Pattern:
        patterns.removeIf([&](const Entry &e) { return e.path == entry.path && e.regex == entry.regex; });
        break;
    case Kind::Remembered:
        rememberFor(entry.path, QString());
        break;
    }
}

void FolderFormats::follow(const QString &oldPath, const QString &newPath) {
    followIn(folders, oldPath, newPath);
    followIn(remembered, oldPath, newPath);
}

void FolderFormats::setFavourite(const QString &name, const QString &format) {
    if (name.isEmpty())
        return;
    for (Favourite &f : favourites)
        if (f.name == name) {
            f.format = format;
            return;
        }
    favourites << Favourite{name, format};
}

QStringList FolderFormats::favouriteNames() const {
    QStringList names;
    for (const Favourite &f : favourites)
        names << f.name;
    return names;
}

FolderFormats FolderFormats::load(QSettings &settings) {
    FolderFormats formats;
    int count = settings.beginReadArray("format/folders");
    for (int i = 0; i < count; ++i) {
        settings.setArrayIndex(i);
        formats.set(settings.value("path").toString(), settings.value("subfolders", false).toBool(),
                    settings.value("format").toString());
    }
    settings.endArray();
    count = settings.beginReadArray("format/patterns");
    for (int i = 0; i < count; ++i) {
        settings.setArrayIndex(i);
        const QString pattern = settings.value("pattern").toString();
        if (!pattern.isEmpty())
            formats.patterns << Entry{pattern, false, settings.value("format").toString(), Kind::Pattern,
                                      settings.value("regex", false).toBool()};
    }
    settings.endArray();
    formats.remember = settings.value("format/remember", false).toBool();
    // Many of them, so each is one text: the format, a line end, the path.
    const QStringList remembered = settings.value("format/remembered").toStringList();
    for (const QString &text : remembered)
        if (const qsizetype end = text.indexOf('\n'); end > 0 && formats.remembered.size() < kMaxRemembered)
            formats.remembered << Entry{text.mid(end + 1), false, text.left(end), Kind::Remembered};
    count = settings.beginReadArray("format/favourites");
    for (int i = 0; i < count; ++i) {
        settings.setArrayIndex(i);
        formats.setFavourite(settings.value("name").toString(), settings.value("format").toString());
    }
    settings.endArray();
    return formats;
}

void FolderFormats::save(QSettings &settings) const {
    settings.remove("format/folders");
    if (!folders.isEmpty()) {
        settings.beginWriteArray("format/folders", int(folders.size()));
        for (int i = 0; i < folders.size(); ++i) {
            settings.setArrayIndex(i);
            settings.setValue("path", folders.at(i).path);
            settings.setValue("subfolders", folders.at(i).subfolders);
            settings.setValue("format", folders.at(i).format);
        }
        settings.endArray();
    }
    settings.remove("format/patterns");
    if (!patterns.isEmpty()) {
        settings.beginWriteArray("format/patterns", int(patterns.size()));
        for (int i = 0; i < patterns.size(); ++i) {
            settings.setArrayIndex(i);
            settings.setValue("pattern", patterns.at(i).path);
            settings.setValue("regex", patterns.at(i).regex);
            settings.setValue("format", patterns.at(i).format);
        }
        settings.endArray();
    }
    settings.setValue("format/remember", remember);
    QStringList texts;
    for (const Entry &e : remembered)
        texts << e.format + '\n' + e.path;
    if (texts.isEmpty())
        settings.remove("format/remembered");
    else
        settings.setValue("format/remembered", texts);
    settings.remove("format/favourites");
    if (!favourites.isEmpty()) {
        settings.beginWriteArray("format/favourites", int(favourites.size()));
        for (int i = 0; i < favourites.size(); ++i) {
            settings.setArrayIndex(i);
            settings.setValue("name", favourites.at(i).name);
            settings.setValue("format", favourites.at(i).format);
        }
        settings.endArray();
    }
}

QString FolderFormats::describe(const QString &text) {
    const ViewFormat format = ViewFormat::fromString(text);
    const QString sort = format.ownOrder ? QCoreApplication::translate("FolderFormats", "My Own Order")
                                         : Columns::title(format.sortColumn);
    const QString mode = ViewFormat::modeTitle(format.mode);
    if (format.filter.isActive() || !format.types.isEmpty())
        return QCoreApplication::translate("FolderFormats", "%1, by %2, filtered").arg(mode, sort);
    return QCoreApplication::translate("FolderFormats", "%1, by %2").arg(mode, sort);
}

FormatPatternDialog::FormatPatternDialog(const QString &pattern, bool regex, const QString &folder, QWidget *parent)
    : QDialog(parent),
      m_folder(folder),
      m_pattern(new QLineEdit(pattern, this)),
      m_regex(new QCheckBox(tr("Regular expression"), this)),
      m_note(new QLabel(this)) {
    setWindowTitle(tr("Format for Matching Folders"));
    m_pattern->setMinimumWidth(fontMetrics().averageCharWidth() * 50);
    m_pattern->selectAll();
    m_regex->setChecked(regex);
    auto *label = new QLabel(tr("&Use this format for folders that match:"), this);
    label->setBuddy(m_pattern);
    auto *hint = new QLabel(tr("* stands for anything, and ; goes between patterns, as in */Photos*;DCIM. Without a / "
                               "it's compared with the folder's name alone. A regular expression has to match the "
                               "whole path."),
                            this);
    hint->setWordWrap(true);
    m_note->setWordWrap(true);
    m_note->setTextFormat(Qt::PlainText);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_ok = buttons->button(QDialogButtonBox::Ok);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(label);
    layout->addWidget(m_pattern);
    layout->addWidget(m_regex);
    layout->addWidget(hint);
    layout->addWidget(m_note);
    layout->addStretch(1);
    layout->addWidget(buttons);
    connect(m_pattern, &QLineEdit::textChanged, this, &FormatPatternDialog::validate);
    connect(m_regex, &QCheckBox::toggled, this, &FormatPatternDialog::validate);
    validate();
}

QString FormatPatternDialog::pattern() const { return m_pattern->text().trimmed(); }

bool FormatPatternDialog::isRegex() const { return m_regex->isChecked(); }

QString FormatPatternDialog::suggestion(const QString &folder) {
    QString name = folder.section('/', -1);
    if (name.isEmpty())
        return {};
    // Signs that mean something in a pattern; ? fits any of them.
    for (QChar &c : name)
        if (QStringLiteral("*?[];\\").contains(c))
            c = '?';
    return "*/" + name + '*';
}

void FormatPatternDialog::validate() {
    const QString error = FolderFormats::patternError(pattern(), isRegex());
    m_ok->setEnabled(error.isEmpty());
    if (!error.isEmpty())
        m_note->setText(error);
    else if (m_folder.isEmpty())
        m_note->clear();
    else if (FolderFormats::fits(m_folder, pattern(), isRegex()))
        m_note->setText(tr("The folder you're in matches."));
    else
        m_note->setText(tr("The folder you're in doesn't match."));
}

FolderFormatsDialog::FolderFormatsDialog(const FolderFormats &formats, QWidget *parent)
    : QDialog(parent),
      m_formats(formats),
      m_list(new QTreeWidget(this)),
      m_rename(new QPushButton(tr("&Rename"), this)),
      m_edit(new QPushButton(tr("&Edit Pattern…"), this)),
      m_up(new QPushButton(tr("Move &Up"), this)),
      m_down(new QPushButton(tr("Move Do&wn"), this)),
      m_delete(new QPushButton(tr("&Delete"), this)),
      m_clear(new QPushButton(tr("&Clear Remembered"), this)) {
    setWindowTitle(tr("Saved Formats"));
    m_list->setObjectName(QStringLiteral("savedFormats"));
    m_list->setHeaderLabels({tr("Folder or Name"), tr("Used For"), tr("Shows")});
    m_list->setRootIsDecorated(false);
    m_list->setUniformRowHeights(true);
    m_list->setTextElideMode(Qt::ElideMiddle);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    const int em = fontMetrics().averageCharWidth();
    m_list->setMinimumSize(em * 80, fontMetrics().lineSpacing() * 14);
    m_list->header()->resizeSection(0, em * 34);
    m_list->header()->resizeSection(1, em * 22);
    m_list->header()->setStretchLastSection(true);
    m_up->setToolTip(tr("A folder gets the first pattern it matches"));
    m_down->setToolTip(m_up->toolTip());
    m_clear->setToolTip(tr("Forget the formats remembered from your changes"));

    auto *side = new QVBoxLayout;
    for (QPushButton *b : {m_rename, m_edit, m_up, m_down, m_delete, m_clear}) {
        b->setAutoDefault(false);
        side->addWidget(b);
    }
    side->addStretch(1);
    auto *middle = new QHBoxLayout;
    middle->addWidget(m_list, 1);
    middle->addLayout(side);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(middle, 1);
    layout->addWidget(buttons);

    connect(m_list, &QTreeWidget::itemSelectionChanged, this, &FolderFormatsDialog::updateButtons);
    connect(m_rename, &QPushButton::clicked, this, [this] {
        if (QTreeWidgetItem *item = m_list->currentItem())
            m_list->editItem(item, 0);
    });
    connect(m_list, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *item, int column) {
        if (column != 0 || Row(item->data(0, kKindRole).toInt()) != Row::Favourite)
            return;
        FolderFormats::Favourite &favourite = m_formats.favourites[item->data(0, kIndexRole).toInt()];
        const QString name = item->text(0).trimmed();
        // A name already taken, or none, leaves the old one.
        if (!name.isEmpty() && !m_formats.favouriteNames().contains(name))
            favourite.name = name;
        if (item->text(0) != favourite.name)
            item->setText(0, favourite.name);
    });
    connect(m_edit, &QPushButton::clicked, this, &FolderFormatsDialog::editPattern);
    connect(m_up, &QPushButton::clicked, this, [this] { movePattern(-1); });
    connect(m_down, &QPushButton::clicked, this, [this] { movePattern(1); });
    connect(m_delete, &QPushButton::clicked, this, &FolderFormatsDialog::removeSelected);
    connect(m_clear, &QPushButton::clicked, this, [this] {
        m_formats.remembered.clear();
        fill();
    });
    fill();
}

void FolderFormatsDialog::removeSelected() {
    QTreeWidgetItem *item = m_list->selectedItems().value(0);
    if (!item)
        return;
    const int index = item->data(0, kIndexRole).toInt();
    const int row = m_list->indexOfTopLevelItem(item);
    switch (Row(item->data(0, kKindRole).toInt())) {
    case Row::Folder:
        m_formats.folders.removeAt(index);
        break;
    case Row::Pattern:
        m_formats.patterns.removeAt(index);
        break;
    case Row::Remembered:
        m_formats.remembered.removeAt(index);
        break;
    case Row::Favourite:
        m_formats.favourites.removeAt(index);
        break;
    }
    fill();
    // On to the next, so several can go one after another.
    if (m_list->topLevelItemCount() > 0)
        m_list->setCurrentItem(m_list->topLevelItem(std::min(row, m_list->topLevelItemCount() - 1)));
}

void FolderFormatsDialog::movePattern(int step) {
    QTreeWidgetItem *item = m_list->selectedItems().value(0);
    if (!item || Row(item->data(0, kKindRole).toInt()) != Row::Pattern)
        return;
    const int index = item->data(0, kIndexRole).toInt();
    const int row = m_list->indexOfTopLevelItem(item);
    if (index + step < 0 || index + step >= m_formats.patterns.size())
        return;
    m_formats.patterns.swapItemsAt(index, index + step);
    fill();
    m_list->setCurrentItem(m_list->topLevelItem(row + step));
}

void FolderFormatsDialog::editPattern() {
    QTreeWidgetItem *item = m_list->selectedItems().value(0);
    if (!item || Row(item->data(0, kKindRole).toInt()) != Row::Pattern)
        return;
    const int index = item->data(0, kIndexRole).toInt();
    const int row = m_list->indexOfTopLevelItem(item);
    FormatPatternDialog dialog(m_formats.patterns.at(index).path, m_formats.patterns.at(index).regex, QString(), this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    m_formats.patterns[index].path = dialog.pattern();
    m_formats.patterns[index].regex = dialog.isRegex();
    fill();
    m_list->setCurrentItem(m_list->topLevelItem(row));
}

void FolderFormatsDialog::fill() {
    const QSignalBlocker quiet(m_list);
    m_list->clear();
    const auto add = [this](const QString &name, const QString &use, const QString &format, Row kind, int index) {
        auto *item = new QTreeWidgetItem(m_list, {name, use, FolderFormats::describe(format)});
        item->setToolTip(0, name);
        item->setData(0, kIndexRole, index);
        item->setData(0, kKindRole, int(kind));
        return item;
    };
    for (int i = 0; i < m_formats.folders.size(); ++i) {
        const FolderFormats::Entry &e = m_formats.folders.at(i);
        add(e.path, e.subfolders ? tr("It and its sub-folders") : tr("This folder"), e.format, Row::Folder, i);
    }
    for (int i = 0; i < m_formats.patterns.size(); ++i) {
        const FolderFormats::Entry &e = m_formats.patterns.at(i);
        add(e.path, e.regex ? tr("Folders matching it (regular expression)") : tr("Folders matching it"), e.format,
            Row::Pattern, i);
    }
    for (int i = 0; i < m_formats.favourites.size(); ++i) {
        const FolderFormats::Favourite &f = m_formats.favourites.at(i);
        QTreeWidgetItem *item = add(f.name, tr("Favourite"), f.format, Row::Favourite, i);
        item->setFlags(item->flags() | Qt::ItemIsEditable);
    }
    // Last, as there can be many.
    for (int i = 0; i < m_formats.remembered.size(); ++i) {
        const FolderFormats::Entry &e = m_formats.remembered.at(i);
        add(e.path, m_formats.remember ? tr("Remembered") : tr("Remembered (turned off)"), e.format, Row::Remembered, i);
    }
    updateButtons();
}

void FolderFormatsDialog::updateButtons() {
    const QTreeWidgetItem *item = m_list->selectedItems().value(0);
    const Row kind = item ? Row(item->data(0, kKindRole).toInt()) : Row::Folder;
    const int index = item ? item->data(0, kIndexRole).toInt() : 0;
    const bool pattern = kind == Row::Pattern;
    m_rename->setEnabled(kind == Row::Favourite);
    m_edit->setEnabled(pattern);
    m_up->setEnabled(pattern && index > 0);
    m_down->setEnabled(pattern && index + 1 < m_formats.patterns.size());
    m_delete->setEnabled(item);
    m_clear->setEnabled(!m_formats.remembered.isEmpty());
}
