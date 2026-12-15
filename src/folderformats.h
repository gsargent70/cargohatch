#pragma once

#include <QDialog>
#include <QList>
#include <QString>
#include <QStringList>

class QPushButton;
class QSettings;
class QTreeWidget;

// FMT-01, FMT-02: the formats saved for folders, and the favourite ones kept
// by name. A format is a ViewFormat as text (ViewFormat::toString()), with
// the filters saved in it. With none saved, tabs keep their own look
// wherever they go.
struct FolderFormats {
    struct Entry {
        QString path;
        // For every folder inside it too, unless one has its own.
        bool subfolders = false;
        QString format;
        bool operator==(const Entry &o) const {
            return path == o.path && subfolders == o.subfolders && format == o.format;
        }
        // Tells one entry from another, and from itself once changed.
        QString key() const { return (subfolders ? QStringLiteral("*") : QStringLiteral("=")) + path + '\n' + format; }
    };
    struct Favourite {
        QString name;
        QString format;
        bool operator==(const Favourite &o) const { return name == o.name && format == o.format; }
    };

    QList<Entry> folders;
    QList<Favourite> favourites;

    bool operator==(const FolderFormats &o) const { return folders == o.folders && favourites == o.favourites; }
    bool operator!=(const FolderFormats &o) const { return !(*this == o); }

    // The entry `path` shows with: the folder's own, or else the one of the
    // nearest folder it's in that was saved with its sub-folders. Null if
    // there's none.
    const Entry *find(const QString &path) const;
    // Saves `format` for `path`, in place of one it has. A folder can have
    // one for itself and another for what's in it.
    void set(const QString &path, bool subfolders, const QString &format);
    void remove(const QString &path, bool subfolders);
    // Takes entries along when a folder is renamed.
    void follow(const QString &oldPath, const QString &newPath);

    // Saves `format` under `name`, in place of one with that name.
    void setFavourite(const QString &name, const QString &format);
    QStringList favouriteNames() const;

    static FolderFormats load(QSettings &settings);
    void save(QSettings &settings) const;

    // "Thumbnails, by Modified", for lists of formats.
    static QString describe(const QString &format);
};

// View → Folder Format → Saved Formats…: what's saved, to rename the
// favourites and delete any of them.
class FolderFormatsDialog : public QDialog {
    Q_OBJECT

public:
    explicit FolderFormatsDialog(const FolderFormats &formats, QWidget *parent = nullptr);
    FolderFormats formats() const { return m_formats; }

private:
    void fill();
    void updateButtons();

    FolderFormats m_formats;
    QTreeWidget *m_list;
    QPushButton *m_rename, *m_delete;
};
