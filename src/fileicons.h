#pragma once

#include <QByteArray>
#include <QIcon>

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
// The same icon, drawn from the theme's scalable drawing if it has one.
QIcon sharp(const QIcon &icon);

// The theme's scalable drawing of an icon, or nothing when there is none or
// a nearer theme has the icon in another form.
QString drawingOf(const QString &name);
// An SVG as Qt can draw it: Qt ignores clip-path, and paints a clipPath
// outside <defs> as a black shape, but it does know masks.
QByteArray drawable(const QByteArray &svg);

} // namespace FileIcons
