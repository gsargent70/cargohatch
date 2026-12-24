// CFG-01: what the preferences window shows. Each row reads the shared
// options and changes them through setTabOptions, so a change reaches every
// window and is saved at once, as the Settings menu's choices are.

#include "mainwindow.h"
#include "settingsfile.h"

#include "applications.h"
#include "autostart.h"
#include "instance.h"
#include "filemodel.h"
#include "fileops.h"
#include "foldertab.h"
#include "copynames.h"
#include "filedrag.h"
#include "listermanager.h"
#include "preferencesdialog.h"
#include "thumbnails.h"
#include "savedsets.h"
#include "textsize.h"
#include "theme.h"

#include <QCheckBox>
#include <QFileInfo>
#include <QLocale>
#include <QMessageBox>
#include <QPointer>
#include <QSettings>

namespace {

// One preferences window for the whole program.
QPointer<PreferencesDialog> s_preferences;

// How long files are held over a tab or a folder before it opens.
PreferencesDialog::Items dragDelays() {
    PreferencesDialog::Items items;
    for (int ms : {0, 400, 700, 1500})
        items.append({ms == 0 ? MainWindow::tr("Never")
                              : MainWindow::tr("After %1 seconds").arg(QLocale().toString(ms / 1000.0, 'g', 2)),
                      ms});
    return items;
}

} // namespace

PreferencesDialog *MainWindow::preferences() const {
    return s_preferences;
}

void MainWindow::showPreferences(const QString &page) {
    if (!s_preferences)
        s_preferences = new PreferencesDialog([this](PreferencesDialog *d) { fillPreferences(d); }, this);
    if (!page.isEmpty())
        s_preferences->showPage(page);
    s_preferences->show();
    s_preferences->raise();
    s_preferences->activateWindow();
}

void MainWindow::refreshPreferences() {
    // The window that built it reads its own options, so it refreshes once
    // they're up to date here.
    if (s_preferences && s_preferences->parentWidget() == this)
        s_preferences->refresh();
}

void MainWindow::fillPreferences(PreferencesDialog *d) {
    auto change = [this](auto edit) {
        TabOptions options = m_options;
        edit(options);
        setTabOptions(options);
    };
    auto flag = [this, d, change](const QString &text, bool TabOptions::*field, const QString &tip = {}) {
        d->addCheck(
            text, [this, field] { return m_options.*field; },
            [change, field](bool on) { change([&](TabOptions &o) { o.*field = on; }); }, tip);
    };
    auto treeFlag = [this, d, change](const QString &text, bool TreeOptions::*field, const QString &tip = {}) {
        d->addCheck(
            text, [this, field] { return m_options.tree.*field; },
            [change, field](bool on) { change([&](TabOptions &o) { o.tree.*field = on; }); }, tip);
    };
    // A drop-down list for a text option.
    auto pick = [this, d, change](const QString &text, QString TabOptions::*field, PreferencesDialog::Items items,
                                  const QString &tip = {}) {
        d->addChoice(
            text, [items] { return items; }, [this, field] { return QVariant(m_options.*field); },
            [change, field](const QVariant &v) { change([&](TabOptions &o) { o.*field = v.toString(); }); }, tip);
    };
    // How the lists look.
    auto lookFlag = [this, d, change](const QString &text, bool ListLook::*field, const QString &tip = {}) {
        d->addCheck(
            text, [this, field] { return m_options.look.*field; },
            [change, field](bool on) { change([&](TabOptions &o) { o.look.*field = on; }); }, tip);
    };
    // A drop-down list for one of its choices.
    auto lookPick = [this, d, change](const QString &text, auto field, PreferencesDialog::Items items,
                                      const QString &tip = {}) {
        d->addChoice(
            text, [items] { return items; }, [this, field] { return QVariant(int(m_options.look.*field)); },
            [change, field](const QVariant &v) {
                change([&](TabOptions &o) {
                    o.look.*field = std::decay_t<decltype(o.look.*field)>(v.toInt());
                });
            },
            tip);
    };
    auto noAmpersand = [](QString text) { return text.remove('&'); };

    // Files: copying, moving, dropping.
    d->addPage(tr("Copying and moving"), QStringLiteral("Copying and moving"));
    d->addGroup(tr("When names are taken"));
    PreferencesDialog::Items policies;
    for (int i = 0; i < int(WhenExists::Count); ++i)
        policies.append({noAmpersand(WhenExistsNames::title(WhenExists(i))), WhenExistsNames::id(WhenExists(i))});
    pick(tr("When a name is already taken:"), &TabOptions::whenExists, policies);
    d->addKeywords(QT_TR_NOOP("replace overwrite skip rename conflict exists"));
    flag(tr("Ask before merging folders"), &TabOptions::askBeforeMerging);
    flag(tr("Ask before replacing read-only files"), &TabOptions::askBeforeReplacingReadOnly,
         tr("Even when names that are taken are replaced"));
    flag(tr("Skip files already there"), &TabOptions::skipIdentical,
         tr("A file with the same name, size and date (to two seconds) is left as it is, without asking"));
    d->addKeywords(QT_TR_NOOP("identical same skip"));
    // COPY-28: copied, moved, pasted or dropped from Flat View.
    d->addGroup(tr("Flat View"));
    pick(tr("Items from sub-folders in Flat View:"), &TabOptions::flatSubFolders,
         {{tr("Ask each time"), QStringLiteral("ask")},
          {tr("Keep their folders"), QStringLiteral("keep")},
          {tr("All in one folder"), QStringLiteral("one")}},
         tr("Kept, they go into the same sub-folders where they're copied or moved to"));
    d->addKeywords(QT_TR_NOOP("flat view sub-folders structure paste drop"));
    d->addGroup(tr("What copies keep"));
    flag(tr("Tags and comments"), &TabOptions::keepNotes,
         tr("And anything else programs have noted on a file, as extended attributes. Dates and permissions are always "
            "kept, and moves keep everything"));
    d->addKeywords(QT_TR_NOOP("extended attributes xattr metadata preserve"));
    flag(tr("The owner, group and access list"), &TabOptions::keepOwner,
         tr("As far as you may give files to others. Off, copies are yours, and in a shared folder belong to its group"));
    d->addKeywords(QT_TR_NOOP("acl chown preserve permissions"));
    d->addGroup(tr("Names of duplicates and dated folders"));
    auto names = [this, d, change](const QString &text, QString TabOptions::*field, const QString &usual,
                                   const QString &tip) {
        d->addText(
            text, [this, field, usual] { return (m_options.*field).isEmpty() ? usual : m_options.*field; },
            [change, field, usual](const QString &pattern) {
                change([&](TabOptions &o) { o.*field = pattern.trimmed() == usual ? QString() : pattern.trimmed(); });
            },
            tip);
    };
    names(tr("Duplicates are called:"), &TabOptions::duplicateNames, CopyNames::usualDuplicate(),
          tr("{name} is the original's name, {n} a number from 2 up, {date} and {time} when it's copied. The extension "
             "stays at the end"));
    d->addKeywords(QT_TR_NOOP("copy of template pattern number"));
    names(tr("Dated folders are called:"), &TabOptions::datedFolders, CopyNames::usualDatedFolder(),
          tr("For Move into Dated Folder. With {date} alone, everything moved on one day goes into one folder"));
    d->addKeywords(QT_TR_NOOP("date time template pattern"));
    d->addGroup(tr("Jobs"));
    flag(tr("One job at a time on each drive"), &TabOptions::onePerDrive,
         tr("A copy or move waits for the one before it writing to the same drive, as two at once are slower"));
    d->addKeywords(QT_TR_NOOP("queue jobs serialise"));
    flag(tr("Count the files first"), &TabOptions::countFirst,
         tr("So the progress can say how much is left. Off, copies, moves and deletes start at once, and only show "
            "what's done so far"));
    flag(tr("Warn before a copy that won't fit"), &TabOptions::checkRoom,
         tr("Counted first, a copy or move that needs more room on a drive than is free asks before it starts"));
    d->addKeywords(QT_TR_NOOP("free space disk full room"));
    flag(tr("Open a progress window for each job"), &TabOptions::progressWindows,
         tr("Besides the jobs bar at the bottom of the window, whose Details button opens one any time"));
    flag(tr("Play a sound when a long job is done"), &TabOptions::soundWhenDone,
         tr("One that took more than five seconds. A job that's stopped makes no sound"));
    flag(tr("Play a sound when a job has a problem"), &TabOptions::soundOnProblem);
    d->addKeywords(QT_TR_NOOP("sound audio beep chime finished complete error"));
    d->addGroup(tr("Dragging and dropping"));
    PreferencesDialog::Items drops;
    for (const QString &id : FileDrag::behaviours())
        drops.append({FileDrag::behaviourTitle(id), id});
    pick(tr("Dropping files with no key held:"), &TabOptions::dropAction, drops);
    d->addKeywords(QT_TR_NOOP("drag drop move copy"));
    flag(tr("Drop files into the folder they're let go on"), &TabOptions::dropIntoFolders,
         tr("Off, files dropped anywhere in a list go into the folder it shows"));
    d->addChoice(
        tr("Open a folder when dragging over it:"), [] { return dragDelays(); },
        [this] { return m_options.folderDragOpenMs; },
        [change](const QVariant &v) { change([&](TabOptions &o) { o.folderDragOpenMs = v.toInt(); }); });
    d->addKeywords(QT_TR_NOOP("spring-loaded hover hold"));
    d->addGroup(tr("Afterwards"));
    flag(tr("Select items copied or moved into a folder"), &TabOptions::selectArrivals,
         tr("In tabs showing the folder they went to"));

    d->addPage(tr("Deleting"), QStringLiteral("Deleting"));
    d->addGroup(tr("The trash"));
    flag(tr("Delete moves to the trash"), &TabOptions::useTrash,
         tr("Off, Delete deletes permanently and Shift+Delete moves to the trash"));
    flag(tr("Ask before moving to the trash"), &TabOptions::confirmTrash);
    d->addGroup(tr("Folders"));
    pick(tr("Folders that aren't empty:"), &TabOptions::fullFolders,
         {{tr("Delete them with what's in them"), QStringLiteral("delete")},
          {tr("Leave them, and delete the rest"), QStringLiteral("leave")},
          {tr("Delete nothing, and say which"), QStringLiteral("stop")}},
         tr("For the trash too. A folder holding only empty folders counts as empty; one with a hidden file doesn't"));
    d->addKeywords(QT_TR_NOOP("contents full skip non-empty"));
    d->addGroup(tr("Deleting permanently"));
    flag(tr("Ask before deleting permanently"), &TabOptions::confirmDelete);
    flag(tr("Ask about each file"), &TabOptions::confirmEachFile);
    flag(tr("Ask about each folder"), &TabOptions::confirmEachFolder);
    flag(tr("Delete read-only files without asking"), &TabOptions::deleteReadOnlyWithoutAsking);
    d->addGroup(tr("Afterwards"));
    flag(tr("Select the next item after deleting"), &TabOptions::selectNextAfterDelete);

    // File lists.
    d->addPage(tr("File lists"), QStringLiteral("Seeing your files"));
    d->addGroup(tr("What shows"));
    d->addCheck(
        tr("Show hidden files"), [this] { return m_options.filter.showHidden; },
        [change](bool on) { change([&](TabOptions &o) { o.filter.showHidden = on; }); });
    d->addKeywords(QT_TR_NOOP("dot files"));
    flag(tr("Show .. at the top of the list"), &TabOptions::parentItem, tr("An item that goes up a folder"));
    d->addKeywords(QT_TR_NOOP("parent"));
    flag(tr("Add up folder sizes automatically"), &TabOptions::autoFolderSizes,
         tr("Not on network drives, where it would be slow"));
    flag(tr("Open archives as folders"), &TabOptions::browseArchives, tr("Zip, 7z, tar and other archives"));
    d->addButton(tr("Global Filters…"), [this, d] { editGlobalFilters(d); },
                 tr("Names every folder hides, and whether hidden files show"));
    d->addGroup(tr("Sorting"));
    flag(tr("Sort numbers by value (2 before 10)"), &TabOptions::naturalSort);
    d->addKeywords(QT_TR_NOOP("natural"));
    flag(tr("Ignore hyphens and apostrophes"), &TabOptions::wordSort);
    flag(tr("Sort names before extensions"), &TabOptions::extensionsSeparately);
    flag(tr("Keep folders in name order"), &TabOptions::foldersAlphabetical,
         tr("Whatever the files are sorted by"));
    flag(tr("Put new items at the end"), &TabOptions::newAtEnd, tr("Until the list is sorted again"));
    flag(tr("Ignore words at the start of names"), &TabOptions::sortSkipsWords,
         tr("So The Wall sorts under W. The names themselves don't change"));
    d->addKeywords(QT_TR_NOOP("the a an article prefix sort"));
    d->addText(
        tr("Words to ignore:"), [this] { return m_options.sortSkippedWords; },
        [change](const QString &text) { change([&](TabOptions &o) { o.sortSkippedWords = text; }); },
        tr("Separated by ;"));
    d->enableWhen([this] { return m_options.sortSkipsWords; });
    d->addGroup(tr("Selecting and renaming"));
    flag(tr("Select the first item in a folder"), &TabOptions::selectFirst);
    const char *const renameParts[] = {QT_TR_NOOP("The name without extension selected"),
                                       QT_TR_NOOP("The whole name selected"), QT_TR_NOOP("The extension selected"),
                                       QT_TR_NOOP("The cursor at the start"), QT_TR_NOOP("The cursor at the end")};
    PreferencesDialog::Items renames;
    for (int i = 0; i < 5; ++i)
        renames.append({tr(renameParts[i]), TabOptions::renameSelectId(RenameDelegate::Selection(i))});
    pick(tr("Renaming starts with:"), &TabOptions::renameSelect, renames);
    flag(tr("Add (2), (3)… when a new name is taken"), &TabOptions::renameNumbers,
         tr("When renaming one item in place; otherwise it says so and leaves both alone"));
    flag(tr("Suggest names while renaming"), &TabOptions::renameSuggests,
         tr("The rest of a name in the folder that starts with what you've typed"));

    d->addPage(tr("List appearance"), QStringLiteral("Rows, names and dates"));
    d->addGroup(tr("Columns"));
    d->addButton(tr("Column Appearance…"), [this, d] { editColumnLooks(-1, d); },
                 tr("Each column's heading, colour, alignment and width"));
    d->addKeywords(QT_TR_NOOP("column colour bold italic alignment heading width"));
    d->addButton(tr("Labels…"), [this, d] { editLabels(d); }, tr("The labels files can have: their names and colours"));
    d->addKeywords(QT_TR_NOOP("tags coloured dots"));
    lookFlag(tr("Draw graphs behind sizes and dates"), &ListLook::graphs,
             tr("A bar for how big each item is beside the biggest, and how new beside the newest"));
    d->addKeywords(QT_TR_NOOP("graph bar size date"));
    d->addGroup(tr("Icons"));
    d->addButton(tr("Icons for Kinds of Files…"), [this, d] { editFileIcons({}, d); },
                 tr("Your own icon for files with an extension, or of a type"));
    d->addKeywords(QT_TR_NOOP("icon picture extension type"));
    d->addGroup(tr("Rows"));
    const PreferencesDialog::Items lines{{tr("None"), int(ListLook::Line::None)},
                                         {tr("Solid"), int(ListLook::Line::Solid)},
                                         {tr("Dotted"), int(ListLook::Line::Dots)},
                                         {tr("Dashed"), int(ListLook::Line::Dashes)}};
    lookPick(tr("Lines between rows:"), &ListLook::rowLines, lines);
    d->addKeywords(QT_TR_NOOP("grid lines"));
    lookPick(tr("Lines between columns:"), &ListLook::columnLines, lines);
    d->addKeywords(QT_TR_NOOP("grid lines"));
    d->addNumber(tr("Strength of the lines:"), 5, 100, QStringLiteral(" %"),
                 [this] { return m_options.look.lineStrength; },
                 [change](int v) { change([&](TabOptions &o) { o.look.lineStrength = v; }); });
    d->enableWhen([this] {
        return m_options.look.rowLines != ListLook::Line::None || m_options.look.columnLines != ListLook::Line::None;
    });
    lookFlag(tr("Shade every other row"), &ListLook::shadeRows);
    d->addKeywords(QT_TR_NOOP("stripes alternate zebra"));
    lookFlag(tr("Highlight the whole row in Details"), &ListLook::fullRow,
             tr("Off, only the name is highlighted, and a click beside the names selects nothing"));
    d->addKeywords(QT_TR_NOOP("full row select"));
    lookFlag(tr("Boxes to tick beside names"), &ListLook::tickBoxes,
             tr("Ticking one adds the item to the selection, without holding Ctrl"));
    d->addKeywords(QT_TR_NOOP("checkbox tick select"));
    lookFlag(tr("Arrows to open folders in place"), &ListLook::folderArrows,
             tr("In Details and Power, a folder's arrow lists what's in it under it; Alt+click opens every level"));
    d->addKeywords(QT_TR_NOOP("expand expandable tree inline"));
    d->addGroup(tr("Names"));
    lookPick(tr("Hide extensions:"), &ListLook::hideExtensions,
             {{tr("Never"), int(ListLook::HideExtensions::Never)},
              {tr("Of every file"), int(ListLook::HideExtensions::All)},
              {tr("Only these"), int(ListLook::HideExtensions::Listed)}},
             tr("Programs always show theirs. Renaming, finding and copying use the whole name"));
    d->addKeywords(QT_TR_NOOP("extension hide suffix"));
    d->addText(
        tr("Extensions to hide:"), [this] { return m_options.look.hiddenExtensions; },
        [change](const QString &text) { change([&](TabOptions &o) { o.look.hiddenExtensions = text; }); },
        tr("Without dots, separated by ;"));
    d->enableWhen([this] { return m_options.look.hideExtensions == ListLook::HideExtensions::Listed; });
    lookFlag(tr("Show names that are all capitals in small letters"), &ListLook::tameCapitals,
             tr("HOLIDAY.JPG shows as Holiday.jpg. The file's name doesn't change"));
    d->addKeywords(QT_TR_NOOP("uppercase capitals"));
    lookFlag(tr("Leave out invisible text direction marks"), &ListLook::stripMarks,
             tr("They can make a name read differently from what it is"));
    d->addKeywords(QT_TR_NOOP("unicode right-to-left direction marks"));
    d->addGroup(tr("Dates"));
    lookFlag(tr("Show recent days by name"), &ListLook::friendlyDates,
             tr("Today, Yesterday, and the day of the week for the six days before"));
    d->addKeywords(QT_TR_NOOP("today yesterday monday friendly relative dates"));
    lookPick(tr("Times show:"), &ListLook::seconds,
             {{tr("Hours and minutes"), int(ListLook::Seconds::None)},
              {tr("Seconds too"), int(ListLook::Seconds::Whole)},
              {tr("Thousandths of a second too"), int(ListLook::Seconds::Thousandths)}});
    d->addKeywords(QT_TR_NOOP("seconds milliseconds time"));
    d->addGroup(tr("Details"));
    d->addButton(tr("Details in Tiles…"), [this, d] { editDetailFields(true, d); },
                 tr("Which lines show under the name, for each kind of file"));
    d->addKeywords(QT_TR_NOOP("tiles lines fields"));
    d->addButton(tr("Details in Tips…"), [this, d] { editDetailFields(false, d); },
                 tr("What shows when the pointer rests on a name, for each kind of file"));
    d->addKeywords(QT_TR_NOOP("tooltips hover fields"));
    d->enableWhen([this] { return m_options.detailTips; });

    d->addPage(tr("Thumbnails"), QStringLiteral("Thumbnails"));
    d->addGroup(tr("The pictures"));
    PreferencesDialog::Items fits;
    for (const auto &[fit, text] : thumbnailFits())
        fits.append({text, int(fit)});
    lookPick(tr("Pictures in their squares:"), &ListLook::thumbFit, fits);
    d->addKeywords(QT_TR_NOOP("thumbnail fit fill crop enlarge"));
    lookFlag(tr("Show names"), &ListLook::thumbNames);
    lookFlag(tr("Draw a border round each picture"), &ListLook::thumbBorders);
    lookFlag(tr("Show the type's icon in the corner"), &ListLook::thumbBadges);
    lookFlag(tr("Show the dimensions"), &ListLook::thumbDimensions, tr("Of pictures and videos, in pixels"));
    lookFlag(tr("Draw film edges on videos"), &ListLook::thumbFilm);
    d->addGroup(tr("What has one"));
    lookPick(tr("Folders show:"), &ListLook::folderPicture,
             {{tr("Their icon"), int(ListLook::FolderPicture::Off)},
              {tr("One of their pictures"), int(ListLook::FolderPicture::One)},
              {tr("Up to four of their pictures"), int(ListLook::FolderPicture::Four)}},
             tr("Not on network drives, where looking inside every folder would be slow"));
    d->addKeywords(QT_TR_NOOP("folder thumbnail cover"));
    d->addText(
        tr("Pictures that stand for their folder:"), [this] { return m_options.look.folderPictureNames; },
        [change](const QString &text) { change([&](TabOptions &o) { o.look.folderPictureNames = text; }); },
        tr("Names, separated by ;. * and ? stand for any characters. One of these shows alone"));
    d->enableWhen([this] { return m_options.look.folderPicture != ListLook::FolderPicture::Off; });
    lookFlag(tr("Text files show their first lines"), &ListLook::textThumbs);
    lookFlag(tr("Music and sounds show their waveform"), &ListLook::waveforms,
             tr("When they have no cover picture. In the viewer pane too"));
    d->addKeywords(QT_TR_NOOP("audio waveform music sound"));
    d->addGroup(tr("Keeping them"));
    flag(tr("Keep thumbnails in the shared cache"), &TabOptions::thumbnailCache,
         tr("In ~/.cache/thumbnails, where other file managers and viewers find them too, so each is made once"));
    d->addKeywords(QT_TR_NOOP("thumbnail cache pictures previews"));
    flag(tr("Thumbnails of videos, PDFs and documents"), &TabOptions::thumbnailers,
         tr("Made by the thumbnailers other programs install, such as ffmpegthumbnailer"));
    d->addKeywords(QT_TR_NOOP("thumbnailer video pdf"));
    d->addNote([] { return tr("The cache takes %1.").arg(FileModel::sizeText(Thumbnails::cacheSize())); },
               tr("thumbnail cache size"));
    d->addButton(tr("Clear the Thumbnail Cache…"), [this] {
        if (QMessageBox::question(this, tr("Clear the Thumbnail Cache"),
                                  tr("Delete every thumbnail in the cache? It's shared with other programs, and "
                                     "they and CargoHatch make them again as they're needed.")) != QMessageBox::Yes)
            return;
        QString error;
        if (!Thumbnails::clearCache(&error))
            activeTab()->showError(error);
        else
            showBriefly(tr("The thumbnail cache is cleared."));
        refreshPreferences();
    });
    d->addPage(tr("Finding"), QStringLiteral("Selecting and finding"));
    d->addGroup(tr("Find as you type"));
    flag(tr("Anywhere in the name"), &TabOptions::findAnywhere);
    flag(tr("Ignore accents"), &TabOptions::findIgnoreAccents);
    flag(tr("Ignore extensions"), &TabOptions::findIgnoreExtensions);
    flag(tr("Prefer shorter names"), &TabOptions::findPreferShorter);
    flag(tr("Repeating a letter steps through names"), &TabOptions::findRepeatFirst);
    flag(tr("Highlight matches"), &TabOptions::findHighlight);
    flag(tr("Mark matches on the scroll bar"), &TabOptions::findScrollMarks);
    flag(tr("Keep highlights until Escape"), &TabOptions::findKeepHighlights);
    flag(tr("Enter opens the found item"), &TabOptions::findEnterOpens);
    flag(tr("Typed first, / goes to an alias, \\ filters and ? finds files"), &TabOptions::findQuickKeys);
    d->addGroup(tr("Filter bar"));
    flag(tr("Filter while typing"), &TabOptions::filterRealTime);
    flag(tr("Select the first match"), &TabOptions::filterSelectFirst);
    flag(tr("Clear when changing folders"), &TabOptions::filterClearOnNavigate);
    d->addGroup(tr("Path completion"));
    flag(tr("Complete paths"), &TabOptions::completePaths, tr("In the location bar and folder choosers"));
    for (auto [text, field] : {std::pair{QT_TR_NOOP("Show a list"), &TabOptions::completePopup},
                               std::pair{QT_TR_NOOP("Only when an arrow key is pressed"), &TabOptions::completeOnArrows},
                               std::pair{QT_TR_NOOP("Local drives only"), &TabOptions::completeLocalOnly}}) {
        flag(tr(text), field);
        d->enableWhen([this] { return m_options.completePaths; });
    }

    // NAV-20.
    d->addGroup(tr("The location bar's menu for /"));
    flag(tr("List favourites"), &TabOptions::rootMenuFavorites);
    flag(tr("List drives"), &TabOptions::rootMenuDrives);
    flag(tr("Also phones and cameras not opened yet"), &TabOptions::rootMenuEmptyDrives);
    d->enableWhen([this] { return m_options.rootMenuDrives; });
    flag(tr("List system folders"), &TabOptions::rootMenuSystem, tr("/bin, /boot, /dev, /etc, /proc, /usr and the like"));

    d->addPage(tr("Tabs"), QStringLiteral("Tabs"));
    d->addGroup(tr("The tab bar"));
    d->addChoice(
        tr("Tabs go at the:"),
        [] {
            return PreferencesDialog::Items{{tr("Top"), 0}, {tr("Bottom"), 1}, {tr("Left"), 2}, {tr("Right"), 3}};
        },
        [this] { return int(m_options.position); },
        [change](const QVariant &v) { change([&](TabOptions &o) { o.position = TabOptions::Position(v.toInt()); }); });
    flag(tr("Show the new tab button"), &TabOptions::newTabButton);
    flag(tr("Close buttons on tabs"), &TabOptions::closeButtons);
    flag(tr("Show folder icons on tabs"), &TabOptions::tabFolderIcons);
    flag(tr("Number the tabs"), &TabOptions::tabNumbers);
    flag(tr("Show drive names on tabs"), &TabOptions::tabDriveNames,
         tr("For folders on a drive other than the system's, such as a USB stick or a network share"));
    d->addChoice(
        tr("Shorten long names:"),
        [] {
            return PreferencesDialog::Items{{tr("In the middle"), 0}, {tr("At the end"), 1}, {tr("By fading out"), 2}};
        },
        [this] { return int(m_options.tabShortening); },
        [change](const QVariant &v) {
            change([&](TabOptions &o) { o.tabShortening = FolderTabBar::Shortening(v.toInt()); });
        });
    d->addButton(tr("Tab Sizes…"), [this, d] { editTabSizes(d); });
    d->addGroup(tr("Colours"));
    d->addButton(tr("Tab Colour Rules…"), [this, d] { editTabColors(d); },
                 tr("Folders whose tabs take a colour, with everything inside them"));
    d->addGroup(tr("Opening and closing"));
    flag(tr("Open new tabs next to the current one"), &TabOptions::openNextToCurrent);
    flag(tr("Switch to an open tab instead of duplicating it"), &TabOptions::findExistingTab);
    flag(tr("Closing the last tab closes the window"), &TabOptions::closeWindowWithLastTab,
         tr("Or in a dual display, that side"));
    flag(tr("Close tabs when their drive is removed"), &TabOptions::closeTabsOnEject,
         tr("When a USB stick is ejected or a share disconnected, its tabs close. Reopen Closed Tab brings them back."));
    d->addGroup(tr("Keeping up"));
    flag(tr("Update background tabs as files change"), &TabOptions::updateBackgroundTabs,
         tr("Off, tabs you can't see catch up when you switch to them"));
    d->addChoice(
        tr("Switch to a tab when dragging over it:"),
        [] { return dragDelays(); },
        [this] { return m_options.tabDragSwitchMs; },
        [change](const QVariant &v) { change([&](TabOptions &o) { o.tabDragSwitchMs = v.toInt(); }); });

    // How things look: the colours and the size of the text.
    d->addPage(tr("Appearance"), QStringLiteral("The window"));
    d->addGroup(tr("Colours"));
    PreferencesDialog::Items appearances;
    appearances.append({tr("Follow the desktop theme"), Theme::appearanceId(Theme::Appearance::Follow)});
    appearances.append({tr("Always dark"), Theme::appearanceId(Theme::Appearance::Dark)});
    appearances.append({tr("Always light"), Theme::appearanceId(Theme::Appearance::Light)});
    d->addChoice(
        tr("Theme:"), [appearances] { return appearances; },
        [this] { return Theme::appearanceId(Theme::appearanceFromId(m_options.appearance)); },
        [change](const QVariant &v) { change([&](TabOptions &o) { o.appearance = v.toString(); }); },
        tr("Following the desktop, CargoHatch takes Omarchy's colours and changes with them"));
    d->addKeywords(QT_TR_NOOP("dark light mode colours appearance"));
    d->addGroup(tr("Text"));
    d->addChoice(
        tr("Text size in the lists and the folder tree:"),
        [] {
            PreferencesDialog::Items items;
            for (int percent : TextSize::steps())
                items.append({percent == 100 ? tr("Normal") : QLocale().toString(percent) + QLocale().percent(), percent});
            return items;
        },
        [this] { return TextSize::steps().contains(m_options.textSize) ? m_options.textSize : 100; },
        [change](const QVariant &v) { change([&](TabOptions &o) { o.textSize = v.toInt(); }); },
        tr("Ctrl+= and Ctrl+- change it from anywhere in the window, and Ctrl+0 puts it back"));
    d->addKeywords(QT_TR_NOOP("font zoom bigger smaller larger"));
    d->addGroup(QString());
    d->addButton(
        tr("Reset Appearance"),
        [change] {
            change([](TabOptions &o) {
                const TabOptions fresh;
                o.appearance = fresh.appearance;
                o.textSize = fresh.textSize;
            });
        },
        tr("Puts the theme and the text size back as they were at first; nothing else changes."));
    d->enableWhen([this] {
        const TabOptions fresh;
        return m_options.appearance != fresh.appearance || m_options.textSize != fresh.textSize;
    });

    d->addPage(tr("Windows"), QStringLiteral("Windows and layouts"));
    d->addGroup(tr("The window"));
    pick(tr("The title shows:"), &TabOptions::windowTitle,
         {{tr("The folder's name"), QStringLiteral("folder")}, {tr("The full path"), QStringLiteral("path")}});
    flag(tr("Show the layout's name in the title"), &TabOptions::titleShowsLayout);
    pick(tr("Status bar:"), &TabOptions::statusBar,
         {{tr("One for the window"), QStringLiteral("window")},
          {tr("One for each side"), QStringLiteral("sides")},
          {tr("Off"), QStringLiteral("off")}});
    if (m_manager) {
        d->addCheck(
            tr("Remember a window when it's closed"), [this] { return m_manager->remembersOnClose(); },
            [this](bool on) {
                m_manager->setRemembersOnClose(on);
                updateOptionActions();
            },
            tr("A new window opens as the last one closed was"));
        d->addCheck(
            tr("Pair windows as source and destination"), [this] { return m_manager->pairsWindows(); },
            [this](bool on) { m_manager->setPairsWindows(on); });
    }
    d->addGroup(tr("Turning on the dual display"));
    d->addChoice(
        tr("The other side shows:"),
        [this] {
            PreferencesDialog::Items items{{tr("Its own tabs from before"), QStringLiteral("keep")},
                                           {tr("The same folder"), QStringLiteral("same")}};
            if (!m_options.dualFolder.isEmpty())
                items.append({tr("The folder %1").arg(m_options.dualFolder), QStringLiteral("folder")});
            if (m_settings)
                for (const QString &name : SavedSets::tabGroupNames(*m_settings))
                    items.append({tr("The tab group %1").arg(name), QStringLiteral("group:") + name});
            return items;
        },
        [this] {
            return m_options.dualOpens == QLatin1String("group") ? QStringLiteral("group:") + m_options.dualGroup
                                                                 : m_options.dualOpens;
        },
        [change](const QVariant &v) {
            const QString id = v.toString();
            change([&](TabOptions &o) {
                if (id.startsWith(QLatin1String("group:"))) {
                    o.dualOpens = QStringLiteral("group");
                    o.dualGroup = id.mid(6);
                } else {
                    o.dualOpens = id;
                }
            });
        });
    d->addButton(tr("Choose a Folder for It…"), [this] { chooseDualFolder(); });
    flag(tr("Make the new side the source"), &TabOptions::dualNewSource);

    d->addPage(tr("Mouse and keyboard"), QStringLiteral("The keyboard in the window"));
    d->addGroup(tr("Mouse"));
    flag(tr("A single click opens items"), &TabOptions::singleClickOpens,
         tr("Hold Ctrl or Shift to select without opening"));
    d->addKeywords(QT_TR_NOOP("double-click"));
    d->addChoice(
        tr("Resting on an item selects it:"),
        [] {
            return PreferencesDialog::Items{{tr("Never"), 0},
                                            {tr("After a quarter of a second"), 250},
                                            {tr("After half a second"), 500},
                                            {tr("After a second"), 1000}};
        },
        [this] { return m_options.mouse.hoverSelect; },
        [change](const QVariant &v) { change([&](TabOptions &o) { o.mouse.hoverSelect = v.toInt(); }); },
        tr("With Ctrl held, as well as what's selected; with Shift, the run up to it"));
    d->addKeywords(QT_TR_NOOP("hover"));
    d->enableWhen([this] { return m_options.singleClickOpens; });
    d->addCheck(
        tr("Underline the name under the pointer"), [this] { return m_options.mouse.hoverUnderline; },
        [change](bool on) { change([&](TabOptions &o) { o.mouse.hoverUnderline = on; }); });
    d->addKeywords(QT_TR_NOOP("hover"));
    d->enableWhen([this] { return m_options.singleClickOpens; });
    d->addCheck(
        tr("Dragging from an item that isn't selected selects more"), [this] { return m_options.mouse.lassoNames; },
        [change](bool on) { change([&](TabOptions &o) { o.mouse.lassoNames = on; }); },
        tr("Off, it drags that item. Selected items are always dragged"));
    d->addKeywords(QT_TR_NOOP("lasso rubber band"));
    flag(tr("Rename by clicking a selected name"), &TabOptions::clickToRename,
         tr("A slow second click, not a double-click"));
    d->enableWhen([this] { return !m_options.singleClickOpens; });
    flag(tr("Show details when hovering over a name"), &TabOptions::detailTips,
         tr("Its type, size and date, in a tool tip"));
    d->addKeywords(QT_TR_NOOP("tooltips"));
    flag(tr("Shift+mouse wheel goes back and forward"), &TabOptions::shiftWheelHistory,
         tr("Instead of scrolling the list sideways"));
    flag(tr("Double-clicking a tab closes it"), &TabOptions::doubleClickCloses);
    d->addGroup(tr("Mouse buttons in Power mode"));
    using Action = ListMouseOptions::Action;
    const auto button = [&](const QString &text, const QString &usual, Action ListMouseOptions::*member) {
        d->addChoice(
            text,
            [usual] {
                return PreferencesDialog::Items{{usual, ListMouseOptions::id(Action::Usual)},
                                                {tr("Adds or removes the item"), ListMouseOptions::id(Action::Toggle)},
                                                {tr("Adds the item"), ListMouseOptions::id(Action::Add)},
                                                {tr("Removes the item"), ListMouseOptions::id(Action::Remove)}};
            },
            [this, member] { return ListMouseOptions::id(m_options.mouse.*member); },
            [change, member](const QVariant &v) {
                change([&](TabOptions &o) {
                    o.mouse.*member = ListMouseOptions::action(v.toString(), o.mouse.*member);
                });
            },
            tr("From or to the selection, and the items it's dragged over too. Shift takes the run from the last one"));
    };
    button(tr("Left button:"), tr("Selects only the item"), &ListMouseOptions::left);
    button(tr("Middle button:"), tr("Opens a folder in a new tab"), &ListMouseOptions::middle);
    button(tr("Right button:"), tr("Opens the menu"), &ListMouseOptions::right);
    d->addGroup(tr("Keyboard"));
    d->addChoice(
        tr("The Tab key:"),
        [] {
            return PreferencesDialog::Items{{tr("Switches between the sides"), false},
                                            {tr("Moves through the window"), true}};
        },
        [this] { return m_options.tabMovesThroughWindow; },
        [change](const QVariant &v) { change([&](TabOptions &o) { o.tabMovesThroughWindow = v.toBool(); }); });
    flag(tr("Ctrl+Tab opens the tab switcher"), &TabOptions::ctrlTabSwitcher, tr("Off, it steps to the next tab"));
    flag(tr("Space opens QuickShow"), &TabOptions::quickShowOnSpace, tr("Off, Space selects"));

    d->addPage(tr("Folder tree"), QStringLiteral("The folder tree"));
    d->addGroup(tr("Position"));
    d->addChoice(
        tr("Trees in a dual display:"),
        [] { return PreferencesDialog::Items{{tr("One for both sides"), true}, {tr("One for each side"), false}}; },
        [this] { return m_options.tree.shared; },
        [change](const QVariant &v) { change([&](TabOptions &o) { o.tree.shared = v.toBool(); }); });
    d->addChoice(
        tr("Side:"), [] { return PreferencesDialog::Items{{tr("Left"), false}, {tr("Right"), true}}; },
        [this] { return m_options.tree.right; },
        [change](const QVariant &v) { change([&](TabOptions &o) { o.tree.right = v.toBool(); }); });
    treeFlag(tr("Put the second tree at the far right"), &TreeOptions::secondOnRight);
    d->enableWhen([this] { return !m_options.tree.shared; });
    d->addGroup(tr("Appearance"));
    d->addChoice(
        tr("Style:"),
        [] {
            return PreferencesDialog::Items{
                {tr("Arrows"), 0}, {tr("Plus and minus boxes"), 1}, {tr("Boxes and lines"), 2}};
        },
        [this] { return int(m_options.tree.style); },
        [change](const QVariant &v) { change([&](TabOptions &o) { o.tree.style = TreeOptions::Style(v.toInt()); }); });
    d->addNumber(tr("Indent:"), 8, 48, tr(" px"), [this] { return m_options.tree.indent; },
                 [change](int v) { change([&](TabOptions &o) { o.tree.indent = v; }); });
    d->addNumber(tr("Extra row height:"), 0, 16, tr(" px"), [this] { return m_options.tree.extraHeight; },
                 [change](int v) { change([&](TabOptions &o) { o.tree.extraHeight = v; }); });
    treeFlag(tr("Select the full row"), &TreeOptions::fullRow);
    treeFlag(tr("Separate groups of top-level items"), &TreeOptions::separateRoots);
    treeFlag(tr("Show the heading"), &TreeOptions::header);
    treeFlag(tr("Mark the way to the current folder"), &TreeOptions::markCurrent);
    treeFlag(tr("Mark the folders open in tabs"), &TreeOptions::markTabs,
             tr("A spot in the tab's colour, and a ring on the folders above it"));
    d->addGroup(tr("Contents"));
    treeFlag(tr("Favourites"), &TreeOptions::favorites);
    treeFlag(tr("Hidden folders, when hidden files show"), &TreeOptions::hidden);
    treeFlag(tr("System folders (/proc, /sys, /dev…)"), &TreeOptions::system);
    treeFlag(tr("Drives and network mounts"), &TreeOptions::drives);
    treeFlag(tr("Trash"), &TreeOptions::trash);
    treeFlag(tr("Collections"), &TreeOptions::collections);
    treeFlag(tr("Archives"), &TreeOptions::archives, tr("Zip, 7z, tar and other archives, which open like folders"));
    treeFlag(tr("Remove other folders shown only while they were open"), &TreeOptions::removeDynamic);
    d->addGroup(tr("Following"));
    treeFlag(tr("Expand to the current folder"), &TreeOptions::autoExpand);
    treeFlag(tr("Expand the current folder itself"), &TreeOptions::expandSelected);
    d->enableWhen([this] { return m_options.tree.autoExpand; });
    treeFlag(tr("Collapse other branches"), &TreeOptions::collapseOthers);
    treeFlag(tr("Except those open in other tabs"), &TreeOptions::collapseUnlessOpen);
    d->enableWhen([this] { return m_options.tree.collapseOthers; });
    treeFlag(tr("Remember expanded branches, in layouts too"), &TreeOptions::remember);
    treeFlag(tr("Remember them for each tab"), &TreeOptions::rememberTabs);
    d->enableWhen([this] { return m_options.tree.remember; });

    d->addPage(tr("Viewer"), QStringLiteral("The viewer pane"));
    d->addGroup(tr("The viewer pane"));
    flag(tr("Keep the last item when nothing is selected"), &TabOptions::viewerKeepLast);
    flag(tr("Wrap long lines of text"), &TabOptions::viewerWrap);
    flag(tr("Play audio and video when shown"), &TabOptions::viewerAutoPlay);
    flag(tr("Show a grid under 3D models"), &TabOptions::viewerGrid);
    d->addButton(tr("Folders Without Previews…"), [this, d] { editViewerExclusions(d); });
    d->addKeywords(QT_TR_NOOP("network exclusions"));
    d->addGroup(tr("Double-clicked files"));
    flag(tr("Show text that no application opens in QuickShow"), &TabOptions::textInQuickShow,
         tr("When it's double-clicked, rather than saying it can't be opened"));
    flag(tr("Play sound files in CargoHatch"), &TabOptions::soundsInPlayer,
         tr("When they're double-clicked, rather than in their application"));
    d->addKeywords(QT_TR_NOOP("music audio player double-click"));
    d->addGroup(tr("Pictures"));
    flag(tr("Open pictures in the image viewer"), &TabOptions::picturesInViewer,
         tr("Rather than in their application"));
    flag(tr("Enlarge small pictures to fit"), &TabOptions::imageViewerEnlarge);
    flag(tr("Keep the image viewer in step with the list"), &TabOptions::viewerLinked,
         tr("The list's cursor goes to the picture shown, and the viewer shows the one it's moved to"));
    flag(tr("The wheel goes to the next picture"), &TabOptions::viewerWheelSteps, tr("Ctrl and the wheel still zooms"));
    flag(tr("Clicking near the left or right edge goes back or on"), &TabOptions::viewerEdgeClicks);
    const PreferencesDialog::Items clicks{{tr("Full screen"), QStringLiteral("fullScreen")},
                                          {tr("Actual size, or fitted"), QStringLiteral("actualSize")},
                                          {tr("Close"), QStringLiteral("close")},
                                          {tr("Nothing"), QStringLiteral("nothing")}};
    pick(tr("Double-click in the image viewer:"), &TabOptions::viewerDoubleClick, clicks);
    pick(tr("Middle click in the image viewer:"), &TabOptions::viewerMiddleClick, clicks);
    d->addKeywords(QT_TR_NOOP("mouse button scroll"));
    d->addNumber(tr("Seconds for each picture in a slideshow:"), 1, 3600, QString(), [this] { return m_options.slideSeconds; },
                 [change](int v) { change([&](TabOptions &o) { o.slideSeconds = v; }); });
    flag(tr("Show slides in random order"), &TabOptions::slidesRandom);
    flag(tr("Start the slideshow again after the last picture"), &TabOptions::slidesRepeat);
    flag(tr("Fade from one slide to the next"), &TabOptions::slidesFade);
    flag(tr("Read other pictures with ImageMagick"), &TabOptions::useImageMagick,
         tr("Those nothing else can read, when ImageMagick is installed"));
    d->addButton(tr("Image Converters…"), [this, d] { editImageConverters(d); });

    d->addPage(tr("Favourites and history"), QStringLiteral("Favourites and folder aliases"));
    d->addGroup(tr("Favourites"));
    flag(tr("Show the favourites bar"), &TabOptions::favoritesBar);
    flag(tr("Keep favourites in name order"), &TabOptions::favoritesAutoSort);
    d->addButton(tr("Edit Favourites…"), [this, d] { editFavorites(d); });
    d->addGroup(tr("Folders visited"));
    flag(tr("Remember the folders you visit"), &TabOptions::historyRecord,
         tr("For Go → Recent Folders and Favourites → Frequent Folders"));
    d->addKeywords(QT_TR_NOOP("privacy history recent"));
    flag(tr("Leave out folders only passed through"), &TabOptions::historySkipTransit,
         tr("Those left again within two seconds"));
    d->enableWhen([this] { return m_options.historyRecord; });
    flag(tr("Include folders inside archives"), &TabOptions::historyArchives);
    d->enableWhen([this] { return m_options.historyRecord; });
    d->addNumber(tr("Recent folders listed:"), 1, 100, QString(), [this] { return m_options.recentSize; },
                 [change](int v) { change([&](TabOptions &o) { o.recentSize = v; }); });
    d->enableWhen([this] { return m_options.historyRecord; });
    flag(tr("Suggest the folders you open most"), &TabOptions::frequentShow,
         tr("In Favourites → Frequent Folders, leaving out those that are favourites already"));
    d->addKeywords(QT_TR_NOOP("smart frequent learned"));
    d->enableWhen([this] { return m_options.historyRecord; });
    d->addNumber(tr("Visits before a folder is suggested:"), 1, 100, QString(),
                 [this] { return m_options.frequentMinimum; },
                 [change](int v) { change([&](TabOptions &o) { o.frequentMinimum = v; }); });
    d->enableWhen([this] { return m_options.historyRecord && m_options.frequentShow; });
    d->addText(
        tr("Never suggest:"), [this] { return m_options.frequentExclusions.join(QStringLiteral("; ")); },
        [change](const QString &text) {
            QStringList patterns;
            for (const QString &part : text.split(';'))
                if (!part.trimmed().isEmpty())
                    patterns << part.trimmed();
            change([&](TabOptions &o) { o.frequentExclusions = patterns; });
        },
        tr("Folders, with what's inside them, separated by ;. * and ? stand for any characters"));
    d->enableWhen([this] { return m_options.historyRecord && m_options.frequentShow; });
    d->addGroup(tr("File operations"));
    flag(tr("Keep a log of file operations"), &TabOptions::logOperations,
         tr("What copies, moves, renames and deletes did, on the panel's Log page. Undo needs it"));
    d->addKeywords(QT_TR_NOOP("log undo history operations"));
    d->addNumber(tr("Operations kept:"), 10, 100000, QString(), [this] { return m_options.logLimit; },
                 [change](int v) { change([&](TabOptions &o) { o.logLimit = v; }); });
    d->enableWhen([this] { return m_options.logOperations; });
    d->addButton(tr("Show the Log"), [this] { showLog(); });
    d->addGroup(tr("Forgetting"));
    d->addButton(tr("Clear Folders Visited"), [this] {
        clearFoldersVisited();
        showBriefly(tr("Recent and frequent folders cleared."));
    });
    d->addKeywords(QT_TR_NOOP("privacy history recent frequent"));
    d->addButton(tr("Clear Closed Tabs and Windows"), [this] {
        clearClosed();
        showBriefly(tr("Closed tabs and windows forgotten."));
    });
    d->addKeywords(QT_TR_NOOP("privacy history reopen"));
    d->addButton(tr("Clear Back and Forward History"), [this] {
        clearBackAndForward();
        showBriefly(tr("Every tab's back and forward history cleared."));
    });
    d->addKeywords(QT_TR_NOOP("privacy history"));
    d->addButton(tr("Clear Typed Patterns and Names"), [this] {
        clearTyped();
        showBriefly(tr("Patterns and names typed before cleared."));
    });
    d->addKeywords(QT_TR_NOOP("privacy history select rename create"));
    d->addGroup(tr("Copying names"));
    flag(tr("Copy several names on one line"), &TabOptions::copyNamesOneLine);
    d->addKeywords(QT_TR_NOOP("clipboard"));

    d->addPage(tr("Desktop"), QStringLiteral("Starting CargoHatch"));
    d->addGroup(tr("Starting"));
    d->addCheck(
        tr("Start CargoHatch when you log in"), [] { return Autostart::isOn(); },
        [this](bool on) {
            // With settings of its own, it starts with them.
            QStringList arguments;
            if (m_settings && QFileInfo(SettingsFile::path(*m_settings)).absoluteFilePath() !=
                                  QFileInfo(Instance::defaultConfigFile()).absoluteFilePath())
                arguments << QStringLiteral("--config") << SettingsFile::path(*m_settings);
            QString error;
            if (!Autostart::setOn(on, arguments, &error))
                activeTab()->showError(error);
        },
        tr("Through an entry in ~/.config/autostart"));
    d->addKeywords(QT_TR_NOOP("login autostart startup"));
    if (m_manager && m_settings) {
        d->addChoice(
            tr("When CargoHatch starts, open:"),
            [this] {
                PreferencesDialog::Items items{{tr("The window last closed"), QStringLiteral("last")},
                                               {tr("Every window open when it last ended"), QStringLiteral("all")}};
                for (const QString &name : SavedSets::layoutNames(*m_settings))
                    items.append({tr("The layout %1").arg(name), QStringLiteral("layout:") + name});
                return items;
            },
            [this] {
                return m_options.startupOpens == QLatin1String("layout") ? QStringLiteral("layout:") + m_options.startupLayout
                                                                         : m_options.startupOpens;
            },
            [change](const QVariant &v) {
                const QString id = v.toString();
                change([&](TabOptions &o) {
                    if (id.startsWith(QLatin1String("layout:"))) {
                        o.startupOpens = QStringLiteral("layout");
                        o.startupLayout = id.mid(7);
                    } else {
                        o.startupOpens = id;
                    }
                });
            },
            tr("Starting it with a folder or --layout opens that instead"));
        d->addKeywords(QT_TR_NOOP("session restore reopen"));
    }
    d->addGroup(tr("Other programs"));
    d->addButton(tr("Open Folders from Other Programs Here"), [this] { makeDefaultFileManager(); },
                 tr("Folders opened in a browser's downloads, or from a terminal with xdg-open, open in CargoHatch"));
    d->enableWhen([] {
        return Applications::defaultFor(QStringLiteral("inode/directory")).id != QLatin1String("cargohatch.desktop");
    });
    d->addKeywords(QT_TR_NOOP("default file manager"));
    if (m_settings) {
        d->addGroup(tr("The settings file"));
        d->addNote(
            [this] {
                return tr("Settings are kept in %1. Start CargoHatch with --config and another file to share "
                          "one with other people or computers; a change made there shows here at once.")
                    .arg(SettingsFile::path(*m_settings));
            },
            tr("config shared sync"));
        d->addButton(
            tr("Show the Settings File"),
            [this] {
                if (m_manager)
                    m_manager->openDefault(SettingsFile::path(*m_settings));
            },
            tr("The file is made the first time a setting is saved."));
        d->enableWhen([this] { return m_manager && QFileInfo::exists(SettingsFile::path(*m_settings)); });
    }
}
