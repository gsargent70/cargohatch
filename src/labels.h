#pragma once

#include <QByteArray>
#include <QColor>
#include <QIcon>
#include <QList>
#include <QString>
#include <QStringList>

#include "filetags.h"

// FCMD-04, FCMD-05: labels and a comment on any file or folder. They're kept
// with the file in the extended attributes that other programs use for them
// (user.xdg.tags and user.xdg.comment, as KDE's Dolphin does), so they go
// where the file goes, but not onto drives that can't keep them. The file
// itself isn't changed.
struct FileNotes {
    QStringList labels;
    QString comment;
    // Whether it could be asked: not of a file that can't be read.
    bool sure = true;
    bool operator==(const FileNotes &o) const { return labels == o.labels && comment == o.comment; }
    bool operator!=(const FileNotes &o) const { return !(*this == o); }

    // Of a link, what it goes to has them. Quick on a local drive; on a
    // network drive each takes a moment.
    static FileNotes read(const QString &path);
    // Gives an item what's in `changes`, by "labels" and "comment"; an empty
    // list takes it away. `before` gets what those were, for Undo; nothing if
    // they were that already.
    static bool write(const QString &path, const FileTags::Values &changes, QString *error, FileTags::Values *before = nullptr);
    // The longest comment taken; drives differ in what they can keep.
    static constexpr int kLongestComment = 2000;
};

// The labels to choose from. A file can have others, from another program or
// a label since removed; those show too, without a colour.
namespace Labels {

struct Label {
    QString name;
    // One of colors().
    QString color;
    // What it was called before: files given it then still have it.
    QStringList was;
    // Taken off the list. One that had been renamed is kept, as files that
    // have it by an older name still go by the last one.
    bool removed = false;
    bool operator==(const Label &o) const { return name == o.name && color == o.color && was == o.was && removed == o.removed; }
};

QStringList colors();
QString colorTitle(const QString &color);
QColor color(const QString &color);
// Red to grey, called by their colours.
QList<Label> starting();

// Those on the list.
QList<Label> all();
// With any that are off it but remembered.
void setAll(const QList<Label> &labels);
// What a label on a file is called now.
QString nameNow(const QString &onFile);
QStringList namesNow(const QStringList &onFile);
bool has(const QStringList &onFile, const QString &name);
// The labels on a file with `name` on or off; the others stay as they are.
QStringList with(const QStringList &onFile, const QString &name, bool on);
// Its place in the list, for sorting; past the end for one that isn't there.
int place(const QString &name);
// Its colour; not valid for a label that isn't in the list.
QColor colorOf(const QString &name);
// A dot in the label's colour, or a ring for one without.
void drawDot(class QPainter *painter, const QRectF &rect, const QColor &color, const QColor &edge);
// With a tick in it for one that's on, as menus hardly show that otherwise.
QIcon icon(const QString &name, bool ticked = false);
// Without what can't be in one: a comma parts them on the file.
QString cleaned(const QString &name);

QString toText(const QList<Label> &labels);
QList<Label> fromText(const QString &text);

} // namespace Labels
