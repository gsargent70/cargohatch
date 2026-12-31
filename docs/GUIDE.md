# CargoHatch User Guide

CargoHatch is a file manager for people who move a lot of files around: two
sides of tabs, a source and a destination, and a key for almost everything.
This guide goes through what it can do and how to use it, a task at a time.

Every key is also listed under **Help → Keyboard Shortcuts** (F1), which you
can search and keep open beside the window while you try things. This guide
is under **Help → User Guide** (Shift+F1) as well, and opens at the part
about where you are: Shift+F1 in the file list opens it at *Seeing your
files*, on a Preferences page at that page's part, and in a dialog or panel
at the part about it.

**Help → Search Help** (Ctrl+F1) answers a question such as "undo a copy" or
"rename several files" with the menu commands and the parts of this guide
that fit, best first. Every word you type must be there, except small words
like "how" and "a". Press Enter, or click, to run the command or open the
guide there; a command that can't be used just now is greyed out.

In the guide's window, **Open in Browser** shows the same guide on the CargoHatch website, for
the version you have, at the section you're reading. If no browser opens, the
window gives the address to copy.

![CargoHatch with two sides, the folder tree and the viewer pane](screenshot.png)

## Contents

- [The window](#the-window)
- [Sides, source and destination](#sides-source-and-destination)
- [Tabs](#tabs)
- [Windows and layouts](#windows-and-layouts)
- [Getting around](#getting-around)
- [Favourites and folder aliases](#favourites-and-folder-aliases)
- [The folder tree](#the-folder-tree)
- [Seeing your files](#seeing-your-files)
- [The viewer pane](#the-viewer-pane)
- [Selecting and finding](#selecting-and-finding)
- [Copying and moving](#copying-and-moving)
- [The clipboard](#the-clipboard)
- [Deleting](#deleting)
- [Renaming](#renaming)
- [Undo and the log](#undo-and-the-log)
- [Creating folders and files, and opening a terminal](#creating-folders-and-files-and-opening-a-terminal)
- [Settings](#settings)
- [Starting CargoHatch](#starting-cargohatch)

## The window

From the top, a CargoHatch window has:

- **The menu bar.** File acts on the selected items, Edit copies, moves,
  selects and finds, View changes what you see, Go moves between folders,
  Tabs holds every tab command, Favourites your saved places, Window your
  windows and layouts, Settings every choice that stays set, and Help this
  guide.
- **The favourites bar**, if you turn it on (Ctrl+Shift+B).
- **One or two sides**, each with its own row of tabs, a location bar with
  back, forward and up buttons, and the file list.
- **The folder tree** (F9) and **the viewer pane** (F11), if they're on.
- **The status bar**, with how many items there are, how many are selected,
  and anything that went wrong. An error clears on the next key or click,
  or by itself after eight seconds.

**View → Status Bar** chooses **One for the Window**, the usual bar along
the bottom; **One for Each Side**, a line under each side's files with that
side's own count; or **Off**. Messages and errors still show along the
bottom while they last, whichever you choose.

**Preferences → Windows → The title shows** **The folder's name** or **The
full path** of the source side's folder. A window opened from a layout, or
saved in one, starts its title with the layout's name while **Show the
layout's name in the title** is on.

**Preferences → Appearance → Theme** decides between light and dark.
**Follow the desktop theme** uses the Omarchy theme, or, without Omarchy,
the desktop's own light or dark setting. **Always dark** and **Always
light** keep to one: when the Omarchy
theme is the other kind, CargoHatch uses colours of its own, with the
theme's accent.

**View → Bigger Text** (Ctrl+=) and **Smaller Text** (Ctrl+-) change the
size of the text in the file lists and the folder tree, in every window,
and their small icons grow and shrink with it; **Normal Text Size** (Ctrl+0)
puts it back, and Ctrl with the mouse wheel over the files does the same.
The size is kept for next time, and Preferences → Appearance
has it too, with **Reset Appearance**, which puts the theme and the text
size back as they were at first without touching any other setting.

### Window styles

A **window style** is how a window is arranged: one side or two and how
they're split, the folder tree, the viewer pane, the utility panel, and the
size of each. **View → Window Style** lists them; pick one and the window
takes that arrangement, while your folders and tabs stay where they are. The
one your window has now is ticked.

It starts with **One Side**, **Two Sides**, **Tree and Files** and **Tree,
Files and Viewer**. To add your own, arrange the window the way you want it
and choose **Save Window as Style…**. The name of one that's already there
replaces it. Your own styles also keep whether each side has **Keep Formats
on This Side** on. Sizes are kept as a share of the window, so a style suits
a small window and a large one.

**Edit Styles…** renames, reorders and deletes them. Every window has the
same list. What all windows share, such as the status bar and the favourites
bar, isn't part of a style. To bring back folders and tabs too, save a
[layout](#windows-and-layouts) instead.

### The keyboard in the window

**Go → Move the Keyboard To** puts the keyboard in one part of the window:
the **Left Files** or **Right Files** (**Top Files** and **Bottom Files**
when the sides are stacked; asking for the second side turns on the dual
display), the **Folder Tree** (Ctrl+Shift+E), the **Location Bar**, ready
to type a path, or the **Viewer Pane**, where the arrow keys scroll what it
shows. The tree and the viewer pane are shown if they weren't.

**Next Part of the Window** (Ctrl+F6) and **Previous Part of the Window**
(Ctrl+Shift+F6) go round the parts showing: the trees, the files of each
side, then the viewer pane.

**Preferences → Mouse and keyboard → The Tab key** decides what Tab does.
**Switches between the sides**, the usual way, makes Tab in a file list go
to the other side's. **Moves through the window** makes Tab and Shift+Tab go round the same parts
as Ctrl+F6, from any of them.

Each tab has a right-click menu, and so does the file list: on items it
offers what you can do with them, and on empty space it offers to create a
folder, paste, copy the folder's path, open a terminal, select, change the
view and the sort, and add the folder to your favourites.

## Sides, source and destination

**View → Dual Display** (Ctrl+Shift+D) shows two sides. **View → Dual Display
Layout** puts them **Side by Side** or **Stacked**, and **Switch Layout**
(Ctrl+Shift+L) swaps between the two. Drag the line between the sides to
size them, or use **Even Split** (Alt+=), **Widen This Side** (Alt+]) and
**Narrow This Side** (Alt+[).

The side you're working in is the active one; **Go → Other Side** (Tab)
moves to the other. (Tab can go round the whole window instead: see The
keyboard in the window.) The active side is the **source** and the other is the
**destination**: **Edit → Copy to Other Side** (F5) and **Move to Other Side**
(F6) take the source's selected items to the destination's folder. Each
side shows which it is.

**Preferences → Windows → Turning on the dual display** decides what the
other side shows when you turn it on from the View menu:

- **Keep the Other Side's Tabs**: the usual way. The side comes back with
  the tabs it had last time, or with this folder the first time.
- **Show the Same Folder**: its tab goes to the folder you're in.
- **Show a Set Folder…**: asks for a folder, such as Downloads, and the
  side always opens there. The menu shows the folder once it's set.
- **Show a Tab Group**: the side gets the tabs of a saved tab group (see
  Tab groups), in place of its own, apart from locked ones. It says No tab
  groups saved until there are some.

With **Make the New Side the Source** on, the side that appears becomes the
active one and the source, ready to copy from; otherwise you stay where you
were, and the new side is the destination.

Normally the roles follow you, so whichever side you click in is the
source. **View → Source and Destination** can fix them instead:

- **Follow the Active Side**: the usual way.
- **Keep This Side as Source**: this side stays the source while you work
  in the other one. F5 and F6 still copy from here, and the menus say
  **Copy from Source Side**, so you can browse the destination while the
  selection waits.
- **Keep This Side as Destination**: this side stays the destination.

Two more commands work between the sides:

- **Go → Swap Folders with Other Side** (Ctrl+U) trades the two folders.
- **Go → Show This Folder on Other Side** (Ctrl+Shift+O) opens the same
  folder over there.

With only one side showing, separate windows can play the two parts: turn
on **Preferences → Windows → Pair windows as source and destination**. The
window you use becomes the source and the one you used before it the
destination, so F5 in one window copies to the folder in the other. **View
→ Source and Destination** can keep a window in its role, and a window kept
as the destination copies and moves from the source window: its menus say
**Copy from Source Window**.

### Moving in step: the Navigation Lock

**Go → Navigation Lock** (Ctrl+Shift+K) makes both sides move together,
for going through two copies of the same folders, such as a project and its
backup. Go into `src` on one side and the other side goes into its own
`src`; go up, back or anywhere else and it follows the same way. Either
side can lead. Turning the lock on turns on the dual display if it's off,
and turning the dual display off turns the lock off.

The two sides don't need to be in folders of the same name. The lock
remembers where each side was when it went on, and the other side always
goes to the matching place under its own folder. If you go above where the
lock started, both sides go up together.

When the other side has no matching folder, it stays where it is and the
status bar says so. The status bar then shows **Navigation Lock, out of
step** instead of **Navigation Lock**. Going back to a folder both sides
have puts them in step again. A tab locked to its folder (see [Locking
tabs](#locking-tabs)) doesn't follow either. Switching to another tab on
either side starts the lock again from the two folders showing.

### Paired folders

Some folders belong together, such as a website and the copy on its
server's mount, or a project and its backup. Pairing them lets the other
side show one whenever you're in the other:

- **Go → Paired Folders → Show the Paired Folder on Other Side**
  (Ctrl+Shift+P) shows the partner of the folder you're in on the other
  side, turning on the dual display if need be.
- **Go → Paired Folders → Pair This Folder with Other Side's…** pairs the
  folders the two sides are showing now.
- **Go → Paired Folders → Edit Paired Folders…** lists every pair, to add,
  change or delete them.

The folders inside a pair are paired too: `~/site/css` pairs with
`/mnt/backup/site/css`, and so on, both ways. A pair can also work by
itself: tick **Going into either one shows the other on the other side**
and the partner opens as soon as you go into either folder from outside the
pair. Moving about inside the pair afterwards leaves the other side alone.
Under that, **Turning on the dual display if need be** decides whether it
may turn the dual display on, and **And turning on the Navigation Lock**
locks the two sides together once they're showing.

For many folders that pair up the same way, tick **Match the first as a
pattern**. The first folder is then a regular expression for the whole path,
and in the second, `\1` to `\9` stand for what its brackets matched. For
example, `/home/me/src/(.*)` pairs with `/mnt/mirror/\1`. Pattern pairs
work one way, from the folders that match.

## Tabs

Each side has its own tabs, each with its own folder, history, view and
sort.

- **Tabs → New Tab** (Ctrl+T), or the + button, or a double-click on the
  empty part of the tab bar.
- **Tabs → Duplicate Tab** opens another tab on the same folder.
- **Tabs → Close Tab** (Ctrl+W), the tab's close button, or a middle-click.
- **Tabs → Recently Closed Tabs** lists the tabs you closed; **Reopen Last
  Closed Tab** (Ctrl+Shift+T) brings back the last one, with its history.
- **Tabs → Next Tab** (Ctrl+PgDown) and **Previous Tab** (Ctrl+PgUp) go
  along the row.
- **Tabs → Switch Tab** (Ctrl+Tab) opens a switcher with the tabs you used
  most recently first. Hold Ctrl and press Tab to move down the list, or
  Ctrl+Shift+Tab to move up, and let go of Ctrl to switch.
- **Tabs → All Tabs** (Ctrl+Shift+A) lists every tab on the side, as does
  the list button on the tab bar, which helps when there are more tabs than
  fit.
- **Tabs → Move Tab to Other Side** (Ctrl+Shift+M), or drag a tab across.
  Dragging also reorders tabs.
- **Tabs → Split Tabs to the Right** moves the current tab and every tab
  after it in one go. **To the Other Side** turns on the dual display if
  it's off and puts them there, after any tabs that side already has. **To
  a New Window** opens a window with them instead. The tabs before stay
  where they are, so it isn't available on the first tab. Tabs keep their
  history, views, names, colours and locks. Links between the sides are
  dropped, since the linked tabs would no longer face each other. The same
  choices are on a tab's right-click menu, for that tab.
- **View → Tab Position** puts the tabs at the **Top**, **Bottom**, **Left**
  or **Right** of each side. Down the left or right, names read level and
  line up at the left, like a list.

### Naming and colouring tabs

**Tabs → Rename Tab** gives a tab a name of its own; leave the name empty to
show the folder's name again. **Tabs → Colour** gives it one of the theme's
colours (**No Colour**, **Red**, **Orange**, **Yellow**, **Green**, **Cyan**,
**Blue** or **Magenta**). **Use This Colour for This Folder and Below**
colours every tab that opens there or in a folder inside it, and **Forget
the Colour for This Folder** removes that rule.

**Preferences → Tabs → Tab Colour Rules…** lists the rules, in order: the first one that matches a tab's
folder gives it its colour, and a colour picked for one tab, or one from its
[format](#folder-formats), comes before them all. **Add** makes a new rule and **Add Current Folder** one for the
folder you're in; double-click a folder to change it, using `*` and `?` as
wildcards and `~` for your home folder, and pick its colour beside it.
**Move Up** and **Move Down** change the order, and **Remove** takes a rule
away. Nothing changes until you press OK.

### Locking tabs

**Tabs → Lock Tab** keeps a tab on its folder, so you can't lose it or close
it by mistake. A locked tab shows a padlock.

- **Unlocked**: the usual tab.
- **Locked**: the tab stays on its folder. Opening another folder from it
  opens a new tab beside it.
- **Locked, Changes Allowed**: you can browse away from the folder, but the
  tab can't be closed, and its right-click menu can take it back to the
  folder it was locked on.
- **Locked, Reusing One Tab**: like Locked, but the other folders all open
  in one tab beside it, rather than a new tab each time.

**Read Only**, at the bottom of the same menu, locks the files rather than
the folder. Nothing in a read-only tab can be renamed, deleted, cut,
created or moved out, and nothing can be pasted, dropped or copied into it;
files can still be opened, and copied or dragged elsewhere. The status bar
says **Read only**, and the choice is kept with the tab. It's a guard for
browsing a backup or someone else's files: the same folder in another tab,
or in another program, can still be changed.

**Keep This Format** keeps the tab's view as it is, whichever folder it goes
to; see [Folder formats](#folder-formats).

**Keep Inside This Folder**, last in the same menu, fences the tab in: it
can go anywhere inside the folder it's in now, but not above or beside it.
Up stops there and **Go → Root** goes there; going anywhere outside it, by
the location bar, the tree, Back or a favourite, is refused with a message.
The menu then says **Keep Inside** and the folder's name; choose it again to
let the tab out. It's kept with the tab, like the locks.

### Home folders and linked tabs

Each tab has a home folder, the one it first opened. **Tabs → Go to the
Tab's Home Folder** (Alt+Home) goes back there, and **Make This Folder the
Tab's Home** changes it.

**Tabs → Link with Other Side's Current Tab** pairs the tab with the one
showing on the other side. Switching to either brings the other forward
too, so a pair of folders you work between stays together. The same command
unlinks them.

### Tab groups

A tab group is a named set of tabs, with their folders, views, locks,
colours and links. **Tabs → Tab Groups → Save Tabs as Group** saves the
window's tabs. **Open Group** replaces the unlocked tabs with the group's,
**Add Group's Tabs** adds them to the ones already open, and **Delete
Group** forgets one.

Choices for tabs are under **Preferences → Tabs**: **Show the new tab
button**, **Close buttons on tabs**, **Open new tabs next to the current
one**, **Switch to an open tab instead of duplicating it** (opening a folder
that's already open in a tab goes to that tab) and **Closing the last tab
closes the window**; and under Mouse and keyboard, **Double-clicking a tab
closes it** and **Ctrl+Tab opens the tab switcher** (otherwise Ctrl+Tab
goes to the next tab).

**Close Tabs When Their Drive Is Removed** (on to begin with) closes the
tabs showing a folder on a USB stick, another drive or a network share as
soon as it's ejected, unmounted or disconnected, locked tabs included.
They go on the list of closed tabs, so **Reopen Closed Tab** brings them
back once the drive is back. A side's only tab can't close, so it goes to
your home folder instead.

**Preferences → Tabs → Tab Sizes…** sets how wide tabs are. The tabs in the
window change as you choose, so you can see the effect before pressing OK.
Cancel puts them back as they were.

- For tabs along the top or bottom:
  - **Make every tab the same size**: tabs are **As wide as the widest**,
    or all one **Width**.
  - **No wider than** and **No narrower than** set limits on how wide a tab
    can be. Longer names are shortened in the middle. A set width ignores
    these limits.
  - **Shrink tabs to fit before scrolling**: when there isn't room for
    every tab, they get narrower first, down to the narrowest size allowed.
    The bar only scrolls after that. With no narrowest size set, a side's
    only tab shortens its name as far as it needs to, so the bar never
    scrolls to show one tab. Turn this off and the bar scrolls as soon as
    the tabs don't fit.
- For tabs down the side, every tab is as wide as the widest name, up to
  240 pixels, or all one **Width**. You can also drag the edge between the
  tabs and the files to set the width, which changes it in every window.
  Double-click that edge to go back to fitting the names.

**Restore Defaults** sets every choice back to how tabs start out.

Further down **Preferences → Tabs** are more choices for tabs:

- **Show folder icons on tabs**: the folder's icon, which is the theme's
  own for Home, Downloads and the like. A locked or linked tab shows its
  padlock or link instead.
- **Number the tabs**: `1: src`, `2: Downloads` and so on, in order along
  the bar. The numbers update as tabs move.
- **Show drive names on tabs**: for a folder on another drive, such as a
  USB stick or a network share, the drive's name comes first:
  `[USBSTICK] photos`. Folders on the drive with the system or your home
  folder don't get one.
- **Update background tabs as files change**: on, as it starts, every tab
  keeps its list up to date as files are added, changed or removed, even
  tabs you can't see. Turn it off and only the tabs showing do; the others
  catch up when you switch to them. That saves work when many tabs show
  folders that change a lot, such as a downloads or build folder.
- **Switch to a tab when dragging over it**: hold dragged files over a tab
  and it comes to the front, so you can drop them into its folder. Choose
  how long you hold first: **After 0.4 seconds**, **After 0.7 seconds** (as
  it starts) or **After 1.5 seconds**, or **Never**, to drop onto the tab
  itself without it switching.
- **Shorten Long Names**: a name too long for its tab is cut **In the
  Middle** with "…" (so the start and end both show), **At the End** with
  "…", or **By Fading Out** towards the end.

## Windows and layouts

- **File → New Window** (Ctrl+N), and **Window → Duplicate Window** for one
  just like this.
- **File → Close Window** (Ctrl+Shift+W) and **File → Quit** (Ctrl+Q).
- **Window → Recently Closed Windows** lists the windows you closed, and
  **Reopen Last Closed Window** (Ctrl+Shift+N) brings the last one back, tabs
  and all.

The last window you close comes back the next time you start CargoHatch,
with its tabs, history, sides and panels, as long as **Preferences → Windows →
Remember a window when it's closed** is on. **Window → Save as Default Window** makes
this window the one new windows start from.

A **layout** is every open window at once. **Window → Layouts → Save Windows
as Layout** saves them under a name, **Open Layout** opens them again, and
**Delete Layout** forgets one. A layout can also be opened from the command
line, as `cargohatch --layout Work`.

A `/` in a layout's name puts it in a folder: `Work/Photos` is listed as
Photos in a Work menu. **Show in Open Layout** has a tick for each layout;
untick one to leave it out of Open Layout. A hidden layout still opens from
the command line, which suits one started from a key binding or a launcher.

## Getting around

### Opening things

- **File → Open** (Enter) opens every selected item: files in the
  applications set up for them, folders in new tabs after the current one.
  It asks first if that's more than ten items. A double-click opens the item
  you click; with **A single click opens items** ticked in Preferences (Mouse
  and keyboard), one click does, and Ctrl or Shift selects without opening.
  With that on, **Resting on an item selects it** selects what the pointer
  stays on for a moment (with Ctrl as well as the rest, with Shift the run up
  to it), and **Underline the name under the pointer** shows what a click
  would open. A click in Power mode only selects, either way.
  Files of one kind open together in one window of their
  application when it takes several at once, so ten photos open in one
  image viewer rather than ten.
- **Open With** on the right-click menu of files lists the applications
  that open them, the default first (two with the same name, such as two
  "Document Viewer"s, say which program each is); **File → Open With…** opens a window
  with every application, to find one by typing part of its name. Tick
  **Always open … files with it** there to make it the default for that
  kind of file, for the whole desktop.
- **File → Open in New Tab** (Ctrl+Enter) opens a folder in a new tab on
  this side, and **Open on Other Side** (Shift+Enter) on the other.

### Back, forward and up

- **Go → Back** (Alt+Left) and **Forward** (Alt+Right), or the mouse's side
  buttons anywhere in the window. Hold the back or forward button, or click
  its arrow, for the list of folders you went through. Turn on **Preferences → Mouse and
  keyboard → Shift+mouse wheel goes back and forward** to go back by rolling the wheel
  up with Shift held, and forward by rolling it down. (Turned on, Shift and the wheel no
  longer scroll the list sideways.)
- **Go → Up** (Alt+Up, or Backspace) goes to the folder above. The cursor
  lands on the folder you came from, framed in the accent colour, so you can
  see where you were.
- **Go → Root** (Ctrl+\\) goes to the top of the drive the folder is on, and
  from there to `/`.
- **Preferences → File lists → Select the first item in a folder** selects
  the first item each time a folder opens, so the keyboard can act on it
  straight away. **Preferences → Copying and moving → Select items copied
  or moved into a folder** selects
  them where they arrive, in every tab showing that folder, so you can see
  what came in.
- **Preferences → File lists → Show .. at the top of the list** adds a ".." item above
  everything else, whichever way the list is sorted. Double-click it, or
  press Enter on it, to go up. It's never selected, so Select All, copying
  and deleting leave it alone, and it isn't counted among the items.
- **Go → Go to Link Target** (Ctrl+Shift+G), with a link selected, goes to
  the folder of what the link points to and picks it out there, whether it's
  a file or a folder.

### Quick Go

**Go → Quick Go…** (Ctrl+G) opens a box near the top of the window. Type a
few letters of a folder's name and the list below it narrows to the folders
that fit, from your open tabs, aliases, favourites, frequent folders and
recent folders. The name counts most: a folder called what you typed comes
first, then one starting with it, then one with a word starting with it.
Type several words to narrow it further, in any order; case and accents don't
matter, so `resume` finds `Résumé`. A favourite is found by its own name too,
and an alias by its `~name`.

Up and Down move through the list. **Enter** goes to the highlighted folder,
**Ctrl+Enter** opens it in a new tab, and **Shift+Enter** shows it on the other
side. Escape closes the box and leaves everything as it was. You can also type a
whole path or an alias, such as `~downloads/old`; if it's a folder, it's offered
first.

### Folders that can't be read

When a folder can't be read, the list says why in a panel of its own: you
don't have permission to see inside it, it isn't there any more (deleted,
or on a drive that's gone), or an archive is damaged. The panel stays until
the folder can be read. **Try Again** reads it again once you've sorted it
out, for example after changing its permissions or plugging the drive back
in; **Go Up** goes to the folder above.

### The location bar

The location bar shows the folder as a row of buttons, one per folder in the
path. Click one to go there. Click › beside one for a menu of the folders
inside it, hidden ones below the rest; inside an archive, the folders in
it. With **Preferences → Folder tree → Archives** on, archives are
listed last, to go into like folders. After going up, the folders you came from stay in the bar,
dimmed, so you can click your way back down.

The › after `/`, the first one in the bar, lists your favourites and drives
before the folders in `/`, so it works as a quick way anywhere. It leaves out
the folders the system itself is spread over (`/bin`, `/boot`, `/dev`,
`/etc`, `/proc`, `/sys`, `/usr`, `/var` and the like) unless you're on your
way through one. **Preferences → Finding → The location bar's menu for /**
chooses what it lists: **List favourites**, **List drives**, **Also phones
and cameras not opened yet** (they're opened when chosen), and **List system
folders**.

**Go → Edit Path** (Ctrl+L), or a click on the bar's empty space, turns it
into a field to type a path in. Tab completes it, and Enter goes there; Esc
puts the buttons back. Typing a file's path opens its folder with the file
selected. Paths can start with `~` for your home folder, or with a folder
alias (see below); typing `~` on its own lists the aliases.

**Preferences → Finding → Path completion** sets how typing a path helps:
**Complete paths** fills in the rest of a name as you type, **Show a list**
shows the choices under the field, **Only when an arrow key is pressed**
waits for ↓ before showing it, and **Local drives only** leaves out network mounts,
which can be slow to read.

**View → Location Bar Buttons** picks the buttons around each location bar.
**Back**, **Forward** and **Up** sit before it and are on to start with; the
others sit after it: **Show This Folder on the Other Side**, **Swap Folders
with the Other Side**, **Dual Display** (turns the second side on or off) and
**Close Tab** (closes the tab the bar belongs to). Each does what its menu
command does, for the side its bar is on. The choice is the same in every
window and every tab.

### Inside archives

Opening a zip, 7z, rar or tar file (gzip, bzip2, xz and zstd ones too), an
ISO image, or a cpio, cab, lha or xar archive goes into it, as if it were a
folder. Its folders open the same way, **Go → Up** comes back out, and you
can type a path that goes inside one, such as
`~/Downloads/photos.zip/2024`. Documents that happen to be zips, such as
OpenDocument and EPUB files, still open in their applications.

Inside an archive you can sort, filter and find as in any folder, and the
viewer pane, QuickShow and the image viewer show what's in its files. The
status bar says when you're in one. Zip, 7z and tar archives can be
changed too (see [Changing archives](#changing-archives)); other kinds,
such as rar and ISO images, can only be read. A damaged archive says so
in the status bar.

When an archive is protected by a password, CargoHatch asks for it as you
go in, and again if it isn't right. Some archives show their names without
the password and only need it for what's in the files; others hide even
the names. If you cancel, you can still see whatever names it shows, and
extracting asks again. The password is kept in memory only while a tab is
inside that archive, or while it's being extracted, and is forgotten
after that. Zips need nothing more; encrypted 7z and rar archives are read
with 7-Zip, from the `7zip` package. Thumbnails aren't shown inside those.

A compressed tar has to be read from the start, so a big one takes a
moment the first time; moving around inside it afterwards is quick.
Thumbnails aren't shown inside compressed tars, for the same reason.

To open archives in their applications instead, turn off **Preferences → File
lists → Open archives as folders**.

### Taking files out of archives

Copying files out of an archive, to the other side or with **Copy To…**,
extracts them, with the usual progress window and the usual choices when a
name is already taken. The archive is read through once, however many
files you take.

**File → Extract** works on the selected archives, several at once, or on
the selected items inside the archive you're in:

- **Here** puts what's in them in the folder the archive is in.
- **To a New Folder** puts each archive's contents in a new folder beside
  it, named after it: `photos.zip` goes into `photos`. An archive that
  holds a single folder already isn't put in another one.
- **To the Other Side** puts them in the other side's folder.
- **To a Folder…** asks which folder, as **Copy To…** does; a folder that
  isn't there yet is made.

Opening a file inside an archive takes it out into a private folder and
opens it in its application; **Open With** on the right-click menu, or
**File → Open With…**, does the same in the application you pick. In a zip, 7z or tar archive, which can be
changed, you can edit it there: each time the application saves it,
CargoHatch puts it back into the archive, and the status bar says so.
From other kinds, such as rar and ISO images, the copy is read-only, as
changes couldn't go back in; save it somewhere else to keep them.
Saving back only works while CargoHatch is running, so quitting it, or
closing its last window, while such a file may still be open asks first:
save and close the file, or choose **Quit Anyway**.
Dragging files out of an archive, or copying them to the
clipboard, takes them out the same way, so any application can have them;
that's up to 256 MB at once, as the window waits meanwhile. The private
copies are tidied away after a day.

Symbolic links in an archive are made last, so nothing in an archive can
use one of its own links to put a file outside the folder you chose, and
names that try to climb out with `..` are left out.

### Making archives

**File → Create Archive…** puts the selected files and folders into a new
archive in the folder you're in, and picks it out when it's done. The
window asks for:

- **Name**: what the items suggest (a file's name, a folder's, or the
  folder you're in for several), with a number added if it's taken.
- **Type**: zip, 7-Zip, or tar, plain or compressed with gzip, xz or
  Zstandard.
- **Compression**: from none, which is quickest, to Ultra, which is
  smallest and slowest.
- **Password**: for a zip or, with 7-Zip installed (the `7zip` package), a
  7z. The contents are protected with AES-256. A zip's names can still be
  seen, and most unzip programs open it, though some old ones can't. A 7z
  can hide its names too: tick **Hide the names too**. Type it twice.
- **Split into parts of**: a zip or 7z in parts no bigger than the size
  you choose, to fit a CD, a FAT32 USB stick, or a limit on email
  attachments. The parts are named `photos.7z.001`, `photos.7z.002` and so
  on; 7-Zip opens the set from the first. This needs 7-Zip too.

A set of parts, made here or anywhere else, opens from its first part
(`photos.7z.001`) like any archive, as long as the parts are together in
one folder and 7-Zip is installed: browse it, preview what's in it, and
extract from it. A set can only be read, not changed.

And below them:

- **One archive for each item, named after it**: `photos` becomes
  `photos.zip` and `notes.txt` becomes `notes.zip`.
- **Leave out a single folder, keeping just what's in it**: an archive of
  one folder holds its contents at the top, rather than the folder itself.
- **Keep each item's full path from /**: names in the archive start from
  the top of the disk, as `home/me/photos/a.jpg`.
- **Date the archive as the newest file in it**, rather than now.

The choices but the name and password are kept for next time. The archive
is written beside its name and only takes it once it's whole, so one
that's stopped or fails leaves nothing behind, and an archive it replaces
is kept until then; a set of parts it replaces goes as a whole. A name
already taken brings the usual choices. Files with several names (hard
links) go in as separate copies.

With 7-Zip installed, 7z archives are made by it, as it compresses on every
core and is several times quicker than without it.

### The Archive menu

Right-click the selection and choose **Archive** for the quick way to all
of this:

- **Add to "*name*.zip"** makes the archive straight away, without the
  window, using the type and compression you chose last time and a name
  that's free.
- **Create Archive…** opens the window, for the other choices.
- **Send by Email**, beside the Archive menu, attaches the selected files
  as they are to a new email. Folders can't be attached; use **Archive and
  Email** for them.
- **Archive and Email** puts the selection in a zip and starts a new email
  with it attached, in the email program the desktop uses for email links
  (through `xdg-email`). The zip is made in a private folder and tidied
  away after a day.
- **Zip Comment…**, for a zip selected or the one you're in, shows the
  comment stored in it, and lets you change it unless the zip can only be
  read.
- With archives selected: **Extract Here**, **Extract to "*name*/"** (or
  **Extract Each to a Folder of Its Own**, for several), **Extract To…** and,
  with two sides showing, **Extract to Other Side**.

Inside an archive, the menu has only the Extract commands, for the items
you've chosen.

### Changing archives

Inside a zip, 7z or tar archive (plain, or compressed with gzip, xz or
Zstandard), files can be changed much as in a folder:

- **Copy or move in:** copy or move to an archive's folder on the other
  side, paste, drag files onto it, or type a path inside an archive in
  Copy To…. Moving takes the files off the disk once they're in. A name
  that's taken brings the usual choices; folders merge.
- **Rename:** F2, or Rename Several (names can trade places).
- **New folders and duplicates:** Create Folder (F7) and Duplicate
  (Ctrl+D) work inside an archive as in a folder.
- **Delete:** Delete or Shift+Delete removes items from the archive for
  good, as nothing in an archive can go to the trash.
- **Move or cut out:** Move to Other Side (F6), Move To…, or Cut and then
  Paste in CargoHatch take items out of the archive and put them where you
  paste. They leave the archive only once every one has come out whole:
  if a name was taken and you skipped it, or something failed, the archive
  keeps them all. Cut items pasted into another program stay in the
  archive too.

CargoHatch can't change an archive where it is, so each change writes the
whole archive again beside the old one, with the progress window, and
puts it in place once it's whole. A change that's stopped or fails, or a
USB stick pulled out part way, leaves the archive as it was. On a big
archive that takes a while: a 170 MB zip takes a few seconds for each
change. A password-protected zip asks for its password, and stays
protected; everything in it is then protected with AES-256.

Links can't be made inside an archive. A 7z or rar read through 7-Zip, a
set of parts, and kinds such as rar and ISO images can only be read.

## Favourites and folder aliases

### Favourites

**Favourites → Add to Favourites** (Ctrl+B) saves the current folder under a
name of your choice, in a branch if you like, or on the favourites bar.
Files can be favourites too, added from Edit Favourites.
Favourites appear in the Favourites menu, in the folder tree and on the
favourites bar.

**Favourites → Edit Favourites** opens the list to add folders, files,
branches and separators, edit them, move them up and down, sort them, or
delete them. Deleting a favourite never touches the folder itself.

**Favourites → Show Favourites Bar** (Ctrl+Shift+B) shows them as a bar of
buttons across the top of the window. A branch on the bar opens as a menu
that can also open all its folders in tabs. Right-click the bar to add the
current folder. Drag folders or files onto the bar, from the list or another
program, to add them where you drop them; a thin line shows where they'll
go. Drag a button along the bar to move it. While the favourites are kept in
name order, the bar says so instead of moving them.

### Recent and frequent folders

**Go → Recent Folders** lists the folders you've been in lately, newest
first, leaving out the one you're in; pick one to go back to it. It says **No
folders yet** at first. **Clear Recent Folders** at its foot forgets them all.

**Favourites → Frequent Folders** suggests the folders you open most, once
you've been in one four times, leaving out those that are favourites
already. A visit counts for less as the weeks go by, so it follows what
you're working on now. It says **None yet** until there are some. **Never
Suggest This Folder** keeps the folder you're in, and what's inside it, off
the list. To keep a folder for good, make it a favourite with **Favourites →
Add to Favourites…**.

Folders you only pass through, leaving them again within two seconds, don't
count, and neither do folders inside archives. Preferences → Favourites and
history changes all of this: how many recent folders are listed, how many
visits make a folder frequent, which folders are never suggested, and
whether folders are remembered at all (with it off, both menus say **Turned
off in Preferences**). The record is kept in
`~/.local/state/cargohatch/folders.json`, not with the settings, so a
shared settings file doesn't carry it.

The **Forgetting** buttons there clear what CargoHatch remembers of what
you've done: **Clear Folders Visited**, **Clear Closed Tabs and Windows**,
**Clear Back and Forward History** (every tab's) and **Clear Typed Patterns
and Names** (those offered again when selecting by pattern, renaming
several or creating folders).

### Collections

A collection is a list of files and folders from anywhere, kept under a
name: the photos for a project, the documents for this year's taxes. The
files stay where they are; the collection points to them.

- **Edit → Add to Collection**, also on the right-click menu, adds the
  selected items to a collection, or to a **New Collection…**.
- **Go → Collections** opens one in a new tab, or **All Collections** (it
  says **No collections yet** until you make one). They
  are also in the folder tree, under **Collections**, and at
  `~collections`.
- In a collection, F7 makes a sub-collection. Copying, moving, pasting or
  dragging items onto a collection adds them to it; it never makes copies.
- What you do with an item in a collection happens to the file itself:
  opening, copying it elsewhere, renaming. Moving it away takes it out of
  the collection.
- **Delete** in a collection only takes items out of it, and deleting a
  whole collection leaves its files where they are.
- A collection is a folder of symbolic links in
  `~/.local/share/cargohatch/collections`, so other programs can open it
  too.

Find can put what it found in a collection, or in a tab of its own (see
[Finding files](#finding-files)).

### Folder aliases

A folder alias is a short name for a folder, typed with a `~` in front
wherever a path goes: `~downloads/invoices`. CargoHatch has built-in ones,
which follow your system's folder settings:

| Alias | Folder |
|---|---|
| `~home` | Your home folder |
| `~desktop`, `~documents`, `~downloads`, `~music`, `~pictures`, `~videos` | Those folders in your home folder |
| `~config`, `~data`, `~cache` | Where programs keep settings, data and caches |
| `~trash` | The trash |
| `~collections` | Your collections |
| `~media` | Where removable drives appear |
| `~temp` | The folder for temporary files |

**Favourites → Folder Aliases → Add Alias for This Folder** makes one of your
own for the current folder, and **Edit Aliases** lists them all to add,
edit, duplicate or delete, including deleting those whose folders have
gone. An alias of your own can take the place of a built-in one. The menu
also lists every alias, to go straight there.

## The folder tree

**View → Folder Tree** (F9) shows a tree of folders beside the files, with
your home folder, the whole file system, drives and network mounts, your
favourites, the trash and your collections. New windows show it until you save a default
window without it (**Window → Save as Default Window**). It follows the folder you're in, and clicking a
folder in it opens that folder. **Go → Move the Keyboard To → Folder Tree** (Ctrl+Shift+E) moves the
keyboard into it. Moving with the arrow keys opens each folder after a
moment's pause, or straight away with Enter; Ctrl+Enter opens it in a new
tab and Shift+Enter on the other side. Esc or Tab goes back to the files. Folders in the tree have a right-click menu too, which can
open a terminal in them, and files can be dropped on them. A drive's or
share's own menu leaves out Cut, Rename, Move to Trash and Delete
Permanently, and their keys say why: a whole drive is ejected, not deleted.

**View → Lock Folder Tree**, also on the tree's right-click menu, keeps the
tree as it is while you go from folder to folder or tab to tab; its heading
says **Folders (locked)**. Folders still open from it. Unlocked, it goes to
the folder you're in. Each window has its own lock, kept with the window and
in layouts.

**Keep Expanded**, on a folder's right-click menu in the tree, pins its
branch open: nothing closes it, not **Collapse All**, not **Collapse other
branches**, nor a click on its arrow, which turns solid. New windows open
with it expanded, and the way to it. It holds in every window, follows the
folder when CargoHatch renames it, and waits for a drive that's away.
Choose it again to unpin the branch.

Drag the edge between the tree and the files to make it wider or
narrower; the window remembers that width. A narrow window squeezes the
tree for a while, and it grows back when the window is wide again.

The tree's own keys act on the folder highlighted in it, never on the files
selected in the list: **F2** renames it, asking for the new name; **F7**
makes a folder inside it; **Delete** moves it to the trash and
**Shift+Delete** deletes it for good, asking first as in the list. The same
commands are on its right-click menu. Drives, the home folder and `/` can't
be renamed or deleted from there. Tabs showing a folder that's renamed,
from the tree or the list, follow it to its new name.

**Preferences → Folder tree**, or **Folder Tree Options…** in the tree's
right-click menu, sets:

- **Position**: one tree for both sides or one for each, on the left or
  right.
- **Contents**: whether it shows drives and network mounts, favourites, the
  trash, hidden folders (when hidden files show), system folders such as
  `/proc` and `/sys`, and archives, which open in the tree like folders
  (while **Open Archives as Folders** is on). Inside an archive, the tree
  shows the way to where you are whether or not archives are shown.
- **Following**: whether it expands to the current folder, and collapses
  the other branches except those open in other tabs.
- **Appearance**: arrows or plus and minus boxes, the indent, the row
  height, selecting the full row, and a heading. **Mark the way to the
  current folder** (on to begin with) puts the names of the folders above it
  in bold. **Mark the folders open in tabs** puts a spot in the tab's colour at the end of
  each one's row, and a ring on the folders above it, so you can see where
  your tabs are in a closed-up tree.

### Phones and cameras

A phone, music player or camera plugged in by USB shows in the folder
tree with the drives, as long as the `gvfs-mtp` package (phones and
players), `gvfs-gphoto2` (cameras) or `gvfs-afc` (iPhones and iPads) is
installed. A phone may first ask, on its own screen, whether to let the
computer see its files: say yes, or choose **File transfer**. Click it, or
expand it, to mount it and see its files; it then works like a drive, if a
slow one. Right-click it and choose **Eject Drive**, or use **Go → Eject
This Drive** from inside it, before unplugging it.

### Network shares

Type a share's address in the location bar (Ctrl+L), or use **File →
Connect to Server…**, which also lists the addresses used lately:

- `smb://nas/photos` for a Windows or Samba share (with the `gvfs-smb`
  package), `sftp://me@server/home/me` for a computer you can reach by SSH,
  `ftp://` and `ftps://`, `dav://` and `davs://` (WebDAV), `nfs://`, and
  `afp://`.

CargoHatch connects through gio, as other file managers do, and opens the
share's folder. If it needs a login, a window asks for the user, the
password and, for Windows shares, the domain; if the login doesn't work
it says so and asks again, up to three times. A server it hasn't seen
before may ask whether to trust it. Once connected, the share is in the
folder tree with the drives, and works like a folder, if a slower one;
**Eject Drive** on it, or **Go → Eject This Drive** from inside it,
disconnects it. A share connected already, by CargoHatch or another
program, opens straight away. Its tab, the window title and the location
bar call it by its name ("photos on nas"), not by the folder gio keeps it
in under /run.

A share whose server has gone away can take minutes to answer. CargoHatch
doesn't wait for that: Quick Go and the folder menus leave its folders out
until it answers again, and going to one says that it can't be reached. If
the server was only waking up, try again a moment later.

### Ejecting drives

To take out a USB stick or another drive, right-click it in the folder
tree and choose **Eject Drive**, or, from any folder on it, choose **Go →
Eject This Drive**. CargoHatch unmounts everything on the drive and, if it
can, powers it off, then says it can be removed safely. A disk built into
the computer is only unmounted. Tabs on the drive close, as long as **Close
Tabs When Their Drive Is Removed** is on.

A data partition on the disk the system is on is only unmounted, by itself:
the disk's other partitions stay as they are.

Editors usually read a file and let it go, so a drive can be ejected
while an editor still has unsaved work from it. Before ejecting, CargoHatch
looks for signs of that: Neovim's and Vim's swap files, which also say
whether there are changes not saved; LibreOffice's and Emacs's lock files;
and programs that were started with a file from the drive. If it finds any,
it lists them and asks before going on: **Eject Anyway**, or **Cancel** to
save and close them first. A file an editor has open but saved doesn't
count, as there's nothing to lose. Not every program leaves a sign, so
it's worth saving your work before ejecting all the same.

If a program still has a file or folder open on the drive, it can't be
ejected; CargoHatch lists the programs using it, so you know what to close
first. Only drives of their own can be ejected: not the one with the system
or your home folder. A disk image the desktop opened for you (an ISO or a
.img file, under /run/media) is ejected the same way, which lets go of the
image; a network share is disconnected (see above).

## Seeing your files

### View modes

**View → View Mode** has seven ways to show a folder, each remembered by the
tab:

- **Large Icons** (Ctrl+1) and **Small Icons** (Ctrl+2).
- **List** (Ctrl+3): names in columns, reading down and then across.
- **Details** (Ctrl+4): a row per item, with columns.
- **Power** (Ctrl+5): like Details, but a click adds an item to the
  selection or takes it out, without holding Ctrl, for building up a
  selection with the mouse.
- **Thumbnails** (Ctrl+6): pictures of what's in each file (see
  [Thumbnails](#thumbnails)).
- **Tiles** (Ctrl+7): large icons with the name, type and size beside them,
  or the details you choose: **Preferences → List appearance → Details in
  Tiles…** picks up to five lines for each kind of file, such as the artist
  and length for music or the dimensions for pictures.

**Next View Mode** (Ctrl+Shift+V) steps through them.

### Thumbnails

In Thumbnails mode:

- **Pictures** show themselves, and videos, PDFs and documents their first
  page or a scene, where a thumbnailer for them is installed.
- **Folders** show up to four of their newest pictures, or those in the
  folders inside when they have none of their own. A picture named `folder`,
  `cover`, `front` or `albumart…` shows alone. Folders on network drives
  keep their plain icon, as looking inside each would be slow.
- **3D models** (STL, OBJ, PLY and 3MF) show as they do in the [viewer
  pane](#3d-models), and sliced files the picture inside them.
- **Text files** show their first lines.
- **Music and sounds** without a cover picture show their waveform: how loud
  they are from start to end.

**Hold Ctrl and turn the mouse wheel** to make them bigger or smaller, from
48 to 512 pixels across. **View → Thumbnails** has the same as **Bigger
Thumbnails**, **Smaller Thumbnails** and **Normal Thumbnail Size**. Each tab
keeps its own size, and **View → Folder Format** keeps it for a folder or
for new tabs. (In the other modes, Ctrl and the wheel change the size of the text.)

The same menu chooses what goes with each picture, in every tab:

- **Names** under the pictures. Without them, rest the pointer on a picture
  to see its name.
- **Borders** round the pictures.
- **Type Icons** in the corner, to tell a photo from a video.
- **Dimensions** of pictures and videos, in pixels.
- **Film Edges on Videos**.

And how pictures go into their squares:

- **Fit, Small Ones as They Are**: the whole picture, and one smaller than
  its square isn't enlarged.
- **Fit, Enlarging Small Ones**, smoothly, or **Fit, Enlarging with Square
  Pixels**, which suits icons and pixel art.
- **Fill, Cutting Off the Edges**: every square is full, and what doesn't fit
  isn't shown.

**Preferences → Thumbnails** has all of these, and turns off the folders'
pictures, the text or the waveforms. **Pictures that stand for their
folder** lists the names that show alone.

Thumbnails are kept in the cache your desktop's other programs share
(`~/.cache/thumbnails`), so each is made once: one a file manager or image
viewer made before shows here straight away, and one made here is there
for them. A file that has changed since gets a new one. Pictures are drawn
by CargoHatch; videos, PDFs and documents by the thumbnailers other
programs install (ffmpegthumbnailer for videos, for example), when there
are any. **Preferences → Thumbnails** can stop saving them in
the cache, or stop using thumbnailers, and shows how much room the cache
takes, with **Clear the Thumbnail Cache…**.

### Columns

In Details and Power, **View → Columns** shows or hides each column:
**Name**, **Extension**, **Size**, **Type**, **Modified**, **Created**,
**Accessed**, **Permissions**, **Owner**, **Group**, **Link Target** (where a
symbolic link points), **Full Path** and **Date Added** (when a link was
made, which in a collection is when an item was added to it), **Rating**,
**Labels** and **Comment** (see *Labels and comments*).
Inside archives four more say how
each file was packed: **Packed Size**, **Ratio** (the packed size as a share
of the full size, so 30% is small), **CRC** (the checksum stored with it)
and **Method** (such as Deflate, or AES-256 Deflate for a protected file).
Zips give all four; archives read through 7-Zip give what it reports. Drag
a column's heading to move it,
drag its edge to size it, or use **Size All Columns to Fit**. Right-click a
heading for the same choices. When a list is too narrow for all its
columns (two sides and the viewer pane in a small window, say), the Name
column narrows, down to about 12 letters, so the others stay in view; it
goes back to the width you gave it when there's room again. Drag the Name
column's edge past that and it stays as wide as you made it, with the other
columns off to the right; drag it back until they all fit, and it makes room
for them again. When the columns don't fit, scroll sideways with the scroll bar, sideways
on a touchpad, or by holding Shift and rolling the mouse wheel: the Name column stays at the left edge, with a line where the
other columns slide under it, so you can always see which file a row is.

**Rating** shows the stars pictures have, in JPEG, PNG, TIFF, WebP, HEIF and
AVIF files. Click a star to give a picture that many, and the same star again
to take them away; **Edit → Undo** works on it. The rating is kept in the
picture itself, where other photo programs find it. It needs ExifTool (see
*Tags in files*).

**View → Columns → Column Appearance…** changes how a column looks in every
tab: a heading of your own, the text's colour, bold or italic, its
alignment, whether long text loses its middle rather than its end, the
width it has when it's turned on, and which way round the first click on its
heading sorts. The same is on a heading's right-click menu.

**Graphs Behind Sizes and Dates**, in the same menu, draws a bar behind each
one: how big the item is beside the biggest in the list, and how new beside
the newest. Folders get one once their sizes are added up.

To take the list elsewhere, **Edit → Copy Names → Columns as a Table**
copies the columns you see for the selected items, or for all of them when
none are selected, ready to paste into a spreadsheet. **Columns as CSV**
does the same with commas, for a .csv file. Both start with a line of the
headings while **With Column Headings** is ticked. **Copy This Column**, on a
heading's right-click menu, copies just that one.

A spreadsheet takes a name that starts with `=`, `+`, `-` or `@` for a
formula. If you have such names, tick **Keep a Spreadsheet from Reading Names
as Formulas** in the same menu: they get a `'` in front, so they're read as
text. The mark is part of what's copied, so leave this off when another kind
of program will read the list.

**File → Save or Print List…** saves the list to a file, prints it or copies
it. It takes the list as you see it: the same columns, order and filters, and
every sub-folder's files in Flat View. **Type** is lined-up text, a table with
tabs, CSV or a web page, and a preview shows how it starts. **Only the
selected items** leaves out the rest. **Keep a spreadsheet from reading names
as formulas** does here what it does for copying, for the table with tabs and
CSV. To make a PDF, choose **Print…** and
then **Print to File (PDF)**.

### Rows, names and dates

**Preferences → List appearance** has the rest of how lists look:

- **Lines between rows** and **between columns**: solid, dotted or dashed,
  as strong as you like, and **Shade every other row**.
- **Highlight the whole row in Details**. Off, only the name is highlighted,
  and a click beside the names selects nothing.
- **Boxes to tick beside names**: ticking one adds the item to the selection
  or takes it out, without holding Ctrl. They show in every view mode.
- **Arrows to open folders in place**, in Details and Power (see *Folders
  that open in place*).
- **Hide extensions**, of every file or only the ones you list. Programs
  always show theirs, so `photo.jpg.sh` can't pass for a picture.
- **Show names that are all capitals in small letters**: `HOLIDAY.JPG` shows
  as `Holiday.jpg`.
- **Leave out invisible text direction marks**, which can make a name read
  differently from what it is.
- **Show recent days by name**: Today, Yesterday, then the day of the week.
  **Times show** adds seconds, or thousandths of a second. If a date is cut
  short, double-click the edge of its heading.

The names are only shown differently: renaming, finding, sorting and
copying all use the file's real name.

**Preferences → Mouse and keyboard → Show details when hovering over a
name** shows a tip with the file's type, size and date. **Details in
Tips…**, under List appearance, chooses what's in it for each kind of file,
in your own order: a song's title, artist and album, say. Details read from
inside a file take a moment to appear.

### Icons for kinds of files

Files from retro computers have icons of their own: a disk, tape, cartridge
or program, with the machine's colour on it. Blue is Commodore, red Amiga,
amber Atari 8-bit, green Atari ST, teal TI-99, pink NES, purple SNES, and
black with four stripes the Spectrum. An extension that several machines
use, such as `.dsk` or `.tap`, is grey. A `.prg` file shows as a Commodore
program, and a `.crt` file as a cartridge only when its size is a
cartridge's, as certificates end in `.crt` too.

To give a kind of file an icon of your own, right-click one and choose
**Change Icon…**, or open **Preferences → List appearance → Icons for Kinds
of Files…** to see them all.

- **Add** starts a new one. Type one or more extensions, such as
  `.d64 .d71 .d81`, or a file type's name, such as `application/pdf`.
- **Theme Icon…** picks one of your icon theme's icons, or one of those for
  retro computers (so `.prg` can be an Atari ST program). **Picture…** takes a
  picture of your own: CargoHatch keeps a copy, so you can move or delete
  the original.
- **Remove** gives those files their usual icon back.

Your own icons come before the included ones, an extension before a file
type, and a longer one (`.tar.gz`) before a shorter one (`.gz`). Files that
show a thumbnail keep showing it in the Thumbnails view.

### Sorting

Click a column heading to sort by it, and again to reverse it. **View → Sort
By** has the same choices for every view mode, plus:

- **Reverse Order**.
- **Folders First**, **Files First**, or **Folders and Files Mixed**.
- **Keep Folders in Name Order**: folders stay sorted by name whatever the
  files are sorted by.
- **Sort Numbers by Value (2 before 10)**: so `file2` comes before
  `file10`.
- **Ignore Hyphens and Apostrophes**: so `co-op` sorts with `coop`.
- **Ignore “The” and “A” at the Start**: so `The Wall` sorts under W.
  **Preferences → File lists → Words to ignore** lists the words, for other
  languages.
- **Sort Names Before Extensions**: so `report.pdf` comes before
  `report-old.pdf`.
- **Put New Items at the End**: items that appear while you're in a
  folder, copied in or newly made, go at the end of the list in the order
  they came, rather than jumping into their places. Sorting again, or
  coming back to the folder, puts them in place.

A link to a folder sorts among the folders.

#### My own order

**View → Sort By → My Own Order** keeps the list in an order you choose. It
starts as the order the list is in, and then you drag items into place: drop
them on the top or bottom edge of an item to put them before or after it,
or past the end of the list to put them last. A line shows where they'll go.
The middle of a folder's name still means the folder, so dropping there
moves the items into it, and items dragged in from somewhere else are
copied or moved in as usual. **Move Selected Items Up** and **Move Selected
Items Down** move the selected items a step without the mouse. New items go
at the end, and **Reverse Order** turns your order upside down.

Each folder keeps its own order, in CargoHatch's data folder
(`~/.local/share/cargohatch/order.json`): nothing is written to the folder
or the files. Clicking a column heading or choosing a column sorts by it
instead, and choosing **My Own Order** again brings your order back. **Forget
My Order for This Folder** throws it away.

### Folders that open in place

Turn on **Arrows to open folders in place** in **Preferences → List
appearance**,
and in Details and Power each folder gets an arrow before its name. Click
the arrow, or press Right on the folder, and what's in it is listed under it,
moved over a step; click it again, or press Left, to close it. Alt+click
(or Alt+Right) opens every level under it at once, up to 100,000 items.
Left on an item inside a folder goes to that folder. Double-click or Enter
still goes into a folder as usual.

What's inside an open folder sorts among itself, by the column you chose,
and stays under its folder when the list is grouped. You can select, copy,
move, rename and delete items in open folders just as at the top. Open
folders stay open when the list is read again, and show what changes in
them. They all close when you go to another folder, change to another view
mode, or turn on Flat View.

### Groups

**View → Group By** puts the items in Details and Power under a heading for
each group, with how many items are in it. Each column groups in its own
way:

- **Name**: by first letter, 0–9, A–H, I–P and Q–Z (accents set aside),
  with a group for each letter of other alphabets.
- **Size**: Empty, Tiny (under 16 KB), Small (16 KB to 1 MB), Medium (1 to
  128 MB), Large (128 MB to 1 GB), Huge (1 to 4 GB) and Gigantic (over 4 GB).
  Folders not added up yet are a group of their own.
- **Modified**, **Created**, **Accessed** and **Date Added**: Today,
  Yesterday, Earlier This Week, Last Week, Earlier This Month, Last Month,
  Earlier This Year, Last Year, then a group for each year before.
- **Type**, **Extension**, **Owner**, **Group**, **Permissions**, **Link
  Target** and the others: a group for each value.

Inside each group the items keep the sort you chose. Click a heading, or
press Space, Left or Right on it, to fold the group away or open it again;
**Fold All Groups** and **Open All Groups** do every group at once. A
folded group's items still count in the status bar. **Groups in Reverse
Order** turns the groups around, and **Folders in a Group of Their Own**
puts the folders first, under one heading. **Groups of One Together**
gathers the items that are alone in their group (a single file from 2019,
say, or the only one of its type) under one heading, **Groups of One**, at
the end. Hidden files count as company only while they're shown; the
filter bar never moves an item from one group to another. **No Groups**
turns grouping off.

Grouping is saved with the tab's format. In the other view modes the list
isn't grouped, and the groups come back when you go back to Details or
Power.

### Flat View

**View → Flat View** lists what's in every sub-folder too, in one list, so
you can sort a whole tree of photos by date or find the biggest files
anywhere inside a folder:

- **Files and Folders**: every file and folder, at every level.
- **Files Only**: the files, without the folders they're in.
- **Grouped by Folder**: the files, under a heading for each folder they're
  in.
- **Off** goes back to the folder's own items.

A **Location** column shows which sub-folder each item is in, and a banner
over the list says that Flat View is on, with a button to turn it off.
Flat View stays on in the tab as you go to other folders, and is saved
with the tab's format.

The list fills in as the sub-folders are read. Flat View stops at 100,000
items and says so, doesn't follow links to folders (which could go round
in circles) and doesn't go onto other drives mounted inside the folder.
Hidden folders are only looked into while hidden files show (Ctrl+H), and
a folder the global filters hide keeps what's in it out of sight too. It
isn't available inside archives.

Files added or removed in the sub-folders show up by themselves, for the
first 500 sub-folders; in a bigger tree, **View → Refresh** (Ctrl+R) reads
it again.

Renaming one item (F2) or many (**Rename Several**) renames each in its own
sub-folder. When you copy or
move items from sub-folders, whether to the other side, with **Copy To**,
by pasting them or by dragging them, CargoHatch asks whether to **Keep
Their Folders**, making the same sub-folders where they go, or put them
**All in One Folder**. Tick **Always do this, without asking** to stop the
question; **Preferences → Copying and moving → Items from sub-folders in
Flat View** changes the choice again. Keeping their folders, a folder you
copy along with what's in it brings those files once, not twice.

### Folder formats

How a tab shows its files is its **format**: the view mode, the columns with
their widths and order, the sort, the groups, Flat View, the size of the
thumbnails and the size of the text. Each tab has its own, and takes it along
from folder to folder. **View → Folder Format** can also keep one for a
folder, so your photos always open as thumbnails and your downloads with the
newest first:

- **Save for This Folder** keeps the format for the folder you're in, and
  **Save for This Folder and Its Sub-folders** for everything inside it too.
  Every tab and window shows it that way from then on.
- **Save for Matching Folders…** keeps it for every folder whose path fits a
  pattern, wherever it is (see below).
- **Save for Folders of One Kind of File…** keeps it for folders with mostly
  pictures, say, or music (see below).
- **Make This Format the Default** makes it the one new tabs start with.
- **Go Back to This Folder's Format** and **Go Back to the Default Format**
  undo what you've changed since.
- **Forget This Folder's Format** goes back to how it was before. In a
  sub-folder, the menu names the folder the format was saved for.

When you leave a folder with a saved format, the tab goes back to the format
it had before. While you're there you can change anything as usual; the
changes last until you leave, unless you save again or have CargoHatch
remember them. A folder with a format of its own uses that one. Otherwise the
first pattern it matches decides, then the nearest folder above it that was
saved with its sub-folders, and last what kind of files are in it.

In a pattern for **Save for Matching Folders…**, `*` stands for anything,
slashes too, and `?` for any one character; capitals make no difference. So
`*/Photos*` is for every folder whose name begins with Photos and everything
inside them, and `~/Projects/*` for everything in Projects in your home
folder. A pattern without a `/`, such as `DCIM`, is compared with the
folder's name alone. Put `;` between several, or tick **Regular expression**
for one that has to match the whole path. The window says whether the folder
you're in matches. A new pattern goes before the others.

**Save for Folders of One Kind of File…** asks for the kind (pictures, music,
videos, documents, text, archives or programs), how much of the folder has to
be that kind, 75% of the files at first, and the fewest files there have to
be. It starts with the kind there's most of where you are, and says whether
that folder matches. Folders and hidden files aren't counted. The files are
counted when you go into a folder; ones that come or go while you're there
don't change how it looks.

**Remember Changes for Each Folder** saves you the saving: whatever you
change about a folder's format, it opens that way the next time, in any tab.
It's off until you turn it on. Only that folder is affected. **Filters of
This Format…** are remembered, but what you type in the filter bar isn't.
Another tab that already shows the folder stays as it is. A remembered format
goes before a saved one; **Go Back to This Folder's Format** drops it for the
saved one, and **Forget This Folder's Format** just drops it. CargoHatch
remembers the 500 folders you changed last. Turning this off goes back to the saved formats, and the
remembered ones wait until you turn it on again.

If you save while the filter bar or **View → Show Only** is in use, the
filter is saved as well, and comes back each time you go there, so a folder
can open showing only what has a certain label; press Esc in
the filter bar to see everything. The default never has filters. Renaming a
folder in CargoHatch keeps its format.

**Filters of This Format…** chooses what the list leaves out, for good rather
than for a moment: files and folders to hide by name, such as `*.o` or
`build`, or the only ones to show. Wildcards go between `;`, or tick
**Regular expression** for one that has to match the whole name. Links to
files, read-only files, files that can be run and empty files can each be
hidden, or be the only files shown. What's in a hidden folder is left out of
Flat View too. Save the format for the folder to keep its filters; otherwise
they last until you leave. A strip over the list says how many items are left
out, and its **Show All** button shows them for now.

**Tab Colour of This Format** colours the tab while the format is in use:
save it for your photo folders, and any tab showing one stands out. Like the
filters, it goes when you leave, unless you save it. A colour you pick for
the tab itself with **Tabs → Colour** shows instead, and the format's shows
before one from **Tab Colour Rules…**.

**Favourite Formats → Add This Format…** gives a format a name, to put on any
tab from the same menu. **Saved Formats…** lists every format you've saved
and every one remembered. There you can rename the favourites, change the
patterns and the kinds of file and put them in order, and delete any of them,
or all the remembered ones with **Clear Remembered**.

**Copy Format** puts the tab's format on the clipboard as a line of text, with
the filter if one is in use, to keep or to send to someone. **Paste Format**
puts the format on the clipboard on the tab you're in; it finds the line in a
longer message too.

**Text Size in This Tab** gives one tab its own text size, as part of its
format: 80%, 90%, 100%, 110%, 125%, 150%, 175% or 200% of the desktop's. Ctrl+=, Ctrl+- and Ctrl+0 (and Ctrl with the wheel) then change that
tab alone, and **As Everywhere**, or Ctrl+0, puts it back with the rest.

**Keep This Format in This Tab** stops folders from changing the tab's
format: it keeps the look it has wherever it goes, until you turn it off.
**Keep Formats on This Side** does the same for every tab on that side. The
status bar then says **Format locked**. You can still change the view
yourself, or ask for the folder's own with **Go Back to This Folder's
Format**. Turning the lock off shows the folder's saved format straight away.

### Hidden files

Names starting with a dot are hidden, as are the names listed in a folder's
`.hidden` file. **View → Show Hidden Files** (Ctrl+H) shows them. When you
type the path of a hidden file, CargoHatch says why you can't see it.

**Preferences → File lists → Global Filters…** hides more, in every folder of every window:
patterns for files and for folders, such as `*.bak;*~` or
`__pycache__;node_modules`, as wildcards or regular expressions. It also
turns the hiding of dotfiles and `.hidden` names on and off. Names under
**Never show these** (`desktop.ini;Thumbs.db`, say) stay out of sight even
while hidden files show, and aren't counted as hidden.

### Tags in files

**Edit → Edit Tags…** (Ctrl+Shift+I) opens the Tags page of the utility
panel, with what the selected files say about themselves, to read and to
change:

- **Music:** title, artist, album, album artist, track, disc, year, genre,
  composer and comment, in MP3, FLAC, Ogg, Opus, M4A, WAV, AIFF, WMA, APE and
  WavPack.
- **Pictures:** title, description, keywords, creator, copyright, the date
  taken, a rating from 0 to 5, and the position as latitude and longitude, in
  JPEG, PNG, TIFF, WebP, HEIF and AVIF.
- **PDFs:** title, author, subject and keywords.

Pictures and PDFs need the program ExifTool (`perl-image-exiftool` on Arch).

Press Enter or **Save** to put your changes in the file; **Revert** drops
them.

- With several files selected, a field they don't agree on says **Several
  values**. Only the fields you type in are changed, in all of them. When
  they're of different kinds, those like the first one are shown. Emptying a
  field that says **Several values** leaves them alone: to take it out of
  them all, give them one value first.
- Several artists, genres, composers, keywords or creators go in one field
  with a semicolon between them. An emptied field is taken out of the file.
  In a PDF the keywords are one text, kept just as you type it. WMA files
  take one of each.
- If a file can't be changed, you're told why, and what you typed stays.
- The page follows the selection, but stays with its files while there are
  changes you haven't saved.
- **Show on Map** opens a picture's position on openstreetmap.org in your
  browser. CargoHatch sends the position nowhere until you press it.
- **Edit → Undo** puts the old tags back.

The sound or picture itself is never touched: a change is made to a copy, and
only if everything else in it is still as it was does it take the file's
place. A file that isn't what its name says, belongs to someone else, or is a
signed or protected PDF is left alone. Old MP3s
can lose what today's players no longer read: the volume setting, and notes
of the file's size and when it was tagged. FLAC inside an Ogg file can't be
read. Where a file says a thing in several places, they're all changed, and
Undo makes them all say what was shown.
If the file has other names (hard
links), those keep the old tags. Emptying the position takes out the
latitude and longitude; anything else a camera wrote, such as the height,
stays. In a PDF the old tags can still be dug out of the file, so don't
count on this to hide something. Files inside archives have to be taken out
first.

### Labels and comments

**File → Label**, also in the right-click menu, puts a coloured label on the
selected files and folders. An item can have several. Choose a label the
items all have to take it off again, or **No Labels** to take them all off.
Each label is a dot in its colour beside the name, up to three of them, and
the **Labels** column gives their names. Sort or group by that column to
bring labelled items together, in the order of your list.

**Edit Labels…** in that menu, or **Preferences → List appearance →
Labels…**, changes the list: it starts with seven, called by their colours:
Red, Orange, Yellow, Green, Blue, Purple and Grey.
Double-click a name to change it, such as Red to Urgent, and files that have
the label follow. A name one label used to have can't be given to another,
as files may still have it. Add more, remove some, choose each one's colour
and put them in order. Files keep a label you remove from the list, shown as an
empty ring, until you take it off them.

**File → Comment…** keeps a note with the selected items, up to 2,000
characters. It shows in the **Comment** column and when you point at it
there. Leave it empty to take the comment away. **Edit → Undo** works on
labels and comments.

Both are kept with the file by the file system, not inside it, so the file
itself doesn't change. They're the same tags and comments that KDE's Dolphin
uses, so each program shows the other's. They stay when you rename or move
the file, and when CargoHatch copies it. They can be **lost** when a file goes
to a drive that can't keep them, such as most USB sticks and memory cards
(FAT and exFAT) and many network shares, and when it's sent by email,
uploaded or handled by a program that doesn't keep them. On a drive that
can't keep them, CargoHatch says so when you try to add one.

To find labelled files, use **View → Show Only**, or a rule for the label or
comment in a filter (see *Filters*), which Find and Select by Filter use.

### Checksums

**File → Checksums…**, also on the right-click menu of files, works out a
checksum for each selected file: SHA-256 at first, or CRC32, MD5, SHA-1,
SHA-512, SHA3-256 or BLAKE2b-512 from **Kind**. Big files show how far
along they are, and the window stays out of the way of the list meanwhile.

To check a download, paste the checksum its website gives into **Compare
with**. A whole line from a `SHA256SUMS` file works too, and an MD5 or SHA-1
switches the kind to match. The window says which file it matches, in bold,
or that none does. **Copy** puts the checksums on the clipboard, one
`checksum  name` line per file as `sha256sum` writes them, or just the
checksum for one file. Folders are left out; files inside archives need
extracting first.

### What kinds of files take up the space

**File → Summary of File Types…** counts the files in the selected folders,
with everything inside them, or in the folder you're in when nothing is
selected. Each kind, such as Pictures or Archives, has a row with its number
of files, their size and their share of the whole; open it to see the
extensions in it. Click a heading to sort. **Copy** puts the figures on the
clipboard for a spreadsheet, with sizes in bytes.

Files are sorted by their extensions, without looking inside them. Folders on
another drive aren't entered, and it works inside archives too.

### Folder sizes

The Size column leaves folders blank until they're added up, as that means
reading everything inside them. **View → Add Up Folder Sizes**
(Ctrl+Shift+S) adds up the selected folders, or every folder in the list
when no folder is selected. Each shows "…" while it's counted and its size
once done, and sorting by size then puts folders in order too, unless
**View → Sort By → Keep Folders in Name Order** is on.

**Settings → Add Up Folder Sizes Automatically** adds up every folder you
see, as soon as the list is shown, except on network drives, where it would
mean a long wait. Sizes stay while you're in the folder, and are added up
again when a copy, move or delete changes what's in them, or when the list
is reloaded and a folder has changed. They skip other drives mounted inside,
as Properties does.

### Properties

**File → Properties** (Alt+Enter), or **Properties** at the bottom of the
right-click menu, opens a window about the selected items:

- what each one is, the folder it's in, where a link points, and when it was
  created, modified and last opened;
- its size, exactly, and how much room it takes on the drive;
- for a folder, how many files and folders are inside it and their total
  size, which grows as CargoHatch adds them up;
- who can read, change and run or open it: its owner, its group and
  everyone else.

For your own files and folders, the access is a set of boxes you can
change: **Read**, **Write** and **Run** (**Open** for folders) for you, the
file's group and everyone else. With several items selected, a box that's
filled in rather than ticked means some have it and some don't; leave it like
that to keep each as it is. Below them you can pick the group, from the
groups you're in, change the modified date, and tick **Change everything inside
the folders too**. Then press **Apply**. Files inside folders keep whether
they can be run, so opening a folder to everyone doesn't make its documents
into programs, and the date changes only on the items you chose. Files that
belong to someone else, such as system files, show their access in words
instead.

**Change the modified date to** takes one date for them all, or moves each
item's own date **later** or **earlier** by minutes, hours or days, for a
camera whose clock was wrong. For pictures it can be **the date taken**,
which the camera wrote inside them (this needs ExifTool, as in *Tags in
files*); one that doesn't say is left alone, and named.

With several items selected it adds them all up. With nothing selected it
shows the folder you're in, as does **Folder Properties** on the right-click
menu of an empty spot. The window stays open beside the list, so you can
keep working or open another; closing it stops the count.

Adding up skips what's on another drive mounted inside a folder, such as a
network share or a phone, and counts a file with several hard links once.
Inside an archive, it shows the sizes, how each file was packed and its CRC.

## The viewer pane

**View → Viewer Pane** (F11) shows what's under the cursor on the active
side:

- **Images**, including animated ones, fitted to the pane. See [Kinds of
  pictures](#kinds-of-pictures) for which ones it reads. Its Fit button
  switches between fitting and actual size, and so does clicking the
  picture. The mouse wheel zooms in and out about the point under the
  mouse, and dragging moves a zoomed picture about. Right-click it for
  **Zoom In**, **Zoom Out**, **Fit to Pane**, **Actual Size**, **Rotate
  Left**, **Rotate Right**, **Flip Horizontally** and **Flip Vertically**.
  These only change how it's shown, never the file, and the next picture
  starts upright and fitted again.
- **3D models**, from STL, OBJ, PLY and 3MF files, and other kinds as a
  still picture. See [3D models](#3d-models).
- **Files sliced for a 3D printer**: the picture the slicer put in, and what
  it says about the print. See [Sliced files](#sliced-files).
- **Text**, from the first 512 KB of a file. Its Hex button switches to a
  hex dump and back. With the keyboard in the text (click in it), Ctrl+F
  finds something in it: Enter or Down goes to the next match, Up to the one
  before, and Escape closes the field, after which F3 and Shift+F3 still go
  on. Ctrl+G goes to a line by its number. Both are on its right-click menu.
- **A hex dump** of anything else, from the first 64 KB.
- **The first page of a PDF**, if poppler is installed.
- **The first page of a document**, spreadsheet or presentation, from Word,
  Excel, PowerPoint, LibreOffice and others, if LibreOffice and poppler are
  installed. It takes a second or two the first time. LibreOffice runs out of
  sight with macros off, and, where the system allows it, no way onto the
  network, so a file from a stranger can't tell anyone it was looked at.
- **Audio and video**, with a play button and a slider to move through it.
  A video shows its first picture until you play it. Music shows its title
  and artist, and its waveform, which fills with colour as it plays; click in
  it to go to that place.
- **For a folder**, how many items are in it.

Below the preview are the item's type, size and date, and a picture's
dimensions or a recording's length, album and genre. The arrows in the pane's
title move the cursor through the list without leaving the pane.

**View → Viewer Pane Layout** puts it **Beside the Files** or **Below the
Files**, and **Switch Layout** swaps between them. Drag its edge to size it.
**Lock Viewer Pane**, or the padlock in the pane's title, keeps the current
item in view while you move on, for comparing it with others.

The pane keeps up with the file it shows. If the file changes, say a log
that's being written to or a picture you've just saved, it shows the new
version, keeping your place in text. If the file is deleted or moved away,
the pane says so, unlocks if it was locked, and follows the selection again.

**Preferences → Viewer** has **Keep the last item when nothing is
selected**, **Wrap long lines of text**, **Play audio and video when
shown**, which starts them playing without pressing Play, and **Show a grid
under 3D models**.

**Preferences → Viewer → Folders Without Previews…** lists folders where
the pane shows only a file's name, type, size and date, without opening it:
for private folders you'd rather not see on screen, or slow ones where
reading every file you pass would hold things up. One folder to a line,
with the folders inside it included; `*` and `?` stand for any characters
and `~` for your home folder, so `~/Private` or `/mnt/backup*`. **Add
Current Folder** adds the folder you're in. **Network drives** treats every
share from another computer the same way.

### 3D models

STL, OBJ, PLY and 3MF files show as solid objects in the viewer pane and in
QuickShow (Space), from inside zips and other archives too:

- **Drag** to turn the model, or use the arrow keys once you've clicked it.
- **Shift+drag**, or drag with the middle button, to move it about.
- **Turn the wheel** to zoom in on what's under the mouse, or press + and -.
- **Double-click**, or press Home, to go back to how it was at first.
- **Wireframe**, in the pane's title, shows the edges of the triangles it's
  made of.
- Right-click it for **Zoom In**, **Zoom Out**, **Reset View**,
  **Wireframe** and **Grid**.

The grid under the model is for scale. Its squares are 10 mm, or 100 mm and
so on for something big, and the line below the model says which. That line
also has the model's width, depth and height, how many triangles it has and
its volume. The volume is what the solid takes up: a print with infill uses
less plastic. It's left out for a model with holes in its surface, which has
no inside to measure.

STL, OBJ and PLY files don't say what they're measured in, so the numbers
are taken as millimetres, as slicers do. A model of more than ten million
triangles isn't shown.

Other kinds, such as STEP, IGES, FBX, glTF, 3DS, COLLADA and USD, show as a
still picture if [F3D](https://f3d.app) is installed.

### Sliced files

For a file a slicer made for a 3D printer, the pane shows the picture of the
print inside it. Below are the print time, the filament or resin it takes,
the height of a layer and how many there are, as far as the file says. It
reads G-code (`.gcode`), Prusa's binary G-code (`.bgcode`), Bambu Studio's
and OrcaSlicer's `.gcode.3mf`, and the resin printers' `.ctb`, `.cbddlp`,
`.photon` and `.goo`. For a file with several plates, the picture is the
first one's and the rest is for all of them together.

G-code without a picture shows as text, with the same facts below. Slicers
put a picture in only when the printer's settings ask for one. Some newer
`.ctb` files are encrypted, and the pane says so.

### Splitting and joining files

**File → Split File…** cuts the selected file into parts that fit where the
whole doesn't: an e-mail, a stick or card formatted as FAT32 (which can't
hold a file over 4 GB), a CD or a DVD. Choose a number of parts, a size of
your own or one of the usual ones. The parts of "film.mkv" are called
"film.mkv.001", "film.mkv.002" and so on, as other programs name them, and
the file itself stays as it is.

**File → Join Files…** puts them together again. Select any one of the
parts, and the others in the folder are found; if one between them is
missing, you're told which. The window shows them in order, with the name
and size of the new file. Select several files instead to join just those,
such as text files: drag them, or use **Move Up** and **Move Down**, to
change the order. The parts stay until you delete them.

Neither replaces a file that's there, and both can be undone. If something
goes wrong part of the way, such as a full drive, nothing is left behind.
Parts made here can also be joined without CargoHatch: `cat film.mkv.* >
film.mkv` on Linux, or 7-Zip on Windows.

### Converting pictures

Select the pictures and choose **File → Convert Pictures…**, or the same in
their right-click menu, to make them into another kind or size:

- **Type:** JPEG, PNG, WebP, TIFF or BMP, or the kind each one is already.
  With ImageMagick installed (the `imagemagick` package) there's also GIF,
  AVIF and JPEG XL.
- **Quality**, for the kinds that lose a little to save room. At 90 a
  picture is hard to tell from the original.
- **Size:** as it is, a percentage, or to fit within a width and height,
  keeping its shape. **Never make a picture bigger** leaves small ones
  alone.
- **Turn:** to the right, to the left or upside down, or mirrored. A JPEG
  that's only turned loses nothing at all, when its size allows that and
  `jpegtran` is installed (part of `libjpeg-turbo`).
- **Put them:** beside each picture, or in the folder on the other side.
- **Add to the names:** `-small` makes `beach-small.jpg` from `beach.png`.

The lines at the bottom show the first picture's new name and size. The
choices are remembered, except **Move the originals to the trash**.

The new pictures keep the date taken, the camera, the place, the title and
the other details of the originals, if ExifTool is installed (the
`perl-image-exiftool` package) and the kind has room for them: BMP and GIF
haven't. They keep the file's date too, unless you say otherwise.

Some phones save a short video in a photo, or a layer that makes it brighter
on an HDR screen. The video stays in when a JPEG is turned, cropped, resized
or saved again as a JPEG with its details. Where it can't, the original is
never replaced; a copy beside it is fine. The HDR layer isn't kept, and
CargoHatch says so when the original has gone to the trash.

When a name is taken, it goes as it does for copying (see [When a name is
taken](#when-a-name-is-taken)), but a picture never takes the place of
another made at the same time. **Edit → Undo** takes the new pictures away
again and brings the originals back from the trash. A camera's RAW files
are developed in full, which takes a few seconds each. Of a picture that
moves, or a file with several pages, only the first picture is converted,
and the original is never moved to the trash.

### Kinds of pictures

The viewer pane, QuickShow and the picture thumbnails read the same kinds
of pictures:

- **The usual ones**: JPEG, PNG, GIF (animated too), WebP, BMP, TIFF, TGA,
  SVG, ICO and a few more.
- **Camera RAW files** from almost any camera (CR2, CR3, NEF, ARW, DNG, ORF,
  RW2, RAF, PEF and others). These show the preview the camera saved inside
  the file, which is quick, turned the right way up; the line under the
  picture says so. A RAW file with no preview is developed at half size
  instead, which takes a moment.
- **Many more** if **kimageformats** is installed: PCX, Photoshop, GIMP,
  Krita and others, and AVIF, HEIF and HEIC, JPEG XL, JPEG 2000 and EXR
  when the libraries for them are installed too (libavif, libheif, libjxl,
  openjpeg2 and openexr).
- **Anything ImageMagick reads**, if it's installed, for pictures nothing
  else can read.

A picture of a kind none of these read shows only its details, with a note
saying so.

**Preferences → Viewer → Image Converters…** sets your own commands for
other kinds. Each line is the extensions, a colon, then the command, with
`%f` where the file goes. The command writes the picture to its output, as
PNG or any kind CargoHatch reads, for example:

```
jxl: djxl %f - --output_format png
heic heif: magick %f png:-
```

Your converters come first, so one can also replace the usual way of
reading a kind. A converter has 15 seconds to finish. Turn off **Use
ImageMagick for other pictures CargoHatch can't read** there to keep
ImageMagick out of it.

### QuickShow

Press **Space** in a file list for a quick look at what's under the
cursor, big, in a popup over most of the screen. It shows everything the
viewer pane does, and the pane doesn't need to be open.

- **Tap Space** and it stays open. Space again, Escape or Enter closes it.
- **Hold Space** and it shows only while you hold it, closing when you let
  go.
- **The arrow keys** move to the item before or after, so you can go
  through a folder of pictures without closing it. **+** and **−** zoom,
  and Page Up, Page Down, Home and End scroll text.
- Clicking outside it closes it.

**View → QuickShow** opens it from the menu. Space usually selects the item
under the cursor; with QuickShow it doesn't, but Ctrl+Space still does. If
you'd rather Space selected, turn off **Preferences → Mouse and keyboard →
Space opens QuickShow**.

**Text that no application opens** shows in QuickShow when you double-click
it, instead of a message saying that it can't be opened. **Preferences →
Viewer** turns that off.

### Playing sounds

**View → Play Sounds** plays the sound file under the cursor in a small
window of its own, and then the ones after it in the list. If several are
selected, it plays just those. The window shows the sound's waveform, and
its title, artist and album when the file has them. Click the waveform to go
to that place. A file that can't be played is passed over, and the window
says why.

| Key | What it does |
|---|---|
| Space | Play or pause |
| ← and → | Back or on 5 seconds |
| Page Up and Page Down | The sound before or after |
| ↑ and ↓ | Louder or quieter |
| Home | Back to the start |
| Escape or Q | Close, which stops the sound |

To have a double-click play sounds here instead of in their application,
turn on **Preferences → Viewer → Play sound files in CargoHatch**.

### The image viewer

**View → View Picture** (Shift+Space) opens the picture under the cursor
in a window of its own, to look at properly and step through the rest. If
several pictures are selected, it steps through just those; otherwise
through every picture in the list, in the list's order. It reads the same
kinds of pictures as the viewer pane, and reads the next one ahead, so
stepping through is quick.

| Key | What it does |
| --- | --- |
| Right, Down, Page Down, Space | Next picture |
| Left, Up, Page Up, Backspace | Previous picture |
| Home, End | First and last picture |
| + and − (or the wheel) | Zoom in and out |
| 0 | Fit to the window |
| 1 | Actual size |
| R and L | Rotate right and left |
| C | Crop: choose the part to keep |
| M | Mark the picture, or take the mark off |
| I | Information about the picture |
| H | Histogram |
| Z | Magnifier |
| G and Shift+G | Lighter and darker |
| N | As light as it is |
| Ctrl+S | Save the picture as turned and cropped |
| Ctrl+Shift+S | Save it as another file |
| F, F11 or Enter (or double-click) | Full screen, on black |
| S or F5 | Start or stop the slideshow |
| P | Pause the slideshow, or go on |
| [ and ] | Less or more time for each slide |
| Escape | Stop the slideshow, leave full screen, or close |
| Q or Ctrl+W | Close |

Drag a zoomed picture to move it about. Pictures bigger than the window
are fitted to it; smaller ones stay their own size, unless you turn on
**Enlarge Small Pictures to Fit** in the right-click menu, which also has
flipping. See-through parts show a checkerboard. Turning and flipping
only change how the picture is shown, until you save it.

**Keep in Step with the List** in the right-click menu links the viewer to
the list it came from: the cursor there goes to each picture you look at,
and the viewer shows the picture you move the cursor to, even in another
folder. Beside the main window, it's a big preview you can work with.

To pick out the best of a folder, press M on each one you want: a star shows
that it's **marked**. **Marked Pictures** in the right-click menu then looks
through just those, selects them in the list, or adds them to a
[collection](#collections). You can mark pictures from several folders; the
marks stay until you clear them or quit CargoHatch.

**Preferences → Viewer** says what the mouse does here. The wheel can go to
the next picture and back rather than zooming (Ctrl and the wheel still
zooms), and a click near the left or right edge can do the same. A
double-click or a middle click can go full screen, switch between actual
size and fitted, close the viewer or do nothing. A mouse's back and forward
buttons always step through the pictures.

**Look Closer** in the right-click menu has what helps to judge a photo:

- **Information** (I) shows what's known about the picture in a corner: its
  type and size, and with ExifTool installed also its title, the date it
  was taken, the camera, lens and exposure.
- **Histogram** (H) shows how many of its pixels are dark (left) and light
  (right), for red, green and blue. A photo bunched up at one end is too
  dark or too light.
- **Magnifier** (Z) shows the part under the mouse three times as big.
- **Lighter** and **Darker** (G and Shift+G) bring out what's hidden in
  shadows or glare. Only what you see changes, never the file, and it stays
  for the next pictures until you press N or close the viewer.

To **crop** a picture, press C and drag over the part to keep. Drag its
edges and corners to adjust it, or its inside to move it; hold Shift to keep
the picture's shape. The line at the bottom says how many pixels are left.

**Save** (Ctrl+S) puts the turned, flipped or cropped picture in the old
one's place, and the old one goes to the trash. **Undo** in the main window
brings it back. **Save As…** (Ctrl+Shift+S) makes another file and leaves
this one alone; the name's extension says which kind, so `beach.webp` saves
a WebP. A JPEG that's only turned loses nothing at all, when its size
allows; otherwise it's saved at quality 95. The date taken and other details
are kept, which needs ExifTool, as for [converting
pictures](#converting-pictures); without it, a picture that has them isn't
replaced. Moving pictures, and pictures inside archives, can't be changed.

If a picture is saved again while it's shown (from a photo editor, say),
the viewer shows the new version, keeping its zoom and turn. If it's
deleted or moved away, the viewer goes on to the next one.

**View → Slideshow** shows the same pictures full screen, one after
another, from the one under the cursor; in the viewer, press S. The arrow
keys still go forward and back. Each picture shows for 5 seconds and fades
into the next, and after the last it starts again. **Slideshow Options** in
the right-click menu changes the time, the fading and whether it starts
again, and can show the pictures in **random order**, each once before any
comes twice. The same choices are in **Preferences → Viewer**. The pointer
hides while slides show, and the desktop is asked to keep the screen on.

To open pictures in the viewer when you double-click them or press Enter,
rather than in their application, turn on **Preferences → Viewer → Open
pictures in the image viewer**.

## Selecting and finding

### Selecting

Click to select one item, Ctrl+click to add or remove one, Shift+click for a
run of them, or drag across empty space. **Preferences → Mouse and keyboard
→ Dragging from an item that isn't selected selects more** lets you start the
drag on an item too.

In Power mode, a click adds or removes without Ctrl, and Shift+click takes
the run from the last one you clicked. **Preferences → Mouse and keyboard →
Mouse buttons in Power mode** sets what each button does there: add or
remove the item, only add, only remove, or what it does in the other modes.
Keep the button down and move to do the same to every item you pass over.
Where the right button selects, Ctrl+right-click or the Menu key opens the
menu.

- **Edit → Select All** (Ctrl+A).
- **Edit → Select → Files Only** and **Folders Only**.
- **Edit → Select → Empty Folders** selects the folders here with nothing
  in them, not even hidden files.
- **Edit → Select → Not on the Other Side**, **Also on the Other Side** and
  **Newer Than on the Other Side** compare names with the folder on the
  other side (or the paired window), to copy across just what's missing or
  changed.
- **Edit → Select → None** (Esc).
- **Edit → Select → Invert Selection** (Ctrl+I).
- **Edit → Select → Reselect Previous** (Ctrl+Shift+R) brings back the
  selection from before the last command, such as a copy or a rename.
- **Edit → Select → Select Matching** (Ctrl+S) selects by name: wildcards
  such as `*.jpg;*.png` (separate several with `;`) or a regular expression
  that matches the whole name, for files, folders or both. It can select
  only the matching items, add them to the selection, or take them out of
  it, and remembers the patterns you used.
- **Edit → Select → Select by Filter…** (Ctrl+Alt+S) selects by a
  [filter](#filters): size, dates, type, contents and so on. It can select
  only the matching items, add them or take them out, hide them, or hide
  everything else, and starts with the filter you used last.
- **Edit → Select → Newest File**, **Oldest File**, **Largest File** and
  **Smallest File**. If several tie, all of them are selected, and where
  there are only folders, it goes by those.
- **Edit → Select → Same Extension** and **Same Type** add everything like
  the items already selected. The one below follows the column the list is
  sorted by: the same size, the same day, or for names **Same Name, Any
  Extension** (`photo.jpg` and `photo.raw`).
- **Edit → Select → Saved Selections** keeps the names of the selected items
  under a name with **Save Selection…**, and selects them again when you
  pick it, in this folder or in another that has items with those names.
- **Edit → Select → Go to Next Selected** (Ctrl+F3), **Go to Previous
  Selected** (Ctrl+Shift+F3), **Go to First Selected** and **Go to Last
  Selected** move through the selected items without changing the
  selection, scrolling to each one. With the viewer pane open, it shows
  each in turn. After the last comes the first again.

### Find as you type

Type in the file list and CargoHatch jumps to the first name that matches,
in a small field at the bottom. Every matching name is highlighted, and
marked on the scroll bar. **Edit → Find Next** (F3) and **Find Previous**
(Shift+F3), or ↓ and ↑ while the field is open, go between the matches. Esc
closes the field; Enter closes it too, or opens the item if you choose.

**Preferences → Finding → Find as you type** sets how it looks:

- **Anywhere in the name**: matches inside names, not only at the start,
  though names that start with the text come first.
- **Ignore accents**: `cafe` finds `café`.
- **Ignore extensions**: doesn't match the text in extensions.
- **Prefer shorter names**: jumps to the shortest match.
- **Repeating a letter steps through names**: pressing `d` again and again
  goes through the names starting with d.
- **Highlight matches**, **Mark matches on the scroll bar**, and **Keep
  highlights until Escape**.
- **Enter opens the found item**.

Three keys do something else when they're typed first: `/` starts a path
in the location bar with `~`, listing your folder aliases to pick one or
type on; `\` opens the filter bar; and `?` opens **Find Files** for this
folder. Turn **Typed first, / goes to an alias, \ filters and ? finds
files** off to find names that start with them instead.

### The filter bar

**View → Filter Bar** (Ctrl+F) shows only the names that match what you
type: part of a name, or wildcards such as `*.jpg;*.png`. Esc shows
everything again, and Enter or an arrow key goes back to the list. Its
Options menu has **Match Part of the Name**, **Match Any Word** (any of
several words separated by spaces), **Ignore Accents**, **Ignore
Extensions** and **Regular Expression**, and **Make These the Defaults**.

**Preferences → Finding → Filter bar** has **Filter while typing** (otherwise
it filters when you press Enter), **Select the first match**, and **Clear
when changing folders**.

### Showing only some items for now

These are about the tab you're in, and change nothing on the disk. A strip
over the list says what's happening, with a button to undo it.

- **View → Show Only** lists the kinds of file in the folder (pictures,
  documents and so on) and their extensions, with how many there are of
  each. Tick one or more; folders always show. The labels in the folder are
  there too: tick **With Any Label**, or the labels you want, to see only the
  files and folders that have one of them. **All Files** shows the rest
  again.
- **View → Hide → Hide Selected** takes the selected items out of the list,
  and **Hide Unselected** leaves only those. **Show All Again** brings
  everything back, and so does going to another folder.
- **View → Show Everything in This Tab** (Ctrl+Shift+H) sets every filter
  aside: hidden files, the names the global filters hide, and the two above.
  It stays on as the tab goes from folder to folder, until you turn it off.

### Finding files

**Edit → Find Files…** (Ctrl+Shift+F) opens the Find page of the utility
panel, along the bottom of the window, set to look in the folder you're
in. **View → Utility Panel** shows or hides the panel, and it's remembered
with the window.

- **Name**: words that must all be in the name, in any order, whatever
  their case and accents (`report 2024` finds "2024 tax report.ods"). The
  list beside it can take **any of the words** instead, **wildcards** that
  match the whole name (`*.jpg; *.png`), or a **regular expression**. Left
  empty, any name will do. The names you looked for are in its list.
- **Match case**, **Ignore accents**, and **Files only** or **Folders
  only**. **Empty folders** finds folders with nothing in them, and
  **Folders with no data** those holding nothing but empty files and
  empty folders, to tidy away.
- **Containing**: text the file must have in it, read as UTF-8. Its
  **Options** are **Regular Expression**, **Match Case**, **Whole Words
  Only** and **Any of the Words**. Only files are searched for text.
- **Rules**: anything more the item must be: its size, dates, type,
  attributes and so on, in any combination. **Rules…** opens the
  [filter](#filters) window to set them, and **Clear** takes them away.
- **Look in**: a folder, typed (with completion) or chosen with
  **Browse…**. It can be a folder inside an archive.
- **Subfolders**, **Inside archives** (searching inside the zip, 7z and tar
  archives it comes across), **Hidden items**, and **This drive only**,
  which doesn't go into other drives mounted inside the folder, such as
  network drives.
- **Quick (from the index)** reads the index of the disk that the `plocate`
  package keeps, instead of going through the folders: much quicker across
  a big folder or the whole disk. The index is brought up to date once a
  day, so files made since then aren't found, and it doesn't look inside
  archives. Everything else on the page works as usual.
- **Leave out**: names to skip, separated by `;`, like `node_modules;
  *.tmp`. Folders with those names aren't gone into.

Enter in any of the fields, or **Find**, starts the search; **Stop** ends
it. The results list on the right as they're found, with their folder,
size and date; click a heading to sort by it. Double-click or Enter opens
an item (a folder opens in the active tab), and Ctrl+Enter shows it in its
folder there. Right-click for **Copy**, **Cut** and **Copy Full Paths**
(then paste anywhere), **Move to Trash**, **Delete Permanently…**,
**Remove from the List** and **Properties**. Items can be dragged out of
the list to a folder or another program.

**Results** under the list puts the results (the selected ones, or all of
them) in a tab of their own with **Show in a Tab**, as the **Find Results**
collection, which the next search there replaces; or adds them to a
collection with **Add to Collection**. Search a collection by typing its
folder in **Look in**, to narrow the results down further.

**Saved Searches** keeps a search under a name: **Save This Search…**, then
pick it from the menu to fill in the page again, or **Delete** it. The
last search is filled in each time the panel opens.

### Filters

A filter is a list of rules about files, used by Find's **Rules…**, **Select
by Filter…** and the [filtered copies and deletes](#only-some-of-the-files). Each
line is one rule: choose what it looks at, how to compare, and with what.

- **Name**: wildcards that match the whole name (`*.jpg;*.png`), text
  anywhere in it, or a regular expression.
- **Item**: a file, a folder or a link. **Type**: pictures, music, videos,
  documents, text, archives or programs.
- **Size**: at least, at most or exactly so many bytes, KB, MB or GB.
- **Date modified**, **Date created** and **Date opened**: in the last so
  many minutes, hours, days, weeks, months or years, or on, before or after
  a day.
- **Attribute**: hidden, read-only, executable, empty, or a broken link.
- **Contents**: text in the file, read as UTF-8, or a regular expression.
- **Label**: one label, or any label at all. **isn't** finds what doesn't
  have it.
- **Comment**: text in the comment, or a regular expression.
- **Saved filter**: whatever another filter you've saved lets through.

**Options** beside a name or text has **Match Case**, and for contents
**Whole Words Only**. At the top, choose whether **all**, **any** or
**none** of the rules must be true. **Add Group** puts a set of rules with
its own all, any or none inside the list: "pictures, and either over 5 MB
or older than a year" is a rule and a group of two.

A rule that can't be answered never lets an item through, even one like
"doesn't contain": a file that can't be opened, the size of a folder, or a
creation date the drive doesn't keep.

**Saved Filters** keeps a filter under a name (**Save As…**) and opens it
again. A filter that uses a saved one follows any change you make to it.
**Export All…** writes your saved filters to a file to share or move to
another computer, and **Import…** reads one; a name you already use for a
different filter comes in with a number after it.

### Finding duplicates

**Edit → Find Duplicates…** opens the Duplicates page of the utility panel,
set to look in the source folder and, with two sides showing, the
destination folder too.

- **Look in**: one or more folders, separated by `;`. **Add…** adds one
  chosen with the desktop's chooser.
- **The same**: what makes two files copies of each other. **Contents**
  (the default) compares what's in them, which takes the size with it;
  **Name**, **Size** and **Date** (modified at the same second) can be
  used alone or together. Contents are compared by size first, then by the
  start and end of each file, and only files still alike are read whole,
  so a big folder doesn't take long. What's been read is remembered while
  CargoHatch runs.
- **Subfolders**, **Hidden items**, **This drive only**, and **Leave out**,
  as in Find.
- **Hard links count once**: hard links to one file take no more room, so
  they aren't copies. Symbolic links are never counted.
- **Empty files** are all the same as each other, so they're left out
  unless ticked; **Leave out under** leaves out small files too.

The groups found come biggest waste first, each copy with a box to mark
it. **Mark** fills in the boxes for you: **All but the First**, **All but
the Newest** or **All but the Oldest**, or **Unmark All**. Right-click a
copy for **Mark the Copies in** its folder, or **Keep the Copies in** it,
which marks the copies elsewhere; marking a folder's copies never marks
every copy in a group. The line below says how much the groups waste and
how much is marked.

**Delete** → **Move Marked to Trash** or **Delete Marked Permanently…**
removes the marked copies, but only once every group has a copy left
unmarked. What's gone leaves the list. Double-click a copy to open it, or
right-click for **Open**, **Show in Folder** and **Copy Full Paths**.

### Synchronising folders

**Edit → Synchronise Folders…** opens the Synchronise page of the utility
panel, with the left and right sides' folders filled in. It brings two
folders into line: a backup with its original, say, or the same project
on two drives.

- **Left** and **Right**: the two folders, typed or chosen with
  **Browse…**; **Swap** turns them round.
- **Copy**: **Left to right →** makes the right like the left, **Right to
  left ←** the other way, and **Both ways ↔** gives each side what's new or
  newer on the other.
- **Compare contents** reads files of the same size to see whether they
  differ; otherwise files differ when their sizes or dates do (dates within
  two seconds count as the same, as some drives keep them roughly).
- **Subfolders**, **Hidden items** and **Leave out**, as in Find.
- **Trash what the other side hasn't** (one way only): what's in the
  folder copied to and not in the other goes to the trash.
- **Dates an hour apart are the same**: memory cards and other drives that
  keep local time look an hour out after summer time starts or ends.

**Compare** lists what would be done, and changes nothing: each item with
what will happen to it (**Copy to the right →**, **Replace on the right
→**, **Trash on the right** and the like) and what each side has. A
folder on one side only is copied whole. A **conflict** is left alone
unless you say otherwise: a file newer on the side being copied to, files
that differ from the same time, a file on one side where the other has
a folder, or a folder that can't be read on one side, as what it's missing
can't be told then. Untick anything to leave it alone, or right-click to choose
**Copy to the Right**, **Copy to the Left**, **Trash on the Left**, **Trash
on the Right** or **Leave Alone**; double-click shows an item in its
folder.

**Synchronise** does what's ticked: the copies in one progress window,
replacing the older files, then the trash. It compares again afterwards,
so anything left shows.

## Copying and moving

### To the other side, or anywhere

- **Edit → Copy to Other Side** (F5) and **Move to Other Side** (F6) take
  the selected items to the destination's folder.
- **Edit → Copy To** (Shift+F5) and **Move To** (Shift+F6) ask where, with a
  field to type a path (aliases work) or the desktop's folder chooser. A
  folder that doesn't exist yet is created.
- **Edit → Move or Copy to Other Side** (Ctrl+F5) moves the items if
  they're on the same drive as the other side, and copies them if not, as
  dragging them there does.
- Hold **Shift** while picking **Copy to Other Side** or **Copy To** from a
  menu to move instead.
- **File → Duplicate** (Ctrl+D) copies the selected items in the same
  folder, with "(2)" and so on added to their names. **Duplicate with Date
  and Time** adds those instead, as in "Report 2026-12-17 14.30.05.txt".
- **Edit → Move into New Folder…** asks for a name, makes that folder here
  and moves the selected items into it. A folder already there is used as it
  is. **Move into Dated Folder** does it without asking, with the date and
  time as the name. Undo moves the items back and removes the new folder,
  unless something else has been put in it.
- **Edit → Make Links** makes links to the selected items instead of
  copies: **Symbolic Links on the Other Side**, **Relative Symbolic Links
  on the Other Side** (which keep working when both folders move together,
  as on a USB stick), or **Hard Links on the Other Side** (a second name for
  the same file, on the same drive). **Symbolic Links To…** asks where.
  **Edit → Paste as Link** does the same with what's on the clipboard.

### Only some of the files

**Edit → Filtered → Copy Filtered…** and **Move Filtered…** take just the
files that pass a [filter](#filters) out of the selected items and the
folders among them, or out of the whole folder if nothing is selected. They
go to the other side, or with no other side, to a folder you choose.

- **Look inside folders** goes into the folders, all the way down; without
  it only the selected files are looked at. **Skip folders called** names
  folders to pass by, such as `node_modules; .git`.
- The files keep the folders they're in, which are made again at the other
  end; folders with nothing to copy aren't. **Put all the files in one
  folder, without their own folders** leaves the folders out, and numbers
  files with the same name ("photo (2).jpg"), so none is lost.

**Find the Files** lists what the filter picks, and how much it comes to.
Nothing is copied until you then press **Copy … Files**, and changing a rule
means looking again. A folder is never picked itself, only the files in it,
and a link is copied as a link.

**Edit → Filtered → Always Filter Copies and Moves** asks for the filter
every time you use F5, F6, **Copy To** or **Move To** in this window, until
you turn it off or close the window. Pasting and dragging aren't filtered.

### Only what's new or changed

**Edit → Update Copy…** brings an older copy up to date, such as a backup on
a USB stick. It takes the selected items, or the whole folder if nothing is
selected, to the other side, or with no other side, to a folder you choose.
It goes into the folders and copies only the files that are, as you tick:

- **Not there yet**, with any folders that are missing.
- **Newer than the one there**.
- **Larger** or **Smaller than the one there**, whichever is newer.

Files there are replaced without asking (except read-only ones, if you've
chosen to be asked about those). The rest are left alone, and nothing is
deleted. The status bar says how many were copied, and how many were already
up to date.

Dates up to two seconds apart count as the same, as USB sticks don't keep
them more closely; **Dates no further apart than** changes that. **Dates an
hour apart are the same** is for drives that keep local time, which summer
time moves. **Sizes no further apart than** does the same for sizes. The
choices are kept for next time.

To see what differs before copying, or to delete what's gone, use
[Synchronise](#synchronising-folders) instead.

### When a name is taken

When an item with the same name is already there, CargoHatch asks, showing
both side by side with their sizes, dates and pictures, and which is newer
or larger. The choices are:

- **Replace** it, or **Replace if Newer**.
- **Skip** this item.
- **Rename the Copy**, to a name it suggests or one you choose.
- **Rename the Existing File**, and copy the new one in beside it.
- **Move the Existing File to Trash, Then Copy**.
- **Resume**: carry on from where an earlier copy of a big file stopped.
- For folders, **Merge**: put the incoming folder's contents into the
  existing one.

**Do this for the rest as well** answers the same for every other name that
clashes. **Settings → When Names Are Taken** sets the answer once for good:
**Ask**, **Skip**, **Replace**, **Replace if Newer**, **Rename the Copy**,
**Rename the Existing Item**, **Resume** or **Move the Existing Item to
Trash**, plus **Ask Before Merging Folders** and **Ask Before Replacing
Read-Only Files**. **Skip Files Already There** leaves a file alone without
asking when one of the same name, size and date (to two seconds) is
already there, so copying a folder again only brings what's new or
changed.

### What copies keep

Copies have the dates and permissions of the originals. **Preferences →
Copying and moving → What copies keep** decides the rest:

- **Tags and comments**: on, as it starts. These, labels, and anything else
  programs have noted on a file or folder, such as where a download came from, are
  extended attributes.
- **The owner, group and access list**: off, as it starts. Copies are then
  yours, and in a shared folder they belong to its group. Turn it on for
  backups. Only root can give files to someone else, but you can give them to
  any group you're in. A program set to run as its owner or group loses that
  if the copy has another.

Moving keeps all of it, to another drive too. Not every drive can hold it:
USB sticks with FAT or exFAT have no permissions or owners, nor many network
shares, and what can't be kept is left out without a message.

Sparse files, such as disk images that are mostly empty, take no more room
as copies than they did, if the drive allows it.

### What duplicates and dated folders are called

**Preferences → Copying and moving → Names of duplicates and dated folders**
has a pattern for each. In them, `{name}` is the original's name, `{n}` a
number from 2 up, `{date}` the date and `{time}` the time. Anything else is
used as you type it, and the extension stays at the end.

| Pattern | "Report.txt" becomes |
|---|---|
| `{name} ({n})`, the usual | Report (2).txt |
| `Copy of {name}` | Copy of Report.txt, then Copy of Report (2).txt |
| `{name} {date}` | Report 2026-12-17.txt |

Pasting into the folder the items came from names them the same way. Dated
folders use `{date} {time}`; with `{date}` alone, everything you move on one
day goes into one folder. Clear a field to go back to the usual.

A name can be at most 255 bytes long, about 255 letters in English and fewer
in many other languages. When a duplicate's name would be longer, the end of
the original's name is cut short, before the extension. If your pattern's own
text leaves no room, the usual `{name} ({n})` is used instead. A dated
folder's pattern that's too long gives way to the usual `{date} {time}`.

### When a copy is done

On a USB stick or another drive you can eject, a copy is done once it's all
written there. The same goes for network drives. Moving to another drive
only removes each original once its copy is written, and a file being
replaced stays until the new one is.

Copies to a drive inside the computer are finished by the system in the
moments after, which is much quicker with many small files. If the power
goes just then, the newest copies may be missing or not whole, while the
originals are untouched.

Within one drive with btrfs or XFS, a copy is there at once, however big. It
shares its contents with the original, and takes room only as one of them
changes. Either can be changed or deleted without touching the other, but
it's no backup: if the drive damages that part, both are hit.

### The jobs bar and the progress window

Copies, moves, deletes and the like that are under way show in the **jobs
bar** along the bottom of the window, in every window: what each is, how
far it's got, and **Pause**, **Stop** (which keeps what's done) and
**Details**. The bar goes once they're all done.

### When the jobs are done

**When they're all done**, under the jobs in the jobs bar, can quit
CargoHatch, put the computer to sleep or shut it down once every job has
finished, so a long copy can run while you're away. It counts for the jobs
under way and any started before they finish, and waits for an **Undo**,
**Redo** or **Empty Trash** still going, then goes back to **Do
nothing**. First a window counts down from 60 seconds, with a button to do
it at once and **Cancel**; Enter and Escape cancel too, so a key pressed by
chance never shuts the computer down. If a job had a problem or was stopped,
nothing happens and a notification says so, so the problem waits for you.
Quitting still asks first about files opened from an archive that may be
open. Choices this computer doesn't allow aren't offered.

### Sounds

**Preferences → Copying and moving → Jobs** has two sounds, both off unless
you turn them on: **Play a sound when a long job is done** (one that took
more than five seconds; a job that's stopped makes none) and **Play a sound
when a job has a problem**, whatever its length. CargoHatch has its own
short chimes, played at the desktop's volume.

Big jobs (copies, moves, extracting, making archives) take turns: one that
writes to a drive another is already writing to waits until that one's
done, as two at once on one drive are slower than one after the other.
Reading from the same drive doesn't count, so copies from your home folder
to two USB sticks run side by side. The bar
says it's waiting, with **Start Now** to start it anyway. **Preferences →
Copying and moving → Jobs** turns that off (**One job at a time on each
drive**).

A copy, move or delete counts its files before it starts, so it can say how
much is left; the bar says **Counting** meanwhile, and stopping it then
leaves everything as it was. With very many files, or over a slow network,
that can take a while. Turn off **Count the files first**, in the same place,
and jobs start at once, but show only what's done so far.

Once counted, a copy or move that needs more room on a drive than is free
there says so before anything is copied: **Not Enough Room**, with how much
it needs and how much is free. **Cancel** leaves everything as it was;
**Copy Anyway** (or **Move Anyway**) starts it all the same, and it stops
with an error if the drive fills. A move on the same drive needs no room,
nor does a copy on a drive that shares what's in copied files (btrfs, XFS),
so neither asks. Turn off **Warn before a copy that won't fit**, in the same
place, to never be asked.

**Details** opens a job's progress window, with a graph of the speed and
the time left. **Open a progress window for each job**, in the same place,
opens one by itself for any job that takes more than a moment. It can **Pause** and **Resume**,
**Skip File** to leave the file being copied and go on, or **Abort**, which
stops but keeps what's done. **Unattended** stops it asking: anything that
would need an answer is skipped and listed at the end.

When an item can't be copied, moved or deleted (the drive is full, a
folder can't be written to, a drive was pulled out), the work waits and
says what went wrong: **Try Again** once it's sorted out, **Skip** it,
**Skip All** to leave this and anything else that goes wrong without
asking, or **Stop**. Whatever was skipped is listed at the end, where
**Copy the List** puts the list on the clipboard.

A file being copied is written beside its new place under a temporary name
(such as `photos.zip.Ab12Cd`) and given its real name once it's whole. If a
USB stick is pulled out or a share drops part way, that unfinished copy
can't be cleared away, and is still there when the drive comes back. So
when a drive is plugged back in (or a phone or share reconnects, or
CargoHatch next starts), CargoHatch looks for what was left and asks:
**Remove** it, or **Keep** it. It never asks about the same one twice.

### Drag and drop

Drag files to the other side, to a tab (hold them over it to switch to it),
to a folder, to the folder tree, to the location bar, to another window, or
to another program. The status bar says what letting go will do. Hold:

- **Ctrl** to copy,
- **Shift** to move,
- **Ctrl+Shift** to make links,
- **Alt** to be asked.

With no key held, **Settings → When Dropping Files** decides: **Move on the
Same Drive, Copy Between Drives**, which is the usual way, or always
**Copy**, always **Move**, or **Ask**. Files from other programs are copied.

**To reach a folder further in**, hold the files over a folder in the list
for a moment. It opens, and you can go on to one inside it in the same way.
Hold them over `..` or a folder in the location bar to go up. Drop them
anywhere in the tab and it stays there, with the way back under **Back**. Take
them out of the tab, and the list goes back to where it was, with the same
items selected. Just after a folder opens, letting go drops the
files into that folder, whatever has come up under the pointer; move the
pointer to choose something inside. Locked tabs stay where they are. With the
[Navigation Lock](#moving-in-step-the-navigation-lock) on, the other side
follows once you drop the files.

In the folder tree, holding files over a closed branch opens it. It closes
again when the files go elsewhere; if you drop them inside it, the way there
stays open.

Two settings under **Preferences → Copying and moving → Dragging and
dropping**:

- **Open a folder when dragging over it**: how long you hold first, **After
  0.4 seconds**, **After 0.7 seconds** (as it starts) or **After 1.5
  seconds**, or **Never**. It goes for the list, the location bar and the
  tree.
- **Drop files into the folder they're let go on**: on, as it starts, files
  dropped on a folder in the list go into it. Turn it off and files dropped
  anywhere in the list go into the folder it shows, so a drop that lands on a
  folder by accident does no harm. Folders still open when you hold files
  over them.

## The clipboard

- **Edit → Cut** (Ctrl+X), **Copy** (Ctrl+C) and **Paste** (Ctrl+V) work
  with other file managers in both directions. Right-click a folder to
  **Paste Into Folder**.
- **Edit → Paste as Link** makes links to the copied items instead: a
  **Symbolic Link**, a **Relative Symbolic Link** (one that still works if
  both are moved together), or a **Hard Link** (another name for the same
  file, on the same drive).

**A picture or text on the clipboard** becomes a file when you paste it in a
folder: "Pasted Picture.png" or "Pasted Text.txt", ready to be given a name
of its own. That's handy for screenshots and pictures copied in a web
browser. **Edit → Paste as New File** lets you choose: **Text**, **PNG Picture**,
**JPEG Picture**, **WebP Picture** or **BMP Picture**. Passwords copied in a password manager
that marks them as such aren't saved.

**Edit → Copy Contents** does the opposite. It copies the picture in the
selected file, or the text of those selected, one after another, to paste
into another program. In the image viewer, Ctrl+C copies the picture as you
see it, turned and lightened.

**Edit → Copy Names** copies the selected items as text:

- **Full Paths** (Ctrl+Shift+C), **Names** (Ctrl+Alt+C), **Names Without
  Extensions**, **Folder Paths** (the folders they're in), **URLs**, and
  **Paths Quoted for the Shell**, ready to paste into a terminal.
- **On One Line** puts them on one line with spaces between, rather than one
  per line.
- **Custom Format** writes them however you like, showing what it gives as
  you type. The codes are `{path}`, `{name}`, `{stem}` (the name without its
  extension), `{ext}`, `{folder}` (the folder's path), `{parent}` (the
  folder's name), `{alias}` (the path with a folder alias), `{url}`,
  `{quoted}`, `{size}`, `{bytes}` and `{date}`, with `\t` for a tab and `\n`
  for a new line. So `[{name}]({url})` makes Markdown links.
- **Columns as a Table** and **Columns as CSV** copy the list as it shows
  (see [Columns](#columns)).

## Deleting

- **File → Move to Trash** (Delete) moves the selected items to the trash,
  where they can be put back from.
- **File → Delete Permanently** (Shift+Delete) deletes them for good, after
  asking.

- **Edit → Filtered → Delete Filtered…** deletes just the files that pass a
  [filter](#filters), from the selected items and the folders among them, or
  from the whole folder if nothing is selected. It lists them first, as
  [Copy Filtered](#only-some-of-the-files) does, and the folders themselves
  stay. They go wherever Delete sends things. **Always Filter Deletes** asks
  for the filter every time you press Delete in this window.

**Go → Trash…** shows what's in the trash, the newest first: each item's
name, the folder it came from and when it was deleted. It's the desktop's
own trash, shared with other file managers, and it includes the trash on
USB sticks and other drives that are plugged in.

- **Restore** puts the selected items back where they were. If the folder
  has gone, it's made again; if the name has been taken since, the item
  comes back as "name (2)". Items put back in the folder you're looking at
  are picked out.
- **Delete Forever** deletes the selected items for good, after asking.
- **Empty Trash** deletes everything in it, after asking. **File → Empty
  Trash…** does the same from the menu.

The trash's own files are still there to browse, in `~trash` (the home
trash's `files` folder), but going through the Trash window keeps the record
of where each item came from in step.

**Preferences → Deleting** has:

- **Delete moves to the trash**: turn it off and Delete deletes for good,
  while Shift+Delete moves to the trash.
- **Ask before moving to the trash** and **Ask before deleting
  permanently**.
- **Folders that aren't empty**: delete them with what's in them (as it is
  unless you change it), leave them and delete the rest, or delete nothing
  at all if there's one among the items. Either way it says which folders
  they were. This goes for the trash and for deleting permanently, inside
  archives too. A folder holding only empty folders counts as empty; one with
  a hidden file doesn't, and nor does one you aren't allowed to look into.
  Synchronise lists what it will delete beforehand, so it doesn't use this.
- **Ask about each file** and **Ask about each folder**, when deleting
  permanently.
- **Delete read-only files without asking**.
- **Select the next item after deleting**, so you can carry on from where
  you were.

## Renaming

### One item: F2

**File → Rename** (F2) edits the name in place. Press F2 again to select the
whole name, and again for just the extension. Enter renames, Esc doesn't.
Tab or Down renames and goes straight on to the next item, and Shift+Tab or
Up to the one before, with the cursor in the same place, so a run of names
can be fixed one after another.
**Preferences → File lists → Renaming starts with** sets what's selected
first: the name without its extension, the whole name, the extension, or
the cursor at the start or the end.

With **Preferences → Mouse and keyboard → Rename by clicking a selected
name** on, clicking the
name of an item that's already selected, and only that one, starts renaming
it after a moment, as in other file managers. A double-click still opens it.

Type a path instead of a name to **move the item as you rename it**:
`../Old/` puts it in the folder Old beside this one under its own name, and
`~/Music/song.mp3` gives it a new name there too. Folders are offered as you
type the path, as in the location bar. The folder must be there already.
Press Enter to move it; leaving the field some other way moves nothing.
It's a move like any other, with Undo. In a collection it moves the file
itself, and a path into a collection adds the item to it. This isn't for
items in archives.

CargoHatch never renames over another item: if the name is taken, it says
so and leaves both alone. With **Preferences → File lists → Add (2), (3)…
when a new name is taken**, it adds a number instead. **Suggest names while
renaming**, beside it, fills in the rest of a name in the folder that starts
with what you've typed; type on to ignore it. Both are off to start with.

### Several items: Rename Several

Select the items and choose **File → Rename Several** (Shift+F2), or from
the right-click menu. The dialog shows every name and what it will become,
as you type. Names that won't change are dimmed, and a name with a problem
is red, with the reason below the list; Rename stays off until every
problem is sorted out.

**Rename by** chooses how the new names are worked out:

- **Finding text**: Find is plain text, and every place it occurs is
  replaced with Replace with. Leave Replace with empty to remove it. Leave
  Find empty and Replace with becomes the whole name.
- **Wildcards**: Find is a pattern for the whole name, where `*` matches any
  run of characters and `?` one character. Each `*` or `?` in Replace with
  takes what the next one in Find matched. So Find `*.jpeg` and Replace with
  `*.jpg` changes the extension, and `IMG_*_*.png` to `*-*.png` turns
  `IMG_2026_0001.png` into `2026-0001.png`.
- **Regular expression**: Find is a regular expression, replaced wherever it
  matches, and `\1` in Replace with is what its first group in brackets
  matched, `\2` the second, and so on. So `^img_(\d+) (.*)` to `\2 (\1)`
  turns `img_0003 sunset.jpeg` into `sunset (0003).jpeg`.
- **Script**: a short piece of JavaScript works out each name. It gets
  `name`, `stem` (the name without its extension), `extension`, `isFolder`
  and `number` (the item's place in the list, from 1), and gives back the
  new name. A single expression is enough, such as
  `stem.replace(/_/g, " ")`; for more than one line, use `return`.
  Giving back nothing leaves the name as it is, so
  `if (isFolder) return;` skips folders. The script can't reach your files
  or anything else, and one that runs for more than two seconds is stopped.
  A mistake in it is shown with its line number.
- **Pieces of the name**: Find is a pattern for the whole name, where `%1`,
  `%2` and so on are pieces of it, and Replace with uses them in any order.
  So `%1 - %2` to `%2 - %1` turns `Bach - Air.mp3` into `Air - Bach.mp3`.
- **Removing parts**, **Adding and moving text**, **List of replacements**
  and **Extensions** need no patterns. They're described
  [below](#removing-adding-and-moving-parts-of-names).
- **List of names**: each line is the new name for the item in the same
  place in the list, and an empty line leaves its item as it is. The list
  starts as the names as they are. **Paste Names** fills it from the
  clipboard, and **Copy Current Names** copies the names, to edit in another
  program and paste back.

**Which** chooses the matches to replace: every one, the first, second and
so on, the last or the second to last, or only one right at the start or end
of the name. Wildcards have it with **Find it anywhere in the name** on,
which also lets the pattern match a part of the name, so `(*)` finds
anything in brackets.

With Regular expression and Pieces of the name, Replace with can change the
capitals of what it puts in: `\U` makes everything after it UPPER case and
`\L` lower case, up to `\E` or the end, and `\u` and `\l` do it for one
letter. So `\U%1\E - %2` turns `bach - Air` into `BACH - Air`.

The options below apply to most of them. Those that don't fit what you've
chosen are hidden or can't be changed:

- **Match case**: Find matches only the same capitals.
- **Leave extensions out of it**: Find, Replace with and the capitalisation
  leave each file's extension alone, and a script or list gives just the
  stem. With wildcards, which always cover the whole name, it only keeps the
  extension out of the capitalisation. Folders never have extensions.
- **Change only part of the name**: the changes are made only between two
  [places](#places-in-a-name), such as inside the brackets, or after the
  second dash. The rest of the name stays as it is, and so does a name
  without those places. Not for scripts, lists of names and extensions.
- **Capitalisation**: **Leave as it is**, **lower case**, **UPPER CASE**,
  **First word capitalised**, **Every Word Capitalised**, **Capital after
  each full stop**, or **Title with Small Words in lower case**. There's
  more on these under [Capitals](#capitals-in-names).
- **Extensions**: leave them as they are, make them lower or UPPER case, or
  make only the **First letter a capital**, as in `Jpg`.
- **Change capitalisation even where Find doesn't match**: otherwise names
  Find doesn't match are left alone.
- **Add (2), (3)… to names that are taken**: a new name that's already
  there, or that two items would share, gets a number rather than stopping
  the rename.
- **Keep files with one name together**: files that differ only in their
  extensions, such as a photo's `a.jpg`, `a.cr2` and `a.xmp` (and
  `a.jpg.xmp`), get the same new name and number, each with its own
  extension. Those that aren't selected come along, and show in the list.
- **Also rename what's in the selected folders**: everything inside them,
  at every level, each in its own folder. Links to folders and other drives
  aren't followed, and hidden files only come along while they show. It's
  off each time the dialog opens.
- **Rename**: with both kinds in the list, **Files and folders**, **Only
  files** or **Only folders**.

**Add Step** makes several changes in one go. Each step has its own choices
of what to find, replace and capitalise, and works on the names the step
before it made; the list under **Steps** shows them all, and the choices
below it are for the highlighted one. The preview shows the names after the
last step. So one step can turn `_` into spaces, the next take `IMG` off the
front, and a third number what's left. Codes such as `{name}` and `{taken}`
always go by the file as it is now, not by an earlier step. **Save as Preset** keeps all the
steps, to use again as one. The options about taken names, files with one
name and what's renamed are for the whole rename.

One rename can change up to 20,000 items. Inside an archive, only the
selected items are renamed.

A big rename, or one on a network drive, works in the background, and shows
how far it is if it takes more than a moment. **Stop** ends it there: each
item then has either its old name or its new one, and Undo puts back those
that changed.

### Removing, adding and moving parts of names

**Removing parts** takes out what you choose beside **Remove**:

- **The first characters** or **The last characters**: as many as you say.
- **From one place to another**, **Everything before a place** or
  **Everything after a place**; see [Places in a name](#places-in-a-name).
  From one place to another has **Every time they come up** when it starts
  at some text, to take out everything in brackets, say, however many there
  are.
- **Characters you choose**: each one typed, wherever it is. `a-f` is all
  the letters from a to f; put a `-` first or last to remove dashes.
- **Words you choose**: whole words only, so `the` leaves `theme` alone.
  Type them with spaces between, or with commas for some that have spaces
  in them: `final version, copy`.
- **Digits**, **Letters**, **Symbols and punctuation** or **Emoji**.
- **Spaces at the ends, and doubled ones**.
- **Dots at the start**, which make a file hidden.
- **Accents (é to e)**.

**Adding and moving text** puts in what you choose beside **Add**, at the
place under **Put it**:

- **Text**: what you type, which can have numbers and codes in it, as
  Replace with does.
- **A piece of the name, moved** or **copied**: what's between two places.
  The **Separator** goes between it and the rest of the name.
- **What earlier steps removed**: with a step that removes something before
  this one, puts it back somewhere else.
- **A space before each capital**: `MyHoliday` becomes `My Holiday`, and
  `MyPDFFile` becomes `My PDF File`.

**List of replacements** has a row for each thing to find and what to
replace it with, read as text, wildcards or a regular expression. They're
all replaced in one go, so what one row puts in isn't changed by another:
with `cat` to `dog` and `dog` to `cat`, the two trade places. Where two rows
find something at the same place, the upper one is used. **Save List** and
**Open List** keep it in a text file, which you can also write yourself: a
line for each, with what to find, a tab, and what to replace it with. For
one that isn't plain text, add another tab and `wildcards` or `regex`. A
list can have up to 1,000 rows.

**Extensions** replaces each file's extension, adds another after it (as in
`notes.txt.bak`), or removes it. **Only these** limits it to the extensions
you type, such as `jpeg jpe`. A new extension doesn't convert the file; for
pictures, there's [Converting pictures](#converting-pictures). When a file would open in
something else because of its new extension, the line under the list says so.

### Places in a name

A place is counted from the start or the end of the name, or is just before
or after some text: **Characters from the start**, **Characters from the
end**, **Before this text** and **After this text**. For text, choose which
one of them if it's there more than once: the first, the second, the last
and so on. An emoji, or a letter with an accent, counts as one character.

Where there are two places, text for the second is looked for after the
first. So from after `(` to before `)` is what's inside the brackets.

### Capitals in names

With a capitalisation chosen, there are more choices under it:

- **Leave words in capitals, such as NASA**: words that are all capitals
  stay so.
- **Roman numerals in capitals**: `part iii` becomes `Part III`. It knows
  those from I to XXXIX.
- **Small words**, for titles: these get no capital, except as the first or
  last word. The list starts with the usual ones for your language, and you
  can change it.
- **Always written**: words to write one way whatever else is chosen, such
  as `iPhone NASA PDF`.

### Numbering

In Replace with, `[#]` is a number that counts up through the items Find
matches. `[###]` gives it three digits, as 001. Under it, **[#] in Replace
with counts from** sets the first number and the step, which can be
negative to count down. So with Finding text, Find empty and Replace with
`Holiday [##]`, a selection of photos becomes `Holiday 01.jpg`,
`Holiday 02.jpg` and so on.

### Names from tags and dates

**Insert**, beside Replace with, puts in a code that stands for what each
file says about itself. With Find empty, `{track} {title}` turns an album
into `01 Overture.mp3`, `02 …`, and `{taken} {name}` puts the date in front
of each photo's name.

| Code | Stands for |
|---|---|
| `{name}`, `{folder}` | the name now, without its extension, and the name of the folder it's in |
| `{modified}`, `{taken}` | the date it was modified, or the photo was taken, by the camera's clock |
| `{width}`, `{height}` | a picture's size |
| `{title}`, `{artist}`, `{album}`, `{albumArtist}`, `{track}`, `{disc}`, `{year}`, `{genre}`, `{composer}` | the tags in music |
| `{title}`, `{creator}`, `{rating}` | the tags in pictures |
| `{title}`, `{author}`, `{subject}` | the tags in PDFs |

- Dates are written like 2026-12-23. For another way, say how after a colon:
  `{taken:yyyy-MM-dd HH.mm}`, where `yyyy` is the year, `MM` the month, `dd`
  the day, `HH` the hour, `mm` the minutes and `ss` the seconds.
- A file that doesn't say is marked in red and stops the rename. Give it
  something else to use after a bar: `{artist|Unknown}`, or `{artist|}` for
  nothing.
- A `/` in a tag becomes a `-`, as names can't have one.

The tags in pictures and PDFs need ExifTool, as in
[Tags in files](#tags-in-files). Files in an archive can't be asked.

### Presets

The **Presets** button keeps sets of choices for next time. **Save as
Preset** names the current choices, picking a preset from the menu loads
it, and **Delete Preset** removes one. **Recent** brings back the choices of
the last ten renames. The choices you last used are there the next time
you open the dialog, apart from Find and Replace with.

### Undo

Ctrl+Z puts back the names the last rename changed, whether by F2 or Rename
Several, like any other operation: see [Undo and the log](#undo-and-the-log).

## Undo and the log

**Edit → Undo** (Ctrl+Z) undoes the last file operation, and says which:
**Undo Copy of 3 Items**, **Undo Rename**, **Undo Move to the Trash**. Press
it again to go further back. **Edit → Redo** (Ctrl+Shift+Z) does
it again. Undo works for everything since CargoHatch started, in every
window:

- A **copy** is undone by moving its copies to the trash, and redone by
  bringing them back. A copy changed since it was made is left alone, as
  it's somebody's work by then.
- A **move** or **rename** goes back where it was, if the old place is free.
- **Moved to the trash** comes back out of the trash.
- A **new folder** or **new file** goes to the trash.
- A file **written over** (Replace when a name was taken) can't come back;
  undoing that copy says so. Setting **Move the Existing Item to Trash**
  instead keeps the old one, and Undo brings it back.
- A **permanent delete** can't be undone. Undo stops there (**Can't Undo
  Delete**) rather than reaching past it to something older.

What came back is picked out in any tab showing its folder, and anything
that couldn't is said in the status bar.

**Edit → Operations Log** opens the Log page of the utility panel: every
operation, newest first, with when it ran, what it was done to ("Copy
photos to Backup", "Delete notes.txt"), how it went, and each step it took
(open it with the arrow), with **Undo**, **Redo** and **Clear the
Log**. The log is kept between runs in `~/.local/state/cargohatch/`, but
only what was done since CargoHatch started can be undone, as the files may
have changed since. **Preferences → Favourites and history → File
operations** turns the log off (Undo needs it) and sets how many
operations it keeps.

## Creating folders and files, and opening a terminal

**File → Create Folder** (F7) asks for a name, with a free one such as "New
Folder" already filled in.

- Type a path such as `2026/Receipts` to make folders inside each other.
- Tick **Create several, one on each line** to make many at once. Braces
  make sets: `2026/{Jan,Feb,Mar}` makes three folders inside 2026, and
  `Disc {01..12}` makes twelve. Shift+Enter, or Enter on an empty line,
  creates them.
- **Then** chooses what happens next: **Select it**, **Open it**, **Open it
  in a new tab**, or **Open it on the other side**.

**File → New File → Empty Text File** (Shift+F7) makes "New Text File.txt"
here, picks it out and starts renaming it, so you can type its name straight
away. The rest of the **New File** menu lists the files in your Templates
folder (`~/Templates`, or wherever the desktop's user folders put it), with
folders in it as submenus: choosing one makes a copy of it here, renamed the
same way. Put a blank letter, a spreadsheet or a script you start from
there, and it's a click away; **Open the Templates Folder** goes there. While
it's empty the menu says "Files in Templates show here". Press Enter on the
name, changed or not, and the new file opens in its usual program, ready to
fill in; press Escape to keep it without opening it. New files work inside
zip, 7z and tar archives too.

**File → Open Terminal Here** (Shift+F4) opens your terminal in the current
folder. Right-click a folder, in the list or the tree, to **Open in
Terminal** there. CargoHatch starts the terminal through
`xdg-terminal-exec`, falling back to `$TERMINAL`.

## Settings

**Settings → Preferences…** (Ctrl+,) opens a window with every setting in
it, in pages: Copying and moving, Deleting, File lists, List appearance,
Thumbnails, Finding, Tabs, Appearance, Windows, Mouse and keyboard, Folder tree, Viewer, Favourites
and history, and Desktop. Type in the search field at the top to see only
the settings that match, on the pages that have any: every word counts, so
`trash ask` finds **Ask before moving to the trash**. **Show details when
hovering over a name** (Mouse and keyboard) shows a file's type, size and
date in a tool tip. The window stays open
while you work, and a change applies at once, to every window.

Beside it, the Settings menu keeps the few choices changed most often a
click away: **When Names Are Taken** and **When Dropping Files** (both under
Copying and moving, above) and **Add Up Folder Sizes Automatically**
(under Seeing your files). They're the same settings as in the window:
ticking one in the menu ticks it there. Every change is saved in
`~/.config/cargohatch/cargohatch.ini`.

CargoHatch follows the Omarchy theme, changing with it, and outlines its
menus in the theme's accent colour, unless **Preferences → Appearance →
Theme** keeps it light or dark.

CargoHatch speaks the language picked in Omarchy (**Setup → Language**),
any of Omarchy's 50, and changes with it while it's open: menus, windows
and messages, with dates and numbers written that language's way. Arabic,
Hebrew, Persian and Urdu lay the window out right to left. This guide stays
in English. In **Preferences**, the search finds settings by English words
as well as by words in the language shown. The translations were made by
machine; corrections are welcome.

**Help → About CargoHatch** shows the version and the licence.

## Starting CargoHatch

Start it from the app launcher, or from a terminal:

- `cargohatch` opens the window you last closed.
- `cargohatch ~/Pictures` opens a folder; `cargohatch ~/Pictures/cat.jpg`
  opens its folder with the file selected.
- `cargohatch ~/Pictures ~/Music` opens a window for each.
- `cargohatch --layout Work` opens a saved layout.
- `cargohatch --config FILE` keeps the settings in another file (see
  [Sharing settings](#sharing-settings)).

Only one CargoHatch runs at a time: starting it again, from a terminal or
the launcher, opens a new window in the one that's running, which keeps the
settings and the list of closed windows in one place. `--separate` starts
one of its own instead.

### Starting at login, and what opens

**Start CargoHatch when you log in**, in Preferences → Desktop, adds an
entry to `~/.config/autostart`, which Omarchy (and most desktops) run at
login. **When CargoHatch starts, open** chooses what a plain start brings
back: **The window last closed** (as it always has), **Every window open
when it last ended**, or one of your layouts. Starting it with a folder, or
with `--layout`, opens that instead.

CargoHatch keeps note of its open windows every two minutes, when you quit,
and when you log out or shut down (it saves them on the way out, as quitting
does), so they come back even after a crash. The **Window → Recently
Closed Windows** list is kept between starts too.

### New versions

The Arch package is updated by pacman, with the rest of the system. The
AppImage can't be, so it asks, the first time it starts, whether to look
for new versions once a week. If you say yes, it asks GitHub which version
is the newest (nothing else is sent, and nothing is downloaded) and says so
only when there's a newer one, with a button to its download page and
**Skip This Version**. **Help → Check for Updates** changes how often it
looks (never, each time it starts, daily or weekly) and has **Check Now**.
Started to open a folder for another program, it leaves the question for a
later start.

### Sharing settings

`cargohatch --config ~/Sync/cargohatch.ini` keeps the settings in a file of
your choosing instead of `~/.config/cargohatch/cargohatch.ini`: one in a
folder that's synced between computers, say, or one that several people
use. Setting `CARGOHATCH_CONFIG` to the file's path does the same for every
start. A CargoHatch already running with other settings is left alone, and
the new one runs on its own. Whichever file is in use, CargoHatch notices
when something else changes it (another computer syncing it, another
CargoHatch using it, a text editor) and takes up the new settings at once;
Preferences → Desktop says which file it is.

For everyone on a computer, an administrator can put starting settings in
`/etc/xdg/cargohatch/cargohatch.ini`, in the same form. Each person's
CargoHatch begins with them, and keeps its own once they change something.

**Preferences → Desktop → Open Folders from Other Programs Here** makes CargoHatch the
desktop's file manager: folders opened from other programs, such as a
browser's downloads list or a folder link in an email, open in it. It
also answers programs that ask the desktop to show a file in its folder (a
browser's **Show in Folder**), opening the folder with the file picked
out, unless another file manager is already answering them. If CargoHatch
isn't running, the desktop starts it for that; it does so through a file
in `~/.local/share/dbus-1/services`, which CargoHatch writes with this
setting. Choose another file manager for folders and CargoHatch takes the
file away the next time it starts. It never touches one another program
put there.
