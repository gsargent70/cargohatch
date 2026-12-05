# The test-control build

A separate build of CargoHatch that a script can drive: it lists what's on
screen, presses keys and clicks inside the program, runs menu commands and
saves pictures of its windows. It's for running the checks in
[HAND-TESTING.md](HAND-TESTING.md) without a person, without sending keys
or clicks to the desktop, and without touching anyone's real settings.

It is never in the package: only `bin/build --test-control` includes it
(qmake `CONFIG+=testcontrol`), into `build/tc/`, and even that copy only
listens when `CARGOHATCH_CONTROL` names a socket. Its windows say
"CargoHatch (test control)".

## Starting and stopping

```sh
bin/build --test-control
tools/testrun /tmp/ch-test ~/Pictures        # prints the PID
export CARGOHATCH_CONTROL=/tmp/ch-test/control.sock
tools/testctl windows
tools/testrun --stop /tmp/ch-test
```

`tools/testrun DIR` keeps everything the program writes in DIR: settings
(`DIR/cargohatch.ini`), and `config/`, `data/` (trash, collections),
`cache/` (thumbnails) and `state/` (history) as the XDG folders. It runs
with `--separate`, so it never hands over to a CargoHatch already running.
It runs offscreen unless `--wayland` comes first, so nothing appears on the
desktop; the offscreen screen is 1920×1080 unless `--screen 2560x1440@1.5`
(say) comes first. `--stop` stops only the copy whose environment names that folder's
socket.

## The client

```sh
tools/testctl COMMAND ARGS...      # one command
tools/testctl - < script           # one command per line; # starts a comment
tools/testctl --json ...           # the replies as they come, one JSON line each
```

It exits 1 if any command failed. Lists, menus and windows are printed
readably; everything else as JSON.

## Naming widgets

Commands that act on a widget take one of:

| Name | Means |
|---|---|
| `w55e8…` | an id from `windows`, `widgets` or `items` |
| `focus` | the widget with the keyboard focus (an open menu first) |
| `active`, `main`, `popup`, `modal` | the active window, the first main window, the open menu, the open dialog |
| `title=Words` | a window whose title contains Words |
| `#name`, `#name@1` | a widget by its object name; `@N` picks the Nth, counting from 0 |
| `.Class`, `.Class@2` | a widget of that class (or a subclass) |

Widgets are counted window by window (the active one first), then as a
person reads: top to bottom, then left to right. The main parts have names: `#fileDetails` and `#fileIcons`
(a side's list, `@1` for the right or lower side), `#location`, `#emptyNote`, `#folderTree`,
`#viewerPane`, `#utilityPanel`, `#findPanel`, `#jobsBar`, `#sides`.

## Commands

Every reply is one line of JSON with `"ok"`; failures say why in `"error"`.

| Command | Does |
|---|---|
| `ping` | answers |
| `windows` | the open windows, which is active, and the focus |
| `widgets [widget]` | every visible widget in it: class, id, place in the window, and its text, ticks, choices, tabs or value |
| `items [view] [max]` | a list's or tree's columns (with widths) and rows as shown: text, selected, current, tooltip, place |
| `actions [window\|popup]` | every menu command as `Menu/Submenu/Command`, with keys, greyed out and ticks |
| `trigger "View/Bigger Text" [window]` | runs a menu command; with a menu open, clicks its item instead (a submenu opens, for the next `trigger`) |
| `activate widget` | makes its window the active one |
| `key "Ctrl+=" [widget]` | presses keys (Qt's names; a comma between keys pressed in turn) |
| `type "text" [widget]` | types text |
| `settext widget "text"` | selects what's in a field and types over it |
| `choose combo "Choice"` | picks from a drop-down list as a person does |
| `click widget [x y] [right\|middle\|back\|forward] [double] [ctrl shift alt]` | clicks; x, y in a window go to the widget under them |
| `clickitem view "name" [right] [double] [ctrl shift]` | clicks the row named so, scrolled to first |
| `wheel widget notches [ctrl shift alt]` | turns the wheel; up is positive |
| `grab file.png [widget]` | saves a picture drawn by the program, so nothing else on the desktop is in it |
| `resize widget w h` | resizes its window |
| `close widget` | closes its window |
| `log [n]` | Qt's warnings and messages so far |
| `settle [ms]` | answers after a while (200 ms), once queued input has happened |
| `wait ms COMMAND…` | repeats a command every 50 ms until it succeeds, e.g. `wait 2000 widgets popup` |
| `quit` | ends the program at once; `trigger File/Quit` quits as a person does, saving the windows |

While a window waits for an answer (a question, a dialog), input aimed
at the windows behind it is refused, as it would be for a person; answer
it first.

Keys, typing, clicks and the wheel go to a window as if a person had
clicked into it first: it's made the active window (shortcuts only work
there), unless a menu is open.

Input (`trigger`, `key`, `type`, `settext`, `choose`, `click`,
`clickitem`, `wheel`, `close`, `quit`) is queued and answered at once, as
it may open a window that waits for an answer. Follow it with `settle` or
`wait` before looking. `wait` only helps when its command fails until the
change happens: while a menu is open, `wait … popup` succeeds at once, so
settle after opening a submenu.

## The test desktop, a stand-in stick and servers

For checks that need other programs, drives or servers (CFG-22):

```sh
tools/testservers start /tmp/ch-srv           # Samba and SFTP on localhost
tools/testdesk start /tmp/ch-desk --servers /tmp/ch-srv
tools/testdesk cargohatch /tmp/ch-desk        # the test build, inside
export CARGOHATCH_CONTROL=/tmp/ch-desk/control.sock
tools/testctl windows
tools/testdesk bg /tmp/ch-desk -- nautilus    # another program beside it
tools/testdesk shot /tmp/ch-desk /tmp/screen.png
tools/testdesk stop /tmp/ch-desk
tools/testservers stop /tmp/ch-srv
```

**`tools/testdesk`** runs a sway session with no screen (it needs the
`sway` package) in a namespace of its own:

- Its home folder is `DIR/home`, made up, so `~/.ssh`, the trash, recent
  files, settings and other programs' state are all stand-ins. The
  repository shows inside at its usual place, read-only.
- It has its own session bus. A stand-in notification service writes down
  each desktop notification (`tools/testdesk notifications DIR`), and gvfs
  runs there, with its FUSE folder, so shares open as paths.
- It has no real input devices, so it holds a virtual keyboard open (so
  windows get the keyboard) and a virtual pointer (`tools/testpointer`).
  `tools/testdesk keys DIR -- -M ctrl l -m ctrl` types as `wtype` does, and
  `tools/testdesk pointer DIR "movein CargoHatch 270 140" "click" "sleep 60"
  "click"` moves and clicks, here a double click at a place in the window
  as `testctl` gives it. Press, a few moves and release make a drag, so
  drag and drop between programs can be tried. Both only reach the
  programs inside. The pointer's commands, its "sleep"s included, carry
  on after `testdesk pointer` returns, so wait in the script before
  looking for what they cause: a tooltip needs 0.7 s of rest after the
  last move.
- Drives already plugged in are still listed, but show as empty and
  read-only inside, so nothing on them can change (Empty Trash also
  empties each drive's own trash). Stand-in sticks plugged in later
  (below) show as usual. `/mnt`, where network drives are often mounted
  on demand, shows as empty.
- Its own `/tmp`, holding only the folder it lives in, so programs inside
  don't find copies of themselves on the real desktop (LibreOffice does,
  through a socket in /tmp).
- Its desktop portal would ask which application opens a file, in a
  window it can't show, so `testdesk cargohatch` has the test build open
  files with `xdg-open` instead (`CARGOHATCH_OPENER`, only in the test
  build); on a real desktop they go through the portal.

**`tools/teststick`** makes a stand-in USB stick: a disk image attached
through udisks (no password needed). The desktop mounts it under
`/run/media` like a real stick, so it shows up in the real desktop too
while it's plugged in. `yank` pulls it out without ejecting.

```sh
tools/teststick make /tmp/stick.img 256M STICK   # vfat; or exfat, ext4
tools/teststick plug /tmp/stick.img              # prints /dev/loopN /run/media/…/STICK
tools/teststick yank /tmp/stick.img
tools/teststick unplug /tmp/stick.img
```

**`tools/testservers`** runs Samba (port 4450, share `share`, this user
with password `secret1`) and SFTP (port 2222, key login only) as this user,
on localhost only; port 4451 has nothing on it. `stop DIR smb` drops one
while it's in use.

## What it can't do

Input made inside the program isn't the desktop's: drag and drop with other
programs needs the test desktop. Omarchy's own windows (its folder
chooser), how Hyprland places windows, phones and cameras, and how things
feel on the real screen still need a person. Video frames aren't in grabs.

## Example

```sh
tools/testctl - <<'END'
wait 3000 clickitem #fileDetails "notes.txt" right
wait 2000 actions popup
trigger Archive
settle 300
grab /tmp/archive-menu.png popup
key Escape
key Escape
key Ctrl+=
settle
items #fileDetails 3
END
```
