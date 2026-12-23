# CargoHatch: notes for working on this repo

Building and testing are described in [README.md](README.md#build-and-test).

## Testing

### Before adding a keyboard shortcut or GUI test

- Search the existing keys for conflicts before assigning one: **Help →
  Keyboard Shortcuts** (built from the menus by `src/shortcutsdialog.cpp`,
  plus the few keys with no menu entry), and the keys typed straight into
  the file list (`FolderTab::quickKey` in `src/foldertab.cpp`). The
  `everyKeyDoesOneThing` test catches two menu commands sharing a key, but
  not a clash with a typed key such as `/`, `\` or `?`.
- GUI tests must not depend on installed fonts, on temporary folder names,
  or on reading buttons from a picture (OCR). Find widgets by object name
  (`#fileDetails`; see [docs/TEST-CONTROL.md](docs/TEST-CONTROL.md)) or
  check the program's state. CI runs in a bare container, with few fonts
  and other folders in `/`.
- Nothing a test does may make a sound or sleep or shut down the computer:
  the tests and the `--test-control` build put their own `Sounds::setPlayer`
  and `AfterJobs::setPower` in place (the test copy writes `sound: done` or
  `power: shut down` to its error output instead). `tools/make-sounds.py`
  remakes the job sounds in `src/sounds/`. Nor does one open a web
  browser: they set `GuideWindow::setUrlOpener` (the test copy writes
  `browser: URL`).

## File, folder and drive icons

Get them from `FileIcons` (`src/fileicons.h`), never straight from
`QIcon::fromTheme` or `QFileIconProvider`: under Omarchy's Qt theme those
give a 16-pixel picture enlarged. App icons still come from `fromTheme`.

The ones for retro files (LOOK-11) are in `src/fileicons`, written by
`tools/make-file-icons.py`: change the script, not the SVGs, and list a new
one in `src/resources.qrc`.

## The user guide

`docs/GUIDE.md` is the only guide. It's shown inside the program and, by
Open in Browser (CFG-25), on GitHub at the release tag. Write it in Markdown
that both show: no GitHub-only extras such as `> [!NOTE]` boxes, folding
`<details>` sections or diagrams. Every heading must give its own anchor (a
test checks), so links within it work in both places.
