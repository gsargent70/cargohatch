#include "folderformats.h"

#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

#include "viewformat.h"

namespace {

// Whether `path` is somewhere inside `folder`.
bool isInside(const QString &path, const QString &folder) {
    return path != folder && path.startsWith(folder.endsWith('/') ? folder : folder + '/');
}

// Which row of the dialog an item stands for.
constexpr int kIndexRole = Qt::UserRole;
constexpr int kFavouriteRole = Qt::UserRole + 1;

} // namespace

const FolderFormats::Entry *FolderFormats::find(const QString &path) const {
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
    return best;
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

void FolderFormats::follow(const QString &oldPath, const QString &newPath) {
    QList<Entry> moved;
    for (Entry &e : folders)
        if (e.path == oldPath || isInside(e.path, oldPath))
            moved << Entry{newPath + e.path.mid(oldPath.size()), e.subfolders, e.format};
    if (moved.isEmpty())
        return;
    folders.removeIf([&](const Entry &e) { return e.path == oldPath || isInside(e.path, oldPath); });
    // One left behind by an earlier folder of the new name gives way.
    for (const Entry &e : std::as_const(moved))
        set(e.path, e.subfolders, e.format);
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

FolderFormatsDialog::FolderFormatsDialog(const FolderFormats &formats, QWidget *parent)
    : QDialog(parent),
      m_formats(formats),
      m_list(new QTreeWidget(this)),
      m_rename(new QPushButton(tr("&Rename"), this)),
      m_delete(new QPushButton(tr("&Delete"), this)) {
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

    auto *side = new QVBoxLayout;
    for (QPushButton *b : {m_rename, m_delete}) {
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
        if (column != 0 || !item->data(0, kFavouriteRole).toBool())
            return;
        FolderFormats::Favourite &favourite = m_formats.favourites[item->data(0, kIndexRole).toInt()];
        const QString name = item->text(0).trimmed();
        // A name already taken, or none, leaves the old one.
        if (!name.isEmpty() && !m_formats.favouriteNames().contains(name))
            favourite.name = name;
        if (item->text(0) != favourite.name)
            item->setText(0, favourite.name);
    });
    connect(m_delete, &QPushButton::clicked, this, [this] {
        QTreeWidgetItem *item = m_list->selectedItems().value(0);
        if (!item)
            return;
        const int index = item->data(0, kIndexRole).toInt();
        const int row = m_list->indexOfTopLevelItem(item);
        if (item->data(0, kFavouriteRole).toBool())
            m_formats.favourites.removeAt(index);
        else
            m_formats.folders.removeAt(index);
        fill();
        // On to the next, so several can go one after another.
        if (m_list->topLevelItemCount() > 0)
            m_list->setCurrentItem(m_list->topLevelItem(std::min(row, m_list->topLevelItemCount() - 1)));
    });
    fill();
}

void FolderFormatsDialog::fill() {
    const QSignalBlocker quiet(m_list);
    m_list->clear();
    for (int i = 0; i < m_formats.folders.size(); ++i) {
        const FolderFormats::Entry &e = m_formats.folders.at(i);
        auto *item = new QTreeWidgetItem(m_list, {e.path, e.subfolders ? tr("It and its sub-folders") : tr("This folder"),
                                                  FolderFormats::describe(e.format)});
        item->setToolTip(0, e.path);
        item->setData(0, kIndexRole, i);
        item->setData(0, kFavouriteRole, false);
    }
    for (int i = 0; i < m_formats.favourites.size(); ++i) {
        const FolderFormats::Favourite &f = m_formats.favourites.at(i);
        auto *item = new QTreeWidgetItem(m_list, {f.name, tr("Favourite"), FolderFormats::describe(f.format)});
        item->setFlags(item->flags() | Qt::ItemIsEditable);
        item->setData(0, kIndexRole, i);
        item->setData(0, kFavouriteRole, true);
    }
    updateButtons();
}

void FolderFormatsDialog::updateButtons() {
    const QTreeWidgetItem *item = m_list->selectedItems().value(0);
    m_rename->setEnabled(item && item->data(0, kFavouriteRole).toBool());
    m_delete->setEnabled(item);
}
