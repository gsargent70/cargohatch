#pragma once

#include "namecodes.h"

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantMap>

// Renaming several items at once (REN-03): find and replace in the names by
// text, wildcards, a regular expression or a script (REN-04), or from a list
// of names (REN-09), change their capitalisation (REN-05), number them
// (REN-06), with the options of REN-10. Working out the new
// names is separate from renaming on disk, so the dialog can show what will
// happen before anything does.
struct BatchRename {
    // How Find and Replace are read:
    // - Text: Find is plain text, replaced wherever it occurs. With Find
    //   empty, Replace becomes the whole name (or stem).
    // - Wildcards: Find is a pattern for the whole name, where * matches any
    //   run of characters and ? one character. Each * or ? in Replace takes
    //   what the next one in Find matched: "*.jpeg" to "*.jpg".
    // - RegularExpression: Find is a regular expression, replaced wherever
    //   it matches; \1 in Replace is what its first group matched.
    // - Script: `script` works out each new name in JavaScript.
    // - List: `names` holds the new names, one per item, in order.
    // In Replace, [#] is a number counting from `numberFrom` by `numberStep`
    // over the items Find matches; [###] pads it to three digits. {artist} and
    // the other NameCodes are what `details` says of the item.
    enum class Mode { Text, Wildcards, RegularExpression, Script, List };
    enum class Case { Keep, Lower, Upper, FirstWord, EveryWord };
    enum class ExtensionCase { Keep, Lower, Upper };

    // A name can be one in a sub-folder, "Summer/a.jpg", and is then renamed
    // there: the rules are only for what comes after the last /.
    struct Item {
        QString oldName;
        bool isDir = false;
        QString newName;
        // Find matched the name (always, when Find is empty).
        bool matched = false;
        // Why the item can't be renamed this way; empty if it can.
        QString problem;
        bool changes() const { return newName != oldName; }
    };

    Mode mode = Mode::Text;
    // Empty leaves the names to the case rules.
    QString find;
    QString replace;
    bool matchCase = false;
    // Find, replace and the name's capitalisation leave a file's extension
    // alone; the extension has its own capitalisation.
    bool ignoreExtension = true;
    // The capitalisation changes even names that Find doesn't match.
    bool applyWithoutMatch = false;
    Case nameCase = Case::Keep;
    ExtensionCase extensionCase = ExtensionCase::Keep;
    // An expression, or the body of a function, given `name`, `stem`,
    // `extension`, `isFolder` and `number` (the item's place in the list,
    // from 1). It gives back the new name, or the new stem when extensions
    // are left out; nothing leaves the name as it is. It runs with no access
    // to files or anything else, and is stopped if it takes too long.
    QString script;
    int scriptTimeLimitMs = 2000;
    // The new names for Mode::List; an empty line leaves its item as it is.
    // A name that ends in its item's extension, when extensions are left
    // out, doesn't get it twice.
    QStringList names;
    // What each item says of itself, by its name now, for the codes in
    // Replace.
    QHash<QString, NameCodes::Values> details;
    int numberFrom = 1;
    int numberStep = 1;
    // A name that's taken gets " (2)", " (3)"… before its extension rather
    // than stopping the rename.
    bool numberClashes = false;
    // REN-08: files with one name but for their extensions (a.jpg, a.cr2,
    // a.xmp, and a.jpg.xmp) stay together: they get the new name, and the
    // number, of the first that Find matches.
    bool together = false;

    // The new name for `name`, the `number`th item, and whether Find matched
    // it. Rules that can't be used (see plan()) leave it as it is.
    QString apply(const QString &name, bool isDir, bool *matched = nullptr, int number = 1) const;
    // The new names for `items` (old names and whether each is a folder),
    // with the problems that stop them: an empty, impossible or too long
    // name, two items ending up with one name, a name taken by another item
    // in the folder (`others`, the names not being renamed), or a script
    // that failed. If the rules can't be used at all (a regular expression
    // or script with a mistake in it), nothing changes and `error` says why.
    QList<Item> plan(const QList<QPair<QString, bool>> &items, const QSet<QString> &others,
                     QString *error = nullptr) const;

    // Renames the items in `folder` that change, never over anything. Names
    // that trade places, or differ only in case, go by way of a temporary
    // name. Returns an error for each item that couldn't be renamed (those
    // keep their old names); `renamed` gets the new names of those that were.
    // `moves` gets the old and new name of each item that was renamed, in
    // the order it was done: what's inside a folder before the folder.
    static QStringList perform(const QString &folder, const QList<Item> &items, QStringList *renamed = nullptr,
                               QList<QPair<QString, QString>> *moves = nullptr);

    static QString changeCase(const QString &text, Case how);

    // The NameCodes that `details` has to have for these rules.
    QStringList codes() const;

    // REN-11: rules used one after another before these, each on the names
    // the one before made. Only their find and replace, numbering and
    // capitalisation count; the rest is for the whole rename.
    QList<BatchRename> earlier;
    static constexpr int kMostSteps = 20;

    // Everything but `names`, `details` and the time limit, to keep as a preset.
    QVariantMap toMap() const;
    static BatchRename fromMap(const QVariantMap &map);

private:
    bool usesReplace() const;
    class Compiled;
    class Chain;
};
