#pragma once

#include <QByteArray>
#include <QIcon>
#include <QList>
#include <QStringList>

#include <functional>

class QMimeType;

// The icon theme's file, folder and drive icons, sharp at every size
// (LOOK-08). Under some desktops' Qt themes (KIconThemes, which Omarchy's
// qtengine uses), a theme such as Adwaita, with 16-pixel pictures and one
// scalable drawing of each icon, gives the small picture enlarged at every
// size. These draw the scalable one themselves.
namespace FileIcons {

QIcon folder();
QIcon file();
// An icon of the theme by name, or the fallback when it has none.
QIcon themed(const QString &name, const QIcon &fallback = {});
// The icon for a kind of file: the most specific one that comes in a large
// size. Never null as long as the theme has any icon for files.
// Tests give their own lookup by name.
using Lookup = std::function<QIcon(const QString &name)>;
QIcon forType(const QMimeType &mime, const Lookup &lookup = {});

// FTYP-05: the user's own icon for a kind of file.
struct Rule {
    // Extensions, or file types' names (with a slash), as typed: ".d64 .d71".
    QString kind;
    // An icon of the theme by name, "retro:" and one of retroNames(), or
    // "picture:" and a file in pictureFolder().
    QString icon;
    bool operator==(const Rule &o) const { return kind == o.kind && icon == o.icon; }
};
// The rules in use are the program's; true if they changed. Like every
// icon, only for the main thread.
bool setRules(const QList<Rule> &rules);
// What a rule's kind names: "d64", "tar.gz" or "application/pdf".
QStringList kinds(const QString &kind);
// The icon a rule asks for; null if it's gone.
QIcon own(const QString &icon);
// The icon for a file: the user's own for its extension (the longest first)
// or type, then one for a retro computer's file, then forType(). The size
// tells some kinds that share an extension apart; -1 when it isn't known.
QIcon forFile(const QString &name, const QString &mimeName, qint64 size = -1);
// LOOK-11: the icon included for a retro computer's file, by its extension:
// "commodore-disk", or nothing.
QString retroFor(const QString &name, qint64 size = -1);
// The icons included, by name (tools/make-file-icons.py draws them).
QStringList retroNames();
// Copies a picture into pictureFolder(), made small if it's large, so the
// icon outlives the file. What to put in Rule::icon, or empty and why.
QString keepPicture(const QString &path, QString *error);
QString pictureFolder();
void setPictureFolder(const QString &folder);
// The theme's icons for files, drives and places, by name.
QStringList themeNames();

// The same icon, drawn from the theme's scalable drawing if it has one.
QIcon sharp(const QIcon &icon);

// The theme's scalable drawing of an icon, or nothing when there is none or
// a nearer theme has the icon in another form.
QString drawingOf(const QString &name);
// An SVG as Qt can draw it: Qt ignores clip-path, and paints a clipPath
// outside <defs> as a black shape, but it does know masks.
QByteArray drawable(const QByteArray &svg);

} // namespace FileIcons
