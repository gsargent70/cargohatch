#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include "favorites.h"
#include "fileicons.h"
#include "findbar.h"
#include "folderaliases.h"
#include "folderformats.h"
#include "windowstyle.h"
#include "folderpairs.h"
#include "globalfilter.h"
#include "labels.h"
#include "listlook.h"
#include "listmouse.h"
#include "pathcompleter.h"
#include "quickfilter.h"
#include "treeoptions.h"
#include "renamedelegate.h"
#include "batchrename.h"
#include "tabbar.h"

#include <QMap>

class QSettings;

// How folder tabs look and behave (TAB-02, TAB-04, TAB-07, TAB-19). Chosen
// from View > Tab Bar until there is a preferences window.
struct TabOptions {
    enum class Position { Top, Bottom, Left, Right };

    // Tabs showing a folder that matches `pattern` (a path, with * and ?
    // wildcards) or is inside it get the theme hue `color` (TAB-10).
    struct ColorRule {
        QString pattern;
        QString color;
        bool matches(const QString &path) const;
    };
    // Whether `path` is the folder `pattern` names (a path, perhaps with *
    // and ? wildcards, which may start with ~) or inside it. The pattern is
    // expanded here, so call it on the main thread, or expand it first with
    // expandPattern() and call isUnder() anywhere.
    static bool matchesFolder(const QString &pattern, const QString &path);
    static QString expandPattern(const QString &pattern);
    static bool isUnder(const QString &expandedPattern, const QString &path);

    Position position = Position::Top;
    TabSizing sizing;
    // What tab labels show besides the name (TAB-06): the folder's icon,
    // the tab's number, and for a folder on another drive, the drive's name;
    // and how a long name is shortened.
    bool tabFolderIcons = false;
    bool tabNumbers = false;
    bool tabDriveNames = false;
    FolderTabBar::Shortening tabShortening = FolderTabBar::Shortening::Middle;
    // Tabs out of sight keep their lists up to date as files change, or
    // catch up when they're shown (TAB-16).
    bool updateBackgroundTabs = true;
    // Holding dragged files over a tab switches to it after this long, in
    // milliseconds; 0 never does (TAB-17).
    int tabDragSwitchMs = 700;
    // COPY-20, TREE-06: the same for opening a folder, in the list, the
    // location bar or the folder tree.
    int folderDragOpenMs = 700;
    // COPY-20: files dropped on a folder in the list go into it, rather than
    // into the folder the list shows.
    bool dropIntoFolders = true;
    bool newTabButton = true;
    // New tabs open beside the current one rather than at the end.
    bool openNextToCurrent = false;
    bool closeButtons = true;
    bool doubleClickCloses = false;
    // Closing the last tab closes the window, or in a dual display, that side.
    bool closeWindowWithLastTab = false;
    // Tabs showing a folder on a drive that's ejected or unmounted close,
    // ready to reopen (TAB-20).
    bool closeTabsOnEject = true;
    // Ctrl+Tab shows the tab switcher; otherwise it steps to the next tab.
    bool ctrlTabSwitcher = true;
    // LST-33: plain Tab in the window goes through its parts (trees, file
    // lists, viewer pane) rather than only between the two file lists.
    bool tabMovesThroughWindow = false;
    // LST-16: the window's title shows the folder's name ("folder") or its
    // whole path ("path"), after the layout's name if it came from one.
    QString windowTitle = QStringLiteral("folder");
    bool titleShowsLayout = true;
    // LST-12: one status bar for the window ("window"), a line under each
    // side ("sides"), or none ("off"), when a message still shows.
    QString statusBar = QStringLiteral("window");
    // LST-05: what the other side shows when the dual display is turned
    // on: its own tabs from before ("keep"), the same folder ("same"),
    // `dualFolder` ("folder") or the tab group `dualGroup` ("group"); and
    // whether it becomes the source.
    QString dualOpens = QStringLiteral("keep");
    QString dualFolder;
    QString dualGroup;
    bool dualNewSource = false;
    // LST-29: Theme::appearanceId().
    QString appearance = QStringLiteral("follow");
    // VIEW-16: the lists' and tree's text size, in percent (TextSize).
    int textSize = 100;
    // Opening a folder in a new tab switches to a tab already showing it
    // on that side instead (TAB-15).
    bool findExistingTab = false;
    QList<ColorRule> colorRules;
    // FTYP-05: icons of the user's own for kinds of files.
    QList<FileIcons::Rule> fileIcons;

    // The view format new tabs start with (ViewFormat::toString()).
    QString defaultFormat;
    // FMT-02: the formats saved for folders, and the favourites.
    FolderFormats folderFormats;
    // LST-18.
    WindowStyles windowStyles;
    // How names sort (SORT-02, SORT-03).
    bool naturalSort = true;
    bool wordSort = false;
    bool extensionsSeparately = false;
    bool foldersAlphabetical = false;
    // SORT-04: words left out of account at the start of a name, separated
    // by ; or ,.
    bool sortSkipsWords = false;
    QString sortSkippedWords = QStringLiteral("The; A; An");
    QStringList skippedWords() const;

    // What a copy or move does about names already taken (COPY-02), as a
    // WhenExistsNames id.
    QString whenExists = QStringLiteral("ask");
    // COPY-12, COPY-28: where items from sub-folders in Flat View go when
    // copied, moved, pasted or dropped: "ask", "keep" their folders, or
    // all into "one" folder.
    QString flatSubFolders = QStringLiteral("ask");
    // What dropping files does when no key is held, as one of
    // FileDrag::behaviours().
    QString dropAction = QStringLiteral("auto");
    // Delete moves to the trash and Shift+Delete deletes for good; off,
    // the other way round (DEL-01).
    bool useTrash = true;
    // COPY-03: ask before merging two folders; ask before replacing a
    // read-only file even when the policy says replace.
    bool askBeforeMerging = false;
    bool askBeforeReplacingReadOnly = true;
    // COPY-10: a file already there, the same size and date, is skipped.
    bool skipIdentical = false;
    // COPY-07: big jobs on one drive wait their turn; LST-13: their
    // progress windows open by themselves, besides the jobs bar.
    bool onePerDrive = true;
    // LOOK-05.
    bool soundWhenDone = false;
    bool soundOnProblem = false;
    // COPY-05: what copies keep, as FileOperation::Keep.
    bool keepNotes = true;
    bool keepOwner = false;
    // COPY-19: what duplicates and dated folders are called (CopyNames);
    // empty is the usual.
    QString duplicateNames;
    QString datedFolders;
    // COPY-09: copies, moves and deletes count their files first.
    bool countFirst = true;
    // COPY-27: and, counted, a copy or move that won't fit asks first.
    bool checkRoom = true;
    // VIEW-10: thumbnails saved in the shared cache, and made by the
    // system's thumbnailers for videos, PDFs and documents.
    bool thumbnailCache = true;
    // NET-14: the addresses connected to lately, newest first.
    QStringList recentServers;
    bool thumbnailers = true;
    bool progressWindows = false;
    // DEL-02.
    bool confirmTrash = false;
    bool confirmDelete = true;
    bool confirmEachFile = false;
    bool confirmEachFolder = false;
    bool deleteReadOnlyWithoutAsking = false;
    // DEL-03: folders that aren't empty: "delete", "leave" or "stop", as
    // FileOperation::fullFoldersFromId().
    QString fullFolders = QStringLiteral("delete");
    bool selectNextAfterDelete = true;
    // REN-01: "stem", "whole", "extension", "start" or "end".
    QString renameSelect = QStringLiteral("stem");
    // Rename Several's choices, kept for next time (Find and Replace
    // aren't); its presets by name (REN-09); and the choices of the last few
    // renames, newest first.
    BatchRename renameRules;
    QMap<QString, BatchRename> renamePresets;
    QList<BatchRename> renameRecent;
    // Puts `rules` at the top of renameRecent, once, keeping the last ten.
    void rememberRename(const BatchRename &rules);
    RenameDelegate::Selection renameSelection() const;
    static QString renameSelectId(RenameDelegate::Selection selection);

    // Patterns recently used to select by name, newest first (SEL-02).
    QStringList selectPatterns;

    // What every folder hides (FILT-03).
    GlobalFilter filter;
    // FILT-01: how the filter bar matches to begin with, and how it acts.
    QuickFilter::Mode filterMode;
    bool filterRealTime = true;
    bool filterClearOnNavigate = true;
    bool filterSelectFirst = true;
    // SEL-11; see FindOptions.
    bool findAnywhere = true;
    bool findIgnoreAccents = true;
    bool findIgnoreExtensions = false;
    bool findPreferShorter = false;
    bool findRepeatFirst = true;
    bool findHighlight = true;
    bool findScrollMarks = true;
    bool findKeepHighlights = false;
    bool findEnterOpens = true;
    // SEL-12: / \ and ? typed first in the find-as-you-type field.
    bool findQuickKeys = true;
    FindOptions findOptions() const;
    TreeOptions tree;
    // FAV-01.
    FavoriteList favorites;
    bool favoritesBar = false;
    bool favoritesAutoSort = false;
    // The user's own folder aliases (NAV-07).
    QList<FolderAliases::Alias> aliases;
    // LST-25.
    QList<FolderPairs::Pair> folderPairs;
    // NAV-03; see PathCompleter::Options.
    bool completePaths = true;
    bool completeLocalOnly = false;
    bool completePopup = true;
    bool completeOnArrows = false;
    PathCompleter::Options completionOptions() const {
        return {completePaths, completeLocalOnly, completePopup, completeOnArrows};
    }
    // FCMD-01: what to do after creating a folder (a CreateFolder::Then id),
    // whether several are made at once, and names used before.
    QString createThen = QStringLiteral("select");
    bool createSeveral = false;
    QStringList createNames;
    // The viewer pane (LST-09): keep showing the last item when nothing is
    // selected, and wrap long lines of text.
    bool viewerKeepLast = false;
    bool viewerWrap = false;
    // VWR-23: lines under 3D models, for scale.
    bool viewerGrid = true;
    // Audio and video play as soon as they're shown (VWR-16).
    bool viewerAutoPlay = false;
    // VWR-05: Space in a file list opens QuickShow rather than selecting.
    bool quickShowOnSpace = true;
    // VWR-02: opening a picture shows it in CargoHatch's image viewer
    // rather than its application; and the viewer enlarges small pictures
    // to fit.
    bool picturesInViewer = false;
    // ARC-01: opening an archive goes into it, as a folder.
    bool browseArchives = true;
    // FCMD-10: folders in the list are added up without asking (not on
    // network drives).
    bool autoFolderSizes = false;
    // NAV-14: Shift with the mouse wheel goes back and forward.
    bool shiftWheelHistory = false;
    // NAV-09: lists start with a ".." item that goes up.
    bool parentItem = false;
    // REN-12: a slow second click on a selected name renames it.
    bool clickToRename = false;
    // REN-14: a name that's taken gets (2), (3)…, and names already in the
    // folder are offered while one is typed.
    bool renameNumbers = false;
    bool renameSuggests = false;
    // FCMD-05.
    QList<Labels::Label> labels = Labels::starting();
    // SEL-15: a folder opens with its first item selected; items copied or
    // moved into a folder shown in a tab are selected there.
    bool selectFirst = false;
    bool selectArrivals = false;
    // SORT-06: new items go at the end of the list until it's sorted again.
    bool newAtEnd = false;
    // CFG-13: a single click opens items; hovering over a name shows its
    // details.
    bool singleClickOpens = false;
    bool detailTips = false;
    // SEL-13, SEL-14: Power mode's buttons, hovering, and dragging on names.
    ListMouseOptions mouse;
    // How the lists and thumbnails look.
    ListLook look;
    // CFG-03: what opens when the program starts without being told:
    // the last window closed ("last"), every window open when it last
    // ended ("all"), or the layout `startupLayout` ("layout").
    QString startupOpens = QStringLiteral("last");
    QString startupLayout;
    // FAV-03, FAV-02, FAV-04: recording the folders visited (not those
    // only passed through, nor inside archives unless asked), the Recent
    // Folders menu's length, and the frequent folders suggested: how many
    // visits make one, and folders never suggested.
    bool historyRecord = true;
    bool historyArchives = false;
    bool historySkipTransit = true;
    int recentSize = 20;
    // FCMD-16: whether file operations are logged (which Undo needs), and
    // how many are kept.
    bool logOperations = true;
    int logLimit = 1000;
    bool frequentShow = true;
    // NAV-05: the buttons in each location bar, by id, from
    // locationButtonIds(). Back, forward and up to start with.
    QStringList locationButtons{QStringLiteral("back"), QStringLiteral("forward"), QStringLiteral("up")};
    static QStringList locationButtonIds();
    // NAV-20: what the location bar's menu for / lists besides its folders
    // (RootMenuOptions).
    bool rootMenuFavorites = true;
    bool rootMenuDrives = true;
    bool rootMenuEmptyDrives = false;
    bool rootMenuSystem = false;
    int frequentMinimum = 4;
    QStringList frequentExclusions;
    bool imageViewerEnlarge = false;
    // FCMD-17: how loud the sound player is, 0 to 100.
    int soundVolume = 100;
    // FTYP-04: sounds opened in the lists play in CargoHatch, and text that
    // no application is set up for shows in QuickShow.
    bool soundsInPlayer = false;
    bool textInQuickShow = true;
    // VWR-03: the viewer and the list's cursor follow each other.
    bool viewerLinked = false;
    // VWR-06: the viewer's mouse; the clicks by ImageViewer::clickId().
    bool viewerWheelSteps = false;
    bool viewerEdgeClicks = false;
    QString viewerDoubleClick = QStringLiteral("fullScreen");
    QString viewerMiddleClick = QStringLiteral("nothing");
    // VWR-19: the viewer's panels.
    bool viewerInfo = false;
    bool viewerHistogram = false;
    // VWR-17: the viewer's slideshow.
    int slideSeconds = 5;
    bool slidesRandom = false;
    bool slidesRepeat = true;
    bool slidesFade = true;
    // VWR-08: "extensions: command" lines, and whether ImageMagick reads
    // the pictures nothing else can.
    QStringList imageConverters;
    bool useImageMagick = true;
    // Folders (paths or wildcards, with what's inside them) whose files the
    // viewer pane only gives the details of, and whether network drives are
    // treated so too (VWR-12).
    QStringList viewerExclusions;
    bool viewerSkipNetwork = false;
    // CLIP-03.
    bool copyNamesOneLine = false;
    // VIEW-23: copied columns start with a line of their headings.
    bool copyHeadings = true;
    // VIEW-29: and a name such as =1+1 gets a mark in front.
    bool copyNoFormulas = false;
    QStringList nameFormats;

    // The hue for `path` from the first matching rule, or empty.
    QString colorFor(const QString &path) const;
    // Adds or replaces the rule for exactly `pattern`; an empty color
    // removes it.
    void setColorRule(const QString &pattern, const QString &color);

    // Missing keys keep their defaults.
    static TabOptions load(QSettings &settings);
    void save(QSettings &settings) const;
};
