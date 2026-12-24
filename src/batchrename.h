#pragma once

#include "namecodes.h"
#include "nameparts.h"

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <functional>

// Renaming several items at once (REN-03): find and replace in the names by
// text, wildcards, a regular expression or a script (REN-04), or from a list
// of names (REN-09), change their capitalisation (REN-05), number them
// (REN-06), with the options of REN-10; take parts out, add and move them
// (REN-15, REN-16), and so on. Working out the new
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
    // - Remove: takes out what `remove` says (REN-15).
    // - Add: puts Replace, or a piece of the name, at a place (REN-16).
    // - Table: every pair in `table` at once (REN-18).
    // - Extension: Replace is the new extension, or a second one (REN-20).
    // - Pieces: %1, %2… in Find are pieces of the whole name, to use in
    //   Replace (REN-17).
    // In Replace, [#] is a number counting from `numberFrom` by `numberStep`
    // over the items Find matches; [###] pads it to three digits. {artist} and
    // the other NameCodes are what `details` says of the item.
    enum class Mode { Text, Wildcards, RegularExpression, Script, List, Remove, Add, Table, Extension, Pieces };
    enum class Case { Keep, Lower, Upper, FirstWord, EveryWord, Sentences, Title };
    enum class ExtensionCase { Keep, Lower, Upper, FirstLetter };
    using Place = NameParts::Place;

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
        // How much of the end of newName is its extensions.
        qsizetype extensions = 0;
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
    // REN-17, for Text, Wildcards (anywhere in a name) and
    // RegularExpression: which match is replaced, as in NameParts.
    int which = NameParts::kEvery;
    // Wildcards find a part of the name rather than the whole of it.
    bool anywhere = false;

    // REN-15. Find has the characters or words; `count` is how many of the
    // first or last; `from` and `to` are for the last three.
    enum class Remove { First, Last, Range, Before, After, Characters, Words, Digits, Letters, Symbols, Emoji, Spaces, Dots, Accents };
    Remove remove = Remove::First;
    int count = 1;
    Place from, to;
    // Range: every time it comes up, as with everything in brackets.
    bool everyRange = false;

    // REN-16: Text is Replace itself; for the others that's what goes
    // between the piece and the name. A piece is `from` to `to`; Removed is
    // what the steps before this one took out.
    enum class Add { Text, Move, Copy, Removed, Spaces };
    Add add = Add::Text;
    Place at;

    // REN-18, each read as Text, Wildcards or RegularExpression.
    struct Pair {
        QString find, replace;
        Mode mode = Mode::Text;
        bool operator==(const Pair &o) const { return find == o.find && replace == o.replace && mode == o.mode; }
    };
    QList<Pair> table;
    static constexpr int kMostPairs = 1000;
    // A line for each, with a tab between the two, and another before
    // "wildcards" or "regex" for those.
    static QString tableText(const QList<Pair> &table);
    static QList<Pair> tableFrom(const QString &text);

    // REN-20. Find has the only extensions to change, if not all.
    enum class ExtensionChange { Replace, Add, Remove };
    ExtensionChange extensionChange = ExtensionChange::Replace;

    // REN-25: the step changes only what's between these.
    bool onlyPart = false;
    Place partFrom, partTo{Place::By::End};
    static bool takesPart(Mode mode);

    Case nameCase = Case::Keep;
    // REN-19: words already in capitals stay so; Roman numerals get them;
    // the small words in titles (null for the usual ones of the language);
    // and words always written one way.
    bool keepCapitals = false;
    bool romanCapitals = false;
    QString smallWords;
    QString ownWords;
    static QString usualSmallWords();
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
    // `progress` is told how many are done, and can stop it by returning
    // false: each item then has its old name or its new one. Safe on any
    // thread.
    static QStringList perform(const QString &folder, const QList<Item> &items, QStringList *renamed = nullptr,
                               QList<QPair<QString, QString>> *moves = nullptr,
                               const std::function<bool(int)> &progress = {});

    static QString changeCase(const QString &text, Case how);
    // With the choices of REN-19.
    QString capitals(const QString &text) const;
    static QString changeExtensionCase(const QString &extension, ExtensionCase how);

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
    // Without what was found, replaced or named: the kind of rename alone.
    BatchRename withoutWords() const;

private:
    bool usesReplace() const;
    class Compiled;
    class Chain;
};
