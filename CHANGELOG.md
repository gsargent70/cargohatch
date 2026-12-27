# Changelog

## 1.7.0 (2026-12-27)

The biggest release so far: what was planned for the next five Sundays came
together in one week. Tags, ratings, labels and comments; a Rename Several
that builds names from them; a picture viewer that edits; a sound player;
and help that opens at the part about where you are.

The Arch package needs two more packages, `taglib` and `qt6-svg`, which
pacman installs with it. The AppImage has them inside. Settings carry
forward.

- **Tags, ratings and dates:**
  - **Edit → Edit Tags…** (Ctrl+Shift+I) opens a Tags page for what the
    selected files say about themselves, to read and to change. Music:
    title, artist, album, track, year, genre and more, in MP3, FLAC, Ogg,
    M4A, WAV and others. Pictures and PDFs too, when ExifTool is installed.
    Several files at once, with Undo.
  - **Nothing else in the file changes:** a change is made to a copy, and
    the copy takes the file's place only if everything else in it is still
    as it was. A file that can't be changed safely is left alone, and you're
    told why.
  - **A Rating column** with stars to click, for pictures. The rating is
    kept in the picture, where other photo programs find it (needs
    ExifTool).
  - **Show on Map** on the Tags page opens a picture's position on
    openstreetmap.org. Nothing is sent anywhere until you press it.
  - **Properties** can move modified dates later or earlier by minutes,
    hours or days, or set them to the date a picture was taken.
- **Labels and comments:**
  - **File → Label** puts coloured labels on files and folders, several to
    an item. Each is a dot beside the name in every view, and a Labels
    column sorts and groups by them. Rename, recolour, add and remove them
    under **Edit Labels…**.
  - **File → Comment…** keeps a note with an item, shown in a Comment
    column.
  - **View → Show Only** shows just the items with a label; filters have
    rules for labels and comments, so Find and Select by Filter use them
    too; and a folder format can keep a folder showing only certain labels.
  - They're the same tags and comments KDE's Dolphin uses, so each program
    shows the other's. They're kept with the file by the file system, so
    they can be lost on drives that can't keep them, such as most USB
    sticks. CargoHatch says so when you try to add one there.
- **Renaming:**
  - **Names from tags and dates** in Rename Several: Insert puts
    `{artist}`, `{taken:yyyy-MM-dd}`, `{width}` and more into the new name.
    `{artist|Unknown}` covers files that don't say.
  - **Several steps in one go:** Add Step, and each step works on the names
    the one before made, with the result in the preview. A preset keeps
    them all.
  - **Also rename what's in the selected folders**, files, folders or both,
    and in Flat View too. **Keep files with one name together** renames
    `a.jpg`, `a.cr2` and `a.jpg.xmp` as one.
  - **While renaming in the list** (F2), type a path such as `../Old/` to
    move the item there, with folders offered as you type. Two new choices
    under Preferences → File lists, both off: add (2), (3)… when a name is
    taken, and suggest names as you type.
- **Pictures:**
  - **Slideshow** (View → Slideshow, or S in the image viewer): full
    screen, from a second to an hour each, in order or at random, fading if
    you like.
  - **Crop, turn and mirror** in the image viewer, saved with Ctrl+S in the
    picture's place (the old one goes to the trash) or with Ctrl+Shift+S as
    another file or kind. A turned JPEG loses nothing when its size allows.
  - **Look Closer:** information (I), a histogram (H), a magnifier (Z), and
    lighter and darker (G, Shift+G).
  - **Mark pictures** with M as you go through them, then select them in
    the list or add them to a collection.
  - **Keep in Step with the List:** the list's cursor follows the picture
    shown, and the viewer follows the cursor.
  - **The mouse in the viewer**, under Preferences → Viewer: the wheel
    steps or zooms, clicks at the edges step, and what a double-click and a
    middle click do.
  - **File → Convert Pictures…** makes the selected pictures another kind
    or size: JPEG, PNG, WebP, TIFF or BMP (GIF, AVIF and JPEG XL with
    ImageMagick), quality, size, turned or mirrored, beside each one or on
    the other side. The date taken, camera and place are kept when ExifTool
    is installed.
  - **A phone's photo keeps its video.** Some phones save a short video
    inside a photo. It stays in when the photo is turned, cropped or saved
    again as a JPEG, and where it can't be kept the original is never
    replaced.
- **Sound, documents and text:**
  - **View → Play Sounds** plays the selected sound files, or the list from
    the cursor on, in a small window with the waveform. A double-click can
    play there too (Preferences → Viewer).
  - **Office documents in the viewer pane:** the first page of Word, Excel,
    PowerPoint, OpenDocument and RTF files, when LibreOffice is installed.
    It runs out of sight, with no macros.
  - **Find in the viewer pane:** with the keyboard in the text, Ctrl+F
    finds, F3 goes on and Ctrl+G goes to a line.
  - **Text that no application opens** shows in QuickShow when you
    double-click it.
- **The clipboard and other file jobs:**
  - **Paste makes a file** of a picture or text on the clipboard. **Edit →
    Paste as New File** chooses the kind. **Edit → Copy Contents** does the
    opposite: a file's picture or text, ready to paste into another
    program.
  - **File → Split File…** cuts a big file into parts, by number, by size
    or to fit an e-mail, a CD, a DVD or a FAT32 drive. **File → Join
    Files…** puts them together again, and names a part that's missing.
  - **File → Save or Print List…** gives the list as the tab shows it, as
    text, CSV or a web page, to a file, the clipboard or a printer.
  - **File → Summary of File Types…** says what kinds of files take up the
    room in a folder or a selection.
- **Copying:**
  - **Not enough room?** A copy or move that needs more than the drive has
    free says so before anything is copied, with a choice to cancel or go
    ahead. It follows the count of the files, so it needs **Count the files
    first** left on.
  - **Items from sub-folders in Flat View** ask whether to keep their
    folders when pasted or dropped too, with a setting to always do one or
    the other.
- **Icons:**
  - **Sharp at every size**, in every view, window and menu. Under
    Omarchy's Qt theme they were small pictures enlarged, and archives,
    documents, spreadsheets and disc images showed a blank page: each now
    has its own.
  - **Your own icon for a kind of file:** right-click → Change Icon…, or
    Preferences → List appearance → Icons for Kinds of Files….
  - **Retro computers' files** look right with nothing to set up: disks,
    tapes, cartridges and programs for Commodore, Amiga, Atari, TI-99, NES,
    SNES and Spectrum.
- **Lists:** Shift and the mouse wheel scroll a list sideways, as in a
  browser. **View → Group By → Groups of One Together** gathers items that
  would each be alone in a group under one heading.
- **Help:**
  - **Shift+F1** opens the User Guide at the part about the window, panel
    or Preferences page you're in.
  - **Help → Search Help** (Ctrl+F1) answers a question such as "undo a
    copy" with the menu commands to run and the parts of the guide to read.
- **Optional programs:** ExifTool (`perl-image-exiftool`) for the tags in
  pictures and PDFs, LibreOffice for previews of documents, `libjpeg-turbo`
  for turning JPEGs without loss, and `cups` for printing lists. CargoHatch
  uses each when it's installed, and the AppImage uses the system's own.

All the new text is in every language CargoHatch speaks.

## 1.6.0 (2026-12-20)

Two waves at once: big copying jobs, made faster and smarter, and folders
that remember how you like to see them. No new dependencies, and settings
carry forward.

- **Copying and moving:**
  - **Fast copies.** New files no longer wait for the drive one by one, so
    copying many small files is close to `cp`: 20,000 small files in about
    a third of a second, where it took about 20 seconds. Within a btrfs or
    XFS drive a copy is there at once, sharing its contents with the
    original until one of them changes. On a USB stick or a network drive a
    copy still counts as done only once it's all written there.
  - **Edit → Update Copy…** brings an older copy up to date, such as a
    backup: it copies only the files that aren't there yet, or are newer,
    larger or smaller, as you tick. Nothing is deleted.
  - **Edit → Move or Copy to Other Side** (Ctrl+F5) moves within a drive
    and copies to another, as dragging does. Hold Shift while picking Copy
    in a menu to move instead.
  - **Edit → Move into New Folder…** and **Move into Dated Folder** gather
    the selected items into a new folder in one step, and Undo puts them
    back.
  - **Names for duplicates**, from a pattern of your own such as
    `Copy of {name}` or `{name} {date}` (Preferences → Copying and moving).
    **File → Duplicate with Date and Time** adds them to a copy's name.
  - **Copies keep more:** tags, comments and other extended attributes,
    and sparse files stay sparse. The owner, group and access lists too, if
    you choose.
  - **Counting first:** a job counts its files before it starts, so it can
    say how much is left. Turn it off to start at once.
  - **Folders open while you drag:** hold files over a folder, or a branch
    of the tree, and it opens, so you can go deeper before you drop them.
  - **When the jobs are done**, from the jobs bar: quit CargoHatch, put the
    computer to sleep or shut it down once every job has finished, after a
    60-second countdown you can cancel.
  - **Sounds** when a long job is done or a job has a problem, off unless
    you turn them on.
- **Folder formats** (View → Folder Format) keep how a folder looks: the
  view mode, columns, sort, groups, Flat View, thumbnail size and text size.
  Save one for a folder (with or without its sub-folders), for folders
  matching a pattern such as `*/Photos*`, or for folders of mostly one kind
  of file, such as pictures.
  - **Remember Changes for Each Folder** does the saving for you. Off until
    you turn it on.
  - **Filters of This Format…** leaves files out of a folder's list by name
    or kind, or shows only the ones you name. A strip over the list says how
    many are left out, and Show All brings them back for now.
  - **Favourite Formats** by name, **Saved Formats…** to change or delete
    them, **Copy Format** and **Paste Format** as a line of text, **Tab
    Colour of This Format**, and locks that keep a tab's look as it is.
  - **Text Size in This Tab** gives one tab a text size of its own.
- **Window styles** (View → Window Style) arrange a window in one go: one
  side or two, the folder tree, the viewer pane, the utility panel and their
  sizes. Save your own.
- **Deleting:** choose what happens to folders that aren't empty (delete
  them, leave them, or delete nothing), under Preferences → Deleting.
- **Help:** the User Guide window has **Open in Browser**, which opens the
  same guide on GitHub for your version, at the section you're reading.
- Preferences now fit their window in every language, with no sideways
  scrolling.

## 1.5.0 (2026-12-13)

Three waves at once, so the version skips 1.3 and 1.4: filters you build
and use everywhere, thumbnails and the look of the list, and new ways to
list a folder. No new dependencies, and settings carry forward. From now
on, new versions come out on Sundays.

- **New ways to list a folder:**
  - **Flat View** (View → Flat View) lists every file in every sub-folder
    as one list: files and folders, files only, or grouped by folder. A
    Location column shows where each one is. It stops at 100,000 items,
    and never follows links to folders or crosses onto another drive.
    **View → Refresh** (Ctrl+R) reads the folder again.
  - **Groups** (View → Group By) put the list under headings, by any
    column: names by letter, sizes from Tiny to Gigantic, dates from
    Today to years ago. Headings fold with a click, and folders can have
    a group of their own. In Details and Power.
  - **Folders that open in place:** turn on Preferences → List appearance →
    Arrows to open folders in place, and a folder's arrow lists what's in
    it under it, in Details and Power. Alt+click opens every level.
  - **My Own Order** (View → Sort By): drag items into the order you
    want, or use Move Selected Items Up and Down. It's kept for each
    folder, and new items go at the end.
- **Filters:**
  - **Filters you build** from rules (name, type, size, dates, attributes,
    contents, or another filter, joined by all, any or none, in groups),
    saved by name, and exported or imported as a file.
  - Use them to **select** (Edit → Select → Select by Filter, Ctrl+Alt+S),
    to **find** (Find → Rules), and to **copy, move or delete** only the
    files that match (Edit → Filtered). Filtered operations list the files
    first and act only on a second press.
  - **View → Show Only** picks the kinds of file to show, with counts.
  - **View → Show Everything in This Tab** (Ctrl+Shift+H) turns every
    filter off for a while, and names you never want to see can be hidden
    for good (Preferences → File lists → Global Filters).
  - **Hide Selected**, **Hide Unselected** and **Show All Again**
    (View → Hide), **Saved Selections**, and selecting the newest, oldest,
    largest or smallest file, or everything with the same extension or
    type.
- **Thumbnails:**
  - Sizes from 48 to 512 pixels, kept by each tab; Ctrl+wheel changes the
    pictures' size in Thumbnails.
  - Folders show the newest pictures in them, or their folder.jpg or cover.
  - Text files show their first lines, and sounds a waveform when they have
    no cover.
  - View → Thumbnails has names, borders, type icons, dimensions and film
    edges, and fit or fill. The thumbnail settings moved from File lists to
    a Preferences page of their own.
- **The look of the list:** lines between rows and columns, shading every
  other row, the whole row highlighted or only the name, boxes to tick,
  friendly dates (Today, Monday), hidden extensions, graphs behind sizes
  and dates, and each column's colour, style, alignment and first sort
  direction (View → Columns → Column Appearance).
- **Tiles and tips** show the details you pick for each kind of file
  (Preferences → List appearance).
- **The viewer** shows music tags and a waveform you can click in.
- **Copy Names** can copy the columns as a table or as CSV, with headings.
- **Sorting** can ignore "The" and "A" at the start of names.
- **Power mode:** you choose what each mouse button does, and a drag
  selects every item it passes. A double-click opens only the item clicked,
  and a single click no longer opens items in Power mode.
- **With a single click opening items,** resting on one can select it, and
  the name under the pointer can be underlined.
- **Network shares:** a file copied, moved or renamed there by CargoHatch
  shows at once, and a share's folder is checked every few seconds for
  changes made by other programs, since shares don't report them.
  **View → Refresh** (Ctrl+R) reads any folder again.
- **No more "not responding":** CargoHatch saved its settings and open
  windows every two minutes and waited for the disk while doing it, which
  took many seconds while other programs were writing a lot. Saving now
  happens in the background.

## 1.2.0 (2026-12-10)

Getting around faster: jumping to a folder by typing, a folder tree that
shows where your tabs are, and a location bar with more on it. No new
dependencies, and settings carry forward.

- **Quick Go** (Ctrl+G): type a few letters of a folder's name and pick it
  from your open tabs, aliases, favourites, and frequent and recent folders.
  Enter goes there, Ctrl+Enter opens a new tab, Shift+Enter the other side.
- **The folder tree:**
  - The folders above the one you're in have their names in bold.
    Preferences → Folder tree turns that off, or adds a spot in the tab's
    colour beside each folder open in a tab.
  - **Keep Expanded**, on a folder's right-click menu, pins its branch open.
  - **View → Lock Folder Tree** keeps the tree as it is while you move
    around.
- **The location bar:**
  - **View → Location Bar Buttons** picks its buttons: Back, Forward and Up,
    and new ones to show the folder on the other side, swap folders, turn on
    the dual display and close the tab.
  - The first › lists your favourites and drives before the folders in `/`,
    and leaves out system folders such as `/usr`. Preferences → Finding
    changes what it lists.
- **Keep Inside This Folder** (Tabs → Lock Tab) lets a tab go anywhere inside
  a folder, but not out of it.
- **Typed first in the file list,** `/` goes to a folder alias, `\` opens the
  filter bar and `?` opens Find Files. `?` used to show the keyboard
  shortcuts, which are on F1.
- **Go to Next Selected** (Ctrl+F3) and **Previous** (Ctrl+Shift+F3) step
  through the selected items without changing the selection; First and Last
  are in Edit → Select.
- **The Name column** can be dragged as wide as you like, with the other
  columns a scroll away. Until you do, it still makes room for them in a
  narrow list.
- **Fixed:** scrolled sideways, a very wide Name column's heading covered the
  ones beside it.
- The new words are in all 50 languages.

## 1.1.0 (2026-12-09)

CargoHatch for other distributions, and the small things the 1.0 hand
checks turned up. No new dependencies for the Arch package, and settings
carry forward.

- **An AppImage** for distributions other than Arch: download
  `CargoHatch-1.1.0-x86_64.AppImage`, make it runnable and start it. It runs
  on Ubuntu 22.04, Debian 12 and anything newer (glibc 2.35 or later).
  Start at login and Open Folders from Other Programs Here work from it too,
  and choosing it for folders adds it to the app launcher. It can't read
  the extra picture formats that kimageformats adds (AVIF, HEIF, JPEG XL);
  ImageMagick still can.
- **New versions, for the AppImage:** the first time it starts, it asks
  whether to look for new versions once a week. If you say yes, it asks
  GitHub which version is the newest and tells you only when there's a
  newer one, with a link to its download page. Nothing is downloaded, and
  Help → Check for Updates changes how often it looks. The Arch package is
  still updated by pacman.
- **Show in Folder** from a browser starts CargoHatch when it isn't
  running, if it opens folders for other programs.
- **Network shares** show by their name ("photos on nas") in the tab, the
  window title and the location bar, rather than gvfs's folder name.
- **The Name column stays put** when you scroll a wide Details list
  sideways.
- **The image viewer follows changes on disk:** an edited picture is shown
  again as it is now, and a deleted one is skipped.
- **A whole drive or share** in the folder tree no longer offers Cut,
  Rename, Move to Trash or Delete Permanently.
- The new words are in all 50 languages.

## 1.0.0 (2026-12-08)

The first full release. Nothing has changed since 0.9.12, and there are no
new dependencies: 1.0 marks that CargoHatch is ready to be anyone's everyday
file manager. Settings from any 0.9 version carry forward.

What came together on the way to 1.0:

- Copies you can trust: an error window with Retry and Skip Identical, an
  operations log, and Undo for copy, move, rename and delete. Big jobs take
  turns, one per drive, in a jobs bar.
- Thumbnails from the desktop's shared cache, so pictures, videos and PDFs
  show quickly and other file managers reuse them.
- Network shares: smb://, sftp:// and nfs:// through the desktop's own
  connections, alongside USB sticks, phones and cameras.
- Archives you can browse, change and make, finding (including quick
  searches from the index), duplicates, folder synchronising and
  collections.
- CargoHatch in 50 languages, following the language Omarchy is set to.
- A polish pass as a first-time user: clearer messages when something goes
  wrong, tidier settings, and lists, tabs and the folder tree that behave
  in narrow, tiled windows.
- Every feature has been tried by hand on a real desktop, as well as by the
  automated tests.

## 0.9.12 (2026-12-08)

Narrow windows, tidied in the last round of the 1.0 polish pass. No new
dependencies.

- When a file list is too narrow for all its columns (two sides and the
  viewer pane in a tiled window, say), the Name column narrows, down to
  about 12 letters, so Size, Type and Modified stay in view. It goes back
  to the width you gave it when there's room again, and that width is the
  one saved.
- A side's only tab shortens its name to fit, rather than showing scroll
  arrows to reach one tab. With two or more tabs, tab sizes work as before.

## 0.9.11 (2026-12-07)

A clearer operations log, and tidying up after a drive goes away. No new
dependencies.

- Each line of the operations log (Edit → Operations Log) says what was
  done and where: "Copy project to out", "Move notes.txt to the trash",
  "Rename a to b". The Undo and Redo buttons keep their short titles
  (FCMD-24).
- When a USB stick or share is pulled out part way through a copy or a
  change to an archive, CargoHatch notices the unfinished file it left
  behind once the drive is back (or the next time it starts), and asks
  whether to remove it or keep it (COPY-24).

## 0.9.10 (2026-12-06)

Open With inside archives. No new dependencies.

- Files inside a zip, 7z or tar can be opened with Open With (right-click,
  or File → Open With…): taken out first, as Enter does, and a saved
  change still goes back into the archive (ARC-15).

## 0.9.9 (2026-12-06)

Fixes for changing language while CargoHatch is running. No new
dependencies.

- Switching to Arabic, Hebrew, Persian or Urdu while CargoHatch ran
  crashed it (new in 0.9.8).
- The folder tree's Home, File System and Favourites, the Type column, and
  Move to Trash / Delete Permanently now change language too; they stayed
  in the one before until CargoHatch was restarted.
- The tabs' close buttons move to the other side when the window turns
  round for a right-to-left language.

## 0.9.8 (2026-12-06)

CargoHatch in your language. No new dependencies.

- CargoHatch follows the language picked in Omarchy, any of its 50, and
  changes with it while running: menus, windows, messages, plural forms,
  dates and numbers (LOOK-06). The translations were made by machine;
  corrections from native speakers are welcome.
- Arabic, Hebrew, Persian and Urdu mirror the window, with Back, Forward
  and the viewer's arrows turned round too.
- Searching Preferences finds the English words in any language.
- The user guide stays in English.

## 0.9.7 (2026-12-05)

Answers to the questions the hand checks raised. No new dependencies.

- A new file (File → New File, Shift+F7, or a template) opens in its
  program once Enter confirms its name; Escape keeps it unopened (FCMD-02).
- Empty files open with the program their name calls for. The desktop's
  own tools call them "empty" and offered nothing, or a web browser.
- Quitting, or closing the last window, while files opened from an
  archive may still be open asks first, as later saves can't go back into
  it (ARC-18).
- Two programs with the same name in Open With say which is which:
  "Document Viewer (Papers)".
- The folder tree grows back to its width after a narrow window squeezed
  it, and the squeezed width is no longer what's saved (TREE-12).

## 0.9.6 (2026-12-05)

More of the polish pass on the way to 1.0, from running nearly every hand
check by script in a test desktop. No new dependencies.

- Disk images the desktop mounted (ISOs, .img files) can be ejected like
  a stick (NAV-21).
- Copies take turns only on the drive they write to, so copies from your
  home folder to two sticks run side by side (COPY-25).
- Files dragged from another program into an open zip, 7z or tar are
  added to it; they used to be refused. The status bar now calls only
  archives that can't be changed read only.
- A file opened from a collection opens as itself, not as the
  collection's link, so an editor that saves by replacing the file
  changes the real one. Open With and dragging out do the same.
- Thumbnails are written so GNOME's programs accept them as current, and
  videos and PDFs get thumbnails from every thumbnailer installed.
  Files written in place show their new size, date and thumbnail.
- Typing an sftp:// or smb:// address in the location bar connects.
  Ejecting a share says it's disconnected and closes its tabs; tabs on a
  stick, phone or share that goes away close and say why; a folder on a
  dropped share says it can't be reached, with Try Again.
- Copies say when the drive is full, or when the stick or share they were
  writing to has gone, instead of a system error.
- Ctrl+Shift+Z redoes. Undoing a folder's rename takes the tabs in it
  along. The utility panel comes back at its height.
- A zip keeps its comment when it's changed.
- Searching the whole computer passes by /proc and /sys. The Find, Select
  Matching and Copy Names As boxes offer earlier entries in a list rather
  than filling them in as you type.
- Extract To names the archives it extracts; the folder window for a new
  side has a Choose button.
- The launcher entry names one main menu category, so menus list
  CargoHatch once.

## 0.9.5 (2026-12-03)

A polish pass on the way to 1.0, looking at CargoHatch as someone opening
it for the first time. No new dependencies.

- View → Bigger Text (Ctrl+=), Smaller Text (Ctrl+-) and Normal Text Size
  (Ctrl+0), or Ctrl with the mouse wheel over the files, change the size
  of the text in the file lists and the folder tree, from 80% to 200%.
  Small icons grow with it and columns keep their proportions; the size
  is kept for next time.
- Preferences has a new Appearance page, with the theme (moved there from
  Windows), the text size, and Reset Appearance, which puts back only
  those two.
- The Settings menu is down to Preferences… and the choices changed most
  often: When Names Are Taken, When Dropping Files and Add Up Folder
  Sizes Automatically. Everything else is in Preferences, as it has been
  since 0.8.0; Folder Tree Options… is still in the tree's right-click
  menu.
- New windows show the folder tree, so a first start shows your folders
  and drives straight away. A default window you've saved (Window → Save
  as Default Window) still decides.
- An empty folder says so, with a hint for filling it, or says that
  everything in it is hidden or filtered out.
- The column headings run to the edge of a wide list instead of stopping
  after the last column.
- Ejecting a drive or phone says it can be removed with a desktop
  notification too, and the status bar keeps the message for 10 seconds.
  The search for files still open on the drive has longer to finish.
- Copy To…, Move To…, Make Links and Extract To… say in their windows what
  they're about to do (Copy “name” to:), and their buttons say Copy, Move,
  Make Links or Extract.
- A picture that can't be read because the file is damaged or still
  downloading says so, rather than suggesting more image formats.
- Inside, the largest source files are split by what they do, with no
  change in behaviour.

## 0.9.0 (2026-12-02)

Finding and tidying, and copies you can trust. Find files by name and
contents, find duplicates, synchronise folders, and keep collections of
files from anywhere, all in a new panel along the bottom of the window.
Undo and redo any file operation, with a log of what each did; retry what
went wrong; jobs in a bar, taking turns on a drive. Thumbnails are shared
with other programs, and videos, PDFs and documents get them too. Connect
to network shares by their address. CargoHatch can now use `plocate` for
quick searches, and `gvfs` with `gvfs-smb` for network shares, all
optional.

- Network shares: type an address such as `smb://nas/photos` or
  `sftp://me@server/` in the location bar, or use File → Connect to
  Server…, and CargoHatch connects through the desktop's gvfs, asking for
  a login if it's needed. Connected shares show with the drives in the
  folder tree, and Eject Drive disconnects them.
- Thumbnails are kept in the cache other programs share, so each is made
  once, and ones they made show straight away. Videos, PDFs and documents
  get thumbnails too, through the thumbnailers other programs install
  (such as ffmpegthumbnailer).
- Jobs under way show in a bar along the bottom of the window, with Pause,
  Stop and Details (the progress window, which no longer opens by itself
  unless you ask for it in Preferences).
- Big copies and moves on the same drive take turns, one after the other,
  which is quicker than both at once; Start Now starts one anyway.
- Edit → Undo (Ctrl+Z) now undoes any file operation since CargoHatch
  started, not just renames: copies go to the trash (unless you've changed
  them since), moves and renames go back, the trash gives back, and new
  folders and files go away. Edit → Redo (Ctrl+Shift+Z) does it again. A
  file written over or deleted for good can't come back, and Undo says so.
- Edit → Operations Log shows what every operation did, step by step, in
  the utility panel, kept between runs.
- When a file can't be copied, moved or deleted (a full drive, a folder
  that can't be written to, a drive pulled out), the work waits and asks:
  Try Again once it's sorted, Skip, Skip All or Stop. The list of problems
  at the end can be copied.
- Settings → When Names Are Taken → Skip Files Already There leaves files
  of the same name, size and date alone, so copying a folder again only
  brings what's new or changed.
- Edit → Find Files… (Ctrl+Shift+F) looks for files and folders by name,
  and by the text inside them, in the folder you're in and the folders
  below it, inside archives too if you like. It opens in the new utility
  panel along the bottom of the window (View → Utility Panel). The results
  list as they're found: open them, show them in their folder, copy, cut,
  delete or drag them out. Searches can be saved by name, and names to
  leave out (like `node_modules`) skip whole folders.
- Find's Quick (from the index) searches the index the `plocate` package
  keeps of the disk, much quicker across big folders, for files that were
  there when it was last brought up to date (once a day). `plocate` is a
  new optional package.
- Edit → Find Duplicates… finds copies of files by their contents (or by
  name, size or date), in the folders on both sides or any you choose.
  Mark all but the first, newest or oldest of each, or the copies in a
  folder, then move them to the trash; a copy of each is always kept.
- Edit → Synchronise Folders… brings two folders into line, one way or
  both: Compare lists every copy, replacement and deletion first, to
  change or untick, and Synchronise does them, with extras going to the
  trash. Dates an hour apart can count as the same, for memory cards.
- Edit → Select → Not on the Other Side, Also on the Other Side and Newer
  Than on the Other Side.
- Collections: lists of files and folders from anywhere, kept by name.
  Edit → Add to Collection (also on the right-click menu), Go →
  Collections, and Collections in the folder tree. A collection opens in a
  tab like a folder; what you do with its items happens to the files, but
  Delete only takes them out of it. Copying or dragging onto a collection
  adds to it.
- Find's Results button shows what was found in a tab of its own, or adds
  it to a collection.
- View → Columns → Date Added: when a link was made, which in a collection
  is when an item was added.
- A message in the status bar is no longer drawn over the bar's own text.
- Find can look for empty folders, or folders holding nothing but empty
  files and folders, and Edit → Select → Empty Folders selects the empty
  folders in the list.

## 0.8.0 (2026-12-02)

Everyday file work and settings: a Properties window with permissions and
dates, new files from templates, Open With, links, checksums, folder sizes
and the trash. A Preferences window holds every setting, with a search.
CargoHatch runs as one program that other programs open folders in, can
start when you log in, and brings its windows back after a restart. Go
lists recent folders, and Favourites the folders you open most.

- Settings → Preferences… (Ctrl+,) holds every setting in one window, in
  pages, with a search that keeps only the settings that match ("trash
  ask" finds "Ask before moving to the trash"). Changes apply at once to
  every window. A few settings are only there: the folder tree's options,
  enlarging small pictures, and ImageMagick.
- Settings → Tabs → Tab Colour Rules… lists the rules that colour tabs by
  their folder, to add, change, reorder and remove them.
- Preferences → Mouse and keyboard: open items with a single click (Ctrl
  and Shift still select), and show a file's details when the mouse rests
  on its name.
- `--config FILE`, or the `CARGOHATCH_CONFIG` variable, keeps the settings
  in a file you choose, such as one in a synced folder. Changes made to the
  settings file while CargoHatch runs are picked up within a second, and
  `/etc/xdg/cargohatch/cargohatch.ini` gives every user's starting
  settings. The settings file is `~/.config/cargohatch/cargohatch.ini`
  (the docs said `cargohatch.conf` before).
- Preferences → Desktop: start CargoHatch when you log in, and choose what
  a start opens: the last window closed, every window open when it last
  ended, or a saved layout. The open windows are saved every two minutes,
  on quit and at logout, and the recently closed windows are remembered
  across restarts.
- Go → Recent Folders lists the folders you've been to, and Favourites →
  Frequent Folders the ones you open most, leaving out folders you only
  passed through. Never Suggest This Folder leaves one out for good.
  Preferences → Favourites and history turns them off, and clears the
  folders visited, closed tabs and windows, back and forward history, and
  typed patterns. The folders visited are kept in
  `~/.local/state/cargohatch/folders.json`, apart from the settings.
- File → Properties (Alt+Enter), also at the bottom of the right-click
  menu, opens a window about the selected items: what each is, where it
  is, its exact size and the room it takes on the drive, its dates, and who
  can read, change and run it, in words. Folders are added up as you watch,
  with how many files and folders they hold. With nothing selected it shows
  the folder you're in.
- Properties can change your own files and folders: tick who can read,
  write and run or open them, pick their group, set the modified date, and
  change everything inside folders too.
- File → New File makes an empty text file (Shift+F7), or a copy of one of
  the files in your Templates folder, and starts renaming it straight away.
- Right-click → Open With lists the applications for the selected files,
  and File → Open With… finds any application, and can make it the default.
- Opening several files of one kind starts their application once with all
  of them, where it takes several: ten photos open in one image viewer.
- Edit → Make Links makes symbolic, relative or hard links to the selected
  items on the other side, or in a folder you choose.
- Go → Trash… shows what's in the trash, with where each item came from
  and when, to put back or delete for good; File → Empty Trash… empties it.
  It's the desktop's own trash, including the trash on other drives.
- Go → Go to Link Target (Ctrl+Shift+G) goes to what a link points to.
- The mouse's back and forward buttons work anywhere in the window, and
  Shift with the wheel can go back and forward too (in Settings).
- Only one CargoHatch runs at a time: starting it again opens a window in
  the running one. Settings → Open Folders from Other Programs Here makes it
  the desktop's file manager, and a browser's Show in Folder opens it with
  the file picked out. `--separate` runs a second one on purpose.
- Settings → Show .. at the Top of the List adds a ".." item to go up.
- A folder that can't be read says why in the list, with Try Again and Go
  Up, instead of a message that disappears.
- Settings → Rename by Clicking a Selected Name: a slow second click on a
  name renames it.
- While renaming with F2, Tab or Down renames and moves on to the next
  item, and Shift+Tab or Up to the one before.
- In the folder tree, F2 renames a folder, F7 makes one inside it, and
  Delete and Shift+Delete delete it, as on its right-click menu. Tabs inside
  a renamed folder follow it.
- Drag folders onto the favourites bar to add them, and drag its buttons
  to rearrange them.
- New settings: select the first item when a folder opens, select items
  where they're copied or moved to, and put new items at the end of the
  list rather than in their places.
- The desktop's folder chooser (Browse in Copy To… and the like) opens over
  the window that asked for it.
- File → Checksums… works out SHA-256, MD5 and other checksums of the
  selected files. Paste the checksum a website gives to see whether your
  download matches it, or copy them as `sha256sum` lines.
- View → Add Up Folder Sizes (Ctrl+Shift+S) shows folders' sizes in the
  Size column, for the selected folders or all of them, and sorts by them.
  Settings → Add Up Folder Sizes Automatically does it for every folder
  you see, except on network drives. Sizes are added up again after a copy,
  move or delete changes what's in them.

## 0.7.0 (2026-12-01)

Making and changing archives: create zip, 7z and tar archives, add to them,
rename, delete, move out and edit files inside them, and see how each file
was packed. Archives and phones show in the folder tree. CargoHatch can now
use `7zip` for archives in parts and protected 7z, `xdg-utils` for sending
files by email, and `gvfs-mtp`, `gvfs-gphoto2` and `gvfs-afc` for phones
and cameras, all optional.

- File → Create Archive… makes a zip, 7z or tar archive (plain, or
  compressed with gzip, xz or Zstandard) of the selected items: choose the
  name and how hard to compress, protect a zip with a password (AES-256),
  make one archive for each item, leave out a single folder, keep full
  paths, or date the archive as its newest file. The archive only takes
  its name once it's whole, so a stopped or failed one leaves nothing.
- Right-click → Archive gathers the archive commands: Add to "*name*.zip"
  in one click, Create Archive…, Archive and Email (a zip attached to a new
  email, through `xdg-email`), and for archives Extract Here, Extract to
  "*name*/", Extract To… and Extract to Other Side.
- File → Extract → To a Folder… extracts into any folder you choose.
- Zip, 7z and tar archives can be changed: copy, move, paste or drag files
  into them, rename inside them (F2 and Rename Several), and delete from
  them. Each change writes the archive again beside the old one and puts
  it in place once it's whole, so a stopped change leaves it as it was.
- Phones, music players and cameras plugged in by USB show in the folder
  tree with the drives, through gvfs (the optional `gvfs-mtp`,
  `gvfs-gphoto2` and `gvfs-afc` packages): a click mounts one, and Eject
  Drive unmounts it.
- The folder tree shows the way into an archive you're in, and with
  Settings → Folder Tree Options → Archives, every archive, to open like a
  folder. The location bar's › menus list the folders inside an archive,
  and with that setting, the archives in a folder.
- Inside archives, the Packed Size, Ratio, CRC and Method columns say how
  each file was packed: zips give all four, archives read through 7-Zip
  what it reports. Right-click → Archive → Zip Comment… shows and edits a
  zip's comment.
- A file opened from inside a zip, 7z or tar archive can be edited in its
  application: each save puts it back into the archive.
- Inside zip, 7z and tar archives, Create Folder and Duplicate work too,
  and items can be moved or cut out: they leave the archive once every one
  has come out whole.
- A set of parts (`photos.7z.001`, `photos.zip.001` and on) opens from its
  first part as one archive, with 7-Zip installed.
- Right-click → Send by Email attaches the selected files to a new email as
  they are.
- With 7-Zip installed, Create Archive can split a zip or 7z into parts
  of a size you choose (CD, FAT32, DVD and others offered), and give a 7z a
  password, hiding its names too if you like. 7z archives are made by
  7-Zip then, on every core: several times quicker.

## 0.6.0 (2026-12-01)

Archives: zip, 7z, rar, tar and more open like folders, and files come out
of them by extracting, copying, dragging or opening, password-protected
ones included. CargoHatch now needs `libarchive`, which every Arch system
already has, and can use `7zip` for encrypted 7z and rar archives.

- Archives open like folders: zip, 7z, rar, tar (plain or compressed with
  gzip, bzip2, xz, zstd and others), ISO images, cpio, cab, lha and xar.
  Go in and out as with any folder, or type a path that goes inside one;
  the viewer pane, QuickShow and the image viewer show what's in its files.
  For now nothing in an archive can be changed.
  Settings → Open Archives as Folders turns this off. CargoHatch now needs
  `libarchive`, which every Arch system already has.
- Files come out of archives: File → Extract puts the contents of the
  selected archives here, in a new folder named after each, or on the other
  side, with the progress window and the usual choices when a name is
  taken. Copying out of an archive you're browsing extracts too. Opening a
  file inside one opens a read-only copy taken out to a private folder,
  and dragging or copying to the clipboard hand other applications real
  files the same way.
- Archives protected by a password ask for it on the way in and when
  extracting, and keep it in memory only while you're inside. Zips work as
  they are; encrypted 7z and rar archives need 7-Zip (the optional `7zip`
  package).

## 0.5.0 (2026-11-30)

An image viewer, QuickShow, camera RAW and many more kinds of pictures,
the Navigation Lock and paired folders, ejecting drives, and more control
over the window. CargoHatch now needs `libraw` and `qt6-imageformats`;
`kimageformats` and ImageMagick are optional, for more kinds of pictures.

- An image viewer: View → View Picture (Shift+Space) opens the picture in a
  window of its own, fitted or zoomed, turned, and full screen with F, with
  the arrow keys going through the folder's pictures, or the selected ones.
  Settings → Viewer Pane → Open Pictures in the Image Viewer opens pictures
  there when you double-click them.
- Camera RAW files (CR2, CR3, NEF, ARW, DNG and others) show in the viewer
  pane, QuickShow and thumbnails, by the preview the camera saved in them.
  CargoHatch now needs `libraw` and `qt6-imageformats` (WebP, TIFF, TGA).
- With `kimageformats` or ImageMagick installed, many more kinds of
  pictures show, and Settings → Viewer Pane → Image Converters… sets your
  own commands for others.
- QuickShow: Space in a file list shows the item under the cursor big, in a
  popup. Tap Space to keep it open, or hold it to look only while held; the
  arrow keys go through the folder. Settings → Viewer Pane → Space Opens
  QuickShow gives Space back to selecting.
- Go → Navigation Lock (Ctrl+Shift+K) moves both sides in step: going
  into a folder on one side goes into the matching folder on the other,
  and the status bar says when the other side has no such folder.
- Go → Paired Folders pairs a folder with another, such as a project and
  its backup, so the other side can show the partner (Ctrl+Shift+P). A pair
  can open its partner by itself, turn on the dual display and the
  Navigation Lock, and match many folders at once with a pattern.
- Settings → Windows → Turning On Dual Display chooses what the other side
  shows when the dual display is turned on: its tabs from before, the same
  folder, a set folder or a tab group; and whether it becomes the source.
- Tabs → Lock Tab → Read Only keeps a tab from changing any files: nothing
  in it can be renamed, deleted or moved out, and nothing put in it.
- Settings → Windows → Appearance keeps CargoHatch always dark or always
  light, whatever the theme.
- Layouts can go in folders, with a / in the name, and Window → Layouts →
  Show in Open Layout hides one from the menu.
- View → Status Bar puts a status line under each side instead, or turns
  the bar off.
- Settings → Windows → Window Title shows the folder's full path, and the
  title starts with the layout's name when the window came from one.
- Go → Move the Keyboard To puts the keyboard in either side's files, the
  folder tree, the location bar or the viewer pane, and Ctrl+F6 goes round
  them. Settings → Windows → Tab Key can make Tab do the same.
- Layouts with a / or a % in their name are saved properly.
- Settings → Viewer Pane → Folders Without Previews lists folders, and
  optionally every network drive, where the viewer pane shows only a file's
  details without opening it.
- Pictures in the viewer pane zoom with the mouse wheel and move about by
  dragging, and its right-click menu rotates and flips them, for viewing
  only.
- A video in the viewer pane shows its first picture before it's played,
  and Settings → Viewer Pane → Play Audio and Video When Shown starts them
  without pressing Play.
- The viewer pane shows a file again when it changes, keeping your place in
  text, and says so when it's deleted or moved, then follows the selection
  again.
- Eject a USB stick or other drive from CargoHatch: Eject Drive on its
  right-click menu in the folder tree, or Go → Eject This Drive. It unmounts
  the drive and powers it off, and if something still has it open, says
  which programs.
- Before ejecting, CargoHatch checks for files from the drive still open in
  an editor, from Neovim's and Vim's swap files (which say whether there are
  unsaved changes), LibreOffice's and Emacs's lock files, and programs
  started with a file from it, and asks before going on.
- Tabs on a USB stick, another drive or a network share close when it's
  ejected, unmounted or disconnected, ready to reopen with Reopen Closed
  Tab. Settings → Tabs → Close Tabs When Their Drive Is Removed turns this
  off.
- Drag the edge between tabs down the side and the files to set how wide
  the tabs are; double-click it to fit them to their names again.

## 0.4.0 (2026-11-29)

A user guide, numbering and presets for renaming, Undo Rename, and more
choices for tabs. Nothing new to install.

- A user guide, which goes through every feature a task at a time: in
  `docs/GUIDE.md`, and in CargoHatch under Help → User Guide (Shift+F1),
  with its sections down the side and a field to find words in it.
- Rename Several numbers names: `[#]` in Replace with counts from a number
  you choose, by a step you choose, and `[###]` pads it to three digits.
  With Find left empty, Replace with is the whole name, so `Holiday [##]`
  numbers a whole selection. It can also add (2), (3)… to names that are
  taken, rather than stopping.
- Rename Several can take its new names from a list, one per line, pasted
  from the clipboard or edited in place.
- Rename Several keeps presets, and its Presets menu brings back the last
  ten sets of choices.
- Edit → Undo Rename (Ctrl+Z) puts back the names the last rename changed,
  by F2 or Rename Several, as far back as twenty renames.
- Settings → Tabs → Tab Sizes… sets how wide tabs are: every tab the same
  size (as wide as the widest, or a width you choose), the widest and
  narrowest a tab can be, whether tabs shrink to fit before the bar
  scrolls, and the width of tabs down the side. The window shows each
  choice as you make it.
- Settings → Tabs can show folder icons on tabs, number the tabs, and put
  the drive's name on tabs for folders on a USB stick, another drive or a
  network share. Long names can be shortened in the middle, at the end, or
  by fading out.
- Tabs → Split Tabs to the Right moves a tab and every tab after it to the
  other side, or to a new window, keeping their history, views and locks.
  It's on each tab's right-click menu too.
- Settings → Tabs → Update Background Tabs as Files Change can be turned
  off, so tabs out of sight catch up when shown rather than as files change.
- Holding dragged files over a tab still switches to it, and Settings →
  Tabs → Switch to a Tab When Dragging Over It sets how long that takes, or
  turns it off.
- Names on tabs down the left or right line up at the left, rather than
  each being centred.

## 0.3.0 (2026-11-28)

A viewer pane, and renaming many items at once. CargoHatch now also needs
`qt6-multimedia` and `qt6-declarative`.

- A viewer pane (F11, or View → Viewer Pane) previews the item under the
  cursor: images, including animated ones; text; a hex dump of other files;
  the first page of a PDF, when poppler is installed; audio and video, with
  a play button and a position slider; and how many items are in a folder.
  It sits beside or below the files, can be resized, and remembers all that
  with the window and in layouts. Its padlock keeps a file in view while you
  move on, and its arrows step through the list.
- Rename Several (Shift+F2, File menu or right-click) finds and replaces in
  the selected names and changes their capitalisation, with a preview of
  every new name. Find can be plain text, wildcards (`*.jpeg` to `*.jpg`)
  or a regular expression (`\1` for its first group), or a short
  JavaScript script can work out each name from its stem, extension and
  place in the list. It can match case, leave extensions out, and change
  the capitalisation even where Find doesn't match. It never renames over
  another item, and stops names that would clash, become hidden or be too
  long.
- Settings → Viewer Pane can keep the last item in view when nothing is
  selected, and wrap long lines of text.

## 0.2.0 (2026-11-27)

The first public release. CargoHatch was two sides of tabs in 0.1.0; it is
now a file manager you can use all day.

### Seeing your files
- Seven view modes: large icons, small icons, list, details, power,
  thumbnails and tiles (Ctrl+1 … Ctrl+7).
- Twelve columns in the details views, which you can show, hide, reorder and
  resize. Each tab keeps its own view mode, columns and sort.
- Sort by any column, with folders first, last or mixed, and numbers sorted by
  value (file2 before file10).
- The list updates by itself as files come and go.
- Hidden files stay hidden until you press Ctrl+H. You can also hide names by
  pattern, and names listed in a folder's `.hidden` file.

### Working with files
- Copy and move to the other side (F5, F6), to a folder you choose (Shift+F5,
  Shift+F6), or duplicate in place.
- When a name is taken, a window shows both items side by side and lets you
  replace, skip, resume or rename. You can also choose one answer for every
  time, under Settings.
- Big jobs show a progress window with a speed graph and time left, and can
  be paused, skipped or left to run unattended.
- Drag and drop to the other side, a tab, a folder, the folder tree, the
  location bar, another window or another program. Ctrl copies, Shift moves,
  Ctrl+Shift links and Alt asks.
- Cut, copy and paste that work with other file managers, paste as links
  (symbolic, relative or hard), and copy names or paths as text.
- Delete moves to the trash; Shift+Delete deletes for good, after asking.
- Rename in place with F2. Pressing F2 again selects the whole name, then the
  extension.
- Create a folder, a path of folders, or many at once (F7, `Disc {01..12}`).
- Enter opens every selected item: files in their applications, folders in
  new tabs. Shift+F4 opens a terminal in the current folder.
- A right-click menu for files, folders and empty space.

### Selecting and finding
- Type in the list to jump to a name. Every match is highlighted and marked
  on the scroll bar; F3 and Shift+F3 move between them.
- The filter bar (Ctrl+F) shows only the names that match, by part of a name,
  wildcards or a regular expression.
- Select all, files only, folders only, none, or the opposite; select by
  pattern (Ctrl+S); and get back the selection from before the last command.

### Getting around
- A folder tree (F9) for the whole window or for each side, with Home, the
  file system, drives, network mounts and the trash. It follows the folder
  you're in.
- Favourite folders and files, in the Favourites menu, the tree and a
  favourites bar, sorted into branches if you like (Ctrl+B adds one).
- Paths complete as you type in the location bar.
- Folder aliases such as `~downloads`, `~config` and `~trash`, plus your own,
  wherever you type a path.
- Going up puts the cursor on the folder you came from.
- Typing or passing a file's path opens its folder with the file selected,
  including on the command line.

### The window
- The menus are sorted by what they do: File, Edit, View, Go, Tabs,
  Favourites, Window, Settings and Help. Settings holds the choices that
  stay set.
- Help → Keyboard Shortcuts (F1, or ? in the file list) lists every key, with
  a search field. It stays open beside the window, so you can try the keys.
- Menus are outlined in the theme's accent colour, so an open menu stands
  apart from the window behind it.
- An About window, under Help.
- A window locked as the destination copies and moves from its paired source
  window, and copy and move follow a side locked as the source.
- Errors in the status bar clear on the next key or click, or after eight
  seconds.

## 0.1.0 (2026-11-21)

The first pre-release: one or more windows, each with one or two sides of
tabs and a source and destination; tab locking, linking, colours, names,
home folders and groups; saved layouts; reopening closed tabs and windows;
and back, forward and up with a location bar of clickable folders.
