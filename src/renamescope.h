#pragma once

#include <QList>
#include <QPair>
#include <QSet>
#include <QString>

// REN-08, IDEA-41: which items Rename Several works on when that's more than
// the selected ones: what's inside selected folders, and the files that go
// with a selected one. Names are from `folder`, so "Summer/a.jpg".
struct RenameScope {
    using Items = QList<QPair<QString, bool>>;

    // The selected items first, then the rest; each once.
    Items items;
    // Every other name in the folders the items are in.
    QSet<QString> others;
    // There are more than kMost, so nothing is listed.
    bool tooMany = false;
    // A folder couldn't be read, so its names can't be checked.
    QString unread;

    static constexpr int kMost = 20000;

    // Doesn't follow links to folders or go onto other drives. Hidden files
    // inside folders come along only when `hidden`. Not for the main thread.
    static RenameScope gather(const QString &folder, const Items &selected, bool inside, bool together, bool hidden);

    // The file that `name` goes with, for a file and those named after it:
    // "a" for a.jpg, a.cr2 and a.xmp. Empty for a folder.
    static QString group(const QString &name, bool isDir);
};
