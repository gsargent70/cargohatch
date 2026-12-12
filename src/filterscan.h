#pragma once

#include "filefilter.h"

#include <QList>
#include <QStringList>

// FILT-07, COPY-12, DEL-07: the files a filter picks out of some items and
// the folders among them, worked out before anything is copied, moved or
// deleted, so they can be counted and seen first.
struct FilterScan {
    struct File {
        QString path;
        // The folder it goes into, under the destination: "" for the top,
        // "photos/2024" when folders are made again there.
        QString folder;
        // The name it gets there, when another of the files has its own.
        QString newName;
        qint64 size = 0;
    };
    struct Options {
        // Goes into the folders among the items; otherwise only the files
        // beside them are looked at.
        bool subfolders = true;
        // Everything into one folder, instead of folders like those the
        // files are in. Files with the same name are numbered, so none
        // takes another's place.
        bool flatten = false;
        // Folders with these names (wildcards, separated by ";") aren't
        // gone into.
        QString exclude;
        // The folder the items are listed in. One deeper down (Flat View, a
        // folder open in place) keeps the sub-folders it's in under the
        // destination, unless everything goes into one folder.
        QString root;
    };

    QList<File> files;
    qint64 bytes = 0;
    // Folders that couldn't be read, whose files are therefore missing.
    QStringList unread;

    // `items` are paths on the disk. Folders are never picked themselves,
    // whatever the filter says: taking one would take everything in it. A
    // link is picked as a link, and never followed.
    static FilterScan of(const QStringList &items, const FileFilter::Matcher &matcher, const Options &options,
                         const std::atomic<bool> *stop = nullptr);
};
