#pragma once

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <atomic>
#include <functional>
#include <memory>

class QSettings;
struct FileEntry;

// The kinds of file a person thinks in ("pictures", "documents"), worked out
// from MIME types (FILT-06, FILT-08).
namespace FileTypes {

// In the order menus show them: "picture", "music", "video", "document",
// "text", "archive", "program".
QStringList ids();
QString title(const QString &id);
bool matches(const QString &id, const QString &mimeName);

} // namespace FileTypes

// FILT-06: one rule of a filter, or a group of them, so a whole filter is
// the group at the top. Find, Select, and filtered copies and deletes all
// use these, saved by name (SavedFilters) or not.
struct FileFilter {
    enum class What {
        // `rules`, joined as `op` says: All or Any. With no rules it lets
        // everything through.
        Group,
        // `text` against the name, as `op` says: Wildcards (several
        // separated by ";", against the whole name), Contains or Regex
        // (anywhere in it).
        Name,
        // `text` is "file", "folder" or "link".
        Kind,
        // `text` is one of FileTypes::ids().
        Type,
        // `number` bytes: AtLeast, AtMost or Exactly. Files only.
        Size,
        // InTheLast `number` `unit`s, or On, Before or After `date`.
        Modified,
        Created,
        Accessed,
        // `text` is "hidden", "readonly", "executable", "empty" or "broken"
        // (a link to nothing).
        Attribute,
        // `text` inside the file: Contains or Regex. Files only.
        Content,
        // Whatever the saved filter called `text` lets through.
        Saved,
        // FILT-09: `text` is the label, or empty for any label at all.
        Label,
        // FCMD-04: `text` in the comment: Contains or Regex.
        Comment,
        Count,
    };
    enum class Op {
        All,
        Any,
        Wildcards,
        Contains,
        Regex,
        Is,
        AtLeast,
        AtMost,
        Exactly,
        InTheLast,
        On,
        Before,
        After,
        Count,
    };
    enum class Unit { Minutes, Hours, Days, Weeks, Months, Years, Count };

    What what = What::Group;
    Op op = Op::All;
    // Turns the answer round: "isn't", "doesn't contain", "none of".
    bool negate = false;
    QString text;
    bool matchCase = false;
    bool wholeWords = false;
    qint64 number = 0;
    Unit unit = Unit::Days;
    QDate date;
    QList<FileFilter> rules;

    bool operator==(const FileFilter &o) const;
    bool operator!=(const FileFilter &o) const { return !(*this == o); }
    bool isEmpty() const { return what == What::Group && rules.isEmpty(); }
    // How many rules there are, groups not counted themselves.
    int ruleCount() const;

    // Gives the saved filter called `name`; false if there's none.
    using Lookup = std::function<bool(const QString &name, FileFilter *filter)>;

    // What's wrong with it, or empty: no text, a broken regular expression,
    // a saved filter that's gone or that uses itself.
    QString error(const Lookup &lookup = {}) const;
    // The same filter with each saved one it uses written out in its place,
    // so it needs no lookup. Only for a filter without an error().
    FileFilter expanded(const Lookup &lookup) const;
    // The names of the saved filters it uses, directly.
    QStringList savedNames() const;

    QJsonObject toJson() const;
    // False for anything that isn't a filter this version understands,
    // leaving `filter` alone: a rule quietly dropped could let through, and
    // delete, far more than was meant.
    static bool fromJson(const QJsonObject &json, FileFilter *filter);

    // As one line, for the settings; an empty filter is empty text.
    QString toText() const;
    static bool fromText(const QString &text, FileFilter *filter);

    // A filter ready for use on many items and on any thread: expressions
    // compiled, saved filters looked up and "the last 3 days" counted from
    // when it was made. One with an error() matches nothing at all.
    //
    // A rule that can't be answered (the text of a file that can't be read,
    // the size of a folder, a date the drive doesn't keep) lets nothing
    // through, turned round or not: "doesn't contain" must never be yes,
    // and perhaps delete a file, because the file couldn't be opened.
    class Matcher {
    public:
        Matcher() = default;
        explicit Matcher(const FileFilter &filter, const Lookup &lookup = {},
                         const QDateTime &now = QDateTime::currentDateTime());
        // `path` is where the item is, for rules that read it; it may be
        // inside an archive.
        bool matches(const FileEntry &entry, const QString &path, const std::atomic<bool> *stop = nullptr) const;

    private:
        struct Node;
        std::shared_ptr<const Node> m_root;
    };

private:
    QString errorWithin(const Lookup &lookup, const QStringList &inside, int depth) const;
};

// Filters the user has named, in the settings file.
namespace SavedFilters {

QStringList names(QSettings &settings);
bool load(QSettings &settings, const QString &name, FileFilter *filter);
void save(QSettings &settings, const QString &name, const FileFilter &filter);
void remove(QSettings &settings, const QString &name);
FileFilter::Lookup lookup(QSettings &settings);

// For sharing: the filters named, with every saved filter they use, as a
// file's contents.
QByteArray exported(QSettings &settings, const QStringList &names);
// Adds the filters in `data`. One whose name is taken by a different filter
// comes in as "name (2)", and the others in the file that use it follow.
// Nothing is added if any part isn't understood; `error` says why. Returns
// the names they have here.
QStringList import(QSettings &settings, const QByteArray &data, QString *error);

} // namespace SavedFilters
