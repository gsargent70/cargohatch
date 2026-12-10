# CargoHatch feature list

CargoHatch is a native Linux file manager for power users. This is the project's single list of features: what's built, what's planned, and ideas for later. It doubles as a map of where the project could go, so most rows are still `Idea`.

**Linux fit**, used in the right-hand column:
- **L**: fits Linux as it is
- **A**: needs a Linux adaptation (the adaptation is noted)
- **W**: only makes sense on Windows, so skip or replace

---

## How to use this list

- Pick features by ID (e.g. `NAV-03`, `COPY-12`). Each ID is one implementable, testable unit, and IDs never change. Items split from a bigger one take the next free number in their section.
- New ideas go in the **Ideas inbox** as soon as they come up, then move into a section once discussed.
- A feature's row is updated in the same change that builds it. The same change adds anything only a person can check, on a real desktop, to [HAND-TESTING.md](HAND-TESTING.md).
- [Road to 1.0](#road-to-10), [Suggested order](#suggested-order-a-design-choice-the-user-decides) and [Done by release](#done-by-release) are near the end.

**Status:** `Idea` (captured) · `Planned` (wanted) · `Doing` (being built) · `Done vX.Y.Z` (shipped; `Done (unreleased, <commit>)` until the release) · `Dropped` (reason in Notes)

**Size:** `S` an afternoon · `M` a day or two · `L` several changes

---

## Ideas inbox

The next new one is IDEA-40.

| ID | Idea | Notes |
|---|---|---|
| IDEA-38 | A Windows version: a zip to unpack and run, and an installer, built by the release workflow | Raised 2026-12-08, not decided. Qt carries the windows, lists, viewer, copying and archives across, but about a third of the source files use Linux-only parts that need a Windows version: drives and eject (UDisks), network shares and phones (GIO), the freedesktop thumbnails, Open With (.desktop files), owners and access rights, the single-instance and notification messages (D-Bus), quick search (plocate), terminals, and following Omarchy's language and theme. Windows already has the program CargoHatch is modelled on, so the gap it fills is smaller there |
| IDEA-39 | Shift and the wheel scroll the file list sideways, as in browsers | Raised 2026-12-09 building VIEW-25: Qt scrolls sideways only with a sideways wheel or touchpad, so a mouse with a plain wheel can reach the other columns only by the scroll bar |

---

## 1. Lister window and layout (LST)

A "Lister" is a file-manager window. Each Lister has one or two file displays, and each display has tabs.

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| LST-01 | Multiple independent Lister windows | L | M | Done v0.1.0 |  |
| LST-02 | Single or **dual file display** (side-by-side or stacked); toggle, flip orientation, remember setting | L | M | Done v0.1.0 |  |
| LST-03 | **Source/destination** concept: one display is source, the other destination; "lock" states (Source, Dest, LockOff) | L | M | Done v0.1.0 |  |
| LST-04 | Option: single-display Listers also have source/dest modes (copy between windows) | L | M | Done v0.1.0 |  |
| LST-05 | When switching to dual: set new panel as source; open a specific folder or tab group in it | L | M | Done v0.5.0 | Settings → Windows → Turning On Dual Display: Keep the Other Side's Tabs (as before), Show the Same Folder, Show a Set Folder… (~ and aliases allowed; says so if it's gone), or Show a Tab Group (its tabs replace the side's unlocked ones); Make the New Side the Source. Applies to View → Dual Display, not to windows coming back |
| LST-06 | Swap the two sides; copy path to the other side; open the item in the other side (`OPENINDUAL/LEFT/RIGHT/DEST`) | L | M | Done v0.1.0 |  |
| LST-07 | Adjustable split size between displays (`DUALSIZE`) | L | S | Done v0.1.0 |  |
| LST-08 | **Folder tree** panel: on/off/toggle; left/right; one tree per side, or one shared tree | L | L | Done v0.2.0 | F9. Content, looks and following are TREE-01/03/04 |
| LST-09 | **Viewer pane** (preview panel): horizontal/vertical, size, lock | L | L | Done v0.3.0 | One pane per window, showing the active side's item under the cursor. F11 or View → Viewer Pane; beside or below the files; resized with its splitter; locked from its padlock or the View menu. Remembered with the window and in layouts |
| LST-10 | **Metadata pane** (edit tags/properties of the selection) | L | L | Idea |  |
| LST-11 | **Utility panel** with modes: Find, Simple Find, Advanced Find, Sync, Duplicates, Undo log, File log, FTP log, Script log, Diagnostic log, Email | L | L | Done v0.9.0 | View → Utility Panel: a panel along the bottom of the window, with a tab for each tool and its height remembered with the window. Find is its first page; Duplicates and Synchronise join it with FIND-07 and FIND-09, and the logs with FCMD-16. Advanced Find is FIND-02. An Email page isn't planned |
| LST-12 | Status bar (on/off); styles: single, dual, independent, at bottom | L | S | Done v0.5.0 | View → Status Bar: One for the Window, One for Each Side (a line under each side's files, with its own count), or Off. Messages and errors still show along the bottom while they last |
| LST-13 | **Jobs bar** showing running and queued operations | L | L | Done v0.9.0 | A bar along the bottom of every window listing the jobs under way and waiting: progress, the file being worked on, Pause/Resume, Stop, Details (its progress window), Start Now; hidden when there are none. Progress windows no longer open by themselves unless Preferences → Copying and moving → Jobs → Open a progress window for each job is on |
| LST-14 | Lister commands: minimize, maximize, restore, tile H/V, cascade, minimize all, to front | A (via the WM) | S | Idea |  |
| LST-15 | Set Lister position, size and title from a command | A (Wayland limits positioning) | M | Idea |  |
| LST-16 | Window title options: full path, layout name, custom title (with codes); window icon = app or current folder icon | L | S | Done v0.5.0 | Settings → Windows → Window Title: Folder Name or Full Path (~ for home), after the layout's name when the window came from a layout or was saved in one (Show the Layout's Name). Not built: custom titles with codes, and a window icon per folder (Wayland takes the icon from the app id) |
| LST-17 | Move top-row toolbars into the window title bar (CSD) | A | M | Idea |  |
| LST-18 | **Styles**: named Lister arrangements (which panels are on, format lock, toolbar), switchable from a menu | L | L | Idea |  |
| LST-19 | **Layouts**: save and restore a set of Listers (paths, tabs, panels, positions); folders of layouts; hide from lists; desktop shortcut to a layout | L | L | Done v0.1.0 | Layout folders and hiding layouts split out as LST-31 |
| LST-20 | **Default Lister**: template for new windows; update automatically on close; positioning rules (fixed, same position, under mouse); virtual-desktop awareness | A | M | Done v0.1.0 | In part: remember on close. Position rules split out as LST-32 |
| LST-21 | Undo close Lister; "Last closed Listers" list | L | S | Done v0.1.0 |  |
| LST-22 | Admin mode: temporarily elevate a Lister with a timeout | A (polkit/pkexec helper) | L | Idea |  |
| LST-23 | Read-only mode for a display | L | S | Done v0.5.0 | Tabs → Lock Tab → Read Only: nothing in the tab can be renamed, deleted, cut, created or moved out, and nothing pasted, dropped or copied in; opening, copying and dragging out still work. Shown in the status bar and kept with the tab |
| LST-24 | **Navigation Lock**: both sides navigate in step, mirroring relative paths; warns when out of sync | L | L | Done v0.5.0 | Go → Navigation Lock (Ctrl+Shift+K): either side leads; the other follows to the matching place under the folder it was in when the lock went on, and both go up together above that. A missing folder or a locked tab leaves it where it is, with a message and "out of step" in the status bar. Kept with the window |
| LST-25 | **Paired folders**: folder A automatically pairs with folder B (regex match/replace); auto-dual, auto-NavLock, default sync target | L | L | Done v0.5.0 | Go → Paired Folders: Show the Paired Folder on Other Side (Ctrl+Shift+P), Pair This Folder with Other Side's…, Edit Paired Folders…. Plain pairs work both ways and cover the folders inside; pattern pairs (regular expression, \1 to \9) work one way. A pair can show its partner by itself on coming in from outside, turning on the dual display and the Navigation Lock. Default sync target waits for FIND-09 |
| LST-26 | Tab key cycles UI elements or swaps source/dest; Ctrl+Tab opens a tab switcher | L | M | Done v0.1.0 | Ctrl+Tab switcher only. Tab key moving focus split out as LST-33 |
| LST-27 | Focus command: move focus to left/right, tree, path field, file display, panes | L | S | Done v0.5.0 | Go → Move the Keyboard To: Left or Right Files (Top or Bottom when stacked), Folder Tree, Location Bar, Viewer Pane. Next and Previous Part of the Window (Ctrl+F6, Ctrl+Shift+F6) go round the parts showing |
| LST-28 | Transition animations (navigate into/up/back/forward) | L | M | Idea |  |
| LST-29 | Dark mode: follow system / always dark / always light | L | S | Done v0.5.0 | Settings → Windows → Appearance: Follow the Desktop Theme (Omarchy's, or the desktop's light or dark setting without it), Always Dark, Always Light. When the theme is the other kind, built-in colours with the theme's accent |
| LST-30 | UI spacing schemes (compact/normal/touch), switch automatically | L | M | Idea |  |
| LST-31 | Layout folders; hide layouts from lists | L | S | Done v0.5.0 | A / in a layout's name puts it in a folder (Work/Photos is Photos in a Work menu). Window → Layouts → Show in Open Layout hides one from the menu; --layout still opens it. Split from LST-19 |
| LST-32 | Default window position rules (fixed, same place, under the mouse) | A (Wayland limits positioning) | M | Idea | Split from LST-20 |
| LST-33 | Tab key moves focus between UI elements or swaps source and destination | L | S | Done v0.5.0 | Settings → Windows → Tab Key: Switches Between the Sides, or Moves Through the Window (Tab and Shift+Tab go round the same parts as Ctrl+F6). Split from LST-26; worth it once there's a tree or more panes |
| LST-34 | Errors in the status bar clear on the next key or click, or by themselves after 8 seconds | L | S | Done v0.2.0 | Was IDEA-08. Being sent home from a folder that did not open stays until a key or click |
| LST-35 | A single window locked as the destination copies and moves from its paired source window, and says so | L | S | Done v0.2.0 | Was IDEA-17. Its menu says "Copy from Source Window" |
| LST-36 | Keep the recently closed windows list across restarts | L | S | Done v0.8.0 | The Recently Closed windows list is saved as it changes and read at start, up to ten. Was IDEA-02 |
| LST-37 | Save window state when the session ends (SIGTERM, logout), not only on close | L | S | Done v0.8.0 | SIGTERM (logout under uwsm), SIGHUP and SIGINT are caught through a pipe; CargoHatch then saves the default window (the one last active), the open windows and the closed list, as quitting does, and ends. Was IDEA-03 |

## 2. Folder tabs (TAB)

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| TAB-01 | Tabs per file display; new, close, duplicate, move to other side, reorder | L | M | Done v0.1.0 |  |
| TAB-02 | Tab bar position: above, below, left, right (vertical tabs) | L | M | Done v0.1.0 |  |
| TAB-03 | Tab sizing: same-size, fixed size, min/max, shrink to fit, vertical width | L | M | Done v0.4.0 | Settings → Tabs → Tab Sizes…: same size (widest or a set width), no wider/narrower than, shrink to fit before scrolling, vertical width (widest up to 240 px, or set). Previews live; Cancel restores. Dragging the edge of a vertical bar split out as TAB-21 |
| TAB-04 | New-tab button; double-click empty bar for a new tab; open new tabs next to the active one | L | S | Done v0.1.0 |  |
| TAB-05 | Overflow menu when tabs exceed the space | L | S | Done v0.1.0 |  |
| TAB-06 | Tab label options: drive letter, folder icon, tab index, truncate with "…" | L | S | Done v0.4.0 | Settings → Tabs: Show Folder Icons on Tabs (theme icon; lock/link icon wins), Number the Tabs ("1: src", renumbered as tabs move), Show Drive Names on Tabs ("[USBSTICK] photos": block devices and network shares other than the system and home drives; Linux has no drive letters), Shorten Long Names: in the middle, at the end, or by fading out |
| TAB-07 | Close behaviours: middle-click, double-click, close buttons (small), close on device eject, Lister closes with its last tab | L | M | Done v0.1.0 | Closing tabs on device eject split out as TAB-20 |
| TAB-08 | **Tab locking**: lock, lock with changes allowed, lock-and-reuse; padlock icon | L | M | Done v0.1.0 |  |
| TAB-09 | **Linked tabs** across sides (show the pair together) | L | M | Done v0.1.0 |  |
| TAB-10 | Tab colour and edge accent per folder or wildcard | L | M | Done v0.1.0 |  |
| TAB-11 | Rename tab (custom label) | L | S | Done v0.1.0 |  |
| TAB-12 | Reopen closed tab (undo close) | L | S | Done v0.1.0 |  |
| TAB-13 | **Tab groups**: save and load named sets of tabs (per side, with formats, active tab, locks, links, colours) | L | M | Done v0.1.0 |  |
| TAB-14 | Split tabs to the right into dual display or a new Lister | L | M | Done v0.4.0 | Tabs → Split Tabs to the Right → To the Other Side / To a New Window, also on the tab's right-click menu. The chosen tab and those after it move; not on the first tab. Other side: turns dual on (adding no tab of its own), appends after its tabs. New window: saved and reopened like Duplicate Window, keeps the window's tree/viewer choices. History, views, names, colours, locks kept; links dropped |
| TAB-15 | Find an existing tab for a folder instead of opening a duplicate | L | S | Done v0.1.0 |  |
| TAB-16 | Per-tab format lock; process file changes in background tabs | L | M | Done v0.4.0 | Background half: Settings → Tabs → Update Background Tabs as Files Change (on by default, as before). Off, tabs out of sight (or on a hidden side) note changes and read the folder again when shown. Per-tab format lock folded into FMT-06: tabs already keep their own format, and nothing changes it while navigating until folder formats (FMT-01) exist |
| TAB-17 | Drag over a tab to activate it after a delay | L | S | Done v0.4.0 | Switching on hover was already there at a fixed 0.7 s; Settings → Tabs → Switch to a Tab When Dragging Over It: Never, 0.4, 0.7 (default) or 1.5 s |
| TAB-18 | Tab home folder (first folder, or a specific folder); `Go HOMEDIR` | L | S | Done v0.1.0 |  |
| TAB-19 | Tab list menu, tab switcher popup | L | M | Done v0.1.0 |  |
| TAB-20 | Close tabs whose device is ejected | A (udisks) | S | Done v0.5.0 | Split from TAB-07. Settings → Tabs → Close Tabs When Their Drive Is Removed (on by default). Watches /proc/self/mounts (MountWatcher, no udisks needed); tabs in or under a mount point that goes close, locked ones too, onto the Reopen Closed Tab list; a side's only tab goes home instead |
| TAB-21 | Drag the inner edge of tabs down the side to set their width | L | S | Done v0.5.0 | Split from TAB-03. Drag the handle between side tabs and the files: previews in that display, sets Tab Sizes' side Width for every window on release; double-click goes back to fitting names |
| TAB-22 | An editor for folder tab-colour rules | L | S | Done v0.8.0 | Settings → Tabs → Tab Colour Rules… and the Tabs page of Preferences: the rules in order (first match wins, a tab's own colour first), with Add, Add Current Folder (written with ~), Remove, Move Up and Move Down; the folder is edited in place and the colour picked from the theme's hues beside it. Applied on OK. Was IDEA-01 |

## 3. Navigation and the path field (NAV)

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| NAV-01 | Back/forward/up/root; history drop-down lists (names only, icons, sorted) | L | M | Done v0.1.0 |  |
| NAV-02 | **Breadcrumb Location Bar** with clickable components, drop-down sub-folder menus, ghost components after going up | L | M | Done v0.1.0 |  |
| NAV-03 | Editable path field with **path completion** (popup list, network server names, ↑/↓ only) | L | M | Done v0.2.0 | Network server names split out as NAV-17 |
| NAV-04 | What the path-field menus include: archives, hidden folders, system folders, favourites, empty drives | L | M | Done v0.7.0 | The › menus list hidden folders below the rest (from LST-02), the folders inside an archive when it is the folder, and with Settings → Folder Tree Options → Archives the archive files in a folder, after its folders. System folders, favourites and empty drives split out as NAV-20 |
| NAV-05 | Location Bar buttons: back/forward/up, copy-to-other-side, swap, layout toggle, close | L | M | Done v1.2.0 | View → Location Bar Buttons: Back, Forward, Up (on to start with, agreed 2026-12-09) before the bar; Show This Folder on the Other Side, Swap Folders, Dual Display and Close Tab after it, for the side the bar is on. Same in every window and tab |
| NAV-06 | Drive buttons/menu, filtered by type (fixed, network, removable, optical, RAM disk, MTP) | A (mounts/udisks) | M | Idea |  |
| NAV-07 | **Folder aliases** (e.g. `/downloads`), built-in plus user-defined | L | M | Done v0.2.0 | Written `~downloads`, as in zsh, since `/name` is a real path on Linux; a typed `/name` still works if no such folder exists |
| NAV-08 | Select previous folder when going up; highlight it with a frame | L | S | Done v0.2.0 | By any way up (Up, Back, the location bar, root). The cursor is framed in the accent colour, not selected, so the next key can't act on it by surprise |
| NAV-09 | `..` parent item in listings (optional; hidden when grouped) | L | S | Done v0.8.0 | Settings → Show .. at the Top of the List (off): a ".." item, always first whichever way the list is sorted, never selected (so Select All, copying, deleting and renaming leave it alone), not counted, not hidden or filtered out; Enter or a double-click goes up. Not at /. Grouping doesn't exist yet (VIEW-15) |
| NAV-10 | Show folder read errors inline, with "attempt access"/"retry" links | L | M | Done v0.8.0 | A panel over the list says why the folder can't be read (no permission, gone, damaged archive, other read errors with the system's reason), with Try Again (reads again; asks again for an archive's password) and Go Up. Unreadable folders are gone into rather than refused, so the panel can say so; it updates after every read, so a folder taken away while shown says so too |
| NAV-11 | **Quick Go**: type to jump to folders from history, favourites, aliases, recent, smart favourites | L | M | Done v1.2.0 | Go → Quick Go… (Ctrl+G, agreed 2026-12-09): a box listing the open tabs, aliases, favourites, frequent and recent folders that fit the words typed (name first, then word starts, then anywhere, then the path; case and accents ignored); a typed path or alias is offered first. Enter goes, Ctrl+Enter opens a new tab, Shift+Enter the other side |
| NAV-12 | Limit path / root lock (`LIMITPATH`): the tab can't leave a subtree | L | S | Done v1.2.0 | Tabs → Lock Tab → Keep Inside This Folder: going outside the folder (any way, Back too) is refused with a message; Up stops there and Root goes there. Kept with the tab |
| NAV-13 | Go to containing folder of a selected item, shortcut or search result | L | S | Done v0.8.0 | Go → Go to Link Target (Ctrl+Shift+G): with a link selected, goes to the folder of what it points to and picks it out (a folder is picked out, not entered); a broken link says where it points. FolderTab::reveal does the going, ready for search results and collections (FIND-01, COLL-01) |
| NAV-14 | Mouse: wheel+Shift for back/forward, side buttons | L | S | Done v0.8.0 | The mouse's side buttons go back and forward anywhere in the window (the location bar, tree and viewer too, not only the list). Settings → Shift+Mouse Wheel Goes Back and Forward (off, as Shift+wheel scrolls sideways elsewhere): up is back, down is forward, a notch at a time, touchpad steps added up |
| NAV-15 | **Eject a drive from CargoHatch**: Eject on a drive's right-click menu in the folder tree, and Go → Eject This Drive for the current folder's drive. Unmounts through udisks2 (no root), then powers a USB stick off so it's safe to pull out; says which program is still using it if the drive is busy. Tabs on it close (TAB-20) | A (udisks) | S | Done v0.5.0 | Asked for 2026-11-29. Eject Drive on the tree's right-click menu and Go → Eject This Drive, for block-device mounts outside the system's folders (Drives::isEjectable). udisks2 over D-Bus (UDisksEjector): unmounts every mounted filesystem on the drive (and unlocked LUKS ones, then locks them), then PowerOff, or Eject for removable media; internal disks just unmount. Busy: lists the user's programs holding it (from /proc). The viewer lets go first. Network shares not covered (NET-14) |
| NAV-16 | Open a folder in the app from other programs (CLI, desktop file, "Open in…" handler); replace the default file manager for folders | A (xdg-mime inode/directory) | M | Done v0.8.0 | One CargoHatch at a time: the first takes io.github.gsargent70.CargoHatch on the session bus, later starts (terminal, launcher, other programs through the .desktop file, now %U) hand their paths to it and end; --separate (and --layout) run on their own. Several paths open several windows; file:// URLs and files work (the file is picked out). While running it also answers org.freedesktop.FileManager1 (ShowFolders, ShowItems, ShowItemProperties) if no other file manager holds it. Settings → Open Folders from Other Programs Here sets it as the default for inode/directory |
| NAV-17 | Complete network server names in the path field | L | S | Idea | Split from NAV-03; needs NET-01 |
| NAV-18 | Typing or passing a **file's path** opens its folder with the file selected | L | S | Done v0.2.0 | Was IDEA-12. In the location bar, on the command line, and for locked tabs. A hidden file says why it can't be seen |
| NAV-19 | **Warn before ejecting a drive with files open in an editor**: before Eject (NAV-15), look for Neovim/Vim swap files naming files on the drive, LibreOffice and Emacs lock files on it, and programs started with a file from it; ask "may have unsaved changes — Eject anyway?" | L | S | Done v0.5.0 | From testing NAV-15 on 2026-11-29. Drives::openWork, run off the main thread before ejecting: Neovim/Vim swap files in their swap folders (path with / as %) or beside the file, read for the editor's pid (alive only) and the unsaved flag (byte 1007 = 0x55, checked against real nvim); LibreOffice locks (while soffice runs), Emacs lock links (pid alive), and processes whose arguments name a file on the drive. Saved files don't count. Asks Eject Anyway / Cancel. OmaWrite leaves no sign |
| NAV-20 | The location bar's › menus: a choice whether to list system folders, favourites and empty drives | L | S | Done v1.2.0 | Split from NAV-04, whose archive part is done. The › for / lists favourites, then drives, then its folders, leaving out the system's own (/bin, /boot, /dev, /etc, /proc, /sys, /usr, /var…) unless on the way through one (agreed 2026-12-09). Preferences → Finding → The location bar's menu for /: favourites, drives, phones and cameras not opened yet (off), system folders (off) |
| NAV-21 | Eject disk images the desktop mounted under /run/media or /media (ISOs, .img files): unmount and let go of the loop device; other loop devices (snaps) stay out | L | S | Done v0.9.6 | Was IDEA-35, agreed 2026-12-05; also lets the test desktop's stand-in stick test ejecting |
| NAV-22 | When CargoHatch opens folders for other programs, it also starts itself for "Show in folder" while closed: a D-Bus service file in ~/.local/share/dbus-1/services for org.freedesktop.FileManager1 (now Nautilus's answers) | L | S | Done v1.1.0 | Written and removed with Open Folders from Other Programs Here; only a file CargoHatch wrote is touched; tests/activation.sh on a private bus; Seen in the hand checks 2026-12-05 (NAV-16) |

## 4. File display: view modes and columns (VIEW)

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| VIEW-01 | View modes: Large icons, Small icons, List, Details, **Power** (details plus extra mouse/keyboard modes), Thumbnails, Tiles; cycle | L | L | Done v0.2.0 | Thumbnails fixed at 128px, in memory only (see VIEW-08, VIEW-10) |
| VIEW-02 | **Details columns**: a very large set (see the column ideas at the end). Add, remove, reorder, resize, auto-size, freeze columns | L | L | Done v0.2.0 | 12 columns. Frozen columns split out as VIEW-25 |
| VIEW-03 | Per-column appearance: colour, font style, alignment, default width, middle ellipsis, custom title, reverse initial sort | L | M | Idea |  |
| VIEW-04 | Relative **graphs** behind size and date columns; free-space graphs for drives | L | M | Idea |  |
| VIEW-05 | Friendly dates (Today, Monday…); show seconds or milliseconds | L | S | Idea |  |
| VIEW-06 | Grid lines, horizontal or vertical (solid, alternate, dot, dash, fill, colour, opacity) | L | S | Idea |  |
| VIEW-07 | Full-row select; checkbox mode (select by ticking) | L | S | Idea |  |
| VIEW-08 | Thumbnail size (Ctrl+wheel), labels, borders, aspect/relative-dimension overlays, film sprockets on video, rating stars, file-type badge | L | L | Idea |  |
| VIEW-09 | Thumbnail resize modes: fit/reduce, smooth/pixelated, fill-crop | L | S | Idea |  |
| VIEW-10 | **Thumbnail cache** with size cap, per drive type, lossless option, clear; thumbnail threads; preload before visible | L (freedesktop thumbnail spec) | L | Done v0.9.0 | Thumbnails come from and go into the freedesktop cache in ~/.cache/thumbnails (normal to xx-large, the file's address and date in the PNG, private to the user, written whole then renamed), shared with other file managers: checked against 300 thumbnails other programs made here, every name matched. Videos, PDFs and documents are made by the system's .thumbnailer programs (ffmpegthumbnailer, evince and the like), with failures noted so they aren't retried until the file changes. Made four at a time at most. Preferences → File lists → Thumbnails: keep them in the cache, use thumbnailers, the cache's size, Clear the Thumbnail Cache…. A size cap and settings by kind of drive aren't covered |
| VIEW-11 | **Folder thumbnails** from `folder.jpg` or from contents (most recent images, look into sub-folders, wildcard); render styles | L | M | Idea |  |
| VIEW-12 | Tiles mode with a configurable field definition (which metadata lines appear) | L | M | Idea | Fixed tiles (name, type, size) came with VIEW-01; this is the configurable part |
| VIEW-13 | **Expandable folders** in the file display: tree-style inline expansion, Alt-click for deeper levels, collapse behaviours | L | L | Idea |  |
| VIEW-14 | **Flat View**: show all files in all sub-folders as one list (modes: mixed, no folders, grouped) | L | L | Idea |  |
| VIEW-15 | **Grouping** by any column, or by evaluator group schemes; collapse groups, order, folders on top, combine single groups | L | L | Idea |  |
| VIEW-16 | Font scale per display mode (Ctrl+wheel) | L | S | Done v0.9.5 | One size for the file lists and the folder tree rather than one per mode: View → Bigger Text (Ctrl+=), Smaller Text (Ctrl+-) and Normal Text Size (Ctrl+0), or Ctrl+mouse wheel over the files, from 80% to 200% of the desktop's size; small icons grow with it and columns keep their proportions. Also in Preferences → Appearance, with Reset Appearance (theme and text size only) |
| VIEW-17 | Icon overlays and status icons (cloud sync state, VCS/Tortoise icons) | A (git status) | M | Idea |  |
| VIEW-18 | Name display: hide extensions (all, or by type), show localized names, change ALL-CAPS display, strip LTR/RTL marks | L | M | Idea |  |
| VIEW-19 | Blur filenames (privacy screenshot mode) | L | S | Idea |  |
| VIEW-20 | Info tips (hover tooltips with metadata), configurable per file type | L | M | Idea |  |
| VIEW-21 | Background images per pane, per folder (tile/stretch/fit/fill, opacity) | L | M | Idea |  |
| VIEW-22 | Highlight cells: Ctrl-drag over cells and copy them | L | M | Idea |  |
| VIEW-23 | Copy column data to clipboard (CSV/tab, with headings) | L | S | Idea |  |
| VIEW-24 | Inline editing of the Rating column by clicking | L | S | Idea |  |
| VIEW-26 | Name can be dragged wider than the list has room for, and stays that wide, the other columns scrolling sideways | L | S | Done v1.2.0 | Asked for 2026-12-10: since v0.9.12 Name always gave way to the other columns, even to a drag. It still does until it's dragged past the room there is; kept with the tab's format |
| VIEW-25 | Frozen columns: Name stays put while scrolling sideways | L | M | Done v1.1.0 | Always on, in Details and Power; Split from VIEW-02; pairs well with VIEW-03 |

## 5. Sorting (SORT)

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| SORT-01 | Sort by any column, reverse, smart toggle | L | M | Done v0.2.0 |  |
| SORT-02 | Folders first / files first / mixed; keep folders alphabetical | L | M | Done v0.2.0 |  |
| SORT-03 | **Natural numeric** sort; **word sort** (special hyphen handling); sort name and extension separately | L | M | Done v0.2.0 |  |
| SORT-04 | Ignore prefixes ("The ", "A ") when sorting | L | S | Idea |  |
| SORT-05 | **Manual sort**: drag to reorder, with the order saved per folder | L (sidecar/xattr) | M | Idea |  |
| SORT-06 | Sort newly created or copied files into place, or append them at the end | L | S | Done v0.8.0 | View → Sort By → Put New Items at the End (off: new items sort into place, as before): items that appear while a folder is shown go after the rest in the order they came, whichever way it's sorted, until it's sorted again or left |
| SORT-07 | Shortcuts to folders sort like folders | L (symlinks) | S | Idea |  |

## 6. Folder formats (FMT)

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| FMT-01 | A **folder format** bundles view mode, columns, sort, grouping, filters, thumbnail size and fonts | L | L | Idea |  |
| FMT-02 | Save a format for one folder, a subtree, or all folders (default); favourite formats | L | M | Idea |  |
| FMT-03 | **Wildcard/regex path formats** (e.g. `*/Photos*` → thumbnails) | L | M | Idea |  |
| FMT-04 | **Content-type formats**: auto-format when ≥ N% of files are images/music/video, with thresholds | L | M | Idea |  |
| FMT-05 | Automatically remember edited formats (LRU cap, clear) | L | M | Idea |  |
| FMT-06 | Format lock (stop formats changing while navigating) per tab or side | L | S | Idea | Includes the per-tab format lock from TAB-16; needs FMT-01 |
| FMT-07 | Share a format to or from the clipboard (text) | L | S | Idea |  |
| FMT-08 | Per-folder toolbars, labels and tab colours (folder-matched settings) | L | M | Idea |  |

## 7. Filtering and hiding (FILT)

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| FILT-01 | **Quick filter / filter bar**: type to filter in real time; wildcard, regex, any-word, partial, ignore diacritics/extension, **evaluator** expressions; clear on folder change or Esc | L | M | Done v0.2.0 | Evaluator expressions split out as FILT-10 |
| FILT-02 | Show/hide filters per format: file-name and folder-name wildcards/regex, attribute filters | L | M | Idea |  |
| FILT-03 | **Global filters**: hide hidden files, hide system files, global wildcard hides | L (dotfiles) | M | Done v0.2.0 | System files on Linux: names in a folder's `.hidden` file. Hiding dotfiles is on by default |
| FILT-04 | **Permanent filters** that can never be shown (e.g. `desktop.ini`) | L | S | Done (unreleased) | Preferences → File lists → Global Filters… → Never show these: wildcards for names hidden even with hidden files shown or Show Everything on, and left out of the hidden count |
| FILT-05 | Toggle "show everything" per tab (temporarily disable all filters), with an info banner | L | S | Done (unreleased) | View → Show Everything in This Tab (Ctrl+Shift+H), with a strip over the list that turns it off. Stays as the tab changes folders; not kept when the window closes. Names never shown (FILT-04) stay hidden |
| FILT-06 | **Filter definitions**: a reusable rule builder (name, size, date, attributes, content, type, labels, nested AND/OR, sub-filters), named and shareable | L | L | Done (unreleased) | A window of rules: name, item, type, size, dates, attribute, contents, or another saved filter, joined by all, any or none, with groups inside groups. Saved by name in the settings; exported and imported as a JSON file. A rule that can't be answered (an unreadable file, a folder's size) never matches, even turned round. Labels come with FILT-09 |
| FILT-07 | Filtered copy and delete (apply a filter to operations; toggle filters on/off) | L | M | Done (unreleased) | Edit → Filtered: Copy, Move and Delete Filtered…, each with a FILT-06 filter and its own last-used one. It finds and lists the files first, and acts only on a second press. Always Filter Copies and Moves, and Always Filter Deletes, make F5, F6 and Delete ask for the filter each time, for the window. Not for pasting, dragging, or items inside archives |
| FILT-08 | Type-filter drop-down menu (filter by file type quickly) | L | S | Done (unreleased) | View → Show Only, and in the list's right-click menu: the kinds and the 20 commonest extensions in the folder, with counts; several can be ticked, and folders always show. Cleared on changing folder when the filter bar is |
| FILT-09 | Label filters (show only items with a label) | L | S | Idea |  |
| FILT-10 | Evaluator expressions in the filter bar | L | S | Idea | Split from FILT-01; needs SCR-05 |

## 8. Selection (SEL)

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| SEL-01 | Select all / files / dirs / none / invert / reselect previous | L | S | Done v0.2.0 |  |
| SEL-02 | Select by wildcard pattern or regex (Simple dialog), deselect non-matching | L | M | Done v0.2.0 |  |
| SEL-03 | **Advanced select** using a filter definition; actions select, deselect, hide, hide non-matching | L | L | Done (unreleased) | Edit → Select → Select by Filter… (Ctrl+Alt+S): a FILT-06 filter that selects only, adds, takes out, hides, or hides everything else. Matching runs on another thread, as contents rules read the files. Starts with the filter used last |
| SEL-04 | Select by date (newest/oldest), by size (largest/smallest) | L | S | Done (unreleased) | Edit → Select → Newest, Oldest, Largest and Smallest File; all of them if several tie; folders where there are no files |
| SEL-05 | **Compare-select across sides**: select items in source that are/aren't in destination (with or without extension) | L | M | Done v0.9.0 | Edit → Select → Not on the Other Side, Also on the Other Side, Newer Than on the Other Side (files, two seconds' slack), against the other side or the paired window. Matching without extensions isn't covered |
| SEL-06 | Select similar (same type/extension/sort-field value) | L | S | Done (unreleased) | Edit → Select → Same Extension, Same Type, and the same value in the column the list is sorted by (the day, for dates; the name without its extension, for names) |
| SEL-07 | Hide selected / hide unselected / unhide | L | S | Done (unreleased) | View → Hide → Hide Selected, Hide Unselected and Show All Again, with a strip over the list saying how many are hidden. Until the folder changes |
| SEL-08 | Save and restore named selections | L | S | Done (unreleased) | Edit → Select → Saved Selections: kept by name in the settings; selects the items with those names in whatever folder is showing |
| SEL-09 | Navigate selection: first, last, next, prev (mark, row, sort field) | L | S | Done v1.2.0 | Edit → Select → Go to First, Next (Ctrl+F3), Previous (Ctrl+Shift+F3) and Last Selected move the cursor through the selection without changing it, and scroll to it; the viewer pane follows. Jumping by mark or sort field isn't covered |
| SEL-10 | Select empty folders / zero-byte folders / duplicates | L | S | Done v0.9.0 | Edit → Select → Empty Folders selects the empty folders in the list (Reselect Previous brings back what was selected). Selecting duplicates is FIND-08 |
| SEL-11 | **Find-as-you-type (FAYT)**: jump to name; highlight matches, scrollbar indicators, anywhere-in-name, first-char repeat mode, prefer shorter names | L | M | Done v0.2.0 | The field stays open until Esc, Enter or a click; a close timeout was left out, as a Backspace just after it would go up a folder |
| SEL-12 | **Quick Keys**, typed first in the find-as-you-type field: `?` search, `/` go to alias, `\` filter | L | M | Done v1.2.0 | `/` starts the location bar with `~` and lists the aliases; `\` opens the filter bar; `?` opens Find Files for this folder (agreed 2026-12-09: it used to open the Keyboard Shortcuts window, which stays on F1). Also works when typed first after emptying the field. Preferences → Finding → Find as you type can turn them off. `>` for commands and script-defined prefixes split as SEL-16 |
| SEL-16 | Quick Keys for commands: `>` typed first runs a command, plus script-defined prefixes | L | S | Planned | Split from SEL-12; needs commands (CUST-05..07, wave 11) |
| SEL-13 | Lasso, range select; Power-mode mouse button actions (select, toggle, drag, context menu) | L | M | Idea |  |
| SEL-14 | Single-click mode (hover to select, underline on hover) | L | S | Idea |  |
| SEL-15 | Auto-select first file in folder; auto-select next file after delete; auto-select newly copied files | L | S | Done v0.8.0 | Settings → Select the First Item in a Folder (off; skips the ".." item) and Select Items Copied or Moved Into a Folder (off: copies, moves, extractions and links are selected where they land, in every tab showing that folder). Selecting the next item after a delete came with DEL-02 |

## 9. Copy, move and file operations (COPY)

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| COPY-01 | Copy/move to destination, to a chosen folder (`TO=ask`), or here (duplicate); create the destination folder | L | M | Done v0.2.0 |  |
| COPY-02 | **When-exists policy**: ask, skip, replace, rename new, rename old, resume, merge, keep newer, recycle old | L | M | Done v0.2.0 |  |
| COPY-03 | **Confirm File Replace** dialog: side-by-side info and thumbnails, Resume/Replace/Skip/Rename with drop-down variants, apply to all, rename presets | L | M | Done v0.2.0 | "Choose a Name…" instead of rename presets; no "make All the default" option |
| COPY-04 | **Update copy**: only when newer, larger or smaller; size/date tolerance | L | M | Idea |  |
| COPY-05 | Preserve timestamps (modified/created for files; separately for dirs), attributes, descriptions, owner, permissions/ACLs, sparse files, ADS | A (mtime/atime, chmod/chown, xattrs/ACLs) | M | Idea |  |
| COPY-06 | Strip "Mark of the Web" | W | S | Dropped | Windows only |
| COPY-07 | **Copy queues**: serialize jobs per device; auto-manage queues; named queues; ghost files for queued copies | L | L | Done v0.9.0 | Copies, moves, extracting and making archives wait while an earlier one is working on any of the same drives (by device, sources and destination), and start by themselves in order; Start Now skips the wait, Stop drops one waiting. Trash, delete and links never wait. Preferences → Copying and moving → Jobs → One job at a time on each drive (on). Named queues and ghost files for queued copies aren't covered |
| COPY-08 | Progress dialogs: speed graph, percent in title, pause/resume/skip/abort, unattended mode, minimize to the jobs bar | L | L | Done v0.2.0 | No jobs bar yet (LST-13); delay, graph and title percentage are fixed, not options |
| COPY-09 | Pre-count files before copy/delete (optionally via an index) | L | S | Idea |  |
| COPY-10 | Error dialog: retry/skip/abort; "skip identical"; merge folders without asking; export error list | L | M | Done v0.9.0 | When an item can't be copied, moved, created or deleted (or trashed), the work waits and asks: Try Again, Skip, Skip All or Stop; a retry forgets the failure and its progress. Settings → When Names Are Taken → Skip Files Already There (and in Preferences) leaves files of the same name, size and date alone. The summary at the end has Copy the List. Merging folders without asking was already there (Ask Before Merging Folders, off by default). Errors inside archives and while making archives aren't retried yet |
| COPY-11 | **Make links**: shortcut, symlink (absolute/relative), hard link, junction, auto | L (symlink/hardlink) | M | Done v0.8.0 | Edit → Make Links: Symbolic, Relative Symbolic and Hard Links on the Other Side, and Symbolic Links To… (asks for the folder), from the source side through the copy engine (names taken, progress, errors as for copies). Paste as Link (CLIP-01) does the same from the clipboard. Junctions and Windows shortcuts don't apply here |
| COPY-12 | Copy filtered (`FILTER`), skip folders, flatten Flat-View copies (single level / recreate / ask) | L | M | Done (unreleased) | Edit → Filtered → Copy Filtered… and Move Filtered…: looks inside folders or not, skips folders by name, and recreates the folders or puts every file in one, numbering names that clash. Undone in one step. Asking about folders for Flat View comes with VIEW-14 |
| COPY-13 | Move-when-same-filesystem shortcut; copy-with-Shift-moves | L | S | Idea |  |
| COPY-14 | Non-buffered I/O threshold; buffer size | L (O_DIRECT) | S | Idea |  |
| COPY-15 | Copy into archives; extract from archives on copy | L | L | Done v0.7.0 | Extracting on copy came with ARC-04, copying in with ARC-03 |
| COPY-16 | Copy to a collection (as member or sub-collection) | L | M | Done v0.9.0 | Copying, moving, pasting or dropping onto a collection adds links to it, never copies. A folder joins as a member; sub-collections are made with F7 |
| COPY-17 | Send to email (attach) | A | S | Done v0.7.0 | Right-click → Send by Email attaches the selected files as they are through xdg-email; folders are refused with a pointer to Archive and Email (ARC-05) |
| COPY-18 | Install fonts | A (~/.local/share/fonts) | S | Idea |  |
| COPY-19 | "Copy of" naming template; duplicate with date/time names; move to a new or dated sub-folder | L | M | Idea |  |
| COPY-20 | Drag-and-drop semantics: drop on files/folders toggle; spring-loaded folders; drag between Listers | L | L | Idea |  |
| COPY-21 | Copy and move are offered by the locked source side's selection, and say so, while the other side is in use | L | S | Done v0.2.0 | Was IDEA-16. Errors show on the side in use |
| COPY-22 | **Drag and drop**: drag files to the other side, a tab, a folder, the folder tree, the location bar, another window or another program. Ctrl copies, Shift moves, Ctrl+Shift links, Alt asks; the status bar says what letting go will do | L | M | Done v0.2.0 | Was IDEA-18. With no key: moves on the same drive, copies between drives and from other programs, or as Edit → When Dropping Files says. Holding files over a tab shows it. For other programs the key must be down as the drag starts (Wayland fixes what a drag offers then). Tested by hand on Hyprland, within CargoHatch and with Flea and Nautilus (2026-11-25). Spring-loaded folders and the rest stay in COPY-20 |
| COPY-23 | Open the desktop's folder chooser on top of the CargoHatch window (pass the window handle to the portal) | L | S | Done v0.8.0 | The portal's folder chooser is told which window it belongs to ("wayland:" plus an xdg-foreign handle, which Hyprland supports), so it opens over the Copy To…, Extract To… and other windows that ask for it. Qt only offers this privately, so it's looked up as the program runs and used only with the exact Qt it was built against; otherwise the chooser opens as before |
| COPY-24 | When a drive goes away part way through a file, offer to remove the half-written temporary file (name.XXXXXX) once it's back | L | S | Done v0.9.11 | A bug from the hand checks 2026-12-05, with IDEA-37 (the same, for a change to an archive). A write that fails because its folder went away is noted in ~/.local/state/cargohatch/left-behind.json. When a drive is mounted, a phone or share comes back, or CargoHatch starts, it looks beside each noted file for one named like Qt's temporary files (the name, a dot and six letters or digits) last written in the ten minutes before the failure, and asks: Remove (the default) or Keep. Either way it isn't asked about again; one written to since it was found is left alone. Notes for a drive that never comes back go after 30 days. Drives that make files without names (ext4, btrfs) leave nothing behind; FAT and exFAT sticks and shares do. Agreed 2026-12-07: ask, Remove or Keep |
| COPY-25 | Jobs take turns only on the drive they write to, not one they read from, so copies from the home folder to two sticks run side by side | L | S | Done v0.9.6 | Was IDEA-34, agreed 2026-12-05 after the hand checks |

## 10. Delete and recycle (DEL)

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| DEL-01 | Delete to Recycle Bin or permanently; Shift reverses | A (freedesktop Trash) | M | Done v0.2.0 |  |
| DEL-02 | Confirmation options: before starting, per file, per folder, read-only files, skip for recycle | L | M | Done v0.2.0 | No "Shift skips confirmation", since Shift means delete for good here |
| DEL-03 | Skip or fail on non-empty folders | L | S | Idea |  |
| DEL-04 | **Secure wipe** delete (N passes); securely empty the recycle bin; securely erase free space (with an SSD warning) | L | M | Idea |  |
| DEL-05 | Empty Recycle Bin; recycle bin toggles | A | S | Done v0.8.0 | File → Empty Trash… and Empty Trash in the Trash window (DEL-06): asks, then empties every trash (home, and .Trash-<uid> or .Trash/<uid> on mounted drives) on a worker thread, leftovers and directorysizes included; read-only folders inside are opened up to be deleted. The Delete Moves to Trash setting is DEL-02's |
| DEL-06 | **Undelete** (restore from the recycle bin) | A | M | Done v0.8.0 | Go → Trash…: one window listing every trash (freedesktop.org spec) with name, original folder, deletion date and size, newest first, sortable; Restore puts items back (making the folder again, "name (2)" if taken, picked out if it's the folder shown), Delete Forever after asking. Keeps .trashinfo and directorysizes in step, so other file managers agree |
| DEL-07 | Filtered delete | L | S | Done (unreleased) | Edit → Filtered → Delete Filtered…: only files, never the folders, after listing and counting them; Cancel is the default button when it's permanent |

## 11. Rename (REN)

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| REN-01 | **Inline rename** (F2) with selection modes (name only, all, extension, home/end) and control keys to switch parts | L | M | Done v0.2.0 | F2 cycles name / whole / extension; configurable control keys are IDEA-06 |
| REN-02 | Inline: rename all selected at once; move to next/prev file keeping the cursor; rename into another dir by typing a path; auto-number on clash; suggestion popups | L | M | Done v0.8.0 | While renaming in place, Tab or Down renames and goes on to the next item, Shift+Tab or Up to the one before, with the cursor (or the selected characters) where they were; the next item is the one that followed before the rename, even if the renamed one sorts elsewhere. A name that's taken stays in the editor with the reason shown. In archives renaming stops after one (each rewrites the archive). Renaming all selected at once is Rename Several (REN-03); typing a path to move, numbering on a clash and suggestions are REN-14 |
| REN-03 | **Advanced Rename dialog** with live **preview list** | L | L | Done v0.3.0 | Rename Several (Shift+F2): every new name previewed as the choices change, problems in red with the reason. Numbering is REN-06, presets REN-09 |
| REN-04 | Modes: standard wildcard (`*`→`*`), **regex** find/replace, find & replace text, **script** (JS rename function) | L | L | Done v0.3.0 | Finding text, wildcards (whole names; each `*`/`?` in Replace takes the next piece), regular expression (`\1` groups), and a JavaScript expression or function body given name, stem, extension, isFolder and number, sandboxed and stopped after 2 s |
| REN-05 | Case actions: upper, lower, first word, all words; extension upper/lower | L | S | Done v0.3.0 | In Rename Several (Shift+F2): lower, UPPER, first word, every word; extensions lower or upper |
| REN-06 | **Numbering** from N by step; auto-number on clash; macros (multi-step recorded rename) | L | M | Done v0.4.0 | `[#]` in Replace with counts from a start by a step over the items Find matches, `[###]` pads it; with Find empty, Replace is the whole name. "Add (2), (3)… to names that are taken". Macros split out as REN-11 |
| REN-07 | **Metadata-based names** using `{field}` codes (EXIF date, ID3 artist, dimensions…) | L | L | Idea |  |
| REN-08 | Recurse into sub-folders; rename folders as well; rename "matching" files together (same stem) | L | M | Idea |  |
| REN-09 | Presets (save/load/history); Undo rename; paste names from clipboard (one per line) | L | M | Done v0.4.0 | Presets menu in Rename Several: saved presets, the last ten choices, save and delete. Edit → Undo Rename (Ctrl+Z) for F2 and Rename Several, 20 deep per window. "List of names" mode, one per line, with Paste Names and Copy Current Names |
| REN-10 | Ignore extension, case-sensitive match, apply even if no match | L | S | Done v0.3.0 | In Rename Several: match case, leave extensions out, change capitalisation where Find doesn't match |
| REN-11 | Macros: several rename steps recorded and run in one go | L | M | Idea | Split from REN-06 |
| REN-12 | Start renaming by clicking the name of an already selected item (slow double-click) | L | S | Done v0.8.0 | Settings → Rename by Clicking a Selected Name (off): a second, slow click on the name of the only selected item starts renaming after the double-click time; a double-click, a wheel turn, a key or another item cancels it. In Details only on the Name column; in the icon modes on the item |
| REN-13 | Configurable rename control keys, each selecting a part of the name or applying a preset | L | M | Idea | A common option for heavy renamers; fits with the hotkey editor (CUST-08). Was IDEA-06 |
| REN-14 | While renaming in place: type a path to move the item to another folder; add a number when the name is taken; suggest names as you type | L | S | Idea | Split from REN-02 |

## 12. Other file commands (FCMD)

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| FCMD-01 | **Create folder** with a name, path (`a/b/c`), multiple folders at once (one per line), name suggestions, optionally read into a new tab | L | M | Done v0.2.0 | Several at once use brace lists and ranges (`{Jan,Feb}`, `{01..12}`) |
| FCMD-02 | Create a new file (text file, or from a template / "New" menu); create from clipboard contents | L (~/Templates) | M | Done v0.8.0 | File → New File (also on the empty-space menu): Empty Text File (Shift+F7) makes "New Text File.txt" (a free name), selects it and starts renaming; the rest of the submenu lists the templates folder (XDG_TEMPLATES_DIR, or ~/Templates), one level of subfolders as submenus, .desktop files left out, with a hint while it's empty and Open the Templates Folder. Copies are made writable. Works inside zip, 7z and tar archives (made privately, then added). Making a file from the clipboard is CLIP-02. Since v0.9.7 (agreed 2026-12-05): Enter on the new name, changed or not, opens the file in its usual program; Escape keeps it unopened. An empty file opens with the program for its name's type, as the desktop's tools call it "empty" |
| FCMD-03 | **Change attributes and timestamps**: set/clear/toggle attrs, chmod with an owner/group/world grid, set created/modified to a date, shift by an offset, or copy from EXIF taken/digitized/parent dates; recurse with a filter | A (chmod/touch; no creation-time set) | M | Done v0.8.0 | In Properties (FCMD-13), when the user owns every item: Read, Write and Run (Open for folders) boxes for owner, group and everyone else, in between when the items differ (left alone); the group, from the user's own groups; the modified date; "Change everything inside the folders too" (files inside keep their run bits; the date changes only on the chosen items). Applied on a worker thread; links are left alone. Owner changes need root (LST-22). Linux can't set the creation date. Shifting dates and dates from EXIF are FCMD-23 |
| FCMD-04 | **Descriptions/comments** on files (stored inside the file, in a sidecar `descript.ion`, or in ADS) | A (xattr `user.comment`) | M | Idea |  |
| FCMD-05 | **Labels** (colour/style tags on files): label categories, wildcard/filter-driven auto-labels, folder labels, stored in the filesystem; label column; pin labelled items to the top | L (xattr) | L | Idea |  |
| FCMD-06 | **Tags, ratings and metadata editing**: EXIF, ID3/APE, document props; multi-value tag add; tag history popup; GPS editing (decimal) | L (exiftool/taglib) | L | Idea |  |
| FCMD-07 | **Split file** into chunks (size, count, or disk presets); join; uuencode/base64 encode | L | M | Idea |  |
| FCMD-08 | **Join files** (ordered list, optional decode uudecode/base64/text) | L | M | Idea |  |
| FCMD-09 | **Checksums**: MD5, SHA-1/256/512, CRC32 (+PHP variants), BLAKE3; hash cache; copy hashes to the clipboard | L | M | Done v0.8.0 | File → Checksums… (and the right-click menu of files): CRC32, MD5, SHA-1, SHA-256 (first), SHA-512, SHA3-256, BLAKE2b-512, one file after another on a worker thread with a percentage for big ones. Compare with: paste a checksum or a SHA256SUMS line; the matching file is in bold and named, and a pasted MD5 or SHA-1 switches the kind. Copy gives sha256sum-style lines. The kind chosen is kept for the session. BLAKE3 would need a new library; PHP variants and a hash cache aren't worth it here; files inside archives need extracting first (ARC-07 shows their CRC) |
| FCMD-10 | **Calculate folder sizes**: on demand, automatically (all/local/fixed/selected), cached, updated after operations; junction handling; per-folder overrides | L | M | Done v0.8.0 | View → Add Up Folder Sizes (Ctrl+Shift+S; also on the empty-space menu): the selected folders, or all in the list. Settings → Add Up Folder Sizes Automatically (off; skips network drives). Two at a time on a worker pool; "…" while counting; sizes go in the Size column and sort. Kept while in the folder (not cached on disk); added up again when a finished copy, move or delete touched them, or a reload sees the folder's date change. Shares FolderSize with Properties (FCMD-13). Junctions don't exist here; per-folder overrides wait for folder formats (FMT-01) |
| FCMD-11 | **Image conversion and resize**: convert to JPG/PNG/GIF/BMP/…, quality, resize by size or percent (presets), never enlarge/reduce, rotate, flip, crop, lossless JPEG rotate, add suffix, regex rename, preserve date | L | L | Idea |  |
| FCMD-12 | Set desktop wallpaper (center/tile/stretch/fit/fill/span) | A (DE-specific) | S | Idea |  |
| FCMD-13 | Properties dialog for files and folders | L | M | Done v0.8.0 | File → Properties (Alt+Enter), Properties at the bottom of the right-click menu, Folder Properties on empty space. Non-modal window: type, location, link target, exact size and size on the drive, files and folders inside (added up on a worker thread, growing as it goes; stays on one drive, hard links once), created/modified/opened, and access for owner, group and everyone else in words. Several items add up; inside archives it shows packed size, method and CRC. Editing permissions and dates is FCMD-03 |
| FCMD-14 | **Print folder listing** (to printer, file, or clipboard; columns, flat view, filter, txt/csv/tab, presets) | L | M | Idea |  |
| FCMD-15 | Undo/redo of file operations (copy, move, rename, delete, create), with an undo list and log | L | L | Done v0.9.0 | Edit → Undo and Redo (Ctrl+Z, Ctrl+Shift+Z), named for what they'll do, for everything since CargoHatch started, in any window; replaces Undo Rename. Copies go to the trash (unless changed since) and come back on Redo; moves and renames go back; the trash gives back; new folders and files go to the trash. Written-over files and permanent deletes can't come back: Undo says so, and stops at a permanent delete. Runs away from the window, picking out what came back. Undo of operations inside archives isn't covered |
| FCMD-16 | File operation **log** (copy/move/delete/rename/create; level and size limit) | L | M | Done v0.9.0 | Edit → Operations Log: the panel's Log page, newest first, with each operation's steps and problems, Undo, Redo and Clear the Log. Every operation the window runs (copy, move, trash, delete, links, extract, archives), every rename (F2, Rename Several, the tree), new folders and new files. Kept in ~/.local/state/cargohatch/operations.json; Preferences → Favourites and history → File operations turns it off and sets how many are kept (1,000 at first). Levels of detail aren't covered |
| FCMD-17 | Play sound files (internal player) | L | S | Idea |  |
| FCMD-18 | File type summary dialog (counts and sizes by extension/group) | L | M | Idea |  |
| FCMD-19 | Run "Open with" menu, "Send to" menu, "New" menu | A (xdg MIME apps) | M | Done v0.8.0 | Open With on the right-click menu of files: the applications for every selected file (from .desktop MimeType, mimeapps.list defaults, added and removed associations, and parent types), the default first and marked, then Open With…: a window of every application, typed to filter, with "Always open … files with it" writing the default to mimeapps.list as xdg-mime does. Exec field codes, quoting and Terminal=true (through xdg-terminal-exec) handled. The New menu is FCMD-02; Send To is covered by Send by Email (COPY-17), Copy To… and Archive and Email. Since v0.9.7: two applications with the same name are told apart by a word from their ids, or failing that their commands ("Document Viewer (Papers)") |
| FCMD-20 | **Open a terminal** in the current folder (Shift+F4, File menu, right-click on empty space), or in a folder from its right-click menu in the list or tree | L | S | Done v0.2.0 | Was IDEA-10. `xdg-terminal-exec` picks the terminal, falling back to `$TERMINAL`; what goes wrong is shown in the status bar. Tested by hand with Alacritty (2026-11-25) |
| FCMD-21 | **Open several selected items** at once, with Enter or the right-click menu: files in their applications, folders in new tabs after the current one | L | S | Done v0.2.0 | Was IDEA-11. Asks first above 10 items. A double-click still opens the one clicked. Tested by hand (2026-11-25) |
| FCMD-22 | Open several files of one type in one application window (all the pictures in one viewer), where the application takes several files | A (desktop files' %F/%U) | S | Done v0.8.0 | Opening several files groups them by default application; a group whose application takes several files (%F or %U) starts it once with all of them, the rest open one by one through xdg-open as before (FCMD-21) |
| FCMD-23 | Shift modified dates by an offset, or set them from a picture's date taken | L | S | Idea | Split from FCMD-03. Needs the metadata reading of FCMD-06 for the EXIF part |
| FCMD-24 | Each line of the operations log names what was done and where: "Copy project to out", "Delete move2.txt", "Rename sub to pieces", "Move 3 items to the trash" | L | S | Done v0.9.11 | Was IDEA-33, seen in the hand checks 2026-12-05. The Undo and Redo buttons keep the short title ("Undo Copy"). Entries logged before keep their title. Changes inside archives keep "Change to an Archive" |

## 13. Clipboard (CLIP)

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| CLIP-01 | Cut/copy/paste files; paste as link (symlink/hardlink) | L | M | Done v0.2.0 | Paste as link: symbolic, relative, hard |
| CLIP-02 | **Paste clipboard content as a file**: image (jpg/png/gif/bmp with quality), text (UTF-8/16/ANSI), zip/7z | L | M | Idea |  |
| CLIP-03 | **Copy names**: full path, name, no extension, URL, UNC, quoted, WSL path, hashes, custom format | L | S | Done v0.2.0 | Hashes are FCMD-09; UNC and WSL paths don't apply on Linux |
| CLIP-04 | Copy file contents as image or text; copy info tips; copy column data | L | M | Idea |  |
| CLIP-05 | **Screenshot** (window/all, save to file, timer, format, quality, name template) | A (Wayland portal) | M | Idea |  |
| CLIP-06 | Clipboard-change script event | L | S | Idea |  |
| CLIP-07 | Check cut, copy and paste against Files, Dolphin and Thunar on Wayland | L | S | Done v0.9.0 | A hand check rather than code: cut, copy and paste with the desktop's file manager both ways passed on 2026-12-02 (copies stay copies, cut-and-paste moves). Formats are tested by the suite; in HAND-TESTING.md under everyday work with other programs. Was IDEA-09 |

## 14. Search, duplicates and sync (FIND)

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| FIND-01 | **Simple find** in the utility panel: name (wildcard, regex, any word, partial, case, diacritics), containing text, in folders, recursive, search archives | L | L | Done v0.9.0 | Edit → Find Files… (Ctrl+Shift+F) opens the panel's Find page in the active folder: every word or any word of the name in any order, wildcards or a regular expression; match case; accents ignored; files or folders only; subfolders; inside archives (zip, 7z, tar, from their index); hidden items; this drive only. Searches on a worker thread, listing results as found (up to 100,000), sortable; open, show in folder, copy, cut, copy paths, trash, delete, properties, drag out |
| FIND-02 | **Advanced find** using full filter definitions (size, date, attrs, metadata, content) | L | L | Done (unreleased) | Find → Rules…: a FILT-06 filter on top of the page's own name and text, for folders, archives and the plocate index, kept with saved searches. Metadata comes with FCMD-06 |
| FIND-03 | Content search options: regex, UTF-8, any word, case, whole word | L | M | Done v0.9.0 | Containing: the text read as UTF-8, a piece at a time with overlaps so nothing across a join is missed; regular expression, match case, whole words, any of the words. Only regular files are read, never pipes or devices. Inside archives too (up to 64 MB a file) |
| FIND-04 | Results go to a **collection** (virtual folder), or into the source/dest/left/right/new tab; refine; clear previous | L | M | Done v0.9.0 | Find → Results: Show in a Tab (the Find Results collection, replaced each time, opened or brought forward in a tab on the active side) or Add to Collection; the selected results, or all. Refining is Find with a collection as Look in |
| FIND-05 | **Indexed search engines**: Everything, Windows Search; "Everything" for folder sizes and counts | A (plocate/recoll/tracker/baloo) | M | Done v0.9.0 | Find → Quick (from the index): reads plocate's index rather than the folders (plocate is an optional package), then checks each path as a search of the folders would (name, case and accents, kind, leave out, hidden, this drive only, contents). Narrowed in plocate by the folder and, when every word must be there, by the words, as globs with every accented form of their letters. 2.6 s against 6.6 s for a word across a home folder. Only as new as the index; no archives. Recoll, Tracker and Baloo content indexes, and sizes from the index, aren't covered |
| FIND-06 | Saved find presets; repeat last; exclusions; skip hidden/system | L | M | Done v0.9.0 | Saved Searches (save, load, delete by name), the last search filled in again, the names typed kept in a list, Leave out (names and wildcards; matching folders aren't gone into), hidden items left out unless ticked |
| FIND-07 | **Duplicate file finder**: compare by name, size, date, MD5 (full or partial 25/50/75%), MD5 cache, column-based; min size; ignore hard links; number groups | L | L | Done v0.9.0 | Edit → Find Duplicates…: the panel's Duplicates page, looking in the source and destination folders or any typed. The same by contents (size, then a SHA-1 of each file's first and last 64 KB, then of the whole file only for those still alike), name, size or date, together or alone; sums kept while CargoHatch runs; hard links count once; symbolic links never; empty and small files left out; subfolders, hidden, this drive, leave out. Groups biggest waste first, numbered, with what they waste. Partial-percentage sums and column-based comparing aren't covered |
| FIND-08 | **Duplicate selection helper**: select all but first, by preferred locations, checkbox mode | L | M | Done v0.9.0 | A box on each copy; Mark → All but the First, Newest or Oldest, Unmark All; right-click Mark or Keep the Copies in a folder (never every copy of a group). Delete → Move Marked to Trash or Delete Marked Permanently…, refused while any group has every copy marked; what's gone leaves the list |
| FIND-09 | **Synchronize folders**: one-way or two-way, compare by size/date/newer/content, delete extras (first, to trash), ignore seconds, DST compensation, sub-folders, filters, preview list with conflicts | L | L | Done v0.9.0 | Edit → Synchronise Folders…: the panel's Synchronise page with the two sides' folders. Left to right, right to left or both ways (newer wins); by size and date (two seconds' slack, and optionally an hour for summer time) or by contents; subfolders, hidden, leave out; one way, optionally trashing what the other side hasn't. Compare lists every action with both sides' sizes and dates; conflicts (newer on the receiving side, different from the same time, file against folder) are left alone; each item can be unticked or given another action. Synchronise copies in one job (FileOperation targets per source, replacing, folders merging), then trashes, then compares again. Filters beyond names wait for FILT-06 |
| FIND-10 | Find empty / zero-byte folders | L | S | Done v0.9.0 | Find's kind list: Empty folders (nothing in them, hidden items counting) and Folders with no data (nothing but empty files and folders); inside archives too |

## 15. Collections, libraries and virtual folders (COLL)

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| COLL-01 | **File collections**: persistent virtual folders of references to files anywhere; sub-collections; add/remove; date-added column | L | L | Done v0.9.0 | A collection is a folder of symbolic links in ~/.local/share/cargohatch/collections, so it opens in a tab like any folder; sub-folders are sub-collections (F7). Edit → Add to Collection (and on the right-click menu) with New Collection…; Go → Collections, All Collections. Members stand for their files when opened, copied, dragged or put on the clipboard; moving one away takes it out; Delete in a collection only takes items out (sub-collections after asking, and only if they hold nothing but links). New Date Added column (a link's own date). Members whose files have gone are pruned after a move |
| COLL-02 | Collections appear in the tree, on the desktop, and in "Send to" | A | M | Done v0.9.0 | A Collections root in the folder tree (Folder Tree Options → Collections, on by default) and the ~collections alias. "Send to" is Add to Collection on the right-click menu. There's no desktop under Omarchy |
| COLL-03 | **Virtual folders built natively**: This PC (drives grouped by type, free-space warnings, size units), Desktop, Network computers, Recycle Bin, Libraries, Quick Access | A (drives page, trash:, network via gvfs/smb) | L | Idea |  |
| COLL-04 | "Treat virtual folders as real" settings | W | M | Dropped | Windows only |

## 16. Archives and VFS (ARC)

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| ARC-01 | **Browse into archives as folders** (zip built-in; 7z, rar and others via plugins), read-only by default, show in tree, hide extensions from tree | L (libarchive) | L | Done v0.6.0 | Opening a zip, 7z, rar, tar (gzip, bzip2, xz, zstd…), ISO, cpio, cab, lha or xar goes into it; Up comes out; typed paths reach inside (archive path + inner path). libarchive, listed once and cached while the archive is unchanged; folders only implied by file names show too. Sort, filter, find; viewer pane, QuickShow and image viewer read from inside (thumbnails too, but not in compressed tars). Read-only: changing and moving out are refused with a message (ARC-03); copying, dragging and opening take files out (ARC-04, ARC-10). Damaged and password-protected archives say so (ARC-11). Documents that are zips (OpenDocument, EPUB, Office) still open in their apps. Settings → Open Archives as Folders (on). Tree part is TREE-09, plugins ARC-08 |
| ARC-02 | **Create archive**: type, compression level, AES 128/192/256 encryption, password, split volumes, full paths, single-folder removal, set archive date to newest file, self-extracting, multiple archives at once | L (SFX is Windows-only) | L | Done v0.7.0 | File → Create Archive…: zip, 7z, tar, tar.gz, tar.xz or tar.zst; compression from none to Ultra; a zip password (AES-256); one archive per item; a single folder left out; full paths from /; the archive dated as its newest file. Written beside its name and renamed into place, so a stopped or failed one leaves nothing. xz and zstd compress on every core; libarchive's 7z writer uses one, so 7z at Normal or above is slow on big folders. Hard links go in as separate copies. Split volumes and encrypted 7z are ARC-12; self-extracting archives are a Windows thing: not planned |
| ARC-03 | Copy into an existing zip (add); ask for encryption/compression on copy; temp-file safety for removable drives | L | M | Done v0.7.0 | Inside a zip, 7z or tar (plain, gzip, xz, zstd): copy, move, paste and drop in (taken names bring the usual choices, folders merge), F2 and Rename Several (names can trade places), Delete (always for good). Each change reads the archive once and writes it again beside itself with QSaveFile, renamed over it once whole, so a stopped change or a pulled stick leaves it as it was; dates, permissions, links and tar hard links kept. A protected zip asks for its password and is written with AES-256 throughout. 5.6 s per change on a 166 MB zip of 25,000 files. 7z/rar read through 7-Zip and other kinds stay read-only. Checkout is ARC-15; new folders and duplicates ARC-16; moving out ARC-17 |
| ARC-04 | Extract (here, to sub-folder, checkout); batch extract; **auto-extract and run** on double-click (installers) | L | L | Done v0.6.0 | File → Extract: Here, To a New Folder (named after the archive; not doubled when it holds a single folder) and To the Other Side; several archives at once, or the chosen items inside the archive being browsed. Copying out of a browsed archive (to the other side, Copy To…) extracts too. One pass through each archive; the copy progress window, pause and skip, and the when-a-name-is-taken choices. Dates and permissions kept; symbolic links made last and ".." names left out, so nothing lands outside the chosen folder. Checkout is in ARC-03, "auto-extract and run" is ARC-10, Extract To… is ARC-13 |
| ARC-05 | Archive context menu (Add, Add to named, Archive and Email, Extract, cascade) | L | M | Done v0.7.0 | Right-click → Archive: Add to "name.zip" (straight away, with last time's type and compression and a free name), Create Archive…, Archive and Email (a zip in a private folder, attached through xdg-email; optional xdg-utils), and for archives Extract Here, Extract to "name/" (Extract Each to a Folder of Its Own for several), Extract To…, Extract to Other Side. Inside an archive only the Extract commands show. Cascading submenus of other programs' actions aren't planned |
| ARC-06 | Zip comments (view/edit) | L | S | Done v0.7.0 | Right-click → Archive → Zip Comment…, for a zip selected or the one being shown: view it, and change it unless the zip can only be read. Written in place, as it's the last thing in the file: the text first, its length last, so a write cut short leaves a readable zip. UTF-8, up to 65,535 bytes |
| ARC-07 | Archive entry properties (packed size, ratio, CRC, method) | L | S | Done v0.7.0 | Packed Size, Ratio, CRC and Method columns, in View → Columns. Zips are read from their own central directory (Zip64 and the WinZip AES record too, so a protected file shows as AES-256 Deflate); archives read through 7-Zip take its listing. Other kinds leave them blank, as libarchive doesn't say. In the item's details too once FCMD-13 (Properties) exists |
| ARC-08 | VFS plugin manager (enable/disable, configure, order); plugin API | L (our own plugin ABI) | L | Idea | Formats come from libarchive and remote places from NET, so a plugin API may never be needed |
| ARC-09 | MTP devices and portable devices browsing | A (gvfs-mtp) | M | Done v0.7.0 | Phones and music players (gvfs-mtp), cameras (gvfs-gphoto2) and iPhones (gvfs-afc) show as roots in the folder tree with the drives, from `gio mount -li`, kept current by `gio mount -o`. A click or expand mounts one (`gio mount`), after which it is the folder gvfs makes under /run/user/<id>/gvfs; Eject Drive and Go → Eject This Drive unmount it. The drive buttons are NAV-06 |
| ARC-10 | Open a file from inside an archive: extract it to a private temporary folder and open it in its application | L | M | Done v0.6.0 | Opening a file inside (Enter, double-click, several at once) extracts it into a private folder under ~/.cache/cargohatch/from-archives, read-only, and opens that. Dragging out and copying to the clipboard extract the same way first (up to 256 MB, as the window waits), so any application can take them; drags are copy-only. Folders more than a day old are removed at startup |
| ARC-11 | Encrypted archives: ask for the password when browsing or extracting, remember it until the archive is closed | L (7-Zip optional) | M | Done v0.6.0 | Asked on the way into an archive (once a visit, again when wrong) and when extracting, opening or copying out needs it; checked against the smallest protected file. Kept in memory only while a tab is inside the archive or an extraction runs. Zips (ZipCrypto and AES) through libarchive; encrypted 7z and rar, names hidden or not, through 7-Zip (optional 7zip package), with the password given on its input, never its command line; no thumbnails in those, and extracting them shows no progress until 7-Zip has finished. A tab in the background asks only once it is shown and reloaded |
| ARC-12 | Split volumes and encrypted 7z when creating an archive | A (7-Zip) | S | Done v0.7.0 | Create Archive → Split into parts of (presets for CD, FAT32, DVD; any size typed), for zip and 7z; a 7z password, with Hide the names too. Both through 7-Zip (optional 7zip), which also makes every 7z when it's installed: on every core, about 5× quicker than libarchive's writer (10.6 s against 53 s on 510 MB of docs). Progress from 7-Zip's own percentages; pause stops it. Parts are made in a hidden folder beside the target and moved into place once all are written. Opening a split set is ARC-14 |
| ARC-13 | Extract To…: choose the folder to extract into, as Copy To… does | L | S | Done v0.7.0 | File → Extract → To a Folder… and Extract To… in the right-click Archive menu ask for the folder in the Copy To… window; a folder that isn't there is made |
| ARC-14 | Open archives split into parts (`name.7z.001`, `name.zip.001`) as one, browsing and extracting the whole set | A (7-Zip) | S | Done v0.7.0 | A file named `….001` opens as the whole set through 7-Zip, listed and read like an encrypted 7z (names hidden by a password asked for too); browsing, previews and extracting work; changing a set is refused. Without 7-Zip it says it's needed. Split rar sets named .part1.rar aren't covered |
| ARC-15 | **Checkout**: edit a file from inside an archive in its application, and put it back in the archive when it's saved | L | M | Done v0.7.0 | A file opened from a zip, 7z or tar (ARC-10) stays writable; its private copy and folder are watched, and a second after each save it's put back into the archive with Replace (ARC-03), the status bar saying so. Saves that rename a new file over the old one are caught too. The archive stays held, so a protected zip's password is still known. One for the whole program, so it outlives the window. Read-only kinds still open read-only. Files inside an archive can be opened with Open With too (right-click, or File → Open With…): taken out first, as Enter does (v0.9.10). |
| ARC-16 | New folders and duplicates inside an archive | L | S | Done v0.7.0 | Create Folder (F7, several and braces too) and Duplicate (Ctrl+D, free names like on the disk) inside zip, 7z and tar; duplicates read the archive a second time, as each entry's data can be written once a pass, and tar hard links inside a copied folder point into the copy |
| ARC-17 | Move or cut items out of an archive: extract them, then remove them from it | L | S | Done v0.7.0 | Move (F6, Move To…) out of an archive extracts, then removes the items only if every one came out: a skipped name, an error or a cancel leaves the archive whole. Cut copies the items to a private folder; a paste in CargoHatch moves them and then takes them out of the archive, while a paste elsewhere leaves it as it is. Drags out stay copies |
| ARC-18 | Files from an archive still open for editing when CargoHatch quits: warn before quitting ("saves after this won't go back into project.zip"), or put late saves back at the next start; now they're lost without a word | L | S | Done v0.9.7 | Found in the hand checks 2026-12-05 (ARC-15). Warning chosen 2026-12-05: Quit, or closing the last window, while files opened from archives may still be open asks first, naming them, with Quit Anyway or Cancel (Cancel the default); not when the session ends |

## 17. FTP / SFTP and network (NET)

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| NET-01 | **FTP/FTPS/SFTP browsing** in a normal file display (copy, delete, rename, etc.) | L (libssh2/curl or gio) | L | Idea |  |
| NET-02 | **FTP address book**: sites, folders, per-site settings (host, port, anon, auth, key file, initial dir, time-zone and DST adjust) | L | L | Idea |  |
| NET-03 | Connection settings: PASV, timeouts, retry/reconnect, keep-alive, site-to-site (FXP), data port range | L | M | Idea |  |
| NET-04 | Server command toggles: MLST, MDTM, FEAT, RESUME, UTF8, custom LIST | L | M | Idea |  |
| NET-05 | Transfer mode ASCII/binary/auto with extension list | L | S | Idea |  |
| NET-06 | Proxy (FTP proxy, SOCKS 4/5, HTTP) | L | M | Idea |  |
| NET-07 | Bandwidth limits for upload/download with schedules | L | M | Idea |  |
| NET-08 | Password caching/saving, global/anonymous password | L (Secret Service/keyring) | M | Idea |  |
| NET-09 | Index-file downloading (ls-lR style) | L | S | Idea |  |
| NET-10 | FTP log panel (find, save, copy, float) | L | M | Idea |  |
| NET-11 | **Edit remote file → re-upload when changed** (with checksum detection) | L | M | Idea |  |
| NET-12 | Network drive credentials (`Go NETUSER/NETPASS`) | A (smb via gvfs) | M | Idea |  |
| NET-13 | Send files by email via SMTP (SSL/TLS, auth) | L | M | Idea |  |
| NET-14 | **Connect to a share**: type `smb://`, `sftp://` or `nfs://` in the location bar (or pick File → Connect to Server…) and CargoHatch mounts it through gio and opens it; gvfs mounts show in the tree's drives with a readable name | A (gio/gvfs) | M | Done v0.9.0 | Typing smb://, sftp://, ftp://, ftps://, dav://, davs://, nfs:// or afp:// in the location bar, or File → Connect to Server… (with the last ten addresses), mounts it with gio mount and opens its folder under gvfs's, found by the folder name gvfs gives it (so nothing waits on the server). gio's questions are answered from one login window (user, password, and domain for smb), asked again up to three times, and a question box for choices such as trusting a new server. Connected shares show with the drives in the tree, named as gio names them, and Eject Drive disconnects them. Tested against a stand-in gio; real shares are a hand test. Saving passwords in the keyring is NET-08 |
| NET-15 | Show a share by its name ("share on nas") in its tab, the window title and the location bar, not gvfs's folder name (smb-share:server=nas,share=photos under /run/user/…/gvfs) | L | M | Done v1.1.0 | Tab, window title and the first crumb of the location bar; Seen in the hand checks 2026-12-05; the folder tree already names it |

## 18. Viewer, preview and QuickShow (VWR)

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| VWR-01 | **Viewer pane** preview of images, text, documents, audio, video, hex | L | L | Done v0.3.0 | Images (animated too, big ones scaled as read), text (UTF-8 or Latin-1, the first 512 KB), a hex dump of anything else (the first 64 KB), the first page of PDFs with poppler's pdftoppm, audio and video with Qt Multimedia, and folder item counts. Read on worker threads. Office documents are VWR-10 |
| VWR-02 | **Standalone image viewer**: fit, zoom, full screen, next/previous in the folder, checkerboard behind transparency | L | L | Done v0.5.0 | View → View Picture (Shift+Space): a window of its own, fitted (small pictures enlarged only if asked) or zoomed and dragged, rotated and flipped as the pane does, full screen on black with F/F11/Enter or a double-click. Arrows, Space and Backspace step through the selected pictures when several are selected, otherwise the list's, in its order; the next one is read ahead. Checkerboard behind see-through parts. Settings → Viewer Pane → Open Pictures in the Image Viewer sends double-clicked pictures there (off by default). One viewer per window, reused |
| VWR-03 | Lister-linked viewer (follows the selection, both ways); reuse the existing viewer | L | M | Idea |  |
| VWR-04 | **Marked pictures**: mark images in the viewer to build a list, then send it to a collection | L | M | Idea |  |
| VWR-05 | **QuickShow**: press Space for an instant popup preview, dismiss on key release, frameless | L | M | Done v0.5.0 | Space in a file list: a frameless popup over most of the screen, with everything the viewer pane shows. Tap to keep it open (Space, Escape or Enter closes), hold to show only while held. Arrows move through the folder, + and − zoom, Page Up/Down scroll text; clicking outside closes it. View → QuickShow; Settings → Viewer Pane → Space Opens QuickShow (on by default; Ctrl+Space still selects) |
| VWR-06 | Viewer mouse configuration (edge-click next/prev, wheel actions) | L | S | Idea |  |
| VWR-07 | Text viewer with hex mode, find/replace, go to line, UTF-8 detection | L | L | Idea |  |
| VWR-08 | Image formats: JPEG, PNG, GIF (animated), BMP, PCX, TGA, WebP, JPEG2000, camera RAW (LibRaw/dcraw settings), PNM; external converter commands for unknown formats | L | L | Done v0.5.0 | Every picture reader goes through one place, for the viewer pane, QuickShow and thumbnails. qt6-imageformats (WebP, TIFF, TGA, WBMP, ICNS) and libraw are now required. Camera RAW by the embedded preview, turned by the camera's orientation; developed at half size when there's none. kimageformats (AVIF, HEIF, JPEG XL, JPEG 2000, PCX, PSD, XCF…) and ImageMagick optional, the latter as a fallback. Settings → Viewer Pane → Image Converters…: "extensions: command %f" lines, tried first. RAW development settings not done |
| VWR-09 | Audio tags and waveform thumbnails; movie thumbnails/preview | L (ffmpeg) | M | Idea | Video thumbnails come with VIEW-10, through ffmpegthumbnailer when it's installed; audio tags and waveforms are still to do |
| VWR-10 | Document preview (Office/PDF via a plugin) | A (poppler; LibreOffice optional) | L | Idea | The first page of a PDF shows in the viewer pane (VWR-01); Office documents still to do |
| VWR-11 | Text-file thumbnails | L | S | Idea |  |
| VWR-12 | Viewer pane exclusions by folder | L | S | Done v0.5.0 | Settings → Viewer Pane → Folders Without Previews…: patterns as for tab colours (path or wildcards, folders inside included, ~ for home), Add Current Folder, and network drives (nfs, cifs/smb, sshfs, rclone, gvfs, davfs and the like). Excluded items load details only (type by name, no folder count), checked off the main thread |
| VWR-13 | Map lookup of GPS coordinates (online services) | L | S | Idea |  |
| VWR-14 | The viewer pane refreshes when the file it shows changes on disk, and moves on when it's deleted | L | S | Done v0.5.0 | Came up building VWR-01. Watches the file and its folder (so a save that renames a new file over the old still counts); reads it again when its size or time changes, keeping the text's scroll position; when it's gone, says so, unlocks, and follows the selection again once something is selected |
| VWR-15 | Zoom with the wheel, and rotate or flip images, in the viewer pane | L | S | Done v0.5.0 | Came up building VWR-01. Wheel zooms ×1.25 a notch about the mouse (up to 16×, down to about 32 pixels across); drag pans; click still toggles fit and actual size; right-click menu: zoom in/out, fit, actual size, rotate left/right, flip horizontally/vertically (each as seen). Zoom % in the details line. View only; a new file starts upright and fitted, a file reread after a change keeps its view |
| VWR-16 | Video shows its first frame before it's played, and the pane can play media by itself | L | S | Done v0.5.0 | Came up building VWR-01. A video plays muted until its first frame reaches the video sink, then pauses at the start; Play during that just carries on with sound. Settings → Viewer Pane → Play Audio and Video When Shown (off by default). Test clip tests/data/clip.webm (4 KB VP8) |
| VWR-17 | Image viewer **slideshow**: timed next picture, fade, random order, speed | L | M | Idea | Split from VWR-02 |
| VWR-18 | Image viewer **edits**: rotate and flip, crop, save as another file or format | L | M | Idea | Split from VWR-02 |
| VWR-19 | Image viewer **inspection**: gamma, histogram and information overlay, magnifier | L | M | Idea | Split from VWR-02 |
| VWR-20 | The image viewer reads a picture again when it changes on disk, and moves past one that's deleted | L | S | Done v1.1.0 | Reloads a changed picture keeping zoom and turn; a deleted one is dropped and the next shown; Came up building VWR-02; the viewer pane does this already (VWR-14) |
| VWR-21 | **Viewer plugins**: more file types for the viewer pane (and QuickShow) added as separate plugin libraries the user can turn on or leave out | L | L | Idea | The user's idea. Viewers for more kinds of file as separate plugins rather than built in, each turned on or off in Preferences → Viewer, so CargoHatch stays small and only shows what the user wants. Decided: plugins are libraries CargoHatch loads (Qt plugins), not separate programs. Each says which plugin interface version it was built for; CargoHatch loads only those it matches and lists the rest as needing an update, rather than crashing. Every plugin we make is built and tested by CI against each release before it goes out, and the release ships them together. The pane's own previews stay built in. VWR-10 (Office documents) could be the first plugin. Testing by outside authors is VWR-22 |
| VWR-22 | **Plugin kit for other authors**: the plugin interface, an example, and a test command for checking a plugin against the current version and coming ones | L | M | Idea | The user's idea, for plugins made by others. A kit with each release: the plugin interface's header and documentation, an example plugin, and a test command (cargohatch --test-plugin) that loads a plugin in this version and runs it over sample files with no window, reporting what failed. To test against future versions too: the interface version changes only when it must, with the changes listed in the changelog, and pre-release builds come out ahead of a release that changes it, so authors can check and update before it ships. A ready-made CI recipe lets an author test against the latest release and pre-release automatically |

## 19. Customization: toolbars, menus, hotkeys and commands (CUST)

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| CUST-01 | **Fully editable toolbars and menus** (drag commands in Customize mode): buttons, menus, sub-menus, three-button groups, fields, separators | L | L | Idea |  |
| CUST-02 | Toolbar positions: top, bottom, left, right, tree, viewer pane, location bar, **floating** (auto-hide, dock to screen edge, appbar) | A (Wayland floating limits) | L | Idea |  |
| CUST-03 | **Toolbar sets** and per-view-mode toolbars (toolbar changes with the view mode); per-folder toolbars | L | L | Idea |  |
| CUST-04 | Button appearance: label/icon/both, colours, fonts, image sizes, icon sets, backgrounds | L | M | Idea |  |
| CUST-05 | **Command editor**: function types (internal command, external/shell, script), run with logging, multi-line functions | L | L | Idea |  |
| CUST-06 | **Internal command language**: about 30 commands with typed arguments, plus `{file}`-style **external control codes** (`{f}`, `{filepath$}`, `{allfilepath}`, `{o}`, `{s}`, `{d}`…), modifiers (`@confirm`, `@async`, `@nodeselect`…) | L | L | Idea |  |
| CUST-07 | **User commands**: define new named commands with templates and arguments, usable like built-ins | L | M | Idea |  |
| CUST-08 | **Hotkeys**: Lister keys, viewer keys, folder-tree keys, **system-wide** hotkeys; conflict detection; import/export; key search | A (global keys need portal/compositor) | L | Idea |  |
| CUST-09 | Configurable **mouse actions**: double-click and middle-click per modifier (file display, tree), Power-mode buttons | L | M | Idea |  |
| CUST-10 | **Context menus** fully editable (file display bg, collection bg, archive bg, tab bar, column headers, tray icon, viewer) | L | L | Idea |  |
| CUST-11 | Shell-extension manager: allow/block context-menu handlers, out-of-process, hide third-party items | W | M | Idea |  |
| CUST-12 | **Launch options** for programs dropped on buttons (send files, per file or single line, async, start-in, test harness) | L | M | Idea |  |
| CUST-13 | Format Painter (copy button styling) | L | S | Idea |  |
| CUST-14 | Customize-dialog command catalogue (categories, drag to toolbar), toolbar glossary | L | M | Idea |  |
| CUST-15 | **Right-click menu** for files, folders and empty space (open, cut, copy, paste, rename, delete, create folder…), fixed for now | L | M | Done v0.2.0 | Was IDEA-07. CUST-10 makes it editable |
| CUST-16 | **Menu bar sorted by what it holds**: File acts on items (Open, Open in New Tab, Open on Other Side, Rename, Delete…), Edit copies, moves, selects (Select submenu) and finds, View shows, Go moves, a **Tabs** menu holds every tab command including lock and colour, Folder Aliases sit under Favourites, and a **Settings** menu gathers every choice that stays set | L | M | Done v0.2.0 | Was IDEA-20 to IDEA-27. Every action is also the window's own, so keys work from any submenu. Reopen Last Closed heads the Recently Closed lists. The source/destination lock reads "Source and Destination ▸ Follow the Active Side / Keep This Side as…" so it isn't confused with a tab's lock. The preferences window (CFG-01) can replace Settings later |
| CUST-17 | **Keyboard Shortcuts window** (Help menu or F1; ? in the file list until SEL-12): every key, read from the menus, plus the file list's and dragging's own, with a search field; stays open beside the window | L | S | Done v0.2.0 | Was IDEA-28 |

## 20. File types (FTYP)

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| FTYP-01 | File type editor: per-extension and per-group actions (double-click, Ctrl/Shift/Alt-double-click, drag-drop, context-menu items), icons, descriptions, info-tip and tile definitions | L (layer over shared-mime-info) | L | Idea |  |
| FTYP-02 | **File type groups** (Images, Music, Movies, Documents, Archives…) used in filters and formats | L | M | Idea |  |
| FTYP-03 | Special pseudo-types: All files, All folders, Drives, No extension, Flat View item, Library item | L | M | Idea |  |
| FTYP-04 | Internal viewer/player overrides on double-click; open unknown plain text in the text viewer | L | S | Idea |  |

## 21. Scripting, Evaluator and automation (SCR)

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| SCR-01 | **Script add-ins** (one language, e.g. JavaScript via QuickJS, Lua or Python) that add commands, columns, Quick-Key commands and event handlers | L | L | Idea |  |
| SCR-02 | **Script events**: start and shutdown, windows and tabs opening, closing and switching, folder changes, clicks, file system changes, finished operations, renames, custom columns and commands, timers, clipboard and settings changes | L | L | Idea |  |
| SCR-03 | Script management dialog (status, version, commands/columns/events per script, include files, packages `.osp`, install from file) | L | L | Idea |  |
| SCR-04 | Script-defined dialogs (resource editor) | L | M | Idea |  |
| SCR-05 | **Evaluator**: a built-in expression language used in filters, columns, grouping, labels, quick filter and button labels | L | L | Idea |  |
| SCR-06 | **Evaluator columns** (user-defined computed columns with type, graph, stars, caching, grouping, markup) | L | L | Idea |  |
| SCR-07 | **CLI / ad-hoc script editor** (run commands or scripts interactively, with output) | L | M | Idea |  |
| SCR-08 | External control: a command-line tool that sends commands to the running instance | A (D-Bus or Unix socket) | L | Idea |  |
| SCR-09 | Scheduled and periodic timers in scripts | L | S | Idea |  |
| SCR-10 | Script log panel; logs with date/time/ms prefixes | L | S | Idea |  |
| SCR-11 | Custom **status bar** definitions with codes (selection counts, sizes, free space, format lock icon…) plus custom codes | L | M | Idea |  |

## 22. Favourites, recent and history (FAV)

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| FAV-01 | **Favourites** list (tree with branches, sort, separators); Favourites Bar; add dialog | L | L | Done v0.2.0 | Also in the folder tree, and files as well as folders |
| FAV-02 | **SmartFavorites**: automatically learned frequently-used folders, with thresholds and exclusions | L | M | Done v0.8.0 | Favourites → Frequent Folders: up to ten folders visited at least four times (adjustable), scored by visits that count for less as the weeks pass, leaving out favourites and folders never to suggest (patterns in Preferences, or Never Suggest This Folder) |
| FAV-03 | Recent folders list (size, include virtual, ignore transit folders) | L | M | Done v0.8.0 | Go → Recent Folders: the folders visited lately, newest first (not the one shown), with Clear Recent Folders. Preferences → Favourites and history: how many are listed, whether folders only passed through (left within two seconds) count, and whether folders inside archives do. Kept in ~/.local/state/cargohatch/folders.json, apart from the (possibly shared) settings |
| FAV-04 | Privacy: disable or clear history categories | L | S | Done v0.8.0 | Preferences → Favourites and history: turn off remembering folders visited, and Forgetting buttons to clear the folders visited, closed tabs and windows, every tab's back and forward history, and the patterns and names typed before |
| FAV-05 | Jump list / tray menu (recent and favourite items) | A (StatusNotifierItem) | M | Idea |  |
| FAV-06 | Drag folders onto the favourites bar, and drag its items to reorder them | L | S | Done v0.8.0 | Folders and files dragged onto the favourites bar (from the list or another program) are added where they're dropped, with a line marking the place; a button dragged along the bar moves (branches open their menu instead). With the favourites kept in name order, it says so rather than moving |

## 23. Folder tree (TREE)

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| TREE-01 | Tree styles, indent, item height, full-row select, root separators, header | L | M | Done v0.2.0 | Drive label styles left out: Linux mounts are named by their folder |
| TREE-02 | Highlight the path to the selection and to all open tabs (with tab colour) | L | M | Done v1.2.0 | Preferences → Folder tree → Appearance: the way to the current folder in bold (on by default, agreed 2026-12-10), and (off) a spot in the tab's colour by folders open in tabs, with a ring on those above them |
| TREE-03 | Content: hidden folders, system folders, archives, virtual folders; remove dynamically added | L | M | Done v0.2.0 | Archives split out as TREE-09; virtual folders beyond the trash are COLL-03 |
| TREE-04 | Auto-expand to the current folder; collapse non-selected branches (unless open in other tabs); remember expansion in layouts/tabs | L | M | Done v0.2.0 |  |
| TREE-05 | **Expansion pins** (permanently expanded branches) | L | S | Done v1.2.0 | Keep Expanded on a folder's menu in the tree, for every window; a pinned branch has a solid arrow (or box). Folders above it can still be closed by hand, but Collapse All and Collapse other branches leave them open |
| TREE-06 | Spring-loaded expansion while dragging | L | S | Idea |  |
| TREE-07 | Tree lock (don't follow navigation) | L | S | Done v1.2.0 | View → Lock Folder Tree, per window and kept with it and in layouts. Other branches aren't collapsed, nor each tab's own branches swapped in, while it is locked |
| TREE-08 | Breadcrumb-style root items (This PC, Network, Cloud) | A | M | Idea |  |
| TREE-09 | Archives in the folder tree | L | S | Done v0.7.0 | The tree shows the way into an archive being browsed, as it does for an open hidden folder. Settings → Folder Tree Options → Archives (off by default) lists archive files among the folders, picked by name so reading stays quick, with an archive icon; they expand into their folders from the archive's index. Off while Open Archives as Folders is off. Archives aren't watched for changes |
| TREE-10 | Rename, delete and create folders from the folder tree | L | M | Done v0.8.0 | In the folder tree, F2 renames the highlighted folder (asking for the name; Undo Rename takes it back), F7 makes a folder inside it, Delete trashes and Shift+Delete deletes it (asking as the list does); also on its right-click menu. Drives, home and / are refused. Tabs inside a renamed folder follow it, from the tree or the list. Ctrl+D and Ctrl+A still do nothing there |
| TREE-11 | A drive's or share's own right-click menu in the folder tree leaves out Cut, Rename, Move to Trash and Delete Permanently, which don't apply to a whole drive | L | S | Done v1.1.0 | The tree's menu leaves them out, and the keys and drags refuse with a message; Seen in the hand checks 2026-12-05 |
| TREE-12 | The folder tree keeps the width it was given: squeezed by a narrow (tiled) window, it grows back when there is room, and the width saved and shown again is the one dragged to, not the squeezed one | L | S | Done v0.9.7 | Was IDEA-36, agreed 2026-12-05. The squeezed width used to be saved with the window and brought back |

## 24. Look and feel (LOOK)

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| LOOK-01 | **Themes**: bundles of colours, fonts, images and blending; import/export, partial apply, backup before apply | L | L | Idea |  |
| LOOK-02 | Colours and fonts for every element (file colours by type/attribute, selection opacities, inactive-pane dimming, progress, graphs) | L | L | Idea |  |
| LOOK-03 | Colour blending (row/column/background) | L | M | Idea |  |
| LOOK-04 | Icon sets (import, order, disable) | L | M | Idea |  |
| LOOK-05 | Sound events (operation complete, errors) | L | S | Idea |  |
| LOOK-06 | Language/translation system | L | M | Done v0.9.8 | Follows the language set in Omarchy (`omarchy language`), any of its 50, live, with its plural forms, dates and numbers; Arabic, Hebrew, Persian and Urdu mirror the window (back, forward and the location bar's arrows too). Catalogues in `src/i18n/`, made by machine (native speakers' corrections welcome); `tools/i18n.py check` keeps them in step with the code; menu-bar letters never clash; Preferences search finds English words in any language. The guide stays English. |
| LOOK-07 | **Menus outlined in the theme accent**, with visible separator lines, so an open menu stands apart from the window behind it | L | S | Done v0.2.0 | Drawn by the app style, so every menu and right-click menu has it and it follows a theme change |

## 25. Configuration and program (CFG)

| ID | Feature | Fit | Size | Status | Notes |
|---|---|---|---|---|---|
| CFG-01 | Preferences dialog with search; several hundred pages (all of the above) | L | L | Done v0.8.0 | Settings → Preferences… (Ctrl+,): a window with every setting, in pages (Copying and moving, Deleting, File lists, Finding, Tabs, Windows, Mouse and keyboard, Folder tree, Viewer, Favourites, Desktop), each change applying at once to every window and saved. A search field narrows the pages, groups and settings to those whose text, tool tip, group or page matches every word typed (case and accents ignored). It also holds settings no menu had (folder tree look, enlarging small pictures, ImageMagick); settings that depend on another are greyed out while it's off; the window stays open and follows changes made from the menus. The Settings menu keeps the choices changed most: since v0.9.5, only When Names Are Taken, When Dropping Files and Add Up Folder Sizes Automatically. An Appearance page (v0.9.5) holds the theme and the text size. CargoHatch has about a hundred settings; later features add theirs here |
| CFG-02 | **Backup/restore configuration** (selective, encrypted, with description); **export to USB** (portable install) | L | L | Idea |  |
| CFG-03 | Startup: launch on login; reopen last Listers or a layout; periodic auto-backup of open Listers; startup delay | A (XDG autostart) | M | Done v0.8.0 | Preferences → Desktop: Start CargoHatch when you log in (an entry in ~/.config/autostart, with --config when the settings are elsewhere; uwsm runs these under Omarchy), and When CargoHatch starts, open: the window last closed, every window open when it last ended, or a layout. The open windows are saved every two minutes, on quitting and at logout (LST-37). A startup delay is left out: systemd's autostart has none, and a file manager doesn't need one. |
| CFG-04 | Tray icon with configurable double-click and menu | A | S | Idea |  |
| CFG-05 | Global hotkey to open a Lister (Win+E replacement) | A | S | Idea |  |
| CFG-06 | Desktop double-click and desktop context-menu integration | W/A | M | Idea |  |
| CFG-07 | Shared vs private configuration per user | L | M | Done v0.8.0 | On Linux this means: `--config FILE` (or `CARGOHATCH_CONFIG`) keeps the settings in a chosen file, to share between people or sync between computers; a CargoHatch running with other settings is left alone (the bus interface reports its file). The settings file is watched, so a change made by another CargoHatch, a sync tool or an editor applies at once. `/etc/xdg/cargohatch/cargohatch.ini` gives every user's starting settings. Preferences → Desktop names the file in use. The docs also now give the file its real name, `cargohatch.ini` |
| CFG-08 | Auto-shutdown when all functions finish; system shutdown/sleep after a job (`Close SYSTEM`, `WHENFINISHED`) | A (systemd) | M | Idea |  |
| CFG-09 | Update checker, news | L (our own) | S | Done v1.1.0 | AppImage only; off until you say yes at the first start; never, each start, daily or weekly; Open the Download Page and Skip This Version; nothing downloaded |
| CFG-10 | Task manager for CargoHatch's own background tasks; diagnostics and crash logs | L | M | Idea |  |
| CFG-11 | Licensing and certificates | W (not wanted) | S | Dropped | Not wanted: CargoHatch is free |
| CFG-12 | Logging: file function log, FTP/script log limits | L | S | Idea |  |
| CFG-13 | Mouse/keyboard behaviours: Alt-click to edit buttons, Alt key toolbar mode, tooltips, single-click mode | L | M | Done v0.8.0 | In Preferences → Mouse and keyboard: a single click opens items (Ctrl and Shift select; the second click of a habitual double-click is ignored, so it doesn't open what's under the pointer in the new folder; slow-click renaming is off with it), and hovering over a name shows its type, size and date. Alt-click to edit buttons and the Alt key toolbar mode are split out as CFG-20, as they need editable toolbars |
| CFG-14 | Cloud storage awareness (sync status columns, allow download of placeholders) | A | M | Idea |  |
| CFG-15 | External tools: text viewer, script editor, external image formats | L | M | Idea |  |
| CFG-16 | **About window** with the logo, version and licence | L | S | Done v0.2.0 | Was IDEA-15. Under Help. Credits the user and Claude |
| CFG-17 | **User guide** that goes through every feature and how to use it | L | M | Done v0.4.0 | Was IDEA-31. docs/GUIDE.md, by task, also in the program under Help → User Guide (Shift+F1) with its contents down the side and a find field. A test fails if a menu command isn't in it |
| CFG-18 | An AppImage for other distributions, built by the release workflow beside the Arch package | A | M | Done v1.1.0 | bin/build-appimage (Ubuntu 22.04 container, Qt 6.12.1); tests/appimage.sh; release.yml attaches it; its variables are cleared for programs it starts; no kimageformats. itch.io page in packaging/itch; Bundles Qt, so programs CargoHatch starts (open with, terminals) must get the system's environment back, not the AppImage's; follows the desktop's Qt theme less well. Was IDEA-29 |
| CFG-19 | A Flatpak | A | M | Idea | Its sandbox works against a file manager: it needs the whole file system, and opening files in other programs or a terminal needs to reach past the sandbox. Doubtful. Was IDEA-30 |
| CFG-20 | Alt-click a tool bar button or menu item to edit it, and an Alt key mode for editing tool bars | L | S | Idea | Split from CFG-13; needs editable tool bars (CUST-01) |
| CFG-21 | A test-control build for running the hand checks by script: list what's on screen, press keys and click inside the program, run menu commands, save window pictures (docs/TEST-CONTROL.md) | L | M | Done v0.9.6 | Never in the package (`bin/build --test-control`). Was IDEA-32 |
| CFG-22 | A test desktop and stand-in hardware for the hand checks: a nested desktop for drag and drop and other programs, a loop-image USB stick, local SFTP and Samba servers | L | M | Done v0.9.6 | tools/testdesk (sway with no screen, its own home and session bus, a virtual keyboard and tools/testpointer), tools/teststick, tools/testservers. Was IDEA-32 |

---

## Road to 1.0

Agreed 2026-12-02. Version 1.0 means CargoHatch is safe and complete enough to be anyone's everyday file manager, and that a person has used it for real, not only that the tests pass. It came before anything else in the suggested order; the rest of the list follows 1.0, in waves.

**Must have**

- [x] **Copies you can trust** (done): COPY-10 (an error window with Retry and Skip Identical), FCMD-16 and FCMD-15 (an operations log, and Undo for copy, move, rename and delete that reads it), COPY-07 with LST-13 (big jobs queued one per drive, shown in a jobs bar).
- [x] **Quick pictures** (done): VIEW-10 (the freedesktop thumbnail cache, shared with other file managers).
- [x] **Network shares** (done): NET-14 (smb://, sftp:// and nfs:// through the desktop's own connections).
- [x] **Tried by hand** (done 2026-12-07): everything under "To test" in [HAND-TESTING.md](HAND-TESTING.md) checked on a real desktop, with CLIP-07 (the clipboard against other file managers, done 2026-12-02).
- [x] **A polish pass** (done 2026-12-08): a review as a first-time user (first start, the everyday jobs, settings, failures and recovering from them), tidying what it finds. Done in v0.9.5: the main window's code split into four files (94d7d68), and the file operations and folder tab split too (d2068e5); empty lists say why, the column headings reach the edge, and a damaged picture is called that (b9b73f1); new windows show the folder tree (e32627a); the text size (VIEW-16, 8157a27); the Settings menu kept to the choices changed most (cc6efb4). In v0.9.6: a picture whose data can't be decoded is called damaged too, not given Qt's own words, found by the test-control build (CFG-21); Redo by keyboard (Ctrl+Shift+Z) did nothing, as the key was listed twice, found in the test desktop (CFG-22); the delete question says "It" for one item; a full drive is called that when copying, not "Unknown error"; typing an sftp:// or smb:// address in the location bar connects (it was taken for a folder); ejecting a share says it's disconnected (not "unplugged") and closes its tabs, as tabs on a share or phone that goes away now close; a folder on a share that's dropped says it can't be reached, with Try Again, not that it doesn't exist; undoing or redoing a folder's rename takes the tabs in it along; the utility panel comes back at its height, even when taller than half the window; videos and PDFs get thumbnails (only the first type a thumbnailer names was read); files written in place show their new size, date and thumbnail; a zip keeps its comment when it's changed. Then: Extract To names the archives it extracts, and the new side's folder window has a Choose button; tabs that close because their drive was pulled out (or a share dropped) say why; a write that fails because the stick or share went away says so, not "No such file or directory"; a search of the whole computer passes by /proc and /sys, and its status line shortens a deep folder so the count stays in sight; the Find, Select Matching and Copy Names As boxes offer earlier entries in a list rather than filling them in (typing "plan" and pressing Enter looked for an earlier "plan-newer"). Thumbnails are written with their text plain, as GLib reads them: compressed, GNOME's programs took them all for out of date. A file opened from a collection opens as itself, not as the collection's link, so an editor that saves by replacing the file changes the real one. Files dragged from another program into an open zip, 7z or tar are added to it (they were refused), and the status bar calls only archives that can't be changed read only. The launcher entry names one main menu category, so menus list CargoHatch once. Done in v0.9.7: a new file (File → New File) opens in its program once its name is confirmed with Enter (FCMD-02), and empty files open with the program for their name's type rather than the web browser. Last round, in v0.9.12: startup with a 50,000-file folder re-measured at 0.49 s (0.4 s on 12-03), so left alone; mainwindow.cpp, the file changed most, split again into mainwindow_menus.cpp and mainwindow_drives.cpp (ee3d816, a pure move, 2,597 → 1,974 lines); in a narrow list the Name column gives way so Size and Type stay in view, keeping the width that was set; a side's only tab shortens its name rather than scroll. Its four hand checks passed by hand on 2026-12-08.

**Good to have**

- [x] LOOK-06 (translations, following the language Omarchy is set to, as its own apps do): done, in all 50 of its languages The translations are machine-made; a native speakers' review was taken off the hand checks on 2026-12-07, as none is at hand.
- [ ] The Omarchy package published (omarchy-pkgs PR #3789), so 1.0 installs with `omarchy-pkg-add cargohatch`.

**Not needed for 1.0**: customisation (CUST), scripting (SCR), metadata and tags, FTP, admin mode (LST-22), viewer plugins (VWR-21, VWR-22) and the other distributions (CFG-18, CFG-19).

## Suggested order (a design choice; the user decides)

Revised 2026-12-08, after v1.0.0. Every open item is in one wave, and each wave is meant to be one release (1.1, 1.2 and on). A wave mostly builds on the ones before it, but the small items inside a wave can come in any order. The window, viewer and archive steps are broken down further below.

Before 1.0 (all done, see [Done by release](#done-by-release)): finishing archives, the everyday gaps, the preferences window and sessions, find, duplicates and sync, and the [Road to 1.0](#road-to-10).

1. **v1.1, more people, and what the hand checks found:** CFG-18 (an AppImage for other distributions, built beside the Arch package) with CFG-09 (an update check, which only the AppImage needs; pacman updates the Arch package), and an itch.io page that offers both. With them, the small things seen in the 1.0 hand checks: NAV-22 (start for "Show in folder" while closed), NET-15 (a share shown by its name), TREE-11 (no Cut or Delete on a whole drive in the tree), VWR-20 (the image viewer follows changes on disk), and VIEW-25 (frozen Name column, already wanted).
2. **v1.2, getting around faster:** NAV-11 (Quick Go: type to jump to a folder from history, favourites and aliases) first, then NAV-05 (location bar buttons), NAV-12 (lock a tab inside a folder), NAV-20 (what the › menus list), SEL-12 (prefixes in the type-ahead field: `/` an alias, `\` a filter, `?` a search; `>` for commands is SEL-16 in wave 11), SEL-09 (go to the first, next or last selected), TREE-02 (the tree marks the way to every open tab), TREE-05 (branches pinned open), TREE-07 (a tree that doesn't follow).
3. **v1.3, filters and selection:** FILT-06 (a rule builder for name, size, date, type and content) first, as everything here uses it: FIND-02 (advanced find), SEL-03 (advanced select), FILT-07, COPY-12 and DEL-07 (filtered copy and delete). Then the small ones: FILT-04, FILT-05, FILT-08, SEL-04, SEL-06, SEL-07, SEL-08, SEL-13, SEL-14.
4. **v1.4, thumbnails and the look of the list:** VIEW-08 (thumbnail size with Ctrl+wheel, labels, borders), VIEW-09 (fit or fill), VIEW-11 (folder pictures), VWR-11 (text thumbnails), VWR-09 (audio tags and waveforms). Then the column and row choices: VIEW-03 (per-column appearance), VIEW-04 (size and date graphs), VIEW-05 (Today, Monday…), VIEW-06 (grid lines), VIEW-07 (full-row select, tick boxes), VIEW-12 (tiles), VIEW-18 (hide extensions), VIEW-20 (hover details per type), VIEW-23 (copy a column), SORT-04 (sort past "The "), SORT-07 (links to folders sort as folders).
5. **v1.5, new ways to list:** VIEW-14 (Flat View: every file in every sub-folder), VIEW-15 (grouping by any column), VIEW-13 (folders that open in place), SORT-05 (an order of your own, dragged into place).
6. **v1.6, folder formats:** FMT-01 (a folder's view, columns, sort, grouping and filters kept together) then FMT-02, FMT-03, FMT-04, FMT-05, FMT-06, FMT-07, FMT-08 and FILT-02, after waves 3 to 5 so formats cover filters, thumbnails and grouping. LST-18 (styles) follows, since its format lock needs them.
7. **v1.7, big jobs,** building on 1.0's queues, error window and undo: COPY-04 (copy only what's newer), COPY-09 (count first), COPY-20 with TREE-06 (spring-loaded folders when dragging), COPY-05 (keep owners, extended attributes and ACLs), COPY-13, COPY-19, DEL-03, DEL-04, COPY-14, CFG-08 (sleep or shut down after a job), LOOK-05 (a sound when it's done).
8. **v1.8, metadata, tags and labels:** FCMD-06 (reading and writing EXIF, ID3 and document tags, through one library chosen here) unlocks REN-07 (names from tags), FCMD-23 (dates from date taken, and shifting dates), LST-10 (the metadata pane) and VIEW-24 (ratings). Then FCMD-05 (labels, in extended attributes) with FILT-09, FCMD-04 (comments), VIEW-17 (git status overlays), CFG-14 (cloud sync status). Renaming grows with it: REN-08 (into sub-folders, matching files together), REN-11 (rename macros), REN-14 (type a path while renaming to move).
9. **v1.9, the rest of the viewer** (steps under [The viewer](#the-viewer-vwr-in-order)): VWR-17 (slideshow), VWR-18 (rotate, crop, save as), VWR-19 (histogram, magnifier), VWR-03 (the viewer and the list follow each other), VWR-06, VWR-10 (Office documents), VWR-07 (text viewer), VWR-04, VWR-13. With them: FCMD-11 (convert and resize pictures), FCMD-17 (play sounds), FTYP-04.
10. **v1.10, drives and remote places:** NAV-06 (drive buttons), COLL-03 (a This Computer page), TREE-08, then NET-01 (SFTP and FTP of its own) with NET-02 (the address book) and NET-08 (passwords in the desktop's keyring), NET-11 (edit a remote file, upload when saved), NAV-17, NET-12, NET-03. FTP extras last, as FTP is fading: NET-06, NET-07, NET-10, NET-04, NET-05, NET-09, NET-13.
11. **v1.11, customisation:** CUST-05, CUST-06 and CUST-07 (commands: what a button or key runs) first, then SEL-16 (`>` in the type-ahead field), as the rest put commands somewhere: CUST-01 (editable tool bars and menus) with CFG-20 (Alt-click to edit them), CUST-10 (right-click menus), CUST-08 (keys inside the app; system-wide keys go through Hyprland's own bindings) with REN-13, CUST-09 (mouse actions), CUST-12, CUST-14, CUST-03, CUST-04, CUST-13. File types: FTYP-01, FTYP-02, FTYP-03.
12. **v1.12, scripting and plugins:** SCR-08 (a command-line tool that drives the running app over a socket) first; then SCR-05 (the expression language) with FILT-10 and SCR-06 (computed columns), SCR-01 (script add-ins), SCR-02 (events) with CLIP-06, SCR-03, SCR-07, SCR-09, SCR-10, SCR-04, SCR-11 (status bar), CFG-12, CFG-10. Plugins once scripting has settled what they need: VWR-21 and VWR-22 (viewer plugins and the kit for other authors), ARC-08 (archive and place plugins, perhaps never: libarchive and gio cover most).
13. **v1.13, look:** LOOK-01 (themes), LOOK-02, LOOK-03, LOOK-04, VIEW-21, VIEW-19, VIEW-22.
14. **Extras, at any point,** between the waves or with any of them: CLIP-02 (paste a picture or text as a file), CLIP-04, CLIP-05 (screenshots through the portal), FCMD-07 and FCMD-08 (split and join files), FCMD-14 (print or save a listing), FCMD-18 (type summary), FCMD-12 (set a picture as the wallpaper), COPY-18 (install fonts), CFG-02 (back up the settings), CFG-15 (outside tools).
15. **LST-22 admin mode:** working in system folders through a polkit helper. Large and security-sensitive, so late, and on its own.
16. **Other systems, undecided:** CFG-19 (Flatpak: doubtful, as its sandbox fights a file manager) and IDEA-38 (a Windows version), to be decided once the AppImage and the itch page show who asks for them.
17. **Little use under Wayland and Omarchy, perhaps never:** LST-14, LST-15, LST-17, LST-28, LST-30, LST-32 (see the window order below), CUST-02 (floating tool bars: Wayland won't place them), CUST-11 (Windows only), CFG-04 and FAV-05 (a tray icon and its menu, which Omarchy's own apps don't have), CFG-05 (a global key: one Hyprland binding does it, so document that instead), CFG-06 (the desktop: Omarchy has none).

### The Lister window (LST), in order

A design choice. Each step builds on the ones before.

1. **Keyboard and small window choices** (all small; done): LST-27 and LST-33 together (commands to put the keyboard in the left or right files, the tree, the location bar or the viewer pane; and whether Tab moves between sides or through every part of the window), LST-16 (window title: folder, full path or layout name), LST-12 (status bar on or off, one for each side in a dual display), LST-23 (a read-only side, which refuses to change files), LST-29 (light or dark regardless of the system theme, for use outside Omarchy), LST-31 (layout folders, and hiding layouts from the menu).
2. **LST-05 turning on the dual display** (done): choose what the new side shows (the same folder, a set folder, or a tab group) and whether it becomes the source.
3. **LST-24 Navigation Lock, then LST-25 paired folders (done):** both sides move in step through matching folders, for comparing two copies of a tree; then folders that pair up by themselves (a project and its backup), which turn on the dual display and the lock.
4. **LST-13 jobs bar (done):** running copies, moves and deletes in a bar at the bottom of the window rather than separate progress windows. It comes into its own with COPY-07 (copy queues), so the two go together.
5. **LST-18 styles:** named arrangements of the panels (tree, viewer, status bar, dual or not), picked from a menu. Its format-lock part waits for folder formats (FMT-01), and its toolbar part for toolbars (CUST).
6. **LST-11 utility panel (done):** a panel at the bottom for Find, Sync, Duplicates and the logs. It's a home for those features, so it's built along with the first of them (FIND-01 find, FIND-07 duplicates, FIND-09 sync), not before.
7. **LST-10 metadata pane:** editing tags and properties of the selection. It needs a metadata library (for pictures, music and documents), shared with REN-07 (names from metadata) and the metadata columns, so it goes with them.
8. **LST-22 admin mode:** working in system folders through a polkit helper, with a time limit. Large and security-sensitive, so last.
9. **Little use under Wayland and Omarchy** (kept as ideas for now): LST-14 (minimise, tile and cascade from inside the app: Wayland leaves that to the compositor, and Hyprland tiles anyway), LST-15 and LST-32 (placing windows at set positions: Wayland doesn't allow it), LST-17 (toolbars in the title bar: Omarchy's windows have no title bars), LST-28 (animated navigation) and LST-30 (spacing schemes), which Omarchy's own apps don't have either.

### The viewer (VWR), in order

A design choice. Each step builds on the ones before.

1. **Viewer pane polish** (all small): VWR-14 (refresh when the file changes, move on when it's deleted), VWR-16 (video's first frame, play by itself), VWR-15 (zoom, rotate and flip in the pane), VWR-12 (no previews in chosen folders, such as network shares).
2. **VWR-05 QuickShow (done):** Space for an instant full-size preview. Reuses the pane's previews in a frameless popup, and settles keys and focus before a separate window.
3. **VWR-08 image formats (done):** declare qt6-imageformats (WebP, TIFF, TGA and more; installed here but not required by the package), camera RAW through the embedded JPEG LibRaw already pulls out, then external converters. Every later viewer gains from it, so it comes before the standalone viewer.
4. **VWR-02 standalone image viewer (done):** fit, zoom, full screen, next and previous in the folder, checkerboard behind transparency, reusing VWR-15's zoom and rotate. Then VWR-17 (slideshow), VWR-18 (rotate, crop, save as) and VWR-19 (gamma, histogram, magnifier).
5. **Viewer and window together:** VWR-03 (the viewer follows the selection and the selection follows the viewer), VWR-06 (mouse: edge clicks, wheel actions).
6. **Media:** VWR-09, audio tags in the pane from Qt Multimedia (no new dependency), and video thumbnails with ffmpegthumbnailer. The thumbnail half belongs with VIEW-10 (the thumbnail cache), so VIEW-10 comes with it.
7. **VWR-10 Office documents:** converted to PDF by LibreOffice when it's installed, then shown by the PDF preview already there. If VWR-21 (viewer plugins) comes first, this can be its first plugin.
8. **VWR-07 text viewer:** a window with find, go to line, hex mode and encoding detection. Large, and the pane already covers reading.
9. **VWR-21 viewer plugins, then VWR-22 the kit for other authors:** more file types as plugin libraries to turn on or leave out, once the built-in viewers have settled what a preview needs, with every plugin of ours tested against each release. VWR-10 can be the first. The kit follows once the interface has settled, so outside authors can test against current and coming versions.
10. **Last:** VWR-11 (text thumbnails, with VIEW-10), VWR-04 (marked pictures; its "send to a collection" waits for collections), VWR-13 (map lookup of GPS, which needs EXIF reading and an online service).

### Archives (ARC), in order

A design choice. Each step builds on the ones before. libarchive, which pacman itself needs and so is on every Arch system, reads zip, 7z, rar, tar.gz/xz/zst, iso and more, and writes zip (with AES-256 passwords), 7z and tar. So formats need no plugins. 7-Zip, optional, covers what libarchive can't: encrypted 7z and rar, split volumes, and quick changes to an existing archive.

1. **ARC-01 browse into archives (read-only; done):** Enter or a double-click goes into an archive as if it were a folder, and Backspace comes back out. Names, sizes and dates show in the usual columns, with sorting and filtering, and the viewer pane and QuickShow preview files inside. The file list has only ever shown local folders, so this is where it learns to list something else. Remote places (NET) and phones (ARC-09) reuse that later, so it's worth doing carefully first.
2. **Getting files out (done):** ARC-10 (open a file from inside: it's extracted to a private temporary folder and opened in its application) and ARC-04 (extract here, to a folder named after the archive, or to the other side; several archives at once; with the copy progress window and the when-a-name-is-taken choices). Copying or dragging out of a browsed archive, COPY-15's extracting half, comes with it.
3. **ARC-11 encrypted archives (done):** ask for the password when going in or extracting. Password-protected zips are common in downloads, so this comes before making archives.
4. **ARC-02 create archives (done):** zip, 7z or tar.gz/xz/zst; compression level; paths kept or not; one archive per item; the archive dated as its newest file; a zip password. Then ARC-12 (split volumes and encrypted 7z, through 7-Zip; done), and ARC-14 (opening a set of parts; done).
5. **ARC-13 and ARC-05, the archive menu (done):** Extract To… (choose the folder), then the commands of steps 2 and 4 in a submenu of the right-click menu, plus Archive and Email (COPY-17). ARC-12 (split volumes and encrypted 7z through 7-Zip) can come before or after.
6. **ARC-03 changing archives (done; checkout split out as ARC-15, new folders and duplicates as ARC-16, moving out as ARC-17):** copying or dragging into an archive (COPY-15's other half), and deleting and renaming inside. A new archive is written beside the old one and renamed over it, so a pulled USB stick never leaves half an archive, or 7-Zip updates it in place when it's installed. Checkout (edit a file from inside and put it back when it's saved) comes last in this step. The largest and riskiest step, so it waits until the reading side is settled.
7. **Details (done):** ARC-07 (packed size, ratio, CRC and method, as columns and in the item's details) and ARC-06 (zip comments). Both read the zip's own directory, which libarchive doesn't give.
8. **Archives elsewhere, each with its own feature:** TREE-09 (archives in the folder tree; done), NAV-04 (archives in the path field's menus; done), FIND-01 (searching inside archives, with Find), CLIP-02 (pasting as a zip).
9. **ARC-09 phones and cameras (done):** through gvfs (mtp, gphoto2 and afc), listed with the drives. Independent of the other steps, so it can come at any point.
10. **Last, perhaps never:** ARC-08 (a plugin API). libarchive covers the formats and NET covers remote places, so little would need it.

## Done by release

- **v0.1.0** (pre-release, 2026-11-21): LST-01/02/03/04/06/07/19/20 (in part)/21/26 (in part), TAB-01/02/04/05/07/08/09/10/11/12/13/15/18/19, NAV-01/02
- **v0.2.0** (first public release, 2026-11-27): VIEW-01, VIEW-02 (in part), SORT-01/02/03, COPY-01/02/03/08, DEL-01/02, SEL-01/02, REN-01, FCMD-01, CLIP-01/03, FILT-01/03, SEL-11, CUST-15, NAV-03/07, LST-08, TREE-01/03/04, FAV-01, CFG-16, LST-34, COPY-21/22, FCMD-20/21, NAV-08/18, LST-35, CUST-16/17, LOOK-07
- **v0.3.0** (2026-11-28): LST-09, VWR-01, REN-03, REN-04, REN-05, REN-10
- **v0.4.0** (2026-11-29): REN-06, REN-09, CFG-17, TAB-03, TAB-06, TAB-14, TAB-16, TAB-17
- **v0.5.0** (2026-11-30): TAB-20, TAB-21, NAV-15, NAV-19, VWR-14, VWR-16, VWR-15, VWR-12, LST-27, LST-33, LST-16, LST-12, LST-29, LST-31, LST-23, LST-05, LST-24, LST-25, VWR-05, VWR-08, VWR-02
- **v0.6.0** (2026-12-01): ARC-01, ARC-04, ARC-10, ARC-11
- **v0.7.0** (2026-12-01): ARC-02, ARC-05, ARC-13, ARC-12, ARC-03, COPY-15, ARC-14, COPY-17, ARC-17, ARC-16, ARC-15, ARC-07, ARC-06, TREE-09, NAV-04, ARC-09
- **v0.8.0** (2026-12-02): FCMD-13, FCMD-10, FCMD-03, FCMD-09, FCMD-02, FCMD-19, FCMD-22, COPY-11, DEL-05, DEL-06, NAV-13, NAV-14, NAV-16, NAV-09, NAV-10, REN-12, REN-02, TREE-10, FAV-06, SEL-15, SORT-06, COPY-23, CFG-01, TAB-22, CFG-13, CFG-07, CFG-03, LST-36, LST-37, FAV-03, FAV-04, FAV-02
- **v1.2.0** (2026-12-10): NAV-11 (Quick Go), NAV-05, NAV-12, NAV-20, SEL-12, SEL-09, TREE-02, TREE-05, TREE-07, VIEW-26
- **v1.1.0** (2026-12-09): CFG-18 (AppImage), CFG-09 (update check, AppImage only), NAV-22, NET-15, TREE-11, VWR-20, VIEW-25; itch.io page files
- **v1.0.0** (2026-12-08): the first full release: the Road to 1.0 done (no changes since v0.9.12)
- **v0.9.12** (2026-12-08): the last round of the 1.0 polish pass: narrow lists keep their columns in view, a lone tab shortens its name
- **v0.9.11** (2026-12-07): FCMD-24 log lines name what and where, COPY-24 unfinished copies offered for removal
- **v0.9.10** (2026-12-06): ARC-15 Open With for files inside archives
- **v0.9.9** (2026-12-06): LOOK-06 fixes: changing language while running (a crash switching to Arabic, text left in the old language)
- **v0.9.8** (2026-12-06): LOOK-06, CargoHatch in all 50 of Omarchy's languages
- **v0.9.7** (2026-12-05): ARC-18, TREE-12, FCMD-02 opening new files once named, Open With naming same-named programs apart
- **v0.9.6** (2026-12-05): NAV-21, COPY-25, CFG-21, CFG-22, and more of the 1.0 polish pass (see Road to 1.0)
- **v0.9.5** (2026-12-03): VIEW-16, and the first part of the 1.0 polish pass (see Road to 1.0)
- **v0.9.0** (2026-12-02): LST-11, FIND-01, FIND-03, FIND-06, FIND-10, SEL-10, FIND-05, FIND-07, FIND-08, FIND-09, SEL-05, COLL-01, COLL-02, COPY-16, FIND-04, COPY-10, FCMD-16, FCMD-15, COPY-07, LST-13, VIEW-10, NET-14, CLIP-07 (checked by hand)

---

## Appendix: column ideas

- **File basics:** name, size, type, modified, created, accessed, attributes, extension, description, owner, full path, path length, parent folder, link target, status, size on disk, relative size, relative dates, folders
- **Pictures:** width, height, bit depth, dimensions, date taken, camera make and model, lens, aperture, shutter speed, ISO, white balance, exposure, focal length, flash, metering
- **Audio and video:** title, artists, album, album artist, year, track, disc, genre, BPM, duration, bit rates, sample rate, codecs, frame rate, languages and stream counts, HDR, encoder
- **Documents:** authors, title, subject, category, pages, comments, created, last saved, last edited by, creating program, protected
- **Programs:** description, version, product name, company, copyright
- **Hashes:** MD5, SHA-1, SHA-256
- **Other:** font name, physical size, group
