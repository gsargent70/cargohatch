#pragma once

#include <QColor>

class QStyle;
#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QPalette>
#include <QTimer>

// Follows the current Omarchy theme live. Omarchy writes a full set of named
// colors to theme/colors.toml, so a widget application can build a complete
// palette from it instead of tinting a fixed dark style with the accent.
class Theme : public QObject {
    Q_OBJECT

public:
    // The directory is ~/.local/state/omarchy/current unless a test passes a
    // temporary one.
    explicit Theme(const QString &currentDirectory = {}, QObject *parent = nullptr);

    // LST-29: follow Omarchy's theme (or, without Omarchy, the desktop's
    // light or dark setting), or always be dark or light. A theme of the
    // other kind gives way to built-in colours, keeping its accent.
    enum class Appearance { Follow, Dark, Light };
    Appearance appearance() const { return m_appearance; }
    void setAppearance(Appearance appearance);
    static Appearance appearanceFromId(const QString &id);
    static QString appearanceId(Appearance appearance);
    // The program's theme, for the windows to set its appearance.
    static Theme *app() { return s_app; }
    static void setApp(Theme *theme) { s_app = theme; }

    QColor color(const QString &name) const;
    QColor accent() const { return color("accent"); }
    bool isDark() const;
    QPalette palette() const;

    // Every `name = "#rrggbb"` pair in a colors.toml file.
    static QHash<QString, QColor> readColors(const QString &path);
    // The colors used when Omarchy isn't installed: a neutral dark scheme with
    // Omarchy's default yellow accent.
    static QHash<QString, QColor> fallbackColors();
    // The same for a light scheme.
    static QHash<QString, QColor> lightColors();
    // Where Omarchy keeps the current theme.
    static QString defaultDirectory();
    // The hues a tab can be coloured with, by their names in colors.toml.
    static QStringList hueNames();
    // A hue's name in words, and its colour in the program's theme.
    static QString hueLabel(const QString &name);
    static QColor hueColor(const QString &name);

signals:
    void changed();

private:
    void reload();
    // Whether the colours read, or the desktop without Omarchy, are dark.
    bool themeIsDark() const;
    // The colours in use: the theme's, or built-in ones when the
    // appearance asks for the other kind.
    bool usesBuiltIn(bool *dark) const;

    static inline Theme *s_app = nullptr;
    Appearance m_appearance = Appearance::Follow;
    bool m_fromOmarchy = false;

    QString m_directory;
    QHash<QString, QColor> m_colors;
    QString m_mode;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
};

// Fusion, with the frames of check boxes and radio buttons drawn in a
// colour that shows on dark themes, where Fusion's own frame (a darker
// shade of the window) disappears.
QStyle *createAppStyle();
