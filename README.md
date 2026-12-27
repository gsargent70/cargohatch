# CargoHatch

[![Test](https://github.com/gsargent70/cargohatch/actions/workflows/test.yml/badge.svg)](https://github.com/gsargent70/cargohatch/actions/workflows/test.yml)

<p align="center">
  <img src="assets/logo/cargohatch.png" alt="CargoHatch" width="640">
</p>

![CargoHatch with the folder tree, the favourites bar and two sides, copying photos from one side to the other](docs/screenshot.png)

CargoHatch is a file manager for Linux, made for people who spend their day
moving files around. It has two sides, tabs on each, a folder tree and a
favourites bar, and you can drive almost everything from the keyboard. It
follows your desktop's theme, and was made with Omarchy in mind.

**Status:** 1.0. It's in daily use, every feature has been tried by hand
on a real desktop, and settings carry forward from one version to the next.

## What it does

**Two sides and many tabs**
- Show one folder or two, side by side or stacked. One side is the source and
  the other the destination, so F5 copies and F6 moves from one to the other.
  Lock a side in its role if you prefer it fixed.
- Tabs on each side, on any edge of the window, sized how you like. Drag
  them to reorder, move them to the other side, reopen closed ones with
  their history, or switch with Ctrl+Tab, most recently used first.
- Colour tabs with your theme's colours (or every tab in a folder and below),
  rename them, give each a home folder, and link a tab to one on the other side.
- Lock a tab to its folder, so other folders open in a new tab and the tab
  can't be closed by accident.
- Several windows, which can pair up as source and destination. Save a set of
  tabs as a group, or every open window as a layout, and open it again later,
  also from the command line (`cargohatch --layout Work`).
- Window styles arrange the panels in one go: one side or two, the tree, the
  viewer, and their sizes, from a menu.
- The last window you close comes back, tabs, history and all.

**Getting around**
- A location bar of clickable folders: click › for a folder's sub-folders, or
  click empty space to type a path. Paths complete as you type, and file paths
  open their folder with the file selected.
- Folder aliases like `~downloads`, `~config` and `~trash`, plus your own, wherever
  you type a path.
- Back, forward and up, with history lists and the mouse's side buttons.
  Going up puts the cursor on the folder you came from.
- A folder tree (F9) for the window or for each side, with Home, the file
  system, drives and network mounts, and the trash.
- Network shares (smb://, sftp://, ftp:// and more), connected through the
  desktop's gvfs by typing their address or with File → Connect to Server….
- Favourite folders and files in the Favourites menu, the tree and a bar of
  their own, in branches if you like.

**Seeing your files**
- Seven view modes: large icons, small icons, list, details, power, thumbnails
  and tiles.
- Columns for name, extension, size, type, dates, permissions, owner, group,
  link target, path, labels, comment and a picture's stars. Show, hide,
  reorder and resize them.
- Thumbnails of pictures, videos and PDFs, of folders (their cover or newest
  pictures), text files and music (its waveform), from 48 to 512 pixels with
  Ctrl and the mouse wheel.
- Sharp icons for every kind of file, your own for any kind you choose, and
  the disks, tapes and cartridges of old computers shown as what they are.
- Lists your way: colours and headings for columns, graphs behind sizes and
  dates, grid lines, boxes to tick, Today and Yesterday for dates, and your
  own details in tiles and tips. Copy the columns as a table or CSV.
- Sort by any column, with folders first, last or mixed, and numbers by value
  (file2 before file10).
- Flat View: every file in every sub-folder in one list, with or without the
  folders, or grouped by folder.
- An order of your own: drag items into place, kept for each folder.
- Folders that open in place in Details, with an arrow, one level or all.
- Groups under headings by any column (Today, Yesterday… for dates; Tiny to
  Gigantic for sizes), each one folded away with a click.
- Folder formats: save how a folder looks (view mode, columns, sort, groups,
  filters, thumbnail and text size) for it alone, everything inside it, every
  folder that matches a pattern or every folder of mostly pictures (or music, or
  videos…), leave files out of it by name or kind, copy a format as text, have changes remembered folder by folder, keep
  favourite formats by name, give a format its own tab colour, or lock a tab's format.
- Each tab keeps its own view mode, columns and sort, and the list updates as
  files come and go.
- Hidden files stay hidden until you press Ctrl+H, and you can hide your own
  patterns too.
- A viewer pane (F11), beside or below the files, previews what's under the
  cursor: images, text (with find and go to line), a hex dump of anything
  else, the first page of a PDF or, with LibreOffice, an office document,
  audio (with its tags and waveform) and video, and how much is in a
  folder. 3D models (STL, OBJ, PLY and 3MF) turn with the mouse, and files
  sliced for a 3D printer show their picture and print time. Lock it to
  keep a file in view while you move on. Space shows the same, big, in
  QuickShow.
- Pictures of most kinds, camera RAW files included, by the preview the
  camera saved in them; your own converter commands handle the rest.
- Archives open like folders: zip, 7z, rar, tar (compressed too), ISO
  images and more, with previews of what's inside. Open, copy, drag or
  extract files out of them, and make new zip, 7z and tar archives, with a
  password for a zip; changing an archive comes later.
- An image viewer (Shift+Space) of its own: fit or zoom, full screen, and
  the rest of the folder's pictures, or the selected ones, a key away. Crop,
  turn and mirror a picture and save it, run a slideshow, look closer with
  a histogram and a magnifier, and mark pictures to gather in a collection.
- A small sound player, with the waveform, for the selected sounds or the
  list from the cursor on.

**Working with files**
- Copy or move to the other side, to any folder you type or pick, or
  duplicate in place. Jobs show in a bar along the bottom, where they can be
  paused or stopped, and big ones going to the same drive take turns. Each has a
  progress window with speed and time left, to pause, skip or leave to run
  unattended.
- Copies are quick: many small files go nearly as fast as `cp`, and on a
  btrfs or XFS drive a copy is there at once, sharing its contents with the
  original until one of them changes. Copies keep tags, comments and sparse
  files, and the owner and access lists if you choose. A job can count its
  files first, to show how far along it is.
- Edit → Update Copy… brings an older copy up to date, such as a backup,
  copying only what's new or changed.
- Move or Copy (Ctrl+F5) moves within a drive and copies to another. Move
  into a New Folder, or one named with today's date, in one step. Duplicates
  are named by a pattern of your own, such as `Copy of {name}`.
- A chime when a long job is done or has a problem, if you like, and
  CargoHatch can quit, put the computer to sleep or shut it down once every
  job is finished.
- A copy that won't fit on the drive says so before it starts.
- When a name is taken, CargoHatch asks and shows both items side by side.
  You can also have it always skip, replace, replace if newer, rename, or
  resume. Folders merge.
- Drag files to the other side, a tab, a folder, the tree, the location bar,
  another window or another program. Ctrl copies, Shift moves, Ctrl+Shift
  links and Alt asks. Hold them over a folder, or a branch of
  the tree, and it opens, so you can go deeper before you drop them.
- Cut, copy and paste with other file managers, paste as links, and copy
  names or paths as text in several formats. A picture or text on the
  clipboard pastes as a new file, and a file's picture or text copies out.
- Delete moves to the trash; Shift+Delete deletes for good after asking. You
  choose what happens to folders that aren't empty.
- F2 renames in place; press it again to select the whole name or the
  extension, or type a path to move the item. Shift+F2 renames several at
  once: find and replace by text, wildcards or a regular expression, or
  from a list of replacements; remove, add and move parts of names; change
  extensions; build names from tags and dates (`{artist} - {title}`,
  `{taken}`); work them out with a short script or paste a list of them;
  number them and change their capitalisation. It can take several steps
  and go into the selected folders too, and it's all previewed before
  anything changes, with presets.
  Ctrl+Z undoes the last copy, move, rename or trip to the trash, and
  Ctrl+Shift+Z redoes it.
- Tags: change the title, artist, album and more in music, and the
  keywords, date taken, stars and position in pictures and the title and
  author of PDFs with ExifTool, for one file or many, with undo.
- Coloured labels and comments on files and folders, the same ones KDE's
  Dolphin uses, to sort, group, filter and find by.
- Convert and resize pictures, many at once, keeping the camera's details.
- Split a big file into parts and join it again; save, copy or print a
  folder's list; and see which kinds of files fill a folder.
- Create a folder, a path of folders, or many at once (`Disc {01..12}`).
- Enter opens every selected item: files in their applications, folders in
  new tabs. Shift+F4 opens a terminal here.

**Selecting and finding**
- Type in the list to jump to a name; every match is highlighted and marked
  on the scroll bar.
- Filters built from rules (name, size, date, type, contents, in any
  combination) pick what to select, find, copy, move or delete, and show you
  the files first.
- The filter bar (Ctrl+F) shows only the names that match, by part of a name,
  wildcards or a regular expression.
- Select by pattern (Ctrl+S), invert the selection, or get back the selection
  from before the last command.
- Find files (Ctrl+Shift+F) by name and by the text inside them, through
  folders below and inside archives, in a panel along the bottom of the
  window, with rules for size, date, type and more in any combination. Save
  the searches and filters you repeat.
- Find duplicate files by their contents, and clear out the extra copies,
  always keeping one.
- Synchronise two folders one way or both, seeing every change before it
  happens.
- Collections: lists of files from anywhere, kept by name, that open in a
  tab like a folder; Find's results can go into one.

**Fits in**
- Follows the Omarchy theme as it changes, and the theme's accent outlines
  the menus.
- Speaks the language picked in Omarchy, any of its 50, changing with it.
- Uses the desktop's folder chooser, your terminal (through
  `xdg-terminal-exec`) and the standard trash.
- Every key is listed under **Help → Keyboard Shortcuts** (F1), with a
  search field.
- The [user guide](docs/GUIDE.md) goes through every feature and how to use
  it. In CargoHatch, Shift+F1 opens it at the part about where you are,
  **Help → Search Help** (Ctrl+F1) finds the command or section for a
  question, and a button opens it in your browser at the section you're
  reading.

## Install

CargoHatch comes as an Arch package, and as an AppImage for other Linux
distributions.

### AppImage, for any distribution

Download `CargoHatch-<version>-x86_64.AppImage` from the
[latest release](https://github.com/gsargent70/cargohatch/releases/latest),
make it runnable and start it:

```sh
chmod +x ~/Downloads/CargoHatch-*-x86_64.AppImage
~/Downloads/CargoHatch-*-x86_64.AppImage
```

It carries its own Qt, so it runs on distributions from Ubuntu 22.04 and
Debian 12 onwards (glibc 2.35 or newer) and needs only a desktop. It has
been started and checked on Arch, Debian 12 and Fedora, and the release
workflow checks it on Ubuntu. Keep it
somewhere it'll stay, such as `~/Applications`: Start at login and Open
Folders from Other Programs Here start it from where it is, and when you
choose it for folders it adds itself to the app launcher. It can look for new
versions once a week, if you say yes the first time it starts (see
[New versions](docs/GUIDE.md#new-versions)); a new version is a new file to
download.

What the AppImage can't do that the package can: pictures read through
`kimageformats` (AVIF, HEIF, JPEG XL), whose plugins only fit the system's
own Qt. ImageMagick, if installed, still reads them. PDF previews
(`poppler`), previews of documents (`libreoffice`), pictures of STEP and other 3D models (`f3d`), tags in pictures (ExifTool), turning
JPEGs without loss (`jpegtran`), printing (`cups`), encrypted archives
(`7zip`), quick searches (`plocate`) and network shares (`gvfs`) use the system's programs, as the package does.
If it won't start, your system may lack FUSE: `--appimage-extract-and-run`
runs it without.

### Arch package

The Arch package needs `qt6-base`, `qt6-wayland`,
`qt6-multimedia`, `qt6-declarative`, `qt6-imageformats`, `qt6-svg`, `libraw`,
`libarchive` and `taglib`, which pacman installs with it. These are optional: `poppler` for previews
of PDFs, `kimageformats` for more kinds of pictures, such as AVIF, HEIF and
JPEG XL, `imagemagick` for pictures nothing else reads,
`perl-image-exiftool` for the tags in pictures and PDFs, `libreoffice` for
previews of documents, `f3d` for pictures of STEP, FBX, glTF and other 3D models, `libjpeg-turbo` for turning JPEGs without loss, `cups`
for printing lists, `7zip` for
encrypted 7z and rar archives, `plocate` for quick searches, and `gvfs` with
`gvfs-smb` for network shares.

#### From a release

Download the `.pkg.tar.zst` file from the
[latest release](https://github.com/gsargent70/cargohatch/releases/latest),
then install it:

```sh
sudo pacman -U ~/Downloads/cargohatch-*-x86_64.pkg.tar.zst
```

Download the file first: given the web address, pacman also looks for a
signature file, which the releases don't have, and stops. The packages are
for x86_64; on other machines, build it from the source.

#### From the source

You also need `gcc` and `make`.

```sh
git clone https://github.com/gsargent70/cargohatch.git
cd cargohatch
bin/install          # builds the package and installs it with makepkg -fsi
```

Either way, it then shows up in your app launcher. To update, install a newer
release the same way, or `git pull` and run `bin/install` again. You can also
run `cargohatch` with a folder or file to open, or `cargohatch --layout <name>`
to open a saved layout.

## Build and test

```sh
bin/build            # builds build/cargohatch
build/cargohatch ~   # runs it on a folder
bin/test             # runs the Qt Test suite, offscreen
bin/screenshot       # retakes docs/screenshot.png from made-up files
bin/build-appimage   # builds dist/CargoHatch-<version>-x86_64.AppImage in podman
```

`bin/build-appimage` builds a commit (HEAD unless you name one) in an
Ubuntu 22.04 container with Qt's own binaries (`packaging/appimage`), and
`bin/test` then checks the newest AppImage in `dist/` with
`tests/appimage.sh`: every library found, nothing exported to the programs it
opens, and a real start. The release workflow does both on GitHub.

For trying the real program by script, `bin/build --test-control` builds a
separate copy with a control channel, and `tools/testrun` and
`tools/testctl` start and drive it in folders of its own; see
[docs/TEST-CONTROL.md](docs/TEST-CONTROL.md).

If [ccache](https://ccache.dev) is installed, `bin/build` and `bin/test` use it,
so files that haven't changed don't compile again after a clean build or a
branch change.

CargoHatch is written in C++17 with Qt 6 Widgets and built with qmake.

## Keys

| Key | Action |
|---|---|
| Enter, double-click | Open (Enter opens every selected item) |
| Ctrl+Enter, Shift+Enter | Open a folder in a new tab, on the other side |
| Alt+Left, Alt+Right | Back, forward |
| Alt+Up, Backspace | Up to the parent folder |
| Ctrl+L | Type a path (Tab completes, `~` lists aliases) |
| Tab | Switch to the other side |
| F5, F6 | Copy, move the selection to the other side |
| Shift+F5, Shift+F6 | Copy, move the selection to a folder you choose |
| Ctrl+X, Ctrl+C, Ctrl+V | Cut, copy, paste |
| F2, Shift+F2 | Rename, rename several |
| Ctrl+Z, Ctrl+Shift+Z | Undo and redo the last file operation |
| F7 | Create a folder |
| Delete, Shift+Delete | Move to the trash, delete for good |
| Ctrl+A, Esc | Select all, select none |
| Ctrl+S | Select by pattern |
| Ctrl+Alt+S | Select by a filter |
| Typing in the list | Find a name; F3 and Shift+F3 for the next and previous match |
| Ctrl+F | Filter bar |
| Ctrl+Shift+F | Find files |
| Ctrl+H | Show hidden files |
| Ctrl+Shift+H | Show everything in this tab, filters or not |
| Ctrl+R | Read the folder again |
| Ctrl+1 … Ctrl+7 | View modes |
| Ctrl+T, Ctrl+W | New tab, close tab |
| Ctrl+Shift+T | Reopen the last closed tab |
| Ctrl+Tab | Switch tabs, most recently used first |
| Ctrl+Shift+D | Dual display on or off |
| F9 | Folder tree on or off |
| F11 | Viewer pane on or off |
| Ctrl+=, Ctrl+-, Ctrl+0 | Bigger, smaller or normal text in the lists |
| Ctrl+B | Add to favourites |
| Shift+F4 | Open a terminal here |
| Shift+F7 | New empty text file |
| Alt+Enter | Properties of the selection |
| Ctrl+Shift+S | Add up folder sizes |
| Ctrl+N, Ctrl+Shift+W | New window, close window |
| Ctrl+Q | Quit |
| F1, ? | Every key, in a window you can search |
| Shift+F1 | The user guide |

## Settings

**Settings → Preferences…** (Ctrl+,) has every setting, in pages, with a
search field; the ones changed most are in the **Settings** menu too. Changes
apply straight away. They're saved in `~/.config/cargohatch/cargohatch.ini`.

## Where it's going

[`docs/FEATURES.md`](docs/FEATURES.md) lists what's built and what could come
next, each with an ID. Features are picked from that list and built, tested
and released one at a time. Things that still need checking by hand, on a
real desktop with real drives and other programs, are in
[`docs/HAND-TESTING.md`](docs/HAND-TESTING.md).

## Licence

MIT. See [LICENSE](LICENSE).
