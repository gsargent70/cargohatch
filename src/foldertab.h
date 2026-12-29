#pragma once

#include <QPointer>
#include <QTimer>

#include <functional>
#include <memory>
#include <optional>
#include <QWidget>

#include "filedrag.h"
#include "filemodel.h"
#include "folderformats.h"
#include "findbar.h"
#include "globalfilter.h"
#include "quickfilter.h"
#include "history.h"
#include "listing.h"
#include "batchrename.h"
#include "renamedelegate.h"
#include "viewformat.h"

struct SelectPattern;
class Breadcrumb;
class FileSortProxy;
class QAbstractItemView;
class QContextMenuEvent;
class QListView;
class QMenu;
class QModelIndex;
class QStackedWidget;
class QToolButton;
class QTimer;
class QTreeView;
class ThumbDelegate;
class TileDelegate;

// One folder tab: its own navigation buttons, breadcrumb location bar, file
// list and back/forward history (TAB-01, NAV-01, NAV-02).
//
// The list has its own model, sort and view format, so sorting or changing
// the view in one tab leaves the others alone (VIEW-01, VIEW-02, SORT-*).
// Details and Power modes use a tree view with columns; the icon, list,
// thumbnail and tile modes use a list view over the same items and
// selection.
class FolderTab : public QWidget {
    Q_OBJECT

public:
    // How a tab is locked (TAB-08).
    enum class Lock {
        None,
        // Stays on its folder; going elsewhere opens a new tab beside it.
        Locked,
        // Can browse, but can't be closed and can be sent back to the
        // folder it was locked on.
        AllowChanges,
        // Like Locked, but going elsewhere reuses one tab beside it rather
        // than opening a new tab each time.
        Reuse,
    };

    // Opens `path`, or the home folder if `path` can't be opened.
    explicit FolderTab(const QString &path, QWidget *parent = nullptr);
    ~FolderTab() override;

    QString currentPath() const { return m_path; }
    QString ghostPath() const { return m_ghost; }
    QString title() const;
    QString statusText() const;
    // The view showing the files in the current mode.
    QAbstractItemView *fileView() const;
    QTreeView *detailsView() const { return m_details; }
    QListView *iconView() const { return m_icons; }
    FileModel *model() const { return m_model; }
    FileSortProxy *proxy() const { return m_proxy; }

    // The view mode, columns and sort, as they are now (column widths and
    // order included).
    // SEL-09.
    enum class SelectedItem { First, Last, Next, Previous };
    // SEL-04, SEL-06.
    enum class Extreme { Newest, Oldest, Largest, Smallest };
    enum class Similar { Extension, Type, Sorted };
    ViewFormat format() const;
    void setFormat(const ViewFormat &format);
    // FMT-01: the format with the filters showing now, to be kept for a
    // folder or by name; and a format put on by hand, with its filters.
    ViewFormat formatToSave() const;
    void applyFormat(const ViewFormat &format);
    // FMT-02: the formats saved for folders. Going into one that has one
    // shows it that way, and leaving brings back the tab's own format.
    // `fallback` is the default format, for a tab that has no other look.
    void setFolderFormats(const FolderFormats &formats, const ViewFormat &fallback);
    // The saved format that goes with this folder, if any, showing or not.
    // FMT-04: one for what's in it is known once the folder has been read.
    const FolderFormats::Entry *folderFormat() const;
    // The same, whatever was remembered.
    const FolderFormats::Entry *savedFormat() const;
    // What's in this folder now.
    FolderContent content() const;
    // FMT-05: hands on changes made to the format here since the folder was
    // shown, if they're to be remembered. Does so by itself a moment after
    // each; before the tab goes, it has to be asked.
    void rememberFormat();
    // Whether the tab shows a saved format; changes made since don't count.
    bool showsFolderFormat() const { return !m_formatKey.isEmpty(); }
    // Puts this folder's saved format back after changes to it.
    void returnToFolderFormat();
    // The tab's own format, while a folder's saved one shows.
    const std::optional<ViewFormat> &ownFormat() const { return m_ownFormat; }
    // Takes up a format kept with a tab's state, as the one the tab has had
    // all along: `own` is its own if it showed a saved one.
    void restoreFormat(const ViewFormat &format, const std::optional<ViewFormat> &own = {}, bool locked = false);
    // FMT-06: keeps the format it has, whichever folder it goes to; for
    // this tab, or because its whole side does.
    bool isFormatLocked() const { return m_formatLocked || m_sideFormatLocked; }
    bool hasFormatLock() const { return m_formatLocked; }
    void setFormatLocked(bool locked);
    void setSideFormatLocked(bool locked);
    // FMT-01: this tab's text size in percent, or 0 for the size it has
    // everywhere.
    int ownTextSize() const { return m_format.textSize; }
    void setOwnTextSize(int percent);
    void setViewMode(ViewFormat::Mode mode);
    // VIEW-16: takes up the lists' text size (TextSize) after it changes.
    void applyTextSize();
    // After the ListLook options change.
    void applyLook();
    // VIEW-08: how big Thumbnails mode's pictures are, in this tab.
    int thumbnailSize() const { return m_format.thumbnailSize; }
    void setThumbnailSize(int size);
    // VIEW-07: where an item's box to tick is in its list; empty without.
    QRect tickRect(const QModelIndex &index) const;
    // VIEW-23: the selected rows, or all when none are, as a table: the
    // columns showing, or just `only`, with tabs between them or as CSV.
    QString columnsText(bool csv, bool headings, int only = -1, bool noFormulas = false) const;
    // FCMD-14: the same as a table, of every item or those selected.
    Listing listing(bool onlySelected, int only = -1) const;
    void setColumnVisible(Column column, bool visible);
    void sortBy(Column column, bool reverse);
    // A click on a heading: the same column again reverses; a new one
    // starts in its natural direction (SORT-01).
    void sortByHeading(Column column);
    void setFolderOrder(ViewFormat::FolderOrder order);
    // An item's name in the list from its path: its path from this folder,
    // which in Flat View can go through sub-folders (VIEW-14).
    QString itemName(const QString &path) const;
    // VIEW-15: grouped by `column` in Details and Power, or not.
    void setGrouping(bool on, Column column = Column::Name);
    // VIEW-28: `onesTogether` puts items alone in their group under one
    // heading.
    void setGroupOptions(bool reversed, bool foldersApart, bool onesTogether = false);
    // Folds every group away, or opens them all.
    void collapseAllGroups(bool collapse);
    // On a group's heading, folds the group or opens it; false elsewhere.
    bool toggleGroupAt(const QModelIndex &index);
    // SORT-05: in the order of one's own, dragged into place, kept for each
    // folder; it starts as the order the list is in now.
    void setOwnOrder(bool on);
    // Puts the items at `paths` just before the item at `target`, or just
    // after it; an empty target is the end. Turns the order of one's own on.
    void putInOrder(const QStringList &paths, const QString &target, bool after);
    // Moves the selected items one place up the list (-1) or down (1).
    void moveSelectedInOrder(int step);
    // Forgets this folder's order, going back to the one it started as.
    void forgetOwnOrder();
    void setReverse(bool reverse);
    // VIEW-13: whether folders have arrows that open them in place: the
    // option is on, in Details or Power, not in Flat View or an archive.
    bool foldersOpenInPlace() const;
    // Opens the folder `name` (as itemName gives it) in place, with every
    // level under it for `allLevels`; or closes it.
    void openInPlace(const QString &name, bool allLevels = false);
    void closeInPlace(const QString &name);
    // VIEW-14: what's in every sub-folder too, or not.
    void setFlat(ViewFormat::Flat flat);
    ViewFormat::Flat flat() const { return m_format.flat; }
    void sizeColumnsToFit();
    // The choices for columns, for View → Columns and a heading's menu;
    // `clicked` is the heading right-clicked, or -1.
    void fillColumnsMenu(QMenu *menu, int clicked = -1);
    // How names compare and whether folders stay A to Z; shared by all tabs.
    void setSortOptions(const FileModel::SortOptions &options, bool foldersAlphabetical);
    Breadcrumb *breadcrumb() const { return m_breadcrumb; }
    // NAV-05: which buttons the location bar shows, by the ids of
    // TabOptions::locationButtonIds(); the button for one, shown or not.
    void setLocationButtons(const QStringList &ids);
    QToolButton *locationButton(const QString &id) const;
    const History &history() const { return m_history; }
    // Used when a tab is duplicated, so the copy can go back as well.
    void setHistory(const History &history);
    // The number of items showing in the current folder once it has been read, or -1
    // while it is still loading.
    int itemCount() const { return m_itemCount; }
    // How many more there are that the global filters hide, and that the
    // filter bar leaves out.
    int hiddenCount() const { return m_hidden; }
    // Whether hidden files show, by the filters or for now.
    bool showsHidden() const;
    int filteredOutCount() const { return m_filteredOut; }
    void setGlobalFilter(const GlobalFilter &filter);

    // SEL-11: typing in the file list opens the find bar.
    FindBar *findBar() const { return m_findBar; }
    void setFindOptions(const FindOptions &options);
    // Goes to the next match (1) or the one before (-1) of what was last
    // looked for. False, saying why, if there is none.
    bool findStep(int step);

    // FILT-01.
    FilterBar *filterBar() const { return m_filterBar; }
    struct FilterBehaviour {
        bool realTime = true;
        bool clearOnNavigate = true;
        bool selectFirst = true;
    };
    void setFilterOptions(const QuickFilter::Mode &mode, const FilterBehaviour &behaviour);
    void openFilterBar();

    // FILT-05, SEL-07, FILT-08: what this tab shows for now, said in a
    // strip over the list with a button to undo it. Showing everything
    // stays while the tab goes from folder to folder; the rest is for the
    // folder it's in (the type filter as the filter bar's setting says).
    bool showsEverything() const;
    void setShowEverything(bool on);
    // Hides the selected items, or all the others.
    void hideSelected(bool selected = true);
    void hideNames(const QStringList &names);
    QStringList typeFilter() const;
    void setTypeFilter(const QStringList &types);
    // FILT-02: the filters of the tab's format, for this folder; kept with
    // the format when that's saved. Show All sets them aside for now.
    const FormatFilter &formatFilter() const { return m_formatFilter; }
    void setFormatFilter(const FormatFilter &filter);
    // FMT-08: likewise the colour the format gives the tab, or empty. One
    // picked for the tab itself (colorName()) shows instead.
    QString formatColor() const { return m_formatColor; }
    void setFormatColor(const QString &name);
    // Shows what was hidden by hand or by type again.
    void unhide();
    // What the strip says; empty when there's none.
    QString bannerText() const;

    // How files are opened in their applications; for tests, which mustn't
    // start any. True if it could be asked.
    using Opener = std::function<bool(const QString &path)>;
    // FCMD-22: opens files in their default applications, each kind in
    // one window where its application takes several files; the names of
    // any that couldn't be opened go in `failed`.
    static void openFiles(const QStringList &files, QStringList *failed);
    static void setOpener(Opener opener);
    // Only the last step, handing a file to the desktop: the test build
    // passes files to xdg-open with it, as the desktop portal there can't
    // ask which program to use.
    static void setDesktopOpener(Opener opener);
    // In the program the desktop has for it, or the error says there's none.
    void openInApplication(const QString &path);
    // Asked first when a file is opened, with its type; true if it saw to
    // it, such as a picture shown in the image viewer (VWR-02).
    using FileHandler = std::function<bool(const QString &path, const QString &mimeName)>;
    void setFileHandler(FileHandler handler) { m_fileHandler = std::move(handler); }
    // VWR-02: the pictures in the list, in its order; only the selected
    // ones when `selectedOnly`.
    QStringList picturePaths(bool selectedOnly) const;
    static bool openFile(const QString &path);

    // Opens the folder or file called `name`.
    void openName(const QString &name);

    // A name the user gave the tab, shown instead of the folder's (TAB-11).
    QString label() const { return m_label; }
    void setLabel(const QString &label);
    // The label if there is one, else the folder name.
    QString displayName() const;

    Lock lock() const { return m_lock; }
    // Locking remembers the current folder as the one to go back to.
    void setLock(Lock lock, const QString &lockedPath = {});
    bool isLocked() const { return m_lock != Lock::None; }
    // COPY-20: how long files are held over a folder before it opens (0
    // never), and whether those dropped on one go into it.
    void setDropOptions(int openMs, bool intoFolders);
    // The tab shows a folder only while files are held over it: it goes
    // back to where it was unless they are dropped here.
    bool isSprung() const { return !m_springFrom.isEmpty(); }
    // LST-23: a read-only tab changes nothing in the folders it shows: no
    // renaming, deleting, creating, moving out or putting files in. The
    // same folder in another tab is not affected.
    bool isReadOnly() const { return m_readOnly; }
    // NAV-12: the folder this tab can't leave, or empty. Going anywhere
    // outside it is refused with a message; Up stops there, and Root goes
    // there. Set to the current folder by Tabs → Lock Tab → Keep Inside
    // This Folder.
    QString limit() const { return m_limit; }
    void setLimit(const QString &folder);
    bool isInsideLimit(const QString &path) const;
    // SEL-12: acts on a quick key typed first in the find-as-you-type
    // field (/ an alias, \ the filter, ? Find); false if `c` isn't one,
    // or they're turned off.
    bool quickKey(QChar c);
    void setReadOnly(bool readOnly);
    // Shows why, and returns true, if the tab is read-only, or shows the
    // inside of an archive (ARC-01), which can't be changed yet.
    bool refuseIfReadOnly();
    // Whether files here can't be changed, for either reason.
    bool refusesChanges() const { return !whyRefused().isEmpty(); }
    // Why changes can't be made here, or empty: a read-only tab, or an
    // archive of a kind that can only be read (ARC-03).
    QString whyRefused() const;
    // ARC-01: whether the tab shows the inside of an archive. Files in one
    // can be looked at and taken out, but not changed.
    bool isInArchive() const { return m_inArchive; }
    // Whether opening an archive goes into it, as a folder (on by default).
    static void setBrowseArchives(bool browse);
    // REN-12: clicking the name of the one selected item, a moment after
    // it was selected, starts renaming it (off at first).
    static void setClickToRename(bool on);
    static void setRenameNumbers(bool on);
    static bool renameNumbers();
    // CFG-13: a single click opens an item (off at first).
    static void setSingleClickOpens(bool on);
    static bool singleClickOpens();
    // SEL-13, SEL-14: after ListMouse's options change.
    void updateMouse();
    // SEL-15: a folder opens with its first item selected (off at first).
    static void setSelectFirst(bool on);
    static bool browsesArchives();
    QString lockedPath() const { return m_lockedPath; }
    // Goes back to the folder the tab was locked on.
    void returnToLockedFolder();
    // The tab a Reuse lock sends its folders to.
    FolderTab *reuseTarget() const { return m_reuseTarget; }
    void setReuseTarget(FolderTab *tab) { m_reuseTarget = tab; }

    // Its expanded branches of the folder tree, kept here while another tab
    // shows (TREE-04).
    QStringList treeBranches() const { return m_treeBranches; }
    // False until it has been given some, even none.
    bool hasTreeBranches() const { return m_hasTreeBranches; }
    void setTreeBranches(const QStringList &branches) {
        m_treeBranches = branches;
        m_hasTreeBranches = true;
    }

    // The tab's home folder (TAB-18): the first folder it opened unless set.
    QString homePath() const { return m_home; }
    void setHomePath(const QString &path);
    void goHome();

    // A hue name from the theme ("red", "blue"…), or empty (TAB-10).
    QString colorName() const { return m_color; }
    void setColorName(const QString &name);

    // The tab on the other side this one is shown with (TAB-09).
    FolderTab *linkedTab() const { return m_linked; }
    // Links both ways; null unlinks both.
    void setLinkedTab(FolderTab *tab);
    // The folder highlighted in the file list, or empty if the highlighted
    // item isn't a folder.
    QString highlightedFolder() const;
    // The selected items' full paths, in display order.
    QStringList selectedPaths() const;
    // As the list names them: in Flat View, with their sub-folders.
    QStringList selectedNames() const;
    // The selected items that aren't folders, inside an archive too.
    QStringList selectedFilePaths() const;
    // What the viewer pane shows (LST-09): the item under the cursor when it
    // is selected, or else the first selected item; empty when nothing is.
    QString previewPath() const;
    // Moves the cursor `delta` items on and selects just that item, for the
    // viewer pane's previous and next buttons. False at either end.
    bool stepSelection(int delta);
    int selectedCount() const;
    // Selects exactly the items with these names, if they are here.
    void selectNames(const QStringList &names);
    // FCMD-17: every sound file in the list, or of those selected.
    QStringList soundPaths(bool selectedOnly) const;
    // The same by path, for lists that show several folders; how many are
    // here.
    int selectPaths(const QSet<QString> &paths);
    // The same for items that were just made: reads the folder again first
    // and scrolls to them. Says so if they are hidden.
    // Selects `names` once they show; `rename` then starts renaming the
    // first, as for a new file (FCMD-02).
    // `openAfterNaming`: once the one new item's name is confirmed (Enter),
    // it opens, as a new file from File → New File does (FCMD-02).
    void selectNew(const QStringList &names, bool rename = false, bool openAfterNaming = false);
    // Keeps the current selection for reselectPrevious(); the select
    // commands and file operations call this before changing it.
    void rememberSelection();

    // The first unselected item after the selection (or before it, at the
    // end of the list): where to land after deleting the selection.
    QString nameAfterSelection() const;
    // Puts the cursor on `name` and selects it alone.
    void focusName(const QString &name);
    // Puts the cursor on `path`, if it's in the list, and in sight. One of
    // several selected stays so, with the others; any other is selected
    // alone.
    void showItem(const QString &path);

    // REN-01: renames `oldName` in this folder to `newName`, never over an
    // existing item. False, with the reason in the status bar, if it can't.
    bool renameItem(const QString &oldName, const QString &newName);
    // The selected items' names, and whether each is a folder, in order; and
    // every name in the folder, shown or not (Rename Several).
    QList<QPair<QString, bool>> selectedItems() const;
    QSet<QString> itemNames() const;
    // REN-14: what was typed over a name, which can be a path to where the
    // item goes: "../Old/", "~/Music/song.mp3".
    bool renameTyped(const QString &oldName, const QString &typed);
    // Renames them as planned, then selects the new names; false, with the
    // errors shown, if any couldn't be renamed.
    bool renameItems(const QList<BatchRename::Item> &items);
    // How many it renames without going to another thread, and how long each
    // takes there; for tests.
    static void setRenameAtOnce(int most, int slowlyMs = 0) {
        s_renameAtOnce = most;
        s_renameSlowlyMs = slowlyMs;
    }
    // The same on disk alone; returns what went wrong, or an empty string.
    static QString renameOnDisk(const QString &folder, const QString &oldName, const QString &newName);
    // Which part of the name inline rename starts with selected.
    void setRenameSelection(RenameDelegate::Selection selection);

    // Shows `message` in the status bar, until the window clears it or the
    // next folder opens.
    void showError(const QString &message) { setError(message); }
    void clearError();
    // A new number for each error, or 0 if there isn't one.
    quint64 errorId() const { return m_error.isEmpty() ? 0 : m_errorId; }
    // Whether the error is worth keeping until the user does something.
    bool errorLasts() const { return m_errorLasts; }

    // The ghost path to show after moving from `oldPath` to `newPath`: going
    // up keeps the deeper folder visible; going anywhere else drops it.
    static QString nextGhost(const QString &oldPath, const QString &oldGhost, const QString &newPath);
    // The canonical form of `path` if it is a readable folder; otherwise an
    // empty string, with the reason in `error`.
    static QString checkFolder(const QString &path, QString *error);

public slots:
    // Returns false, and says why in the status text, if the path isn't a
    // readable folder.
    bool openPath(const QString &path);
    // NAV-13: goes to the folder `path` is in and picks it out, file or
    // folder.
    bool reveal(const QString &path);
    // NAV-10: why the folder couldn't be read, while the list says so;
    // empty otherwise. retryRead() reads it again.
    QString readError() const;
    // What the list says when it's empty, or nothing when it isn't.
    QString emptyNote() const;
    void retryRead();
    bool goBack(int steps = 1);
    bool goForward(int steps = 1);
    void goUp();
    // The top of the filesystem this folder is on, or / if already there.
    void goRoot();
    void editPath();
    // Starts renaming the highlighted item in place (F2).
    void startRename();

    // SEL-01. Each of these remembers the selection it replaces.
    void selectAll();
    void selectFiles();
    void selectFolders();
    void selectNone();
    void invertSelection();
    // Brings back the selection from before the last select command or
    // file operation in this folder. False if there is none.
    bool reselectPrevious();
    // SEL-09: puts the cursor on a selected item and scrolls to it, leaving
    // the selection alone. Next and Previous count from the cursor and go
    // round at the ends. False if nothing is selected.
    bool goToSelected(SelectedItem which);
    // SEL-02. Returns how many items matched.
    int selectMatching(const SelectPattern &pattern);
    // SEL-04: the file (every one, if several tie) that is the most so; a
    // folder only where there are no files. Returns how many.
    int selectExtreme(Extreme which);
    // SEL-06: adds everything that shares its extension, its type or, for
    // Sorted, what the list is sorted by (the day, for a date; the name
    // without its extension, for the name) with a selected item.
    int selectSimilar(Similar how);

signals:
    void pathChanged(const QString &path);
    void statusChanged();
    void folderLoaded(int itemCount);
    // The label, lock, colour or link changed, so the tab bar should redraw.
    void decorationChanged();
    // The view mode, columns or sort changed.
    void formatChanged();
    // FMT-05: `format` is to be remembered for `path`; empty if it's back
    // to the one saved for it.
    void formatRemembered(const QString &path, const QString &format);
    // A locked tab was asked to go to `path`; the display opens it elsewhere.
    void redirectRequested(const QString &path);
    // The user asked to open `path` in a new tab (middle-click a folder).
    void newTabRequested(const QString &path);
    // Enter, or Open, on several selected items (IDEA-11).
    void openSelectionRequested();
    // Files inside an archive to be taken out and opened (ARC-10).
    void openFromArchiveRequested(const QStringList &paths);
    // NET-14: a share's address was typed; the window connects to it.
    void remoteRequested(const QString &uri);
    // ARC-03: items in this archive folder to be renamed, by name, old to
    // new, all at once. Renaming inside an archive writes it again, so it's
    // done as an operation with a progress window, not here.
    // REN-14: `path` goes into `folder` under a new name.
    void moveAsRequested(const QString &path, const QString &folder, const QString &name);
    void archiveRenameRequested(const QList<QPair<QString, QString>> &names);
    // The cursor or the selection moved, so previewPath() may have changed.
    void previewChanged();
    // Items in `folder` were renamed, each from its old name to its new one
    // (REN-09, for Undo Rename).
    void renamed(const QString &folder, const QList<QPair<QString, QString>> &moves);
    // A right click, or the menu key, at `position` on the screen; on the
    // selected items, or on the folder itself (CUST-15).
    void contextMenuRequested(const QPoint &position, bool onItems);
    // The filter bar's ways of matching are to be the ones to start with.
    void filterDefaultsRequested(const QuickFilter::Mode &mode);
    // VIEW-03: the window opens Column Appearance at this column.
    void columnLooksRequested(int column);
    void graphsRequested(bool on);
    // VIEW-23: a column to copy, by the heading's menu.
    void copyColumnRequested(int column);
    // NAV-05: a location bar button that the window acts on: "other",
    // "swap", "dual" or "close".
    void locationButtonClicked(const QString &id);
    // SEL-12: ? typed first; the window opens Find for this folder.
    void findFilesRequested();

protected:
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    static inline int s_renameAtOnce = 100;
    static inline int s_renameSlowlyMs = 0;
    QStringList performRename(const QList<BatchRename::Item> &items, QStringList *renamed, QList<QPair<QString, QString>> *moves,
                              bool *stopped);
    bool navigate(const QString &path, bool record);
    // True, after asking for the folder to open elsewhere, if a lock keeps
    // this tab where it is.
    // `sent`, if given, is what the other tab is to open instead of `path`.
    bool redirectIfLocked(const QString &path, const QString &sent = {});
    bool goSteps(int steps);
    // Opens the item; or all that's selected, if it's one of those and
    // `alone` is false.
    void activate(const QModelIndex &index, bool alone = false);
    void setError(const QString &message);
    void countItems();
    QString whyNotShowing(int modelRow) const;
    QString nameAt(int proxyRow) const;
    bool isShowing(int modelRow) const;
    bool showContextMenu(QAbstractItemView *view, QContextMenuEvent *event);
    // Find-as-you-type: what matches now, the cursor's place in it.
    void find(const QString &text);
    void updateMatches();
    void goToMatch(int proxyRow);
    void closeFind(bool refocus);
    void clearHighlights();
    void setHighlights(const std::shared_ptr<const FindMatcher> &matcher);
    // IDEA-18: whether pressing the mouse at `pos` in `view` can begin to drag the
    // selection, rather than select by dragging.
    bool dragsFrom(QAbstractItemView *view, const QPoint &pos) const;
    // Power mode, with clicks that add to the selection.
    bool buildsSelection() const;
    void startDrag();
    // Where a name starts and ends in Details: pressing beside it selects.
    QRect nameRect(const QModelIndex &index) const;
    QList<RenameDelegate *> delegates() const;
    // VIEW-07: ticks or unticks the item whose box is at `pos`; false if
    // there's none there.
    bool tickAt(QAbstractItemView *view, const QPoint &pos, bool change);
    // VIEW-20: the tip showing, filled in when what's inside the file has
    // been read.
    void updateTip(int row);
    QPersistentModelIndex m_tipIndex;
    QPoint m_tipAt;
    QString m_tipText;
    // A box was ticked by the press now held.
    bool m_ticked = false;
    void acceptDrops(QAbstractItemView *view);
    FileDropTarget::Place dropPlace(QAbstractItemView *view, const QPoint &pos) const;
    // COPY-20: every place in the tab files can be dropped or dragged over.
    void addDropTarget(FileDropTarget *target);
    QList<FileDropTarget *> m_dropTargets;
    bool m_dropIntoFolders = true;
    // What opens when files are held over the folder at `index`.
    QString springsTo(const QModelIndex &index) const;
    void springTo(FileDropTarget *target, const QPoint &pos);
    void springBack();
    void springStays();
    // Where the tab was, and how it looked there.
    struct SpringView {
        QStringList selected;
        QString current;
        int scroll = 0;
        QStringList expanded;
        QSet<QString> hidden;
        QStringList types;
        QuickFilter filter;
        QString ghost;
    };
    QString m_springFrom;
    SpringView m_springView;
    // Back there, what's still to be put as it was once the list is read.
    std::optional<SpringView> m_springRestore;
    void restoreSpringView();
    bool m_springMoving = false;
    QTimer m_springTimer;
    QList<int> matchingRows(const FindMatcher &matcher, bool *anyStarts) const;
    void applyQuickFilter(const QuickFilter &filter);
    void selectPending();
    void updateButtons();
    void updateIcons();
    void fillHistoryMenu(QToolButton *button, bool back);
    void retranslate();
    void applyMode();
    void showHeaderMenu(const QPoint &pos);
    QString pathAt(const QModelIndex &proxyIndex) const;
    // Selects the rows `wanted` says yes to, as whole rows.
    void setSelection(const std::function<bool(int row, bool selected)> &wanted);
    bool isFolderAt(const QModelIndex &proxyIndex) const;

    FileModel *m_model;
    FileSortProxy *m_proxy;
    QStackedWidget *m_views;
    QTreeView *m_details;
    QListView *m_icons;
    TileDelegate *m_tileDelegate;
    ThumbDelegate *m_thumbDelegate;
    RenameDelegate *m_plainDelegate;
    RenameDelegate *m_detailsDelegate;
    ViewFormat m_format;
    // FMT-02.
    FolderFormats m_folderFormats;
    ViewFormat m_fallbackFormat;
    // Which saved format shows (Entry::key()), or empty.
    QString m_formatKey;
    std::optional<ViewFormat> m_ownFormat;
    // The format the tab came into this folder with.
    ViewFormat m_arrivedFormat;
    // The filters showing came from a saved format, and go with it.
    bool m_formatFilters = false;
    FormatFilter m_formatFilter;
    void useFormatFilter(const FormatFilter &filter);
    QString m_formatColor;
    void useFormatColor(const QString &name);
    // The look with the filters of the format, as remembered (FMT-05).
    ViewFormat formatToKeep() const;
    // How many items those leave out.
    int m_leftOut = 0;
    bool m_applyingFilters = false;
    bool m_formatLocked = false;
    bool m_sideFormatLocked = false;
    // Takes note of which saved format goes with the folder now; returns
    // the format to show if that changed.
    std::optional<ViewFormat> nextFolderFormat(bool arriving);
    // The same, showing it: after the saved formats or a lock changed.
    void updateFolderFormat(bool arriving = false);
    // FMT-05: the format as it was put on, to tell what's changed by hand.
    QString m_knownFormat;
    QTimer *m_rememberTimer = nullptr;
    void noteFormat();
    // FMT-04: what was in the folder when the tab came here, which decides
    // its format; files coming and going later don't change it. Still to be
    // found out while m_contentDue.
    FolderContent m_content;
    bool m_contentDue = false;
    void useContent();
    // The format to go back to once that's known, after a restart.
    std::optional<ViewFormat> m_restoredFormat;
    void showFormatFilters(const ViewFormat &format);
    void dropFormatFilters();
    void lockChanged(bool wasLocked);
    // Closes the filter bar without moving the keyboard from elsewhere.
    void closeFilterBar();
    int textPercent() const;
    // The Name column's width as set (by hand or by the format), which a
    // narrow list may show narrower for now (fitNameColumn); -1 until set.
    int m_nameWidth = -1;
    bool m_fittingName = false;
    // VIEW-26: dragged wider than fits, it isn't shown narrower.
    bool m_wideName = false;
    // VIEW-14: the Location column was put up by Flat View, which takes it
    // down again.
    bool m_autoLocation = false;
    void applyFlat();
    void applyGrouping();
    void applySort();
    // SORT-05: where a drop at `pos`, on `index`, would put items in an order
    // of one's own; `between` false for the middle of a folder, which is it.
    FileDropTarget::Place placeBetween(QAbstractItemView *view, const QModelIndex &index, const QPoint &pos) const;
    // The items as the list shows them now, by name, top-level only.
    QStringList shownOrder() const;
    // Closes every folder open in place when they can't be any more.
    void applyTree();
    // On a folder's arrow in Details: opens or closes it (Alt: every level).
    bool toggleArrowAt(const QPoint &point, Qt::KeyboardModifiers modifiers);
    // The group a heading row stands for; empty for an item.
    QString groupIdAt(const QModelIndex &index) const;
    Breadcrumb *m_breadcrumb;
    QToolButton *m_back;
    QToolButton *m_forward;
    QToolButton *m_up;
    // NAV-05: the buttons after the location bar.
    QToolButton *m_toOtherSide;
    QToolButton *m_swap;
    QToolButton *m_dualButton;
    QToolButton *m_closeTab;
    History m_history;
    QString m_path;
    QString m_ghost;
    bool m_readOnly = false;
    QString m_error;
    quint64 m_errorId = 0;
    bool m_errorLasts = false;
    QString m_selectWhenLoaded;
    int m_itemCount = -1;
    QString m_label;
    Lock m_lock = Lock::None;
    QString m_limit;
    QString m_lockedPath;
    QPointer<FolderTab> m_reuseTarget;
    QString m_home;
    QStringList m_treeBranches;
    bool m_hasTreeBranches = false;
    QString m_color;
    QPointer<FolderTab> m_linked;
    QString m_previousFolder;
    QStringList m_previousSelection;
    QStringList m_pendingSelection;
    class QFrame *m_readError = nullptr;
    class QLabel *m_readErrorText = nullptr;
    void showReadError(const QString &message);
    void placeReadError();
    // Over an empty list, saying why it's empty and what can be done.
    class QLabel *m_emptyNote = nullptr;
    QString m_emptyNoteText;
    void updateEmptyNote();
    void placeEmptyNote();
    // When the columns are wider than the list, the Name column gives way
    // (down to about 12 characters) so the others stay in view; it takes
    // back its set width when there's room again.
    void fitNameColumn();
    // The widest Name can be with the other columns in view.
    int roomForName() const;
    class QFrame *m_banner = nullptr;
    class QLabel *m_bannerText = nullptr;
    class QPushButton *m_bannerButton = nullptr;
    enum class BannerAction { ShowAll, FiltersOn, FlatOff };
    BannerAction m_bannerAction = BannerAction::ShowAll;
    void updateBanner();
    bool m_renamePending = false;
    bool m_openPending = false;
    // FCMD-02: the new item whose name is being typed, to open once it's
    // confirmed; and, in an archive, the name to open once the list has it.
    QString m_openAfterRename;
    QString m_openWhenListed;
    // REN-12: the item pressed while it was the only one selected, and
    // the timer that renames it unless a double-click comes first.
    QPersistentModelIndex m_clickedSelected;
    QPersistentModelIndex m_singleClicked;
    QPoint m_singleClickAt;
    class ListMouse *m_mouse = nullptr;
    class QTimer *m_clickRename = nullptr;
    int m_hidden = 0;
    int m_filteredOut = 0;
    FindBar *m_findBar;
    FilterBar *m_filterBar;
    FindOptions m_findOptions;
    FilterBehaviour m_filterBehaviour;
    std::shared_ptr<const FindMatcher> m_find;
    // The rows that match, in order.
    QList<int> m_matches;
    // Where the cursor was when the find bar opened.
    int m_findFrom = -1;
    bool m_highlighting = false;
    QTimer m_matchTimer;
    FileHandler m_fileHandler;
    bool m_inArchive = false;
    // In an archive that can't be changed (a rar, say), as the status says.
    bool m_archiveFixed = false;
    // ARC-11: the archive this tab is in, held so its password is kept,
    // and the one whose password has been asked for on this visit.
    QString m_heldArchive;
    QString m_askedArchive;
    void askForPassword();
};
