#pragma once

#include <QObject>
#include <QPointer>

#include <functional>

#include "filedisplay.h"
#include "leftbehind.h"
#include "listerstate.h"
#include "taboptions.h"

class MainWindow;
class QFileSystemWatcher;
class QSettings;
class QTimer;

// Keeps track of every Lister window (LST-01): opening new ones from the
// remembered default (LST-20), reopening closed ones (LST-21), sharing the
// tab options, and pairing single-display windows as source and
// destination (LST-04).
class ListerManager : public QObject {
    Q_OBJECT

public:
    // `settings` holds the default window and the options; without it
    // nothing is remembered.
    explicit ListerManager(QSettings *settings = nullptr, QObject *parent = nullptr);
    ~ListerManager() override;

    QSettings *settings() const { return m_settings; }
    // While quit() closes the windows, at Quit or when the session ends.
    bool isQuitting() const { return m_quitting; }
    // The open windows, leaving out any that are closing.
    QList<MainWindow *> windows() const;

    MainWindow *openWindow(const ListerState &state);
    // The default window, showing `folder` in its active tab if given.
    MainWindow *openDefault(const QString &folder = {});
    MainWindow *duplicateWindow(MainWindow *window);
    // Brings back closedWindows()[i].
    MainWindow *reopenClosedWindow(int i = 0);
    // Most recently closed first. The last window isn't listed: closing it
    // quits, and it is what the next start opens.
    const QList<ListerState> &closedWindows() const { return m_closed; }
    static constexpr int kMaxClosedWindows = 10;
    void clearClosedWindows();

    // Layouts (LST-19): every open window, saved under a name. Opening one
    // replaces the open windows, which can be reopened from the closed list.
    void saveLayout(const QString &name);
    bool openLayout(const QString &name);

    // CFG-03: the windows the program opens when started without a folder
    // or a layout to open: the last one closed, every one open when it last
    // ended, or a layout, as the options say.
    QList<MainWindow *> openAtStart();
    // The windows open now, kept for openAtStart(). Done every few minutes,
    // so that a crash loses little, on quitting and at endSession().
    void saveSession();
    // LST-37: the session is ending (logout, or SIGTERM): saves what quitting
    // would, then closes every window.
    void endSession();
    static constexpr int kSessionSaveMs = 2 * 60 * 1000;

    ListerState defaultState() const;
    void saveAsDefault(MainWindow *window);
    bool remembersOnClose() const { return m_rememberOnClose; }
    void setRemembersOnClose(bool remember);

    // Whether two or more single-display windows act as source and
    // destination for each other.
    bool pairsWindows() const { return m_pairWindows; }
    void setPairsWindows(bool pair);
    MainWindow *sourceWindow() const;
    MainWindow *destinationWindow() const;
    FileDisplay::Role windowLock(MainWindow *window) const;

    const TabOptions &tabOptions() const { return m_tabOptions; }
    void setTabOptions(const TabOptions &options);
    // CFG-07: reads the options from the settings file again, when another
    // program (another CargoHatch sharing the file, a sync tool, a text
    // editor) has changed them. Done by itself when the file changes.
    void reloadSettings();

    // IDEA-37: asks whether to remove unfinished copies left on a drive
    // that went away part way through a write; true to remove them. Tests
    // answer for the user.
    using LeftoverAsker = std::function<bool(const QList<LeftBehind::Leftover> &, QWidget *parent)>;
    static void setLeftoverAsker(LeftoverAsker asker);
    static bool askAboutLeftovers(const QList<LeftBehind::Leftover> &leftovers, QWidget *parent);

    // Called by the windows.
    void windowActivated(MainWindow *window);
    void lockWindow(MainWindow *window, FileDisplay::Role role);
    void windowDualChanged(MainWindow *window);
    void windowClosing(MainWindow *window);
    // Closes every window, remembering `from` as the default.
    void quit(MainWindow *from);

signals:
    // The windows, their roles or the closed list changed.
    void windowsChanged();

private:
    QList<MainWindow *> singleWindows() const;
    void watchSettingsFile();
    void saveClosed();
    void saveSessionOf(const QList<ListerState> &states);
    void updateRoles();
    void leftoversFound(const QList<LeftBehind::Leftover> &leftovers);

    QSettings *m_settings;
    QList<QPointer<MainWindow>> m_windows;
    QList<ListerState> m_closed;
    QPointer<MainWindow> m_source;
    QPointer<MainWindow> m_destination;
    QHash<MainWindow *, FileDisplay::Role> m_locks;
    TabOptions m_tabOptions;
    bool m_rememberOnClose = true;
    bool m_pairWindows = true;
    bool m_quitting = false;
    QFileSystemWatcher *m_watcher = nullptr;
    QTimer *m_reload = nullptr;
    QTimer *m_sessionTimer = nullptr;
    QPointer<MainWindow> m_lastActive;
};
