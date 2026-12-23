#pragma once

#include <QIcon>
#include <QWidget>

#include "listerstate.h"
#include "taboptions.h"

class FileDropTarget;
class FolderTab;
class FolderTabBar;
class History;
class QLabel;
class QMenu;
class QStackedWidget;
class QToolButton;

// One side of a Lister: a row of folder tabs (TAB-01) and the strip that
// shows whether this side is the source or the destination (LST-03).
//
// The tab bar and the folders are kept in step by hand, rather than with a
// QTabWidget, so the bar can sit on any side with level text, a new-tab
// button right after the last tab and a list of every tab when they don't
// fit (TAB-02, TAB-04, TAB-05).
class FileDisplay : public QWidget {
    Q_OBJECT

public:
    enum class Role { None, Source, Destination };

    explicit FileDisplay(QWidget *parent = nullptr);

    int tabCount() const;
    int currentIndex() const;
    FolderTab *tab(int index) const;
    FolderTab *currentTab() const;
    int indexOf(const FolderTab *tab) const;
    FolderTabBar *tabBar() const { return m_tabBar; }
    QString tabText(int index) const;
    QString tabToolTip(int index) const;

    const TabOptions &options() const { return m_options; }
    void setOptions(const TabOptions &options);
    // Whether the last tab may be closed, in which case closing it asks the
    // window to deal with it (lastTabCloseRequested).
    void setLastTabClosable(bool closable);
    // FMT-06: every tab on this side keeps the format it has, whichever
    // folder it goes to.
    bool isFormatLocked() const { return m_formatLocked; }
    void setFormatLocked(bool locked);

    // A new tab goes at the end, or beside the current tab when the options
    // say so.
    FolderTab *addTab(const QString &path);
    // A tab set up from `state` at `index`, as when one is reopened. Its
    // link is left to the window, which knows the other side.
    FolderTab *restoreTab(const ListerState::Tab &state, int index);
    // What restoreTab() needs to bring `tab` back.
    static ListerState::Tab tabState(const FolderTab *tab);
    // The handle along the inner edge of tabs down the side (TAB-21).
    QWidget *tabEdge() const { return m_edge; }
    // Whether new windows can be opened, for Split Tabs to the Right.
    void setCanOpenWindows(bool can) { m_canOpenWindows = can; }
    // For tab labels (TAB-06): the name of the drive `path` is on, if it's
    // a drive other than the system's or home's; and the folder's icon.
    static QString driveName(const QString &path);
    static QIcon folderIcon(const QString &path);
    // Opens `path` in a new tab at `index` (or where new tabs go), or, with
    // the option on, switches to a tab already showing it (TAB-15).
    FolderTab *openInNewTab(const QString &path, int index = -1);
    FolderTab *duplicateTab(int index);
    // The last tab isn't closed here: a display always shows a folder. The
    // window is told instead. Locked tabs stay until they are unlocked.
    // A locked tab only closes when `evenIfLocked`, as when its drive has
    // gone (TAB-20).
    bool closeTab(int index, bool evenIfLocked = false);
    // Closes every tab, leaving the display empty; for a side that is going
    // away.
    void closeAllTabs();
    // FMT-05: before the window goes (FolderTab::rememberFormat()).
    void rememberFormats();
    // Removes a tab without deleting it, so it can move to the other side.
    FolderTab *takeTab(int index);
    void insertTab(FolderTab *tab, int index = -1);
    void setCurrentIndex(int index);
    void cycleTab(int step);

    // True when the tabs don't all fit and the list button is showing.
    bool isOverflowing() const;
    // Pops up the list of every tab (TAB-05, TAB-19).
    void showTabList();
    // The submenus of a tab's lock and colour, filled afresh for `target`
    // each time they open.
    void fillLockMenu(QMenu *menu, FolderTab *target);
    QIcon swatch(const QString &name) const;
    void fillColorMenu(QMenu *menu, FolderTab *target);
    // The menu showTabList() pops up, filled with the current tabs.
    QMenu *tabListMenu();

    Role role() const { return m_role; }
    bool isRoleLocked() const { return m_locked; }
    void setRole(Role role, bool locked);
    // LST-12: a status line of the side's own under its files.
    void setStatusLineShown(bool shown);
    void setStatusLine(const QString &text);
    QLabel *statusLine() const { return m_statusLine; }

    // Whether "Move to Other Side" is offered; only in a dual display.
    void setCanMoveTabs(bool canMove);
    // Asks for a new name for `tab` (TAB-11).
    void renameTab(FolderTab *tab);

signals:
    void currentTabChanged(FolderTab *tab);
    void tabPathChanged(FolderTab *tab);
    void tabStatusChanged(FolderTab *tab);
    // The tab's cursor or selection moved (for the viewer pane).
    void tabPreviewChanged(FolderTab *tab);
    void tabRenamed(const QString &folder, const QList<QPair<QString, QString>> &moves);
    void tabCountChanged();
    void tabColorChanged();
    void moveTabRequested(int index);
    // Split Tabs to the Right (TAB-14): the tab at `index` and those after
    // it go to the other side, or to a new window.
    void splitTabsRequested(int index, bool newWindow);
    // Sent just before a closed tab is deleted, so it can be reopened later.
    void tabClosed(FolderTab *tab, int index);
    void lastTabCloseRequested();
    void openSelectionRequested(FolderTab *tab);
    // NAV-05: a location bar button the window acts on.
    void locationButtonClicked(FolderTab *tab, const QString &id);
    // SEL-12.
    void findFilesRequested(FolderTab *tab);
    void openFromArchiveRequested(FolderTab *tab, const QStringList &paths);
    void remoteRequested(FolderTab *tab, const QString &uri);
    void moveAsRequested(FolderTab *tab, const QString &path, const QString &folder, const QString &name);
    void archiveRenameRequested(FolderTab *tab, const QList<QPair<QString, QString>> &names);
    // A picture was opened while TabOptions::picturesInViewer is on.
    void viewPictureRequested(FolderTab *tab, const QString &path);
    // FTYP-04: the same for a sound, and for text no application opens.
    void playSoundRequested(FolderTab *tab, const QString &path);
    void showTextRequested(const QString &path);
    // The user asked to link the tab at `index` with the other side's
    // current tab, or to unlink it.
    void linkRequested(int index);
    // A right click in `tab`'s file list (CUST-15).
    void contextMenuRequested(FolderTab *tab, const QPoint &position, bool onItems);
    // VIEW-03, VIEW-23: from a heading's menu.
    void columnLooksRequested(int column);
    void copyColumnRequested(FolderTab *tab, int column);
    // The user changed an option from inside the display: a folder colour
    // rule from a tab's menu, or the filter bar's defaults.
    void optionsChangeRequested(const TabOptions &options);

protected:
    void changeEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void newTabFromCurrent();
    bool m_canOpenWindows = false;
    // A new tab in the default format with the current sort options.
    FolderTab *makeTab(const QString &path) const;
    void applySortOptions(FolderTab *tab) const;
    void connectTab(FolderTab *tab);
    void updateTabLabel(FolderTab *tab);
    // With tab numbers showing, every label changes when tabs move.
    void updateNumbers();
    void showTabMenu(const QPoint &pos);
    void openRedirected(FolderTab *from, const QString &path);
    QColor hue(const QString &name) const;
    void fillTabList();
    void addCloseButton(FolderTab *tab);
    void updateCloseButtons();
    void updateIcons();
    void retranslate();
    void updateRoleIndicator();
    void rebuildLayout();
    void scheduleOverflowCheck();
    void checkOverflow();

    FolderTabBar *m_tabBar;
    FileDropTarget *m_tabDrops = nullptr;
    // The inner edge of tabs down the side, dragged to set their width
    // (TAB-21).
    QWidget *m_edge = nullptr;
    int m_dragStartWidth = 0;
    // Pauses the lists of tabs out of sight, when background tabs don't
    // update (TAB-16).
    void updatePausing();
    QStackedWidget *m_stack;
    QWidget *m_header;
    QWidget *m_strip;
    QLabel *m_roleLabel;
    QLabel *m_statusLine;
    QToolButton *m_newTabButton;
    QToolButton *m_listButton;
    QMenu *m_listMenu;
    TabOptions m_options;
    bool m_formatLocked = false;
    Role m_role = Role::None;
    bool m_locked = false;
    bool m_canMoveTabs = false;
    bool m_lastTabClosable = false;
    bool m_overflowCheckPending = false;
    QHash<QString, QColor> m_hues;
};
