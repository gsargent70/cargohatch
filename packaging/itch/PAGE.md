# The itch.io page

What goes on CargoHatch's itch.io page, kept here so it changes with the
program. `packaging/itch/publish.sh` uploads the files; the page itself is
made and edited on itch.io.

## Settings

- **Kind of project:** Tool. **Classification:** Tools.
- **Title:** CargoHatch
- **Short description:** Stow it. Sort it. Ship it. The two-sided file manager for Linux.
- **Pricing:** No payments, with donations open ("$0 or donate").
- **Cover image:** `cargohatch-itchio-cover.png` (630 × 500), drawn by
  `make-cover.sh`.
- **Theme (Edit theme on the page):** banner `cargohatch-itchio-banner.png`,
  drawn by `make-banner.sh`, centred; BG `#08171d`, BG 2 `#0d252d`, text
  `#e3f0ec`, links `#ffc145`.
- **Screenshots:** the pictures in `screenshots/`, in order but with
  `7-update-copy.png` second, taken by `bin/itch-screenshots` from made-up
  files.
- **Release status:** Released. **Platforms:** Linux (set by the channels).
- **Tags:** file-manager, linux, open-source, productivity, keyboard,
  omarchy, qt
- **Source code:** https://github.com/gsargent70/cargohatch
- **Licence:** MIT

## Uploads (channels)

| Channel | File | Shown as |
|---|---|---|
| `linux-appimage` | `CargoHatch-<version>-x86_64.AppImage` | AppImage, any distribution |
| `linux-arch` | `cargohatch-<version>-1-x86_64.pkg.tar.zst` | Arch Linux package |

## Description

**The two-sided file manager for Linux.**

CargoHatch is a file manager for Linux, made for people who spend their day
moving files around. It has two sides, tabs on each, a folder tree and a
favourites bar, and you can drive almost everything from the keyboard. It
follows your desktop's theme, and was made with Omarchy in mind.

**Two sides and many tabs.** One side is the source and the other the
destination, so F5 copies and F6 moves from one to the other. Tabs on each
side, coloured, locked, linked, saved as groups, and whole windows saved as
layouts.

**Getting around.** A clickable location bar that completes paths, folder
aliases like `~downloads`, a folder tree with drives and network shares,
and favourites. Press Ctrl+G and type a few letters to jump to any folder you
use.

**Seeing your files.** Seven view modes, columns you choose, and sharp icons
for every kind of file, old computers' disks and tapes included. A viewer
pane for pictures, video, sound, PDFs, office documents and text. A picture
viewer that crops, turns and saves, with a slideshow, and a sound player.
Each folder can keep its own look, saved by you or remembered as you go, and
window styles arrange the panels in one go.

**Doing things with them.** Fast copying and moving, with progress, pausing
and undo: thousands of small files in a moment, backups brought up to date
by copying only what changed, and the computer put to sleep when a long job
is done. Renaming many files at once, with names built from their tags and
dates; converting and resizing pictures; archives opened like folders;
finding files and duplicates; folder sync; checksums.

**Tags, labels and comments.** Change the tags in music, pictures and PDFs,
a whole album at once, with undo. Give pictures stars. Put coloured labels
and comments on files and folders, then sort, group and filter by them.

**Which download?**
- **AppImage** for any distribution from Ubuntu 22.04 or Debian 12 on:
  download it, make it executable (`chmod +x`) and run it. It can look for
  new versions once a week, if you say yes the first time it starts.
- **Arch package** for Arch and Omarchy:
  `sudo pacman -U cargohatch-*-x86_64.pkg.tar.zst`. pacman updates it with
  the rest of the system.

It's free and open source (MIT). If it saves you time, a donation is welcome
but never needed. The user guide, the full feature list and the source are
on GitHub.
