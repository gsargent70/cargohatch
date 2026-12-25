#pragma once

#include <QMainWindow>

#include <functional>

#include "applications.h"
#include <QPointer>

#include "favoritesbar.h"
#include "drives.h"
#include "devices.h"
#include "filedisplay.h"
#include "filedrag.h"
#include "fileops.h"
#include "imageconvert.h"
#include "history.h"
#include "listerstate.h"
#include "operationrunner.h"
#include "quickgo.h"
#include "taboptions.h"
#include "filetags.h"
#include "labels.h"

class DriveEjector;
class FolderPicker;
class FolderTab;
class FolderTree;
class ViewerPane;
class UtilityPanel;
class FindPanel;
class DuplicatesPanel;
class SyncPanel;
class LogPanel;
class TagsPanel;
class JobsBar;
class QuickShow;
class ImageViewer;
class SoundPlayer;
class ListerManager;
class ShortcutsDialog;
class GuideWindow;
class HelpSearch;
class OperationRunner;
class QAction;
class QActionGroup;
class QLabel;
class QSettings;
class PreferencesDialog;
class QSplitter;
class TabSwitcher;

// A Lister: one window holding one or two file displays (LST-02), with one
// side the source and the other the destination (LST-03).
namespace ImageConvert {
struct Options;
}

class MainWindow : public QMainWindow, private FavoriteMenus::Receiver, public FileDrag::Receiver {
    Q_OBJECT

public:
    // Where Extract puts things (ARC-04, ARC-13).
    enum class ExtractTo { Here, NewFolder, OtherSide, Chosen };
    // ARC-05: starts an email with these files attached; false if it
    // couldn't, with `error` saying why. Replaceable for tests.
    using Mailer = std::function<bool(const QStringList &files, QString *error)>;
    static void setMailer(Mailer mailer);

    enum class Layout { SideBySide, Stacked };
    // LST-27: the parts of the window the keyboard can be put in.
    enum class Part { LeftFiles, RightFiles, Tree, Location, Viewer };
    // SEL-05: how the items here are chosen against the other side's.
    enum class Against { Missing, Shared, Newer };

    // A window set up from `state`. `settings` holds the options; `manager`,
    // when there is one, knows about the other windows.
    explicit MainWindow(const ListerState &state, QSettings *settings = nullptr, ListerManager *manager = nullptr,
                        QWidget *parent = nullptr);
    // The window remembered in `settings`, showing `startPath`. On close it
    // remembers itself there again.
    explicit MainWindow(const QString &startPath, QSettings *settings = nullptr, QWidget *parent = nullptr);
    ~MainWindow() override;

    // Side 0 is the left (or top) display, side 1 the right (or bottom).
    FileDisplay *display(int side) const { return m_displays[side]; }
    // The display the user last clicked or focused.
    int activeSide() const { return m_active; }
    FolderTab *activeTab() const;

    int sourceSide() const { return m_source; }
    // -1 in a single display, which has no destination.
    int destinationSide() const { return m_destination; }
    FolderTab *sourceTab() const;
    // In a single display, the active tab of the window paired with this one
    // as its destination, if any (LST-04).
    FolderTab *destinationTab() const;
    // The tab on "the other side": the other display, or in a single display
    // the paired window. Null if there is none.
    FolderTab *partnerTab() const;

    // This window's folders, tabs and layout, to remember or reopen.
    ListerState state() const;
    // FMT-05: changes to formats made a moment ago, before the window goes.
    void rememberFormats();
    // How much of the split the first display has, from 0 to 1.
    double splitRatio() const;
    bool isClosing() const { return m_closing; }

    bool isDual() const { return m_dual; }
    Layout layout() const { return m_layout; }

    // Which side is the source and which the destination: the active side is
    // the source, unless one side is locked into a role.
    static void assignRoles(bool dual, int active, int lockedSide, FileDisplay::Role lockedRole,
                            int *source, int *destination);

    const TabOptions &tabOptions() const { return m_options; }

    // A closed tab, kept so it can be reopened (TAB-12).
    struct ClosedTab {
        int side;
        int index;
        ListerState::Tab tab;
    };
    // Most recently closed first.
    const QList<ClosedTab> &closedTabs() const { return m_closedTabs; }
    static constexpr int kMaxClosedTabs = 25;
    // Opening more items than this at once asks first.
    static constexpr int kOpenWithoutAsking = 10;

    // Every tab on a showing side, most recently used first: the order of
    // the tab switcher.
    QList<FolderTab *> tabsByRecentUse() const;
    TabSwitcher *tabSwitcher() const { return m_switcher; }
    // NAV-11: Quick Go (Ctrl+G), listing the open tabs, aliases, favourites
    // and frequent and recent folders to jump to.
    QuickGo *quickGo();
    QuickGo *quickGoPopup() const { return m_quickGo; }
    // What Quick Go offers, in the order shown before anything is typed.
    QList<QuickGo::Place> quickGoPlaces() const;

public slots:
    void setDual(bool dual);
    void setLayout(Layout layout);
    void activateSide(int side);
    // Locks the active side as the source or destination; Role::None unlocks.
    void lockActiveSide(FileDisplay::Role role);
    void moveTabToOtherSide(int fromSide, int index);
    // TAB-14: the tab at `index` on `side` and every tab after it move to
    // the other side, turning on the dual display, or to a new window.
    // The tabs before it stay, so the first tab can't be split from.
    void splitTabs(int side, int index, bool newWindow);
    // TAB-20: tabs showing a folder in or under any of `mountPoints`, which
    // have gone, close; a side's last tab goes home instead.
    // Returns how many tabs it closed or sent home.
    int closeTabsOn(const QStringList &mountPoints);
    void sayDrivesGone(const QStringList &mountPoints, const QStringList &names);
    // Changes the tab options of every window.
    void setTabOptions(const TabOptions &options);
    // Applies them to this window only; the manager calls this.
    void applyTabOptions(const TabOptions &options);
    // The role this single-display window plays among the windows; set by
    // the manager.
    void setWindowRole(FileDisplay::Role role, bool locked);
    void setSplitRatio(double first);
    // Swaps the folders of this side and its partner (LST-06).
    void swapFolders();
    // Shows this folder on the other side, turning on the dual display if
    // there is no other side yet.
    void showFolderOnOtherSide();
    // Opens the highlighted folder on the other side.
    void openInOtherSide();
    // Opens the highlighted folder in a new tab on this side.
    void openInNewTab();
    // Links the tab at `index` on `side` with the other side's current tab,
    // or unlinks it if it is linked (TAB-09).
    void toggleLink(int side, int index);
    // This window's tabs, as a tab group (TAB-13).
    ListerState tabGroup() const;
    // Opens a tab group's tabs, replacing this window's unlocked tabs or
    // adding to them.
    void openTabGroup(const ListerState &group, bool replace);
    // Reopens closedTabs()[i] where it was, and returns it.
    FolderTab *reopenClosedTab(int i = 0);
    // Opens the Ctrl+Tab switcher one step forward (1) or back (-1).
    void openTabSwitcher(int step);
    void saveSettings();

    // COPY-01: copies or moves the source side's selection to `folder`, or
    // to the destination side if `folder` is empty. Null, with the reason
    // in the status bar, if there's nothing to do.
    // With `from`, that tab's selection instead, to the side it isn't on.
    OperationRunner *copySelection(bool move, const QString &folder = {}, FolderTab *from = nullptr);
    // Asks for a folder, then copies or moves there.
    // COPY-11: links to the selected items on the other side, or in
    // `folder`; Links To… asks for the folder.
    OperationRunner *linkSelection(FileOperation::LinkType type, const QString &folder = {});
    void linkSelectionTo();
    void copySelectionTo(bool move, FolderTab *from = nullptr);
    // COPY-13: moves them if they're all on the drive they go to, as
    // dropping them there would, and otherwise copies them.
    OperationRunner *moveOrCopySelection();
    // COPY-19: moves the active tab's selection into `name`, made in its
    // folder if it isn't there. Without one, asks for it.
    OperationRunner *moveIntoFolder(const QString &name);
    OperationRunner *moveIntoNewFolder();
    OperationRunner *moveIntoDatedFolder();
    // COPY-04: copies what's new or newer (UpdateCopyDialog asks) from the
    // selection, or the whole folder if nothing is selected, keeping the
    // sub-folders. Without another side it asks where to as well.
    OperationRunner *updateCopy();
    // FILT-07, COPY-12: the same for the files a filter picks out of the
    // selection, or of the whole folder if nothing is selected; it asks for
    // the filter, and shows what it found first. Without another side it
    // asks where to as well.
    OperationRunner *copyFiltered(bool move, const QString &folder = {}, FolderTab *from = nullptr);
    // DEL-07.
    OperationRunner *deleteFiltered(bool reverse);
    // FILT-07: F5, F6 and Delete ask for a filter each time, in this window
    // while it's open.
    bool filtersCopies() const { return m_filterCopies; }
    bool filtersDeletes() const { return m_filterDeletes; }
    void setFiltersCopies(bool on);
    void setFiltersDeletes(bool on);
    // Copies the selection into its own folder under new names.
    // `dated` puts the date and time in them (COPY-19).
    OperationRunner *duplicateSelection(bool dated = false);
    // DEL-01: to the trash, or for good after asking. `reverse` is Shift
    // held, which swaps the two.
    OperationRunner *deleteSelection(bool reverse);
    // CLIP-01: puts the selection on the clipboard, to copy or to move.
    void copyToClipboard(bool cut);
    // Copies or moves the clipboard's files into the active folder, or into
    // `folder`. Null, with the reason in the status bar, if there are none.
    OperationRunner *pasteFiles(const QString &folder = {});
    // IDEA-18.
    QString dropBehaviour() const override { return m_options.dropAction; }
    void describeDrop(const QString &text) override;
    void receiveDrop(const FileDrag::Drop &drop) override;
    OperationRunner *performDrop(const FileDrag::Drop &drop);
    // COPY-12, COPY-28: the folder Flat View shows in `tab`, whose items
    // from sub-folders may keep them where they go; empty when it isn't flat.
    static QString flatRoot(const FolderTab *tab);
    // Decides where `paths` from sub-folders of `root` go in `target`, by
    // Preferences or by asking: each into its own sub-folder there (filling
    // `targets`, and leaving out what a folder copied along brings anyway),
    // or all into `target`. False if the user would rather not.
    bool placeFlatItems(const QString &root, bool move, const QString &target, QStringList *paths,
                        QStringList *targets);
    // What to do with `drop`, as a menu that deletes itself once closed.
    QMenu *dropMenu(const FileDrag::Drop &drop);
    OperationRunner *pasteLinks(FileOperation::LinkType type);
    // CLIP-03: the selection's names as text, or the folder's if nothing is
    // selected.
    void copyNames(const QString &format);
    void copyNamesAs();
    // VIEW-23: the list as a table, or just the column `only`.
    void copyColumns(FolderTab *tab, bool csv, int only = -1);
    // VIEW-05: after midnight, writes dates named Today again.
    void checkDay(const QDate &today);
    // VIEW-03, VIEW-12, VIEW-20.
    void editColumnLooks(int column = -1, QWidget *parent = nullptr);
    // FTYP-05: opens at the row for `kind`, if one is given.
    void editFileIcons(const QString &kind = {}, QWidget *parent = nullptr);
    void editDetailFields(bool tiles, QWidget *parent = nullptr);
    // IDEA-11: opens `tab`'s selected items: files in their applications,
    // folders in new tabs after it. Asks first if there are many.
    void openSelection(FolderTab *tab);
    // ARC-10: takes files out of an archive into a private folder and opens
    // them in their applications. They're read-only there, as changes
    // wouldn't go back into the archive.
    // Takes the files out of the archive and opens them, in app if given.
    OperationRunner *openFromArchive(FolderTab *tab, const QStringList &paths, const Applications::App &app = {});
    // ARC-04: extracts the selected archives, or the selected items inside
    // one, into the folder the archive is in, into a new folder there named
    // after the archive, into the other side's folder, or into a folder
    // chosen in a window (ARC-13), or `folder` without asking.
    OperationRunner *extractSelection(ExtractTo where, const QString &folder = {});
    // ARC-05: zips the selection into a private folder and starts an email
    // with the zip attached.
    OperationRunner *archiveAndEmail();
    // COPY-17: starts an email with the selected files attached as they
    // are; false, saying why, when nothing can be sent.
    bool emailSelection();
    // FCMD-13: opens a Properties window for `paths`, or for the selection
    // (the folder itself if nothing is selected).
    class PropertiesDialog *showProperties(QStringList paths = {});
    // FCMD-19: opens the selected files in `app`; false, saying why, if it
    // couldn't be started.
    bool openWith(const Applications::App &app, const QStringList &files);
    // FCMD-19: asks which application to open the selected files with;
    // `dialogReady`, for tests, can answer the window.
    bool chooseApplication(const std::function<void(class OpenWithDialog *)> &dialogReady = {});
    // NAV-13: goes to where the selected link points, and picks out what
    // it points to. False, saying why, if it can't.
    bool goToLinkTarget();
    // DEL-05, DEL-06: the Trash window, to put items back or delete them
    // for good; `empty` also asks to empty it.
    class TrashDialog *showTrash(bool empty = false);
    // FCMD-09: opens the Checksums window for the selected files; null,
    // saying why, if there are none.
    class ChecksumDialog *showChecksums();
    // FCMD-18: how many files of each type there are in what's selected, or
    // in the folder shown when nothing is.
    class TypeSummaryDialog *showTypeSummary();
    // FCMD-14: saves, copies or prints the list as it shows.
    class ListingDialog *showListing();
    // FCMD-10: adds up the selected folders, or every folder in the list
    // when no folder is selected.
    void addUpFolders();
    // ARC-06: shows the comment of the zip `zip` in a window to edit, or
    // sets it to `text` without asking. False if it couldn't be changed.
    bool editZipComment(const QString &zip, const QString *text = nullptr);
    // For tests: the removal from an archive started by the last paste of
    // items cut from one (ARC-17).
    OperationRunner *lastArchiveRemoval() const;
    // ARC-15: the files opened from archives, which go back in when saved.
    // One for the whole program, as an editor can outlast the window.
    static class Checkouts *checkouts();
    // ARC-18: true if CargoHatch may quit, having warned, when files opened
    // from archives may still be open, that later saves won't go back.
    bool mayQuit();
    // ARC-03: renames items, by name, in the archive folder `tab` shows.
    OperationRunner *renameInArchive(FolderTab *tab, const QList<QPair<QString, QString>> &names);
    // ARC-02: makes an archive of the selection in its folder, with the
    // choices from the Create Archive window, or `chosen` without asking.
    OperationRunner *createArchive(const ArchiveOptions *chosen = nullptr);
    // FCMD-11: makes the pictures selected into other kinds or sizes, asking
    // how unless `chosen` says; in `destination`, or beside each.
    OperationRunner *convertPictures(const ImageConvert::Options *chosen = nullptr, const QString &destination = {});
    // FCMD-01.
    // FCMD-01; in `base`, or the active tab's folder (TREE-10).
    void createFolder(const QString &base = {});
    // TREE-10: renames the folder at `path`, asking for the new name, or
    // to `newName` without asking. False, saying why, if it couldn't.
    bool renameFolder(const QString &path, const QString *newName = nullptr);
    // TREE-10: deletes `paths`, to the trash unless `reverse` turns the
    // setting around, as Delete and Shift+Delete do for the selection.
    // `planned`: what goes was worked out already, as by Synchronise, so
    // the choice about folders that aren't empty (DEL-03) isn't for it.
    OperationRunner *deletePaths(const QStringList &paths, bool reverse, FolderTab *tab = nullptr, bool planned = false);
    // Tabs in a folder that has been renamed follow it.
    void followRename(const QString &oldPath, const QString &newPath);
    // FCMD-02: makes a new file here, empty or a copy of `templateFile`,
    // with a name that isn't taken, and starts renaming it. False, saying
    // why, if it couldn't be made.
    bool newFile(const QString &templateFile = {});
    // CLIP-02: the clipboard's text or picture as a file in this folder, or
    // `into`: as "txt", "png", "jpg", "webp" or "bmp", or what suits it.
    bool pasteAsFile(const QString &format = {}, const QString &into = {});
    // CLIP-04: the selected file's picture, or the text of those selected,
    // on the clipboard.
    void copyContents();
    // FCMD-02: the user's templates folder, from the desktop's user-dirs
    // file, or ~/Templates.
    static QString templatesFolder();
    // REN-03..REN-10: Rename Several, for the selected names.
    void renameSeveral();
    // FCMD-15: undoes the last file operation of this run that can be
    // undone (copies, moves, renames, the trash, new folders and files),
    // or redoes the last undone; false, saying why, if there's none or one
    // is under way. The work happens away from the window; turned() follows.
    bool undo();
    bool redo();
    // Whether an undo or redo is under way, in any window.
    static bool isTurning();
    // IDEA-10: a terminal in `folder`, or in the active tab's folder.
    void openTerminal(const QString &folder = {});
    // LST-08: the folder tree, one for the window or one for each side.
    bool isTreeShown() const { return m_treeShown; }
    // TREE-07: the window's trees stop following the file list.
    void setTreeLocked(bool locked);
    bool isTreeLocked() const { return m_treeLocked; }
    void setTreeShown(bool shown);
    // The window's tree, or a side's (0 or 1).
    FolderTree *windowTree() const { return m_trees[2]; }
    FolderTree *sideTree(int side) const { return m_trees[side]; }
    // LST-16: the layout the window came from or was saved in, shown in
    // its title.
    QString layoutName() const { return m_layoutName; }
    void setLayoutName(const QString &name);
    // LST-12: shows the window's status bar or the sides' lines, as the
    // options say.
    void updateStatusBars();
    // The window's title, for the folder in `source`, as the options say.
    QString windowTitleFor(const FolderTab *source) const;
    // LST-05: View → Dual Display turning it on: the other side shows what
    // the options say, and may become the source.
    void turnOnDual();
    // LST-24: while on, both sides move in step: going into a folder on
    // one side goes into the folder of the same name on the other, and so
    // on. Turning it on turns on the dual display.
    bool isNavigationLocked() const { return m_navLock; }
    void setNavigationLock(bool on);
    // Whether the lock couldn't follow the last move, because the other
    // side has no matching folder.
    bool isOutOfStep() const { return m_lockOutOfStep; }
    // Where the other side goes when the side whose folders are worked out
    // from `movedBase` goes to `to`. The bases are the folders the two sides
    // were in when the lock went on; going above one moves both up.
    static QString lockedPath(QString *movedBase, QString *otherBase, const QString &to);
    // LST-25: shows the folder paired with the active one on the other side,
    // turning on the dual display; false, saying why, if there is none.
    bool showPairedFolder();
    // Asks to pair the active folder with the other side's.
    void pairWithOtherSide();
    void editFolderPairs();
    // Puts the keyboard in the tree, showing it if need be.
    void focusTree();
    // Ctrl+F6 (or Tab, when it moves through the window) visits the parts
    // in the order of focusParts().
    bool focusPart(Part part);
    // The trees, file lists and viewer pane showing now, in order.
    QList<QWidget *> focusParts() const;
    // Moves the keyboard to the next part showing, or the one before.
    void cycleFocus(int step);
    void editTreeOptions();
    // LST-09: the viewer pane, beside the files or below them.
    bool isViewerShown() const { return m_viewerShown; }
    // LST-18: how the window is arranged now, and arranging it as a style
    // says. The folders and tabs stay.
    WindowStyle windowStyle() const;
    void applyStyle(const WindowStyle &style);
    void setViewerShown(bool shown);
    bool isViewerBelow() const { return m_viewerBelow; }
    void setViewerBelow(bool below);
    ViewerPane *viewerPane() const { return m_viewer; }
    // VWR-05: shows the item under the active tab's cursor big, in a popup;
    // false if there's nothing to show. `byKey` when Space opened it.
    bool quickShow(bool byKey = false);
    QuickShow *quickShowPopup() const { return m_quickShow; }
    // VWR-02: shows `path` (or the item under the cursor) in the image
    // viewer, with the selected pictures to step through when several are
    // selected, otherwise all the list's.
    bool viewPictures(FolderTab *tab = nullptr, const QString &path = {});
    ImageViewer *imageViewer() const;
    // FCMD-17: plays the sounds selected, or all in the list from the one
    // under the cursor (or `chosen`) on.
    bool playSounds(FolderTab *tab = nullptr, const QString &chosen = {});
    SoundPlayer *soundPlayer() const { return m_soundPlayer; }
    // VWR-17: the same pictures as a slideshow, from the one under the
    // cursor.
    bool showSlides();
    // FAV-01: asks for a name and branch, then adds `path` (or the current
    // folder); `onBar` adds it to the bar without asking.
    void addFavorite(const QString &path = {}, bool onBar = false);
    // `over` is the window the dialog opens over, if not this one.
    void editFavorites(QWidget *over = nullptr);
    FavoritesBar *favoritesBar() const { return m_favoritesBar; }
    QMenu *favoritesMenu() const { return m_favoritesMenu; }
    // How long an error stays in the status bar if the user does nothing.
    void setErrorTimeout(int ms);
    // NAV-07.
    void addAlias();
    void editAliases();
    // CFG-16.
    void showAbout();
    // CFG-09: Help → Check for Updates, in the AppImage.
    void showUpdates();
    // CUST-17: every key, gathered from the menus.
    void showShortcuts();
    // CFG-17: the user guide, beside the window; CFG-26: at `heading`, if
    // given.
    GuideWindow *showGuide(const QString &heading = {});
    // CFG-26: Shift+F1, the guide at the part about where the keyboard is
    // (the focus, or `widget`). In a window that blocks the others, such as
    // a question, the guide opens over it.
    GuideWindow *helpHere(QWidget *widget = nullptr);
    // CFG-26: Help → Search Help, for commands and parts of the guide.
    HelpSearch *searchHelp();
    HelpSearch *helpSearchPopup() const { return m_helpSearch; }
    // LST-11: the panel along the bottom, for Find and the like.
    bool isUtilityShown() const { return m_utilityShown; }
    void setUtilityShown(bool shown);
    UtilityPanel *utilityPanel() const { return m_utility; }
    // FIND-01: the panel's Find page, set to look in the active folder,
    // with the keyboard in the name.
    FindPanel *findFiles();
    FindPanel *findPanel() const { return m_findPanel; }
    // FIND-07: the panel's Duplicates page, set to look in this side's
    // folder and the other side's.
    DuplicatesPanel *findDuplicates();
    DuplicatesPanel *duplicatesPanel() const { return m_duplicatesPanel; }
    // FIND-09: the panel's Synchronise page, set to the left and right
    // sides' folders.
    SyncPanel *synchroniseFolders();
    SyncPanel *syncPanel() const { return m_syncPanel; }
    // FCMD-16: the panel's Log page.
    LogPanel *showLog();
    // LST-10.
    TagsPanel *showTags();
    TagsPanel *tagsPanel() const { return m_tagsPanel; }
    // NET-14: mounts the share at `uri` through gio, asking for a login
    // if need be, and opens it in `tab` (the active one if not given).
    void connectToServer(const QString &uri, FolderTab *tab = nullptr);
    // File → Connect to Server…: asks for the address first.
    void askToConnect();
    // For tests: answers gio's questions instead of the login window.
    void setPromptAnswerer(Devices::Answerer answerer) { m_answerer = std::move(answerer); }
    // LST-13.
    JobsBar *jobsBar() const { return m_jobsBar; }
    // For tests: the copy started by the last Synchronise.
    OperationRunner *lastSync() const;
    // SEL-05: selects the items here whose names the other side's folder
    // has too, hasn't, or has an older file of; false, saying why, if
    // there's no other side or nothing to select.
    bool selectAgainstOtherSide(Against against);
    // COLL-01, COPY-16: adds `paths` (or the selection) to the collection
    // folder `folder`, saying so; false, saying why, if nothing was added.
    bool addToCollection(const QString &folder, QStringList paths = {});
    // Makes a collection called `name`, asking for the name if not given;
    // its folder, or empty if none was made.
    QString newCollection(const QString *name = nullptr);
    // Takes `paths` out of their collections, asking first about whole
    // collections; the files stay where they are.
    bool removeFromCollections(const QStringList &paths);
    // Opens a collection (or the collections) in a new tab on this side.
    FolderTab *openCollection(const QString &folder);
    // FIND-04: the items found, in the Find Results collection, in a new tab.
    FolderTab *showFoundInTab(const QStringList &paths);
    // CFG-01: the preferences window, opened at `page` if given.
    void showPreferences(const QString &page = {});
    // LST-05: asks for the folder a new side opens in, from Preferences.
    void chooseDualFolder();
    // NAV-16: makes CargoHatch the desktop's file manager, from Preferences.
    void makeDefaultFileManager();
    // FAV-04: forgetting what's been done. The folders visited (recent and
    // frequent), the closed tabs and windows, every tab's back and forward
    // history, and the patterns and names typed before.
    void clearFoldersVisited();
    void clearClosed();
    void clearBackAndForward();
    void clearTyped();
    PreferencesDialog *preferences() const;
    // The right-click menu for the selection in the active tab, or for its
    // folder (CUST-15). It deletes itself once closed.
    QMenu *contextMenu(bool onItems);
    // ARC-05: the right-click menu's Archive submenu, for `paths` in `tab`.
    void addArchiveMenu(QMenu *menu, FolderTab *tab, const QStringList &paths);
    // The Create Archive choices from last time.
    ArchiveOptions lastArchiveOptions() const;
    // FILT-03.
    // `over` is the window the dialog opens over, if not this one.
    void editGlobalFilters(QWidget *over = nullptr);
    // TAB-03, shown in this window as the choices change.
    // `over` is the window the dialog opens over, if not this one.
    void editTabSizes(QWidget *over = nullptr);
    // TAB-22.
    void editLabels(QWidget *over = nullptr);
    // FCMD-05: puts a label on every selected item, or takes it off when they
    // all have it already; an empty one takes every label off.
    void toggleLabel(const QString &name);
    // FCMD-04: asks for one, for the items selected when it's asked.
    void editComment();
    void setComment(const QString &comment);
    void setComment(const QStringList &paths, const QString &comment);
    void editTabColors(QWidget *over = nullptr);
    // VWR-12.
    // `over` is the window the dialog opens over, if not this one.
    void editViewerExclusions(QWidget *over = nullptr);
    // VWR-08.
    // `over` is the window the dialog opens over, if not this one.
    // FCMD-07: the selected file in parts of `partBytes`, or as asked.
    OperationRunner *splitFile(qint64 partBytes = 0);
    // FCMD-08: the files selected put together, or, with one part selected,
    // all of them; as `name`, in this order, or as asked.
    OperationRunner *joinFiles(const QString &name = {});
    void editImageConverters(QWidget *over = nullptr);
    // SEL-10: selects the empty folders in the active list, and nothing
    // else; false, saying so, if there are none.
    bool selectEmptyFolders();
    // Asks for a pattern and selects by it (SEL-02).
    void selectMatching();
    // SEL-03: asks for a filter and what to do with what it matches.
    void selectByFilter();
    // SEL-08: the selected names, kept under a name, and selected again
    // where they're found, in this folder or any other. Both say so and
    // are false when there's nothing to keep or to select.
    QStringList savedSelections() const;
    bool saveSelection(const QString &name);
    bool restoreSelection(const QString &name);
    void removeSelection(const QString &name);
    // Used by "Browse…" when asking for a folder; the desktop portal if unset.
    void setFolderPicker(FolderPicker *picker) { m_picker = picker; }
    // NAV-15: ejects the drive `path` is on, if it can be ejected.
    void ejectDrive(const QString &path);
    // Ejects the drive mounted at `mountPoint` from `device`, called `name`.
    void ejectMount(const QString &mountPoint, const QString &device, const QString &name);
    // Used for ejecting; udisks if unset.
    void setDriveEjector(DriveEjector *ejector) { m_ejector = ejector; }
    // Where to look for editors' swap files before ejecting (NAV-19), for
    // tests; the usual places if unset.
    void setSwapFolders(const QStringList &folders) { m_editorSwapFolders = folders; }

protected:
    void closeEvent(QCloseEvent *event) override;
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void createActions();
    void applyState(const ListerState &state);
    FolderTab *otherSideTab();
    void fillClosedWindowsMenu();
    void fillTabGroupMenus();
    void fillColumnsMenu();
    void fillThumbnailsMenu();
    // How pictures go into their squares, with what the menu and the
    // preferences call it (VIEW-09).
    static const QList<QPair<ListLook::Fit, QString>> &thumbnailFits();
    void fillSortMenu();
    void fillFlatMenu();
    void fillFormatMenu();
    // FMT-02: keeps the active tab's format for its folder.
    void saveFolderFormat(bool subfolders);
    void changeFolderFormats(const std::function<void(FolderFormats &)> &change);
    // FMT-03: keeps it for folders that fit a pattern.
    void savePatternFormat();
    // FMT-04: keeps it for folders with mostly one kind of file.
    void saveContentFormat();
    // FMT-07.
    void copyFormat();
    // FILT-02.
    void editFormatFilter();
    // LST-18.
    void fillStyleMenu();
    void changeStyles(const QList<WindowStyle> &styles);
    void pasteFormat();
    void editFolderFormats();
    // VIEW-16, FMT-01: a step up (1) or down (-1), or back to normal (0),
    // for the active tab if it has a text size of its own, or else everywhere.
    void stepTextSize(int step);
    void updateTextActions();
    void fillGroupMenu();
    void fillLayoutMenus();
    void saveTabGroupAs();
    void saveLayoutAs();
    // Restores `state`'s tabs after those already on each side, linking
    // the pairs it records.
    void addStateTabs(const ListerState &state);
    // Asks for a name to save under, confirming before replacing one.
    QString askName(const QString &title, const QString &label, const QStringList &taken);
    int sideOf(const QWidget *widget) const;
    OperationRunner *startOperation(FileOperation *operation, FolderTab *source);
    // Starts `operation`, which puts items into `tab`'s folder, and selects
    // them there afterwards.
    // Makes a file with a free name: a copy of `templateFile`, or `contents`.
    bool makeFile(const QString &called, const QString &templateFile, const QByteArray &contents, const QString &into);
    OperationRunner *startPaste(FileOperation *operation, FolderTab *tab);
    // Selects what `runner` makes in `tab`'s folder, unless the user has
    // selected something else meanwhile.
    void fillNewFileMenu();
    void selectCreated(OperationRunner *runner, FolderTab *tab, bool rename = false, bool openAfterNaming = false);
    // Asks, if the options say to, before the trash or a permanent delete.
    bool confirmRemoval(const QStringList &paths, bool permanently);
    // Shows `message` in the status bar for a few seconds.
    void showBriefly(const QString &message);
    void closeLastTab(int side);
    void noteActiveTab();
    void fillClosedTabsMenu();
    void updateOptionActions();
    void nameDeleteActions();
    void updateRoles();
    void updateChrome();
    // Whether F5, F6, Copy To and Move To can act, and where from, when it
    // isn't the side or window in use.
    void updateTransferActions();
    void retranslate();

    QSettings *m_settings;
    ListerManager *m_manager;
    // The viewer pane beside or below everything else.
    QSplitter *m_viewSplit;
    ViewerPane *m_viewer;
    bool m_viewerShown = false;
    QString m_layoutName;
    bool m_viewerBelow = false;
    // Its width or height when last shown; 0 for the default.
    int m_viewerSize = 0;
    void placeViewer();
    // Shows what the active tab has under its cursor, unless locked.
    void updatePreview();
    QAction *m_showViewer, *m_viewerBeside, *m_viewerBelowAction, *m_viewerSwitch, *m_viewerLock;
    QMenu *m_viewerLayoutMenu;
    QuickShow *m_quickShow;
    QAction *m_quickShowAction;
    QAction *m_viewPicture;
    QAction *m_slideshow, *m_playSounds;
    SoundPlayer *m_soundPlayer = nullptr;
    void applyViewerOptions();
    // VWR-03: the list's cursor goes to what the image viewer shows, and
    // the other way about.
    void followViewer(const QString &path);
    void followList();
    // The tab its pictures came from, and the item last followed there.
    QPointer<FolderTab> m_viewedTab;
    QString m_followed;
    // VWR-04: what's marked in the image viewer.
    void collectMarked(const QString &folder);
    void selectMarked();
    void savePicture(const QString &path, const ImageConvert::Options &options, const QString &target);
    QPointer<ImageViewer> m_imageViewer;
    void updateQuickShowText();
    // The window's tree beside everything else.
    QSplitter *m_outer;
    // The two sides, and each side's tree beside its display.
    QSplitter *m_splitter;
    QSplitter *m_panels[2];
    FileDisplay *m_displays[2];
    QLabel *m_status;
    // The error in the status bar, and the time until it goes by itself.
    QTimer *m_errorTimer;
    quint64 m_shownError = 0;
    bool m_dual = false;
    Layout m_layout = Layout::SideBySide;
    int m_active = 0;
    int m_lockedSide = -1;
    FileDisplay::Role m_lockedRole = FileDisplay::Role::None;
    int m_source = 0;
    int m_destination = -1;
    TabOptions m_options;
    // The icons the lists were last drawn with (FTYP-05).
    QList<FileIcons::Rule> m_fileIcons;
    FileDisplay::Role m_windowRole = FileDisplay::Role::None;
    bool m_windowLocked = false;
    bool m_closing = false;
    QByteArray m_splitterState;
    QList<ClosedTab> m_closedTabs;
    QAction *m_undo = nullptr, *m_redo = nullptr;
    void updateUndo();
    bool turn(bool undoing);
    // The utility panel at its remembered height (LST-11).
    void placeUtility();
    QList<QPointer<FolderTab>> m_recentTabs;
    QList<QPointer<FolderTab>> m_switcherTabs;
    TabSwitcher *m_switcher;
    QuickGo *m_quickGo = nullptr;
    HelpSearch *m_helpSearch = nullptr;

    FolderPicker *m_picker = nullptr;
    DriveEjector *m_ejector = nullptr;
    QStringList m_editorSwapFolders;
    // Asks whether to eject although `work` may be open; true to go on.
    bool confirmEject(const QString &mountPoint, const QString &name, const QList<Drives::OpenWork> &work);
    void ejectNow(const QString &mountPoint, const QString &device, const QString &name);
    QAction *m_ejectDrive;
    // Which drive Go > Eject This Drive would eject, worked out once per
    // folder rather than on every update.
    QString m_ejectCheckedFor, m_ejectMount;
    // Where the gio devices and shares mounted now are, to see which go.
    QStringList m_devicePaths;
    // Drives being ejected from here, whose going is no surprise.
    QSet<QString> m_ejecting;
    QHash<QString, QString> m_deviceNames; // gvfs folder -> its name
    bool m_utilityPlaced = false;
    QMenu *m_editMenu, *m_whenExistsMenu, *m_pasteLinkMenu, *m_copyNamesMenu;
    QAction *m_createFolder, *m_cut, *m_copy, *m_paste, *m_pasteSymlink, *m_pasteRelative, *m_pasteHardlink;
    QList<QAction *> m_copyNameActions;
    QAction *m_copyNamesAs, *m_showHidden;
    void openFavorite(const Favorite &favorite, bool newTab, bool otherSide) override;
    void openAll(const QList<Favorite> &favorites) override;
    void fillFavoritesMenu();
    void showFavoriteMenu(int index, const QPoint &position);
    FavoritesBar *m_favoritesBar;
    QMenu *m_favoritesMenu;
    QAction *m_addFavorite, *m_editFavorites, *m_showFavoritesBar;
    QList<QAction *> m_favoriteItems;
    // The sides' trees, then the window's.
    FolderTree *m_trees[3] = {};
    // The text size the lists and trees were last given (VIEW-16).
    int m_textSize = 100;
    ListLook m_look;
    bool m_thumbnailers = true;
    // The day the dates were last written for (VIEW-05).
    QDate m_today = QDate::currentDate();
    bool m_treeShown = false;
    bool m_treeLocked = false;
    // Whose branches the trees show, when each tab has its own.
    QPointer<FolderTab> m_treeTabs[3];
    void createTrees();
    void placeTrees();
    void sizeTree(int t);
    // IDEA-36: gives trees squeezed by a narrow window back the width they
    // were given, as far as there is room.
    void regrowTrees();
    void syncTrees();
    // The tab tree `t` follows.
    FolderTab *treeTab(int t) const;
    // TREE-02: draws the marks for open tabs again.
    void updateTreeMarks();
    void showSide(int side, bool shown);
    QMenu *treeMenu(int t, const QString &path);
    // TREE-11: says why a whole drive or share is left alone, and whether it was.
    bool refuseWholeDrive(const QString &path);
    QAction *m_showTree, *m_lockTree, *m_treeOptions, *m_focusTree;
    QAction *m_preferences = nullptr;
    // FAV-03, FAV-02.
    QMenu *m_recentMenu = nullptr, *m_frequentMenu = nullptr;
    void fillRecentMenu();
    void fillFrequentMenu();
    void fillPreferences(PreferencesDialog *dialog);
    void refreshPreferences();
    QMenu *m_tabsMenu, *m_settingsMenu, *m_selectMenu, *m_formatMenu, *m_styleMenu, *m_dualLayoutMenu;
    // The style chosen last, ticked while the window still fits it.
    QString m_styleName;
    QMenu *m_tabLockMenu, *m_tabColorMenu;
    QAction *m_open, *m_makeHome, *m_linkTab, *m_shortcuts, *m_renameSeveral;
    QPointer<ShortcutsDialog> m_shortcutsDialog;
    QAction *m_guide = nullptr;
    QAction *m_searchHelp = nullptr;
    QPointer<GuideWindow> m_guideWindow;
    QAction *m_biggerText = nullptr, *m_smallerText = nullptr, *m_normalText = nullptr;
    QAction *m_filterBar, *m_findNext, *m_findPrevious, *m_findFiles, *m_showUtility, *m_selectEmpty;
    // LST-11: the utility panel, below the files and the viewer pane.
    QSplitter *m_utilitySplit;
    UtilityPanel *m_utility;
    FindPanel *m_findPanel;
    DuplicatesPanel *m_duplicatesPanel;
    QAction *m_findDuplicates;
    SyncPanel *m_syncPanel;
    LogPanel *m_logPanel;
    TagsPanel *m_tagsPanel;
    void updateTags();
    JobsBar *m_jobsBar;
    QAction *m_connect;
    Devices::Answerer m_answerer;
    QAction *m_showLog, *m_showTags;
    QAction *m_synchronise, *m_selectMissing, *m_selectShared, *m_selectNewer;
    QMenu *m_addToCollectionMenu, *m_collectionsMenu;
    // Fills `menu` with the collections; `chosen` hears the folder picked.
    void fillCollectionMenu(QMenu *menu, const std::function<void(const QString &)> &chosen, bool everything);
    QPointer<OperationRunner> m_lastSync;
    bool m_utilityShown = false;
    int m_utilitySize = 0;
    void createUtilityPanel();
    void createDuplicatesPage();
    void createSyncPage();
    // Copies, then trashes, as the Synchronise page planned.
    void runSync(const QStringList &sources, const QStringList &targets, const QStringList &trash);
    // Opens items found in the panel: files in their applications, a
    // folder in the active tab.
    void openFound(const QStringList &paths);
    QMenu *m_aliasMenu;
    FolderPicker *folderPicker() const;
    void fillAliasMenu();
    QAction *m_copyToOther, *m_moveToOther, *m_copyTo, *m_moveTo, *m_updateCopy, *m_moveOrCopy, *m_moveIntoNew, *m_moveIntoDated, *m_duplicate, *m_duplicateDated, *m_trash, *m_deleteForever;
    QAction *m_selectAll, *m_selectFiles, *m_selectFolders, *m_selectNone, *m_invertSelection;
    QAction *m_reselect, *m_selectMatching, *m_selectByFilter;
    QList<QAction *> m_selectExtremes, m_selectSimilar;
    QMenu *m_filteredMenu;
    QAction *m_copyFiltered, *m_moveFiltered, *m_deleteFiltered, *m_filterCopiesAction, *m_filterDeletesAction;
    bool m_filterCopies = false, m_filterDeletes = false;
    QMenu *m_labelMenu;
    QAction *m_editComment;
    QMenu *m_savedSelections, *m_typeFilterMenu, *m_hideMenu;
    QAction *m_showEverything, *m_hideSelected, *m_hideUnselected, *m_unhide;
    void fillSavedSelections();
    void fillTypeFilterMenu();
    void fillLabelMenu();
    bool allLabelled(const QString &name) const;
    // Changes the labels or comment of these items, on a worker thread, as
    // one step to undo.
    void changeNotes(const QStringList &paths, const QString &title, const QString &what,
                     const std::function<FileTags::Values(const FileNotes &)> &change);
    QAction *m_firstSelected, *m_nextSelected, *m_previousSelected, *m_lastSelected;
    QList<QAction *> m_whenExistsActions;
    QMenu *m_dropMenu;
    QList<QAction *> m_dropActions;
    bool m_describingDrop = false;
    QAction *m_rename, *m_openTerminal;
    QMenu *m_extractMenu = nullptr;
    QAction *m_extractHere, *m_extractToFolder, *m_extractToOther;
    QAction *m_createArchive = nullptr;
    QAction *m_convertPictures = nullptr;
    QAction *m_splitFile = nullptr, *m_joinFiles = nullptr;
    QAction *m_properties = nullptr;
    QAction *m_checksums = nullptr;
    QAction *m_typeSummary = nullptr;
    QAction *m_saveList = nullptr;
    QAction *m_openWith = nullptr;
    QAction *m_showTrash = nullptr, *m_emptyTrash = nullptr;
    QAction *m_goToTarget = nullptr;
    QAction *m_quickGoAction = nullptr;
    int m_wheelHistory = 0;
    // COPY-13: a menu item is being picked with Shift held; Copy then moves.
    bool m_shiftInMenu = false;
    int m_wheelText = 0;
    int m_wheelThumbs = 0;
    QMenu *m_makeLinkMenu = nullptr;
    QAction *m_linkSymbolic = nullptr, *m_linkRelative = nullptr, *m_linkHard = nullptr, *m_linkTo = nullptr;
    QAction *m_newTextFile = nullptr;
    QMenu *m_newFileMenu = nullptr;
    QMenu *m_pasteFileMenu = nullptr;
    QList<QPair<QAction *, QString>> m_pasteFileActions;
    QAction *m_copyContents = nullptr;
    int m_copyContentsRequest = 0;
    QAction *m_addUpFolders = nullptr;
    QAction *m_extractTo = nullptr;
    QPointer<OperationRunner> m_lastArchiveRemoval;
    // Check boxes in the menus bound to a TabOptions field.
    struct OptionAction {
        QAction *action;
        bool TabOptions::*field;
        const char *text;
    };
    QList<OptionAction> m_optionActions;
    QMenu *m_fileMenu, *m_viewMenu, *m_goMenu, *m_lockMenu, *m_tabBarMenu, *m_closedMenu;
    QMenu *m_windowMenu, *m_closedWindowsMenu, *m_helpMenu;
    QAction *m_about;
    QAction *m_checkUpdates;
    QAction *m_newWindow, *m_duplicateWindow, *m_reopenWindow, *m_saveDefault;
    QAction *m_closeWindow;
    QAction *m_evenSplit, *m_widenSide, *m_narrowSide;
    QAction *m_swapFolders, *m_folderToOtherSide, *m_openInOtherSide;
    QAction *m_openInNewTab, *m_tabHome, *m_renameTab;
    QMenu *m_groupsMenu, *m_openGroupMenu, *m_addGroupMenu, *m_deleteGroupMenu;
    QAction *m_saveGroup;
    QMenu *m_layoutsMenu, *m_openLayoutMenu, *m_hideLayoutMenu, *m_deleteLayoutMenu;
    QAction *m_saveLayout;
    QMenu *m_modeMenu, *m_columnsMenu, *m_sortMenu, *m_thumbnailsMenu, *m_flatMenu, *m_groupMenu;
    QAction *m_copyTable, *m_copyCsv;
    QList<QAction *> m_modeActions;
    QActionGroup *m_modeGroup;
    QAction *m_cycleMode, *m_refresh;
    QAction *m_newTab, *m_duplicateTab, *m_moveTab, *m_closeTab, *m_reopenTab, *m_quit;
    QMenu *m_splitMenu;
    QAction *m_splitToSide, *m_splitToWindow;
    QAction *m_tabsTop, *m_tabsBottom, *m_tabsLeft, *m_tabsRight;
    QActionGroup *m_tabPositionGroup;
    QAction *m_dualAction, *m_sideBySide, *m_stacked, *m_toggleLayout;
    QAction *m_lockSource, *m_lockDestination, *m_unlock;
    QAction *m_back, *m_forward, *m_up, *m_root, *m_editPath;
    QAction *m_nextTab, *m_previousTab, *m_switchTab, *m_switchTabBack, *m_tabList, *m_otherSide;
    QActionGroup *m_layoutGroup, *m_lockGroup;
    QMenu *m_focusMenu;
    QAction *m_focusLeft, *m_focusRight, *m_focusLocation, *m_focusViewer, *m_focusNext, *m_focusPrevious;
    QMenu *m_statusBarMenu;
    QMenu *m_locationButtonsMenu = nullptr;
    // LST-24 and LST-25.
    bool m_navLock = false;
    bool m_lockOutOfStep = false;
    // Set while the window itself moves a side, which the lock and the
    // pairs then leave alone.
    bool m_lockFollowing = false;
    // Set once the window is set up, so restoring it doesn't open pairs.
    bool m_ready = false;
    QString m_lockBase[2];
    // The folder each side's current tab was last in.
    QString m_lastPath[2];
    void sidePathChanged(int side, FolderTab *tab);
    void followLock(int side);
    // Shows `folder` on the side that isn't `side`.
    bool showOnOtherSide(int side, const QString &folder);
    QAction *m_navLockAction, *m_goPaired, *m_pairWithOther, *m_editPairs;
    QMenu *m_pairsMenu;
};
