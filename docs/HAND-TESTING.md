# Hand testing

These are the things the automated tests and CI can't check, so a person has
to try them. The test suite runs offscreen with made-up files. It never
touches the real desktop: other programs, drag and drop and the clipboard
between programs, the desktop's own windows (folder chooser, terminal), real
drives, USB sticks and network shares, camera files and videos, or how things
look and feel under Omarchy and Hyprland.

Some items can also be run by script with the test-control build
([TEST-CONTROL.md](TEST-CONTROL.md)). An item ticked that way says
"(automated)" with the date and what was checked; one a person has tried
says so too, since some things only a person can judge.

Each feature's change adds its items here. Tick an item once it's been tried,
with the date and what happened, and move it to **Done** in the next change.
Anything that turns out wrong becomes a bug in [FEATURES.md](FEATURES.md).

## To test

### Wave 1, v1.1.0

- [ ] NAV-22: with CargoHatch set to open folders (Preferences → Desktop →
      Open Folders from Other Programs Here) and then quit, download a file
      in the browser and choose **Show in Folder**: CargoHatch starts, with
      the file picked out. Quitting and doing it again works the same.
      Why by hand: it needs your real browser and your desktop's own
      session bus (dbus-broker), which the automated test can't stand in
      for; tests/activation.sh checks the same steps on a private
      dbus-daemon.
- [ ] VIEW-25: in Details with more columns than fit, scroll sideways
      with the scroll bar, Shift+wheel and the touchpad: Name stays put,
      the other columns slide under it without smearing, and clicking or
      dragging a name still picks the right file. Why by hand: smooth
      touchpad scrolling and how it looks on your screen; the test
      compares pixels offscreen only.
- [ ] CFG-18: download the newest AppImage from the release page
      (not the one built here), `chmod +x` it and start it
      from `~/Applications`. The window follows your theme as the package
      does, pictures, video and sound preview, and **Open With** a GUI
      program (an editor, a picture viewer) starts it normally. Why by
      hand: the real download on your desktop, and judging the look;
      tests/appimage.sh checks libraries and a start offscreen, in Arch,
      Debian and Fedora.
- [ ] CFG-09: in that AppImage, say **Look Once a Week** at the first
      start; then Help → Check for Updates → Check Now says it is the
      newest. (An older one, such as 1.5.0, says 1.6.0 is out.) Why by hand: it asks the real GitHub, which the tests stand
      in for with a file.
- [ ] itch.io: after the page is made and `packaging/itch/publish.sh`
      has uploaded the newest release, the page shows both downloads with the cover,
      and the itch app installs and starts the AppImage. Why by hand:
      your itch account and the itch app.

### Wave 5, new ways to list

- [ ] LOOK-05: turn on both sounds in Preferences → Copying and moving →
      Jobs, then copy something big enough to take more than five seconds,
      and copy a file onto a folder you can't write to. Each chime is
      heard, sounds pleasant and isn't too loud. Why by hand: only you can
      hear your speakers and judge the sound.
- [ ] CFG-08: start a copy that takes a minute, choose Put the computer to
      sleep under the jobs, and let it count down: the computer sleeps and
      wakes with CargoHatch as it was. Then, on a day it's convenient, the
      same with Shut down the computer. Why by hand: it really sleeps and
      shuts down your computer, which a test must never do.
- [ ] SORT-05: in a folder of your own, choose View → Sort By → My Own
      Order and drag a file with the mouse onto the top edge of another:
      a line shows where it goes, and it lands there. Drag one onto the
      middle of a folder's name: it moves into the folder. Why by hand:
      a real drag with the mouse, which the tests can only make up.
- [ ] FCMD-14: File → Save or Print List…, then **Print…** to your own
      printer: the list comes out readable, with the headings at the top of
      each sheet. Why by hand: it needs a real printer; the test prints to
      a PDF.

### Every release

- [x] Install the release package (`sudo pacman -U` the file attached to the
      release; `omarchy-pkg-add cargohatch` once it's in Omarchy's packages).
      CargoHatch shows in the app launcher with its icon, and the window gets
      the icon too.
      2026-12-05 (automated, test desktop): v0.9.5's package (from the
      release, not installed): the launcher entry validates, the icon is
      there at all seven sizes, every linked library is covered by a
      dependency, and the binary runs (--version says 0.9.5) with no
      test hooks in it. The entry named two main menu categories, so
      some menus could list it twice; fixed for the next release.
      Installing it and seeing it in the launcher is yours.
      2026-12-06 (by hand): 0.9.10 installed with `sudo pacman -U`; it's
      in the launcher with its icon, and the window has the icon. (Left
      open: it's for every release.)
      2026-12-07 (by hand): every release so far has been installed this
      way along the way, so this counts as checked for 1.0. Still worth a
      look at each release.
- [x] Open two windows with some tabs, quit with Ctrl+Q and start again: the
      windows, tabs and settings come back.
      2026-12-05 (automated, test desktop): at every restart today (File → Quit):
      windows, tabs and settings came back. Installing the package is
      yours.

## Done

Everything below passed by hand (or by script, where it says so) before
CargoHatch 1.0.0, newest first.

### CFG-25: the guide in a browser (1.6.0)

- [x] CFG-25 (after Sunday's v1.6.0 is out): in the installed AppImage and
      in the Arch package, open Help → User Guide, go to a section further
      down, and press Open in Browser. Your browser opens the guide on
      GitHub for 1.6.0 at that same section. Why by hand: your own desktop's
      browser, opened from a real install; the tests only see the address.
      2026-12-20 (by hand, the official 1.6.0 Arch package): passed.

### COPY-26: fast copies, on a USB stick (1.6.0)

- [x] COPY-26: copy a folder with a few hundred small files to a USB stick,
      and pull the stick out as soon as CargoHatch says it's done, without
      ejecting. Put it back: every file is there and opens. Use a stick
      with nothing you'd miss. Why by hand: a real stick; even a stand-in
      one needs your password to attach.
      2026-12-20 (by hand, a build of 1.6.0 before its release): passed.
      400 files in nested folders, every checksum right.

### The 1.0 polish pass, last round (v0.9.12)

- [x] Tile CargoHatch beside another window and turn on **Dual Display**
      (Ctrl+Shift+D) and the **Viewer Pane** (F11): in each side's list
      the Name column narrows so Size (and Type, if there's room) stays
      in view. Make the window full screen again: Name goes back to its
      usual width.
      2026-12-08 (by hand, 0.9.12): passed.
- [x] While a side is narrow, drag the Name column's edge wider, then
      quit and start CargoHatch again (or save the format as the default
      first): the width you dragged it to is the one kept.
      2026-12-08 (by hand, 0.9.12): passed.
- [x] In a narrow side with only one tab, a long folder name is
      shortened in the middle (Doc…nts) and the tab bar shows no ◂ ▸
      arrows. Open a second tab: both tabs keep their usual size and the
      arrows come back if they don't fit.
      2026-12-08 (by hand, 0.9.12): passed.
- [x] **Settings → Preferences…**: the ✕ on the **Close** button (and
      on the buttons of other windows) is easy to see in the dark theme.
      Offscreen it drew nearly black on the dark button; that may only be
      the offscreen icon theme.
      2026-12-08 (by hand, 0.9.12): passed.

### FCMD-24, COPY-24: the log names things; unfinished copies (v0.9.11)

- [x] Copy a folder to the other side, move a file, delete one to the
      trash and rename one, then **Edit → Operations Log**: each line
      names what was done and where ("Copy project to out", "Move
      notes.txt to Backup", "Move old.txt to the trash", "Rename a to
      b"). Lines from before the update keep their old titles. The Undo
      button still says "Undo Copy" and so on.
      2026-12-07 (by hand, 0.9.11): the log works as described.
- [x] On a USB stick (FAT or exFAT, as most are), start copying a big
      file to it, and pull it out half way (don't eject). Plug it back
      in: CargoHatch asks about the unfinished copy, naming it, its size
      and the stick. **Remove** takes it away; the file you were copying
      isn't there either, as it never finished.
      2026-12-07 (by hand, 0.9.11): passed.
- [x] The same with a change to a big zip on the stick (add a file to
      it, then pull the stick out while it's writing): asked about the
      unfinished `name.zip.XXXXXX`; the zip itself is as it was.
      2026-12-07 (by hand, 0.9.11): passed.
- [x] Do it again and choose **Keep**: the unfinished copy stays, and
      plugging the stick in again doesn't ask about it.
      2026-12-07 (by hand, 0.9.11): passed.
- [x] Pull the stick out during a copy, quit CargoHatch, plug the stick
      in, then start CargoHatch: it asks once it starts.
      2026-12-07 (by hand, 0.9.11): passed.

### ARC-15: Open With inside an archive (v0.9.10)

- [x] Go into a zip, right-click a text file → **Open With**: the
      programs for it are listed; pick one and the file opens in it. Edit
      and save: the zip has the change. **File → Open With…** works the
      same. (On 0.9.0, opening an empty text file from a zip did nothing:
      your desktop has no program for "empty" files; fixed in 0.9.7.)
      2026-12-06 (automated, offscreen): both ways open the copy taken
      out of the zip, in the program picked; folders aren't offered it.
      2026-12-06 (by hand, 0.9.10): Open With and File → Open With… opened
      the file from the zip in the program picked; the saved change was in
      the zip.

### LOOK-06: CargoHatch in your language (v0.9.8)

- [x] With CargoHatch open, run `omarchy language de` (then
      `omarchy language en` to go back): the menus, the open windows and
      the status bar change language straight away, and dates and
      numbers take German separators.
      2026-12-06 (automated, test desktop): German, Japanese, Danish and
      Arabic started in their language with nothing clipped. Switching
      while running found three faults in 0.9.8, fixed since: switching
      to Arabic crashed; the tree's Home, File System and Favourites and
      the Type column stayed in the old language, and so did Move to
      Trash; the tabs' close buttons stayed on the old side. A test now
      switches en → ar → de → en with a window open and compares every
      text with a window opened fresh in that language.
      2026-12-06 (by hand, 0.9.10): switched to German while running and
      back to English, as described.
- [x] Try Arabic or Hebrew: the window is mirrored, the tree on the
      right, Back points right, and the location bar's arrows point
      leftwards along the path.
      2026-12-06 (automated, test desktop): so in Arabic.
      2026-12-06 (by hand, 0.9.10): in Arabic the window was mirrored, the
      tree on the right, Back pointing right and the location bar's arrows
      pointing left.
- [x] The menu letters (Alt+F and so on) open the menus in a language
      you type in. The letters on the menu bar never clash (a test checks
      all 50 languages); letters inside a menu may.
      2026-12-06 (by hand, 0.9.10): in German, Alt+letter opened the menus.

### ARC-18, TREE-12: quitting with archive files open, and the tree's width (v0.9.7)

- [x] Open a text file inside a zip, leave its editor open, and press
      Ctrl+Q: a warning names the file and the zip, with **Cancel**
      picked. Cancel keeps CargoHatch running; **Quit Anyway** quits.
      Closing the last window asks the same; a second window closes
      without asking.
      2026-12-05 (automated, offscreen): Cancel and Quit Anyway on closing
      the last window, and a second window closing without a question.
      2026-12-06 (by hand, 0.9.10): the warning named the file and the zip,
      Cancel kept CargoHatch running, Quit Anyway quit.
- [x] With the folder tree showing, tile three or four other windows
      beside CargoHatch so the tree is squeezed, then close them: the tree
      is back to its width. Quit and start again: still that width.
      2026-12-05 (automated, test desktop): squeezed to 90 px by seven
      terminals, back to 240 px when they closed, and after a restart.
      2026-12-06 (by hand, 0.9.10): squeezed by tiled windows, the tree went
      back to its width when they closed, and kept it after a restart.

### The 1.0 polish pass (v0.9.5)

- [x] Open an empty folder: the list says **This folder is empty** with a
      hint, and right-clicking on that spot still works.
      A folder with only dotfiles says they're hidden; a filter that
      matches nothing says so.
      2026-12-04 (automated): all three messages read right, and a right-click on
      the message gives the folder's menu.
- [x] Drop files from Nautilus onto an empty folder's message: they land
      in the folder.
      2026-12-05 (automated, test desktop): dragged from Nautilus onto the message with
      the pointer: the status bar said "Copy dragme.txt to Documents" and it
      landed (copied, as drags from other programs are).
- [x] A wide window in Details: the column headings run to the right edge
      instead of stopping after the last column, in a dark and a light
      theme.
      2026-12-04 (automated): 1700 px wide, Always dark and Always light: the
      heading bar reaches the edge in both.
- [x] Ctrl+= and Ctrl+- in a file list, and Ctrl with the mouse wheel:
      the text in both sides and the folder tree grows and shrinks, the
      small icons with it, and columns keep their proportions. Ctrl+0 puts
      it back. Quit and start again: the size is kept.
      2026-12-04 (automated): with two sides, Ctrl+= twice took both lists and
      the tree to 125% (every column 1.2 times as wide, icons bigger);
      Ctrl+wheel over a list went down a step; after File → Quit and a new
      start it was still 125%; Ctrl+0 put it back.
- [x] Preferences → Appearance: the theme and text size are there, and
      **Reset Appearance** puts only those two back.
      2026-12-04 (automated): Reset is greyed out at the defaults; after Always
      dark, 125% and turning on Add Up Folder Sizes Automatically, Reset
      put back the theme and size and left the folder sizes on.
- [x] The Settings menu: Preferences…, When Names Are Taken, When
      Dropping Files and Add Up Folder Sizes Automatically, and nothing
      else. Folder Tree Options… is still in the tree's right-click menu.
      2026-12-04 (automated): both as described.
- [x] Start once with a new settings file
      (`cargohatch --separate --config /tmp/fresh.ini`): the window opens
      with the folder tree showing. Your usual windows are as they were.
      2026-12-04 (automated): a new settings file opens with the tree showing
      (View → Folder Tree ticked).
- [x] A picture that's cut short (copy the start of a JPEG with
      `head -c 300 photo.jpg > broken.jpg`): the viewer pane says it may
      be damaged, not that the kind can't be shown.
      2026-12-04 (automated): a JPEG cut in half shows its top half with
      grey below, as other viewers do. One cut inside its header said
      "This image can't be read: Unable to read image data" (Qt's own
      words); now it says it may be damaged, with a test.

### NAV-15, NAV-19: eject news you can't miss (v0.9.5)

- [x] Eject a USB stick: besides the status bar, a desktop notification
      says it can be removed safely.
      2026-12-05 (automated, test desktop): "STICKA can be removed safely" in the status
      bar and as a desktop notification, and its tab moved home.
- [x] With a file from the stick open in Neovim with unsaved changes, eject:
      the warning lists it, on screen, and **Cancel** keeps the stick
      mounted. (Open LibreOffice files with a double-click or File → Open;
      dragging one into Writer pastes it instead of opening it.)
      2026-12-05 (automated, test desktop): a stand-in stick (a disk image, which
      can now be ejected: NAV-21) with notes.txt changed in Neovim: the
      warning listed it, Cancel kept it mounted.

### COPY-01: the folder windows say what they're for (v0.9.5)

- [x] **Copy To…** (Shift+F5) with one file selected: the window says
      Copy “name” to: and its button is **Copy**. With several selected,
      **Move To…** says Move 3 items to: and its button is **Move**.
      2026-12-05 (automated): Copy “one.txt” to: [Copy];
      Move 3 items to: [Move].
- [x] **Links To…**, **Extract To…** and the folder for the new side say
      what they're for in the same way.
      2026-12-05 (automated): Links To said Make links to
      “two.txt” in: [Make Links]. Extract To only said "Extract to:";
      fixed to Extract “arc.zip” to: (with a test). The new side's
      folder window said "Folder the new side opens in:" with OK; its
      button now says Choose.

### CFG-23: saving never holds up the window (1.5.0)

- [ ] Use CargoHatch for an evening as usual, with other heavy work going
      on (builds, encodes, big copies): no "not responding" pop-ups.
      Why by hand: the freeze came from the whole PC's disk being busy,
      which the tests only imitate (each write slowed to 2 s).

### NET-16: lists on network shares keep up (1.5.0)

- [x] On your NAS share: copy a file onto it with CargoHatch (F5 from the
      other side); it shows at once. Then add or delete a file there from
      another computer or program; within a few seconds the list changes.
      Why by hand: tested on a Samba share on this PC (realShareKeepsUp),
      not on a NAS, whose server and clock may behave differently.
      2026-12-12 (by hand, the user's NAS, installed 1.5.0 package): passed.

### NET-14: network shares (v0.9.0)

- [x] File → Connect to Server… with a real Windows or Samba share (a NAS):
      the login window comes up, a wrong password says so and asks again,
      the right one opens the share.
      2026-12-05 (automated, test desktop): a local Samba share: the login window,
      a wrong password said "That didn't work…" and asked again, the right
      one opened it. Not a NAS, so worth a try on yours.
- [x] Ctrl+L, type `sftp://you@another-computer/`: a server not seen before
      asks whether to trust it; then its files show.
      2026-12-05 (automated, test desktop): typing an sftp:// address in the location
      bar did nothing (it was taken for a folder); fixed, and it then
      connected. A server on this computer can't show the trust question:
      gvfs skips host checks for local addresses. Needs another computer.
      2026-12-07 (by hand): passed.
      2026-12-05 (automated, test desktop): gvfs tells ssh to skip the
      check for local addresses, so the question can't come up without
      another computer; a stand-in for gio asking it as gio does
      (choices numbered from 1) was answered and connected, now with a
      test, and glib's source confirms the numbering CargoHatch sends
      back.
- [x] The share is in the folder tree with the drives; Eject Drive on it
      disconnects it.
      2026-12-05 (automated, test desktop): "share on localhost" with the drives;
      Eject Drive disconnected it, but said it "can be unplugged now" with a
      phone icon and left its tab on the gone folder. Fixed: it says
      "Disconnected from …" and the tab closes. Its tab, title and location
      bar show gvfs's folder name (NET-15).
- [X] A share already connected in another file manager opens at once.
- [x] An address of a server that's off: after three tries it gives up and
      says so.
      2026-12-05 (automated, test desktop): smb:// on a port with nothing there:
      "Failed to mount Windows share: Connection refused" straight away.

### VIEW-10: thumbnails from the shared cache (v0.9.0)

- [x] Ctrl+6 in a big Pictures folder: the first time builds them, the next
      time (even after a restart) they appear at once.
      2026-12-05 (automated, test desktop): 60 pictures: made in 0.3 s; after a
      restart they were there within 0.4 s, from the cache (it didn't grow).
- [x] A folder of videos and one of PDFs show thumbnails (ffmpegthumbnailer
      and evince or papers are installed here).
      2026-12-05 (automated, test desktop): neither did: thumbnailer files were
      read as INI, where ; starts a comment, so only the first type on each
      line counted (video/3gpp, a comic-book type). Fixed, with a test: an
      MP4 then got its thumbnail, and a PDF did in a copy outside the test
      desktop (Evince's thumbnailer can't run inside it).
- [x] Thumbnails made in CargoHatch show in another program's file chooser,
      and the other way round.
      2026-12-05 (automated, test desktop): not shown: Nautilus makes no
      thumbnails inside the test desktop.
      2026-12-05 (automated, test desktop): GLib's own check (gio info
      thumbnail::is-valid) said every CargoHatch thumbnail was out of
      date, so GNOME's programs would make their own: Qt compresses text
      over 40 characters, which GLib doesn't read, and the file's
      address is longer. Fixed: written as plain text, and gio now says
      TRUE (with a test that asks gio). The other way: a thumbnail
      written to the standard by ImageMagick (plain magenta) was the one
      CargoHatch showed. Nautilus has gone from your system and flea
      made none, so another program's chooser showing CargoHatch's is
      still worth a look.
- [x] Edit a picture and save it: its thumbnail changes.
      2026-12-05 (automated, test desktop): saved by writing a new file and renaming
      it, yes; rewritten in place (ffmpeg, the shell, many editors), no, and
      the list's size and date didn't change either: the folder watch
      hears only of files added, removed or renamed. Fixed with a watch for
      files closed after writing (with a test); then it changed.

### COPY-07, LST-13: jobs taking turns, and the jobs bar (v0.9.0)

- [X] Start two big copies onto the same USB stick: the second waits in the
      jobs bar and starts when the first is done; Start Now starts it at
      once.
- [x] A copy onto another drive at the same time starts straight away.
      2026-12-05 (automated, test desktop): it waited ("Waiting for the job before
      it on the same drive"), because both copies read from the home
      folder's drive and a job counts the drive it reads from too. Start
      Now sent it at once. Whether reading from the same drive should make
      it wait is a question for you (IDEA-34).
      2026-12-05, after COPY-25: copies to two sticks ran side by side.
- [X] Pause, Resume and Stop in the bar; Details opens the progress window.
- [X] Quit while a job is paused: CargoHatch closes, keeping what was done.

### FCMD-15, FCMD-16: undo and the log (v0.9.0)

- [x] Copy a folder to the other side, Ctrl+Z: it goes to the trash (look in
      Go → Trash…); Ctrl+Shift+Z: it's back.
      2026-12-05 (automated, test desktop): Ctrl+Z put the copy in the trash, but
      Ctrl+Shift+Z did nothing: Redo had the same key twice, which Qt
      treats as ambiguous. Fixed, with a test that no key does two things.
- [x] Move some files to a USB stick, Ctrl+Z: they come back, and are
      picked out in the tab.
      2026-12-05 (automated, test desktop): two files to a stand-in stick and back,
      both selected.
- [x] Delete to the trash, then Ctrl+Z; delete for good (Shift+Delete), and
      the Edit menu says Can't Undo Delete.
      2026-12-05 (automated, test desktop): as described. The question for one file
      said "They won't go to the trash"; it now says "It".
- [x] Edit → Operations Log after a while of normal use: what's listed
      matches what you did, and still shows after restarting.
      2026-12-05 (automated, test desktop): six operations, undone ones marked, the
      same after a restart. The row says only "Copy" or "Delete"; which
      files is under its arrow (IDEA-33 would put it in the row).

### COPY-10: when copying goes wrong (v0.9.0)

- [x] Copy a big folder to a USB stick and pull the stick out part way:
      the question comes up; plug it back in and Try Again.
      2026-12-05 (automated, test desktop): a stand-in stick pulled out part way
      (forced unmount): the question came up; plugged back in, Try Again
      finished and every file matched. But the half-written file was left
      under a temporary name (f014.bin.cZlqUO): COPY-24.
- [x] Copy onto a nearly full drive: when it fills, free some room and Try
      Again; or Skip All, and Copy the List at the end.
      2026-12-05 (automated, test desktop): both ways work, and the list pasted
      right. The reason said "Unknown error"; it now says "the drive is
      full" (with a test). Escape doesn't close that question, as it has no
      Cancel button.
- [x] With Skip Files Already There on, copy a folder to the other side
      twice: the second time only takes a moment and asks nothing.
      2026-12-05 (automated, test desktop): 100 files to a stick, then again: the
      second asked nothing and changed nothing.

### COLL-01, COLL-02, COPY-16, FIND-04: collections (v0.9.0)

- [x] Select some photos from two folders → right-click → Add to Collection
      → New Collection…; Go → Collections opens it, and it's in the folder
      tree under Collections.
      2026-12-05 (automated, test desktop): from the Edit menu (the same
      submenu): photos from two folders in "Holiday", opened from Go →
      Collections and listed under Collections in the tree.
- [x] In the collection: double-click opens the photo, F5 to the other side
      copies the real photo (not a link), Delete takes it out of the
      collection and the photo is still in its folder.
      2026-12-05 (automated, test desktop): F5 copied the real photo (a file, not
      a link); Delete took it out and the photo stayed. Opening wasn't
      seen (the test desktop can't open single files).
      2026-12-05 (automated, test desktop): a double-click opened it,
      but by the collection's link
      (~/.local/share/cargohatch/collections/Holiday/photo1.jpg), so an
      editor that saves by replacing the file would have changed a copy
      in the collection, not the photo. Fixed: it opens the photo
      itself, with Open With too (with a test).
- [x] Drag files from another folder onto the collection's tab: they're
      added, not copied (the folder's size in the data folder stays tiny).
      2026-12-05 (automated, test desktop): a photo dragged onto the Holiday tab
      was added as a link; the collections folder takes no space.
- [x] Find something, then Results → Show in a Tab; search again and Show
      in a Tab: the same tab, with the new results.
      2026-12-05 (automated, test desktop): the same "Find Results" tab, with the
      new results. Same-named files from two folders show as "a.jpg" and
      "a (2).jpg".
- [x] Drag a member of a collection into another program (an email or an
      image editor): it gets the real file.
      2026-12-05 (automated, test desktop): dropped on a stand-in
      program, it received ~/Pictures/share/photo1.jpg, the
      photo itself.
- [x] A short message (copying names, say) no longer overlaps the item
      count in the status bar.
      2026-12-05 (automated, test desktop): "Copied: a.jpg" takes the count's place
      while it shows.

### FIND-09, SEL-05: synchronising folders (v0.9.0)

- [x] Copy a project folder to a USB stick, change a few files on each
      side, then Edit → Synchronise Folders… Both ways: Compare lists just
      those, and after Synchronise both sides match (Compare again says
      they're in line).
      2026-12-05 (automated, test desktop): a project on a stand-in stick with
      changes on both sides: Compare listed just those four, Synchronise
      made both sides match (diff -r), and Compare then said they're in
      line. A file changed within two seconds of its copy counts as "from
      the same time" (FAT keeps two-second times), a fair conflict.
- [x] Left to right with Trash what the other side hasn't: the extras on
      the stick go to its trash (and can be put back), nothing else does.
      2026-12-05 (automated, test desktop): the stick's extra went to its own
      .Trash-1000, nothing else changed.
- [x] A memory card from a camera with Dates an hour apart are the same,
      in summer: unchanged photos don't show up as different.
      2026-12-05 (automated, test desktop): photos whose times differ by
      exactly an hour: three to copy without it, in line with it.
- [x] Edit → Select → Not on the Other Side, then F5: just the missing
      files are copied.
      2026-12-05 (automated, test desktop): the two missing files were selected
      and copied; the rest untouched.

### FIND-07, FIND-08: duplicates (v0.9.0)

- [x] Edit → Find Duplicates… on your Pictures or Downloads folder: the
      groups really are copies (open two from a group to compare), and a
      big folder is done in a reasonable time. Run it again: quicker.
      2026-12-05 (automated, test desktop): two groups, each really copies (cmp),
      the unique file left out. Too small to time a second run.
- [x] Mark → All but the Newest, then Delete → Move Marked to Trash: the
      kept copies are still there, the others are in the trash and can be
      put back from Go → Trash….
      2026-12-05 (automated, test desktop): the newest of each stayed, the rest
      went to the trash, and one came back from Go → Trash….
- [x] Right-click a copy → Keep the Copies in its folder, with two sides
      showing an original folder and a backup.
      2026-12-05 (automated, test desktop): on a copy in backup: every copy outside
      backup marked, the backups not.

### FIND-05: quick searches from the index (v0.9.0)

- [x] Find a word across your whole home folder twice, with and without
      Quick (from the index): the same files, the quick one sooner.
      2026-12-05 (automated, test desktop): "plan" in a test home of
      about 300 files (a copy of this repository plus a few made-up plan
      files): the same 5 both ways, matching find, each in 0.1 s; the
      index's speed showed on / instead (0.4 s against 0.7 s, above).
      Your real home, being far bigger, is where Quick should pull
      ahead.
- [x] Look in `/` with Quick ticked: done in a second or so, and nothing
      from network drives with This drive only ticked.
      2026-12-05 (automated, test desktop): with a private plocate index
      of the whole test computer, made while a Samba share was
      connected: looking for "license" in / with Quick and This drive
      only took 0.4 s, without Quick 0.7 s; both found the same 7,645,
      the same as find -xdev (leaving out hidden items, as the panel
      does), and nothing from the share.
- [x] A file made today isn't found with Quick until the index is brought
      up to date (`sudo updatedb`), and is found without it.
      2026-12-05 (automated, test desktop): plan-newer.txt made after
      the index: not found with Quick, found without it; found with
      Quick once the index was made again.

### FIND-10, SEL-10: empty folders (v0.9.0)

- [x] Find in a project folder with **Empty folders** and then **Folders
      with no data**: each one listed really is empty (check one with
      Ctrl+H on), and a folder holding only a `.gitkeep` isn't in the first.
      2026-12-05 (automated, test desktop): Empty folders: e1, e2, nested/inner;
      with no data, also keep (only .gitkeep) and nested. All really so.
- [x] Edit → Select → Empty Folders in a folder with a few empty ones, then
      Delete: only those go.
      2026-12-05 (automated, test desktop): e1 and e2 selected and trashed; the
      rest stayed.

### LST-11, FIND-01, FIND-03, FIND-06: finding files (v0.9.0)

- [x] Ctrl+Shift+F in your home folder, look for a word you know is in some
      file names: results appear while it searches, and Stop stops it.
      2026-12-05 (automated, test desktop): names with "plan" found in a made-up
      home; too small to watch results arrive or to press Stop.
      2026-12-05 (automated, test desktop): a search of all of / without
      This drive only: results arrived in steps (720, 3,453, 5,261 …)
      with the folder shown, and Stop stopped it ("Stopped: 7,928
      found."). Fixed on the way: it went through /proc and /sys (now
      passed by); the status line showed folders so long the count was
      pushed out of sight (now shortened in the middle); and typing the
      start of an earlier name filled in the rest, so Enter looked for
      that instead (now offered in a list; also in Select Matching and
      Copy Names As). With tests.
- [x] Look for some text inside your documents (Containing), with and
      without Whole Words Only: the files listed really have it.
      2026-12-05 (automated, test desktop): "budget": the same three files as grep;
      with Whole Words Only, the same two as grep -w.
- [x] Tick Inside archives and look for a file you know is in a zip in
      Downloads; double-click it to open it.
      2026-12-05 (automated, test desktop): found secret-plan.txt in
      Downloads/bundle.zip; double-clicking took its copy out to open (the
      test desktop can't open single files, so the opening itself wasn't
      seen).
- [x] Search your home folder with This drive only ticked: no network
      drives or phones are gone into (it should stay quick).
      2026-12-05 (automated, test desktop): the repository, on another drive inside
      the home folder, was left out with it ticked and searched without.
- [x] Drag a few results into a folder on the other side, and into another
      program (an email, say).
      2026-12-05 (automated, test desktop): a result dragged onto the other side was
      copied there; into another program not tried.
      2026-12-05 (automated, test desktop): two results dropped on a
      stand-in program arrived as both photos' real paths.
- [x] Ctrl+Enter on a result shows it in its folder; Delete on a result
      moves it to the trash and takes it off the list, while the files in
      the tab stay as they were.
      2026-12-05 (automated, test desktop): Ctrl+Enter showed plan-b.txt picked out
      in its folder; Delete sent plan-a.txt to the trash and off the list,
      and the tabs stayed as they were.
- [x] Save a search, close CargoHatch, open it again and pick the saved
      search; resize the panel and check its height comes back.
      2026-12-05 (automated, test desktop): the saved search came back and filled
      in. The panel's height didn't: one taller than half the window came
      back short. Fixed (with a test); a 573-pixel panel came back at 573.

### FAV-02, FAV-03, FAV-04: recent and frequent folders (v0.8.0)

- [X] Work for a while, then open Go → Recent Folders: the folders you
      stayed in are there, newest first, without the ones you only clicked
      through on the way.
- [X] After a few days, Favourites → Frequent Folders suggests the folders
      you use most; Never Suggest This Folder takes one off.
- [X] Preferences → Favourites and history → Clear Folders Visited empties
      both menus; with Remember the folders you visit off, nothing new
      appears.

### CFG-03, LST-36, LST-37: starting and ending (v0.8.0)

- [x] Preferences → Desktop → Start CargoHatch when you log in, then log
      out and in: CargoHatch opens. Untick it and it doesn't next time.
      2026-12-05 (automated, test desktop): ticking wrote
      ~/.config/autostart/cargohatch.desktop (Exec=cargohatch), unticking
      removed it. Logging in and out is yours.
      2026-12-05 (automated): the entry fed to systemd's own autostart
      generator (as your session does at login) makes
      app-cargohatch@autostart.service running /usr/bin/cargohatch, in
      xdg-desktop-autostart.target, which uwsm starts after the desktop
      is up on yours. Only the real log-in is left.
      2026-12-07 (by hand): passed.
- [x] Choose **Every window open when it last ended**, open two windows,
      then log out (or reboot) without quitting CargoHatch: both come back
      at the next start, in their folders.
      2026-12-05 (automated, test desktop): two windows, then SIGTERM (what logging
      out sends): both came back in their folders.
- [x] Close a window, quit, start again: Window → Recently Closed Windows
      still lists it.
      2026-12-05 (automated, test desktop): "Pictures (6 tabs)" was listed.

### CFG-07: shared settings (v0.8.0)

- [x] Run `cargohatch --config ~/cargohatch-test.ini` while your usual
      CargoHatch is open: a second, separate CargoHatch starts, with
      starting settings. Change one in it, and the file appears. Quit it and
      delete the file afterwards.
      2026-12-05 (automated, test desktop): a second, separate window with starting
      settings; no file until Show Hidden Files was turned on, then the file
      appeared. Quit and deleted.
- [x] With CargoHatch open, change a setting by hand in
      `~/.config/cargohatch/cargohatch.ini` (say `parentItem=true` under
      `[list]`) and save: the open windows follow within a second.
      2026-12-05 (automated, test desktop): parentItem=false and back, by hand: the
      .. item went and came back within a second and a half.

### CFG-13: single click and hover details (v0.8.0)

- [x] Preferences → Mouse and keyboard → A single click opens items: one
      click on a folder goes into it, on a file opens it. A double-click out
      of habit goes into a folder and stops there. Ctrl-click and
      Shift-click select. Dragging still drags rather than opening.
      2026-12-05 (automated, test desktop): with the pointer: one click went into a
      folder; a double-click went in and stopped (not into the folder now
      under the pointer); Ctrl- and Shift-clicks only selected; a drag moved
      a file into a folder. Opening a file with one click couldn't be
      checked: opening single files doesn't work in the test desktop (its
      portal). Worth one click on a file on yours.
      2026-12-05 (automated, test desktop): one click on photo3.jpg
      opened it (in a stand-in app the test desktop sets as the default
      for pictures); a Ctrl-click only selected.
- [x] Show details when hovering over a name: rest the pointer on a file
      and a tip shows its type, size and date.
      2026-12-05 (automated, test desktop): no tooltip showed, but no tooltips
      show at all in the test desktop, so this needs your screen.
      2026-12-05 (automated, test desktop): with the setting on, the
      list gives photo1.jpg the tip "Type: JPEG image, Size: 137.4 kB,
      Modified: …" (read through the test control); whether it shows
      when the pointer rests is still yours to check.
      2026-12-05 (automated, test desktop): resting the real pointer on
      photo2.jpg showed a tip: "photo2.jpg / Type: JPEG image / Size:
      137.0 kB / Modified: …"; with the setting off, none. (Tooltips do
      show in the test desktop: the earlier checks looked before the 0.7
      s delay was up.)

### TAB-22: tab colour rules (v0.8.0)

- [x] Preferences → Tabs → Tab Colour Rules…: the rules made from tabs' Colour
      menus are listed; add one for a folder you have a tab open in, OK, and
      the tab takes the colour. Move it below a broader rule (say `~/*`) and
      the broader one wins.
      2026-12-05 (automated, test desktop): the rule made from a tab's Colour menu
      was listed; a red rule for ~/Documents/sc at the top coloured its tab;
      a broader blue rule moved above it won.

### CFG-01: the preferences window (v0.8.0)

- [x] Ctrl+, opens Preferences as a floating window beside the CargoHatch
      window; it fits on screen at your scale, and the pages scroll where
      they're long (Folder tree, File lists).
      2026-12-05 (automated, test desktop): floating over the window on a
      1920×1080 sway screen, and Folder tree and File lists scroll. Worth a
      look on your screen and scale under Hyprland.
- [x] With it open, tick a setting in the Settings menu (say Show .. at the
      Top of the List), then click back into Preferences: it's ticked there.
      2026-12-05 (automated, test desktop): Add Up Folder Sizes Automatically
      from the Settings menu showed ticked in Preferences (Show .. is no
      longer in that menu).
- [x] Change the tab position and the folder tree's style in Preferences:
      every open window follows at once.
      2026-12-05 (automated, test desktop): with two windows open, tabs at the
      bottom and "Boxes and lines" reached both at once.
- [x] Type `trash` in the search field: only Deleting and Folder tree stay,
      showing only the trash settings. Clear it and everything is back.
      2026-12-05 (automated, test desktop): as described; clearing it brought all
      twelve pages back.
- [x] Image Converters…, Tab Sizes… and Edit Favourites… open over the
      Preferences window, not behind it.
      2026-12-05 (automated, test desktop): each opened floating, with the focus,
      above Preferences.

### COPY-23: the folder chooser over its window (v0.8.0)

- [x] Shift+F5 → Browse: the chooser opens over the Copy To window, on the
      same workspace, and stays above it. Try it with the CargoHatch window
      tiled and floating.
      2026-12-06 (by hand, 0.9.10): the chooser opened over the Copy To
      window and stayed above it, with CargoHatch tiled and floating.

### SEL-15, SORT-06: selection and new items (v0.8.0)

- [x] With Select Items Copied or Moved Into a Folder on, copy a few files
      with F5 and drag some in from Nautilus: they're selected on arrival.
      2026-12-05 (automated, test desktop): two files copied with F5 arrived selected;
      dragging in from Nautilus wasn't tried.
      2026-12-05 (automated, test desktop): a folder and two files
      dragged in from flea (Nautilus is gone) arrived selected.
- [x] With Put New Items at the End on, download a file into an open
      Downloads folder: it appears at the bottom, not in its place, until
      you click a column heading.
      2026-12-05 (automated, test desktop): a new file landed at the bottom, and a
      click on the Name heading put it in its place.

### FAV-06: dragging to the favourites bar (v0.8.0)

- [x] Drag a folder from the list, and one from Nautilus, onto the bar: the
      line shows where it'll go, and it lands there.
      2026-12-05 (automated, test desktop): Music dragged from the list:
      a line showed between Documents and Pictures and it landed there.
      Nautilus is gone from this system; a folder dragged from flea (now
      the desktop's file manager) landed at the end of the bar.
- [x] Drag a button along the bar: it moves, and a click without moving
      still opens it.
      2026-12-05 (automated, test desktop): Pictures dragged from third
      place to first, and kept there after saving; a plain click on
      Documents opened it.

### TREE-10: changing folders from the tree (v0.8.0)

- [x] F2 on a folder in the tree, while a tab is inside it: the tab follows
      the new name, and Ctrl+Z puts the name back.
      2026-12-05 (automated, test desktop): the tab followed sc → sc2, but
      Ctrl+Z put the folder's name back and left the tab on sc2, which was
      gone. Fixed: undo and redo take the tabs along (with a test).
- [x] Delete on a folder in the tree: it goes to the trash, and the list's
      selection is untouched.
      2026-12-05 (automated, test desktop): beta went to the trash; the files
      selected in the list stayed. (Moving the tree's cursor takes the tab
      along, so the list then shows beta.)

### REN-12: rename with a slow click (v0.8.0)

- [x] Turn on Rename by Clicking a Selected Name. Click a file, wait, click
      its name: renaming starts. A quick double-click still opens it, and
      clicking to focus the window doesn't start a rename.
      2026-12-05 (automated, test desktop): with the pointer: a slow second click
      started renaming (name part selected); a double-click on a selected
      folder opened it; a click that only brought the window back into
      focus didn't rename.

### NAV-10: folders that can't be read (v0.8.0)

- [x] Open /root: the panel says you don't have permission, Go Up works.
      2026-12-05 (automated): the panel said "You don't
      have permission to see what's in this folder." with Try Again and
      Go Up; Go Up went to /.
- [x] Browse a USB stick, pull it out without ejecting: the list says the
      folder isn't there any more (or the tab closes, as before).
      2026-12-05 (automated, test desktop): a stand-in stick pulled out
      while shown: the tab closed, with no word why. Fixed: the status
      bar says "YANKME was removed, so the tabs showing it were closed."
      (not after an eject from here; with tests).
- [x] A network share that drops while shown: the panel, then Try Again
      once it's back.
      2026-12-05 (automated, test desktop): Samba stopped while its share was
      shown: opening a folder said "…/sub2 does not exist." in the status
      bar. Fixed: the panel says it can't be reached, and Try Again worked
      once Samba was back (with a test).

### NAV-09: the .. item (v0.8.0)

- [x] Turn on Show .. at the Top of the List, and in Details, List and
      the icon modes: it's first, double-clicking goes up, and Ctrl+A,
      Ctrl+C, Delete and F2 never include it.
      2026-12-05 (automated, test desktop): first in Details, List, both icon
      modes and Tiles; Ctrl+A never took it; on it, Ctrl+C left the
      clipboard alone, Delete and F2 did nothing; double-clicking went up.

### NAV-16: one CargoHatch, and opening folders from other programs (v0.8.0)

- [x] With CargoHatch open, start it again from the launcher and from a
      terminal (`cargohatch ~/Music`): a new window opens straight away in
      the running one, and the terminal command returns at once.
      2026-12-05 (automated, test desktop): `cargohatch ~/Music` returned in 0.1 s and a
      Music window opened in the running copy; only one copy ran. (The
      launcher wasn't tried.)
- [x] Preferences → Desktop → Open Folders from Other Programs Here, then in Chromium's
      downloads page click Show in folder: CargoHatch opens there with the
      file picked out. (If Nautilus answers instead, note it.)
      2026-12-05 (automated, test desktop): the same request a browser sends
      (FileManager1.ShowItems) opened Documents with the file picked out.
- [x] Quit CargoHatch and click Show in folder again: what happens (the
      browser may open its own way, or start CargoHatch).
      2026-12-05 (automated, test desktop): Nautilus answers, as its service file
      claims the name; NAV-22 would let CargoHatch start itself instead.
- [x] `xdg-open ~/Documents` opens it in CargoHatch.
      2026-12-05 (automated, test desktop): after the button above, `xdg-mime` said
      cargohatch.desktop, and xdg-open opened Documents in CargoHatch.

### NAV-13, NAV-14: links and the mouse (v0.8.0)

- [x] With a mouse that has side buttons: back and forward over the folder
      tree, the location bar and the viewer pane, not just the list.
      2026-12-05 (automated, test desktop): the stand-in pointer's side buttons
      went back over the tree, the location bar and the viewer pane, and
      forward over the list. A real mouse is still worth a try.
- [x] Turn on Shift+Mouse Wheel Goes Back and Forward, and try it with a
      wheel and with a touchpad: one notch is one step, and it isn't jumpy.
      2026-12-05 (automated, test desktop): one notch, one step, both ways (sent
      from inside the program); how a touchpad feels is yours to judge.
      2026-12-06 (by hand, 0.9.10): with a mouse wheel and with a touchpad,
      one notch was one step and it wasn't jumpy.
- [x] Ctrl+Shift+G on a link in ~/.config or /usr/lib (lots of links there).
      2026-12-05 (automated, test desktop): /usr/lib/terminfo went to /usr/share
      with terminfo picked out.

### DEL-05, DEL-06: the trash (v0.8.0)

- [x] Go → Trash…: it lists what Nautilus (or `gio trash --list`) shows,
      with the right folders and dates.
      2026-12-05 (automated, test desktop): the same five items as gio, from
      home and two sticks, with folders and dates; a folder's size is
      blank.
- [x] Delete a file and a folder in CargoHatch, Restore them from the Trash
      window: they come back where they were, and the desktop's own trash no
      longer lists them.
      2026-12-05 (automated, test desktop): a file and a folder came back, and gio
      no longer listed them.
- [x] Trash a file on a USB stick, open the Trash window: it's there, from
      the stick; Restore puts it back on the stick.
      2026-12-05 (automated, test desktop): on a stand-in stick, in its .Trash-1000;
      listed and restored.
- [x] Empty Trash with a few GB in it: the window says it's emptying and
      stays responsive; `du -sh ~/.local/share/Trash` is small afterwards.
      2026-12-05 (automated, test desktop): not tried: the test desktop sees your real
      drives, and Empty Trash would empty the trash on your 128 GB stick
      too.
      2026-12-05 (automated, test desktop): your drives hidden from the
      test desktop first. 30,000 small files and 3 GB in the trash, plus
      one on a stand-in stick: "Delete all 9 items in the trash for
      good?", then "Emptying the trash…" and "The trash is empty." in
      0.3 s (a RAM disk, so too quick to watch); the window answered
      within 19 ms throughout, and every trash was empty afterwards, the
      stick's too.

### COPY-11: making links (v0.8.0)

- [x] Make relative links from a folder on a USB stick to another folder on
      it, eject, plug it in elsewhere (or under another mount point): the
      links still open.
      2026-12-05 (automated, test desktop): relative links on an ext4 stand-in stick
      (FAT can't hold links) still opened after it came back as MOVED.
- [x] Hard links across two drives: the error says why clearly.
      2026-12-05 (automated, test desktop): "one.txt is on another drive, so it can't
      have a hard link here."

### FCMD-19, FCMD-22: Open With, and several files in one window (v0.8.0)

- [x] Select ten photos and press Enter: they open in one image viewer
      window (imv), not ten.
      2026-12-05 (automated, test desktop): ten JPEGs, Ctrl+A, Enter: one imv with
      all ten.
- [x] Right-click a PDF → Open With: the applications match what other
      file managers offer, the default first, with icons. Pick another and
      it opens there.
      2026-12-05 (automated, test desktop): the same eight programs as `gio mime
      application/pdf`, the default first, with icons. Evince and Papers are
      both "Document Viewer", told apart only by their icons. Since
      2026-12-05 they read "Document Viewer (Evince)" and "Document Viewer
      (Papers)".
- [x] Right-click a text file → Open With → Open With…: type "lib", pick
      LibreOffice Writer, tick Always open… and Open. It opens there, and
      `xdg-mime query default text/plain` now says LibreOffice Writer (set
      it back with `xdg-mime default nvim.desktop text/plain`).
      2026-12-05 (automated, test desktop): "lib" left the LibreOffice programs,
      Writer picked; with Always ticked, `xdg-mime` then said
      libreoffice-writer.desktop. Writer itself went to the LibreOffice
      already open on your desktop (through /tmp), which is why a message
      may have appeared there; the test desktop now has its own /tmp.
- [x] Open With Neovim on a text file: it opens in a terminal.
      2026-12-05 (automated, test desktop): in Alacritty.

### FCMD-02: new files (v0.8.0)

- [x] Shift+F7: a text file appears, picked out, with its name ready to
      type over; Enter keeps the name you typed, and the file opens in your
      editor.
      2026-12-05 (automated, test desktop): "New Text File" selected, typed over,
      Enter made notes.txt. It doesn't open in an editor afterwards, and
      the guide doesn't say it does: a question for you.
      2026-12-05 (automated, test desktop): after your yes to FCMD-02:
      named "shopping.txt" and Enter, it opened in the text program set
      as the default (a stand-in), not the web browser that xdg-open and
      GIO offer for an empty file; Escape left a new file unopened.
- [x] Put a LibreOffice document and a folder with a script in
      ~/Templates: they show under File → New File (the folder as a
      submenu) with the right icons, and the copy opens in LibreOffice.
      2026-12-05 (automated, test desktop): Letter.odt and Scripts/run.sh show
      under File → New File (Scripts as a submenu, with icons); choosing
      Letter made an exact copy, named as typed. It doesn't open afterwards
      (the same question).
      2026-12-05 (automated, test desktop): Letter (an .odt template)
      chosen from File → New File, Enter on its name: the copy opened in
      the program set for OpenDocument text.

### FCMD-09: checksums (v0.8.0)

- [x] Download an ISO (Arch's, say) and its SHA256SUMS or the checksum on
      its page. File → Checksums… on the ISO: the percentage moves, and
      pasting the checksum says it matches. Compare against
      `sha256sum` in a terminal.
      2026-12-05 (automated, test desktop): a 200 MB file: the same SHA-256 as
      sha256sum; pasting it said "Matches", one changed digit said it
      doesn't. (Too quick to watch the percentage.)
- [x] Copy with several files, paste into a text file, and run
      `sha256sum -c` on it in that folder: every file is OK.
      2026-12-05 (automated, test desktop): three files, Copy, pasted into
      sums.txt: sha256sum -c said OK for each.
- [x] Close the window half way through a big file: the drive goes quiet.
      2026-12-05 (automated, test desktop): Checksums on a 12 GB file,
      closed part way: reading stopped within 0.3 s (the program's read
      count didn't move over the next 2 s) and the file was let go.

### FCMD-03: changing access, group and dates (v0.8.0)

- [x] Properties on a script you wrote: tick Run for the owner, Apply, and
      run it from a terminal. Untick it again and it refuses to run.
      2026-12-05 (automated, test desktop): on, it ran; off, "Permission
      denied".
- [x] A folder of your own: untick Everyone else's Read and Open with
      Change everything inside the folders too, Apply, and check with
      `ls -lR` that the folders and files inside changed and the files that
      could run still can.
      2026-12-05 (automated, test desktop): ls -lR showed others' read gone on
      every file and folder, Open gone on the folders, and the script
      still ran.
- [X] Set the modified date on a photo, and check the list's Modified
      column and `stat` agree.
- [X] Properties on /etc: it shows words, no boxes.

### FCMD-10: folder sizes (v0.8.0)

- [X] In your home folder, Ctrl+Shift+S with nothing selected: each folder
      shows … then its size, the list stays usable meanwhile, and sorting by
      Size puts the biggest first (with Keep Folders in Name Order off).
- [X] Turn on Settings → Add Up Folder Sizes Automatically and move around
      a few folders, including a big one like ~/.cache: it keeps up, and
      going to another folder part way doesn't leave the drive busy.
- [X] Copy a big file into one of the added-up folders from the other side:
      its size goes up when the copy finishes.
- [x] On a network share with the automatic setting on: folders stay blank,
      and Ctrl+Shift+S still adds them up when asked.
      2026-12-05 (automated, test desktop): as described, on a local Samba share.

### FCMD-13: Properties (v0.8.0)

- [X] Alt+Enter on your home folder: the size grows as it adds up and
      settles on a total close to what `du -sh ~` says (a little different
      is fine: `du` counts blocks). The window doesn't hold up the list
      meanwhile, and closing it part way is instant.
- [X] With a USB stick or phone mounted somewhere inside a folder, Properties
      on that folder doesn't wait on it.
- [X] Properties on a file you can't change (in /etc), a link, and a file
      inside a zip: each reads sensibly, nothing is cut off, and long names
      and paths are shortened with … and shown whole when you hover.

### ARC-09: phones and cameras (v0.7.0)

The tests only see made-up `gio` output, so these matter most.

- [x] Plug in an Android phone and set it to **File transfer**: it shows in
      the folder tree with a phone icon. Click it: it mounts, and its
      folders (Internal shared storage, DCIM…) show in the tree and the
      file list.
      2026-12-07 (by hand): passed.
- [x] Copy a photo off it and a file onto it, and browse a big folder such
      as DCIM/Camera: note how long it takes.
      2026-12-07 (by hand): passed.
- [x] Right-click it → Eject Drive: it goes from the tree and can be
      unplugged. Unplug a phone without ejecting: the tree drops it, and
      tabs on it close.
      2026-12-07 (by hand): passed.
- [x] A camera (gphoto2), and an iPhone if you have one (with the
      `gvfs-afc` package; unlock it and trust the computer).
      2026-12-07 (by hand): passed.

### TREE-09: archives in the folder tree (v0.7.0)

- [x] Turn on Preferences → Folder tree → Archives, and open your
      Downloads folder in the tree: archives show with an archive icon,
      expand to their folders, and a click opens them in the file list.
      2026-12-05 (automated, test desktop): two zips under Downloads with archive
      icons; one expanded to docs and pics, and selecting it opened it.
- [x] With it off, go into a folder deep inside an archive: the tree shows
      the way there, and tidies it away when you leave.
      2026-12-05 (automated, test desktop): Downloads › project.zip › docs › sub
      showed, and went when I left.
- [x] Inside an archive, click › in the location bar: the folders in it
      are listed. With the setting on, › on Downloads lists its archives
      after the folders.
      2026-12-05 (automated, test desktop): › in the zip listed its folder; on
      Downloads, its folders and then the two zips.

### ARC-06, ARC-07: zip details and comments (v0.7.0)

- [x] In a zip you downloaded, turn on View → Columns → Packed Size, Ratio,
      CRC and Method: the numbers look sensible (pictures barely shrink,
      text a lot) and match what 7-Zip's `7z l -slt` says.
      2026-12-05 (automated, test desktop): packed size, CRC and method the same
      as 7z l -slt; the ratio is packed ÷ size.
- [x] Add a comment with Zip Comment…, then open the zip in another
      program (`unzip -z`, 7-Zip, or Windows Explorer's zip properties): the
      comment shows there, and the zip still opens.
      2026-12-05 (automated, test desktop): unzip -z and 7-Zip showed it and the zip
      tested OK. But renaming inside the zip afterwards dropped the comment;
      fixed (it's kept now, with a test).

### ARC-15: editing a file inside an archive (v0.7.0)

- [x] Double-click a text file inside a zip, change it in your editor
      (Neovim, and a graphical one) and save: the status bar says it was
      saved back into the zip, and the zip has the new text.
      2026-12-05 (automated, test desktop): the private copy saved in place:
      "renamed.txt was saved back into project.zip." and the zip had the
      new text. (Editors themselves couldn't be started from the test
      desktop, so try Neovim and a graphical one.)
      2026-12-05 (automated, test desktop): Neovim (in foot, set as the
      default for text inside the test desktop): opened from the zip by
      a double-click, a line added, :w, and the zip had it. A graphical
      text editor is still yours to try.
- [x] Save twice more, quickly: the zip ends with the last version.
      2026-12-05 (automated, test desktop): two saves 0.3 s apart: the zip had the
      second; a save by writing beside and renaming went back too, and the
      zip tested clean.
- [x] Do the same with a picture in an image editor, and a document in
      LibreOffice, which save in their own ways.
      2026-12-05 (automated, test desktop): LibreOffice Writer opened
      letter.odt from the zip; a line typed and Ctrl+S: the zip had the
      new text, tested clean, and LibreOffice's lock file stayed out of
      it. GIMP 3.2.8 aborts at start inside the test desktop (GTK's
      image loader can't start its sandbox there; LibreOffice was run
      with its Qt front end for the same reason), so a save made the way
      GIMP saves (gio save, writing beside and renaming) stood in: the
      zip had the new picture. GIMP itself is worth one try on yours.
- [x] Close the CargoHatch window while the editor is still open, save,
      and check the zip.
      2026-12-05 (automated, test desktop): with only that window, closing it quit
      CargoHatch, and a save after that never reached the zip, without a
      word: ARC-18 asks what should happen.
      2026-12-05: now, closing that last window asks first (ARC-18, see
      above).
      2026-12-06 (by hand, 0.9.10): closed the window with the editor open,
      saved: the zip had the change.

### ARC-16, ARC-17: folders, duplicates and moving out (v0.7.0)

- [X] Inside a zip: F7 makes a folder (try `a/b` and `{one,two}` with
      several at once), Ctrl+D duplicates a file and a folder.
- [X] Inside a zip: Ctrl+X a file, go to a folder and Ctrl+V. It's moved
      out, and gone from the zip. Then cut one and paste it into the
      desktop's file manager instead: it stays in the zip.
- [X] F6 from inside a zip to the other side, with a name already taken
      there and **Skip** chosen: nothing leaves the zip.

### ARC-14, COPY-17: sets of parts, Send by Email (v0.7.0)

- [x] Open the first part of a set someone else made (a `.7z.001` or
      `.zip.001`, or a split rar if you have one), browse it and extract it.
      2026-12-05 (automated, test desktop): a 7z in four parts made by 7-Zip:
      opened from .001, and the extracted 3 MB file matched byte for byte.
- [X] Right-click two files → **Send by Email**: Thunderbird opens a new
      message with both attached.

### ARC-03: changing archives (v0.7.0)

- [x] Drag a few files from the desktop's file manager into a zip open in
      CargoHatch, then paste some in with Ctrl+V: they're added, and the
      list shows them.
      2026-12-05 (automated, test desktop): from flea, nothing could be
      dropped into an open zip at all: the drop check wanted a real
      folder. Fixed (with a test): a folder and two files went in,
      showed and arrived selected; a file pasted with Ctrl+V went in
      too, and the zip tested clean. Archives that can't be changed
      still refuse. The status bar no longer calls every archive read
      only, only those that are. Also fixed: a drag that started over
      somewhere nothing can go could reuse the last drag's "yes".
- [x] Rename a file and a folder inside a zip with F2, and delete one. Open
      the zip afterwards in another program (the archive manager, 7-Zip, or
      Windows Explorer): everything else is still there and opens.
      2026-12-05 (automated, test desktop): 7-Zip listed the new names and not the
      deleted folder; unzip -t found no errors and the contents were right.
- [x] Add a file to a large archive (a few hundred MB) on a USB stick, and
      pull the stick out part way (or cancel): the archive is still the
      old one, whole, when the stick goes back in.
      2026-12-05 (automated, test desktop): a 400 MB zip on a stand-in
      stick (exFAT). Stop part way: the zip was the old one (same
      SHA-256), and the temporary copy beside it was removed. Stick
      pulled out part way: when it went back in the zip was the old one,
      whole (unzip -t), but a full-size temporary copy (big.zip.XXXXXX)
      was left beside it, as there was nothing to remove it from. The
      message said "No such file or directory"; it now says the drive or
      folder it was going to isn't there any more (with a test).
- [x] Add a file to a password-protected zip you have: it asks for the
      password, and the archive still asks for it in other programs.
      2026-12-05 (automated, test desktop): asked on the way in; the file added was
      encrypted like the rest (7-Zip refuses it with a wrong password). It
      didn't ask again for the add, as the password was held from browsing.
- [X] Try a rar or ISO: changing it says it can only be read.

### ARC-12: parts and protected 7z (v0.7.0)

- [X] Make a 7z of a folder of a few GB, split into 700 MB parts, with a
      password and **Hide the names too**. The progress window moves along
      as 7-Zip works, and Pause really pauses (the drive goes quiet).
- [x] Open the first part, `*.7z.001`, in 7-Zip or the desktop's archive
      manager: it asks for the password before showing any names, and
      extracts the whole set.
      2026-12-05 (automated, test desktop): 7-Zip asked for the password before
      showing any names, and with it the whole set tested OK.
- [x] Make a zip in parts and put it together on another computer (Windows
      Explorer can't open split zips; 7-Zip can).
      2026-12-05 (automated, test desktop): 4 parts, put back together by 7-Zip
      here (not another computer), intact.
- [x] Cancel half way through a big set: no parts and no hidden
      `.cargohatch-…` folder are left behind.
      2026-12-05 (automated, test desktop): a 200 MB 7z at Ultra in 20 MB parts,
      stopped at 64% from the jobs bar: no parts, no .cargohatch- folder,
      and 7-Zip gone.

### ARC-05, ARC-13: the Archive menu and Extract To… (v0.7.0)

- [X] Right-click a few files → **Archive → Add to "*name*.zip"**: the zip
      appears straight away, without a window, and is picked out.
- [X] Right-click some files → **Archive → Archive and Email**: Thunderbird
      opens a new message with the zip attached. Send it to yourself and
      open the attachment.
- [X] Right-click a downloaded archive → **Archive → Extract To…**: the
      folder window comes up, a new folder typed into it is made, and the
      files land there.
- [X] Look at the Archive submenu on a plain file, on an archive, and inside
      an archive: the right commands show, and nothing is cut off.

### ARC-02: making archives (v0.7.0)

- [X] **File → Create Archive…** on a few files and a folder: the window
      opens at its own small size (not stretched by the floating-window
      rule), the name is selected ready to type over, and the new archive is
      picked out in the list when it's done.
- [X] Make a zip with a password, then open it in another program (7-Zip,
      the archive manager, or a Windows PC). It asks for the password and
      the files come out right. The names show without the password; the
      contents don't.
- [X] Archive a big folder (a few GB) as tar.xz onto a USB stick. The
      progress window moves steadily, then says "*name*: finishing" for a
      while at the end, and the archive is there afterwards.
- [X] Do it again and press **Cancel** half way: no archive and no stray
      temporary file is left on the stick.
- [X] Try 7z at Normal on a large folder and judge whether the time is
      bearable (it compresses on one core, unlike xz and zstd).

### ARC-01, ARC-04, ARC-10, ARC-11: archives (v0.6.0)

- [X] Open real archives you have, from downloads or backups: zip, rar, 7z,
      tar.gz and an ISO. Go in and out, sort, and preview pictures and text
      inside with the viewer pane and Space.
- [X] Double-click a PDF or picture inside a zip: it opens in its usual
      application, and that application can't save over it (read-only).
- [X] Drag a file out of an archive into another program (a browser upload
      field, a chat app, the desktop's file manager) and check it arrives.
      Copy a file inside an archive with Ctrl+C and paste it in another file
      manager.
- [x] A password-protected zip from a real source: the password is asked on
      the way in, a wrong one asks again, and extracting doesn't ask twice.
      The same for an encrypted 7z or rar, with the `7zip` package installed.
      2026-12-05 (automated, test desktop): a zip and a 7z with hidden names made
      by 7-Zip (not from a real source): asked on the way in, a wrong one
      asked again, and copying or extracting out didn't ask twice.
- [X] **File → Extract → To a New Folder** on a big archive onto a USB stick:
      pause, resume and finish; then once more with Cancel.

### NAV-15, NAV-19: ejecting drives (v0.5.0)

- [X] Eject a USB stick (right-click it in the folder tree → **Eject
      Drive**, or **Go → Eject This Drive**): it says the stick can be
      removed, and tabs showing it close.
      2026-12-02: It did eject the stick and did close the tab but never saw a message that the stick can be removed.
- [X] Before ejecting, leave a file from the stick open with unsaved changes
      in Neovim, and another in LibreOffice: CargoHatch lists both and offers
      **Eject Anyway** or **Cancel**.
      2026-12-02: It ejected the stick but I received no message about either program being open or a choice on what to do.
- [X] Unplug a stick, or let a network share drop, while a tab shows it: the
      tab closes rather than hanging, and the window stays responsive.

### VWR-01, VWR-02, VWR-05, VWR-08: viewer, QuickShow and pictures (v0.3.0 to v0.5.0)

- [X] A video in the viewer pane shows its first picture, then plays with
      sound. Offscreen grabs can't see video, so this is only checked by hand.
- [X] A PDF shows its first page in the pane (with `poppler` installed).
- [x] RAW files from your own camera show in the pane, in QuickShow and in
      the image viewer.
      2026-12-05 (automated, test desktop): nine sample files from
      public RAW samples (Canon CR2 and CR3, Nikon NEF, Sony ARW,
      Fujifilm RAF, Olympus ORF, Panasonic RW2, Pentax and iPhone DNG)
      all showed in the viewer pane, QuickShow and the image viewer, the
      right way up, at the camera's size, stepping through in order.
      Your own camera is still worth a look.
      2026-12-07 (by hand): passed.
- [X] The image viewer (Shift+Space) full screen on your monitor: fit, zoom,
      next and previous, and back out with Esc.
- [x] Space for QuickShow and Space again to close it, quickly and many
      times over, with the keyboard staying in the file list.
      2026-12-05 (automated, test desktop): with the keyboard: one Space opened it,
      the next closed it; after ten quick presses it was closed and the
      keyboard still in the list (Down moved on).

### LST-29 and the theme: how it looks (v0.5.0)

- [X] Switch Omarchy's theme while CargoHatch is open: the accent (selection,
      progress bars) follows. Then **Preferences → Appearance → Theme** set to
      always dark and always light: both are readable, and dialogs match.
- [X] Look over the main windows on your real screen and scale: menus,
      the Keyboard Shortcuts window (F1), the guide (Shift+F1), the progress
      window, the name-taken window. Note anything clipped or cramped.

### Everyday work with other programs (v0.2.0 on)

- [X] Drag files between CargoHatch and the desktop's file manager both
      ways, and into a browser upload field.
- [X] Cut, copy and paste files between CargoHatch and Files, Dolphin or
      Thunar, both ways (CLIP-07): copies stay copies, and cut-and-paste
      moves.
- [X] **Copy To…** (Shift+F5) → Browse opens the desktop's folder chooser,
      and the folder chosen is used.
      2026-12-02: This works but the window that opens just says folder and the path and browse button.  Doesn't really have any indicator that this is a copy to function destination.
- [X] Shift+F4 opens your terminal in the folder you're in.
- [X] Opening files with Enter uses the same applications as the rest of the
      desktop.
- [X] Copy a few GB to a slow USB stick and to a network share: the speed
      graph and time left look sensible, pause holds, and the window stays
      responsive.
- [x] Move a file to the trash on a USB stick, then find it in the desktop's
      trash.
      2026-12-02: It did remove the file from the usb stick but it did not appear in the desktop trash
