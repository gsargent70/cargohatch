#pragma once

#include <QDialog>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSettings;
class QSpinBox;
class QTreeWidget;

// FMT-04: what's directly in a folder, leaving out folders and hidden files.
struct FolderContent {
    int files = 0;
    // How many of each kind (FileTypes::ids()); a file can be of two.
    QHash<QString, int> kinds;

    void add(const QString &mimeName, int count);
    // The kind there's most of, or empty.
    QString mostly() const;
    bool fits(const QString &kind, int percent, int atLeast) const;
};

// FMT-01, FMT-02: the formats saved for folders, and the favourite ones kept
// by name; FMT-03: those for every folder whose path fits a pattern; FMT-05:
// those remembered from changes made while in a folder; FMT-04: those for
// folders with mostly one kind of file. A format is a ViewFormat as text (ViewFormat::toString()), with
// the filters saved in it. With none saved, tabs keep their own look
// wherever they go.
struct FolderFormats {
    enum class Kind { Folder, Pattern, Remembered, Content };
    struct Entry {
        // For a pattern, the pattern; for a content, the kind of file.
        QString path;
        // For every folder inside it too, unless one has its own.
        bool subfolders = false;
        QString format;
        Kind kind = Kind::Folder;
        bool regex = false;
        // For a content: how many of the files have to be of the kind, and
        // the fewest files there have to be.
        int percent = 0;
        int atLeast = 0;
        bool operator==(const Entry &o) const {
            return path == o.path && subfolders == o.subfolders && format == o.format && kind == o.kind &&
                   regex == o.regex && percent == o.percent && atLeast == o.atLeast;
        }
        // Tells one entry from another, and from itself once changed.
        QString key() const {
            return QString::number(int(kind)) + (subfolders ? '*' : regex ? '/' : '=') + path + '\n' + format;
        }
    };
    struct Favourite {
        QString name;
        QString format;
        bool operator==(const Favourite &o) const { return name == o.name && format == o.format; }
    };

    QList<Entry> folders;
    // The first that fits a folder is the one it gets.
    QList<Entry> patterns;
    // So here; they're for folders that get none by their path.
    QList<Entry> contents;
    // The latest changed first, at most kMaxRemembered of them. Used only
    // while `remember` is on; turning it off keeps them for another time.
    QList<Entry> remembered;
    bool remember = false;
    QList<Favourite> favourites;
    static constexpr int kMaxRemembered = 500;

    bool operator==(const FolderFormats &o) const {
        return folders == o.folders && patterns == o.patterns && contents == o.contents && remembered == o.remembered &&
               remember == o.remember && favourites == o.favourites;
    }
    bool operator!=(const FolderFormats &o) const { return !(*this == o); }

    // The entry `path` shows with: what was remembered for it, the one saved
    // for it, the first pattern it fits, or else the one of the nearest
    // folder it's in that was saved with its sub-folders. Null if there's
    // none.
    const Entry *find(const QString &path) const;
    // The same, whatever was remembered.
    const Entry *findSaved(const QString &path) const;
    // The one for folders with such files, if any.
    const Entry *findContent(const FolderContent &content) const;
    // Saves `format` for `path`, in place of one it has. A folder can have
    // one for itself and another for what's in it.
    void set(const QString &path, bool subfolders, const QString &format);
    void remove(const QString &path, bool subfolders);
    // Saves `format` for the folders that fit `pattern`, in place of one
    // with the same pattern, or before the others.
    void setPattern(const QString &pattern, bool regex, const QString &format);
    // Saves `format` for folders with files of `kind`, in place of one for
    // that kind, or before the others.
    void setContent(const QString &kind, int percent, int atLeast, const QString &format);
    // Remembers `format` for `path`, in place of what was; empty forgets it.
    void rememberFor(const QString &path, const QString &format);
    // Removes one, of any kind.
    void forget(const Entry &entry);
    // Takes entries along when a folder is renamed.
    void follow(const QString &oldPath, const QString &newPath);

    // Saves `format` under `name`, in place of one with that name.
    void setFavourite(const QString &name, const QString &format);
    QStringList favouriteNames() const;

    // Wildcards (several separated by ";") or a regular expression, for the
    // whole path; a wildcard without a / is for the folder's name. * stands
    // for slashes too, and ~/ for the home folder.
    static bool fits(const QString &path, const QString &pattern, bool regex);
    // What's wrong with a pattern, or empty.
    static QString patternError(const QString &pattern, bool regex);

    static FolderFormats load(QSettings &settings);
    void save(QSettings &settings) const;

    // "Thumbnails, by Modified", for lists of formats.
    static QString describe(const QString &format);
};

// FMT-03: asks which folders a format is for.
class FormatPatternDialog : public QDialog {
    Q_OBJECT

public:
    // `folder` is the one to say whether the pattern fits, or empty.
    FormatPatternDialog(const QString &pattern, bool regex, const QString &folder, QWidget *parent = nullptr);
    QString pattern() const;
    bool isRegex() const;
    // A pattern to start from, for folders named like `folder`.
    static QString suggestion(const QString &folder);

private:
    void validate();

    QString m_folder;
    QLineEdit *m_pattern;
    QCheckBox *m_regex;
    QLabel *m_note;
    QPushButton *m_ok;
};

// FMT-04: asks for which kind of file, and how many of them.
class FormatContentDialog : public QDialog {
    Q_OBJECT

public:
    // `content` is that of the folder to say whether it fits, or null; with
    // `kind` the choice is made already.
    FormatContentDialog(const QString &kind, int percent, int atLeast, const FolderContent *content,
                        QWidget *parent = nullptr);
    QString kind() const;
    int percent() const;
    int atLeast() const;

private:
    void updateNote();

    bool m_hasContent;
    FolderContent m_content;
    QComboBox *m_kind;
    QSpinBox *m_percent, *m_atLeast;
    QLabel *m_note;
};

// View → Folder Format → Saved Formats…: what's saved, to rename the
// favourites, change the patterns and their order, and delete any of them.
class FolderFormatsDialog : public QDialog {
    Q_OBJECT

public:
    explicit FolderFormatsDialog(const FolderFormats &formats, QWidget *parent = nullptr);
    FolderFormats formats() const { return m_formats; }

private:
    enum class Row { Folder, Pattern, Content, Remembered, Favourite };

    void fill();
    void updateButtons();
    void moveSelected(int step);
    void editSelected();
    void removeSelected();

    FolderFormats m_formats;
    QTreeWidget *m_list;
    QPushButton *m_rename, *m_edit, *m_up, *m_down, *m_delete, *m_clear;
};
