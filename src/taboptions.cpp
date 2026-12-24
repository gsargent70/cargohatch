#include "taboptions.h"

#include <QRegularExpression>
#include <QSettings>

namespace {

const char *const kPositions[] = {"top", "bottom", "left", "right"};
const char *const kRenameSelections[] = {"stem", "whole", "extension", "start", "end"};

} // namespace

QStringList TabOptions::skippedWords() const {
    QStringList words;
    if (sortSkipsWords)
        for (const QString &part : QString(sortSkippedWords).replace(',', ';').split(';'))
            if (!part.trimmed().isEmpty())
                words << part.trimmed();
    return words;
}

TabOptions TabOptions::load(QSettings &settings) {
    TabOptions o;
    const QString position = settings.value("tabs/position", "top").toString();
    for (int i = 0; i < 4; ++i)
        if (position == kPositions[i])
            o.position = Position(i);
    o.sizing = TabSizing::load(settings);
    o.tabFolderIcons = settings.value("tabs/folderIcons", o.tabFolderIcons).toBool();
    o.tabNumbers = settings.value("tabs/numbers", o.tabNumbers).toBool();
    o.tabDriveNames = settings.value("tabs/driveNames", o.tabDriveNames).toBool();
    o.updateBackgroundTabs = settings.value("tabs/updateBackground", o.updateBackgroundTabs).toBool();
    o.tabDragSwitchMs = qBound(0, settings.value("tabs/dragSwitchMs", o.tabDragSwitchMs).toInt(), 5000);
    const QString shorten = settings.value("tabs/shorten", "middle").toString();
    o.tabShortening = shorten == "end"    ? FolderTabBar::Shortening::End
                      : shorten == "fade" ? FolderTabBar::Shortening::Fade
                                          : FolderTabBar::Shortening::Middle;
    o.newTabButton = settings.value("tabs/newTabButton", o.newTabButton).toBool();
    o.openNextToCurrent = settings.value("tabs/openNextToCurrent", o.openNextToCurrent).toBool();
    o.closeButtons = settings.value("tabs/closeButtons", o.closeButtons).toBool();
    o.doubleClickCloses = settings.value("tabs/doubleClickCloses", o.doubleClickCloses).toBool();
    o.closeWindowWithLastTab = settings.value("tabs/closeWindowWithLastTab", o.closeWindowWithLastTab).toBool();
    o.closeTabsOnEject = settings.value("tabs/closeOnEject", o.closeTabsOnEject).toBool();
    o.ctrlTabSwitcher = settings.value("tabs/ctrlTabSwitcher", o.ctrlTabSwitcher).toBool();
    o.tabMovesThroughWindow = settings.value("window/tabMovesThroughWindow", o.tabMovesThroughWindow).toBool();
    o.windowTitle = settings.value("window/title", o.windowTitle).toString() == "path" ? "path" : "folder";
    o.titleShowsLayout = settings.value("window/titleShowsLayout", o.titleShowsLayout).toBool();
    o.appearance = settings.value("window/appearance", o.appearance).toString();
    o.textSize = settings.value("window/textSize", o.textSize).toInt();
    o.dualOpens = settings.value("dual/opens", o.dualOpens).toString();
    if (o.dualOpens != "same" && o.dualOpens != "folder" && o.dualOpens != "group")
        o.dualOpens = QStringLiteral("keep");
    o.dualFolder = settings.value("dual/folder").toString();
    o.dualGroup = settings.value("dual/group").toString();
    o.dualNewSource = settings.value("dual/newSource", o.dualNewSource).toBool();
    o.statusBar = settings.value("window/statusBar", o.statusBar).toString();
    if (o.statusBar != "sides" && o.statusBar != "off")
        o.statusBar = QStringLiteral("window");
    o.findExistingTab = settings.value("tabs/findExistingTab", o.findExistingTab).toBool();
    o.defaultFormat = settings.value("format/default").toString();
    o.folderFormats = FolderFormats::load(settings);
    o.windowStyles = WindowStyles::load(settings);
    o.naturalSort = settings.value("sorting/natural", o.naturalSort).toBool();
    o.wordSort = settings.value("sorting/wordSort", o.wordSort).toBool();
    o.extensionsSeparately = settings.value("sorting/extensionsSeparately", o.extensionsSeparately).toBool();
    o.foldersAlphabetical = settings.value("sorting/foldersAlphabetical", o.foldersAlphabetical).toBool();
    o.sortSkipsWords = settings.value("sorting/skipWords", o.sortSkipsWords).toBool();
    o.sortSkippedWords = settings.value("sorting/skippedWords", o.sortSkippedWords).toString();
    o.copyHeadings = settings.value("names/copyHeadings", o.copyHeadings).toBool();
    o.look = ListLook::load(settings);
    o.whenExists = settings.value("files/whenExists", o.whenExists).toString();
    if (const QString sub = settings.value("files/flatSubFolders").toString();
        sub == QLatin1String("keep") || sub == QLatin1String("one"))
        o.flatSubFolders = sub;
    o.dropAction = settings.value("files/dropAction", o.dropAction).toString();
    o.useTrash = settings.value("files/useTrash", o.useTrash).toBool();
    o.selectPatterns = settings.value("select/patterns").toStringList();
    o.askBeforeMerging = settings.value("files/askMerge", o.askBeforeMerging).toBool();
    o.skipIdentical = settings.value("files/skipIdentical", o.skipIdentical).toBool();
    o.folderDragOpenMs = qBound(0, settings.value("files/dragOpenMs", o.folderDragOpenMs).toInt(), 5000);
    o.dropIntoFolders = settings.value("files/dropIntoFolders", o.dropIntoFolders).toBool();
    o.keepNotes = settings.value("files/keepNotes", o.keepNotes).toBool();
    o.keepOwner = settings.value("files/keepOwner", o.keepOwner).toBool();
    o.duplicateNames = settings.value("files/duplicateNames").toString();
    o.datedFolders = settings.value("files/datedFolders").toString();
    o.countFirst = settings.value("files/countFirst", o.countFirst).toBool();
    o.checkRoom = settings.value("files/checkRoom", o.checkRoom).toBool();
    o.onePerDrive = settings.value("files/onePerDrive", o.onePerDrive).toBool();
    o.soundWhenDone = settings.value("files/soundWhenDone", o.soundWhenDone).toBool();
    o.soundOnProblem = settings.value("files/soundOnProblem", o.soundOnProblem).toBool();
    o.thumbnailCache = settings.value("thumbnails/cache", o.thumbnailCache).toBool();
    o.recentServers = settings.value("network/recent").toStringList();
    o.thumbnailers = settings.value("thumbnails/thumbnailers", o.thumbnailers).toBool();
    o.progressWindows = settings.value("files/progressWindows", o.progressWindows).toBool();
    o.askBeforeReplacingReadOnly = settings.value("files/askReadOnly", o.askBeforeReplacingReadOnly).toBool();
    o.confirmTrash = settings.value("delete/confirmTrash", o.confirmTrash).toBool();
    o.confirmDelete = settings.value("delete/confirmDelete", o.confirmDelete).toBool();
    o.confirmEachFile = settings.value("delete/eachFile", o.confirmEachFile).toBool();
    o.confirmEachFolder = settings.value("delete/eachFolder", o.confirmEachFolder).toBool();
    o.deleteReadOnlyWithoutAsking = settings.value("delete/readOnlyWithoutAsking", o.deleteReadOnlyWithoutAsking).toBool();
    o.fullFolders = settings.value("delete/fullFolders", o.fullFolders).toString();
    o.selectNextAfterDelete = settings.value("delete/selectNext", o.selectNextAfterDelete).toBool();
    o.renameSelect = settings.value("rename/select", o.renameSelect).toString();
    if (settings.contains("rename/rules")) {
        o.renameRules = BatchRename::fromMap(settings.value("rename/rules").toMap());
    } else {
        // As 0.3.0 kept them.
        const BatchRename defaults;
        QVariantMap old = defaults.toMap();
        for (const char *key : {"mode", "script", "matchCase", "ignoreExtension", "applyWithoutMatch", "case", "extensionCase"})
            if (settings.contains(QStringLiteral("rename/") + key))
                old[key] = settings.value(QStringLiteral("rename/") + key);
        o.renameRules = BatchRename::fromMap(old);
    }
    const QVariantMap presets = settings.value("rename/presets").toMap();
    for (auto it = presets.begin(); it != presets.end(); ++it)
        o.renamePresets.insert(it.key(), BatchRename::fromMap(it.value().toMap()));
    for (const QVariant &rules : settings.value("rename/recent").toList())
        o.renameRecent << BatchRename::fromMap(rules.toMap());
    GlobalFilter &f = o.filter;
    f.showHidden = settings.value("filters/showHidden", f.showHidden).toBool();
    f.hideListed = settings.value("filters/hideListed", f.hideListed).toBool();
    f.hideNames = settings.value("filters/hideNames", f.hideNames).toBool();
    f.files = settings.value("filters/files").toString();
    f.filesRegex = settings.value("filters/filesRegex", f.filesRegex).toBool();
    f.folders = settings.value("filters/folders").toString();
    f.foldersRegex = settings.value("filters/foldersRegex", f.foldersRegex).toBool();
    f.never = settings.value("filters/never").toString();
    QuickFilter::Mode &m = o.filterMode;
    m.ignoreAccents = settings.value("filterBar/ignoreAccents", m.ignoreAccents).toBool();
    m.ignoreExtensions = settings.value("filterBar/ignoreExtensions", m.ignoreExtensions).toBool();
    m.anyWord = settings.value("filterBar/anyWord", m.anyWord).toBool();
    m.partial = settings.value("filterBar/partial", m.partial).toBool();
    m.regex = settings.value("filterBar/regex", m.regex).toBool();
    o.filterRealTime = settings.value("filterBar/realTime", o.filterRealTime).toBool();
    o.filterClearOnNavigate = settings.value("filterBar/clearOnNavigate", o.filterClearOnNavigate).toBool();
    o.filterSelectFirst = settings.value("filterBar/selectFirst", o.filterSelectFirst).toBool();
    o.findAnywhere = settings.value("find/anywhere", o.findAnywhere).toBool();
    o.findIgnoreAccents = settings.value("find/ignoreAccents", o.findIgnoreAccents).toBool();
    o.findIgnoreExtensions = settings.value("find/ignoreExtensions", o.findIgnoreExtensions).toBool();
    o.findPreferShorter = settings.value("find/preferShorter", o.findPreferShorter).toBool();
    o.findRepeatFirst = settings.value("find/repeatFirst", o.findRepeatFirst).toBool();
    o.findHighlight = settings.value("find/highlight", o.findHighlight).toBool();
    o.findScrollMarks = settings.value("find/scrollMarks", o.findScrollMarks).toBool();
    o.findKeepHighlights = settings.value("find/keepHighlights", o.findKeepHighlights).toBool();
    o.findEnterOpens = settings.value("find/enterOpens", o.findEnterOpens).toBool();
    o.findQuickKeys = settings.value("find/quickKeys", o.findQuickKeys).toBool();
    o.tree = TreeOptions::load(settings);
    o.favorites = FavoriteList::fromJson(settings.value("favorites/list").toString().toUtf8());
    o.favoritesBar = settings.value("favorites/bar", o.favoritesBar).toBool();
    o.favoritesAutoSort = settings.value("favorites/autoSort", o.favoritesAutoSort).toBool();
    o.completePaths = settings.value("completion/enabled", o.completePaths).toBool();
    o.completeLocalOnly = settings.value("completion/localOnly", o.completeLocalOnly).toBool();
    o.completePopup = settings.value("completion/popup", o.completePopup).toBool();
    o.completeOnArrows = settings.value("completion/onArrows", o.completeOnArrows).toBool();
    o.viewerKeepLast = settings.value("viewer/keepLast", o.viewerKeepLast).toBool();
    o.viewerGrid = settings.value("viewer/grid", o.viewerGrid).toBool();
    o.viewerWrap = settings.value("viewer/wrap", o.viewerWrap).toBool();
    o.viewerAutoPlay = settings.value("viewer/autoPlay", o.viewerAutoPlay).toBool();
    o.quickShowOnSpace = settings.value("viewer/quickShow", o.quickShowOnSpace).toBool();
    o.picturesInViewer = settings.value("imageViewer/openPictures", o.picturesInViewer).toBool();
    o.browseArchives = settings.value("archives/browse", o.browseArchives).toBool();
    o.autoFolderSizes = settings.value("list/autoFolderSizes", o.autoFolderSizes).toBool();
    o.shiftWheelHistory = settings.value("list/shiftWheelHistory", o.shiftWheelHistory).toBool();
    o.parentItem = settings.value("list/parentItem", o.parentItem).toBool();
    o.clickToRename = settings.value("rename/onClick", o.clickToRename).toBool();
    // None at all is a choice too.
    if (settings.contains("labels"))
        o.labels = Labels::fromText(settings.value("labels").toString());
    o.renameNumbers = settings.value("rename/numbers", o.renameNumbers).toBool();
    o.renameSuggests = settings.value("rename/suggests", o.renameSuggests).toBool();
    o.selectFirst = settings.value("select/first", o.selectFirst).toBool();
    o.selectArrivals = settings.value("select/arrivals", o.selectArrivals).toBool();
    o.newAtEnd = settings.value("sort/newAtEnd", o.newAtEnd).toBool();
    o.singleClickOpens = settings.value("mouse/singleClick", o.singleClickOpens).toBool();
    const auto button = [&](const char *key, ListMouseOptions::Action fallback) {
        return ListMouseOptions::action(settings.value(key).toString(), fallback);
    };
    o.mouse.left = button("mouse/powerLeft", o.mouse.left);
    o.mouse.middle = button("mouse/powerMiddle", o.mouse.middle);
    o.mouse.right = button("mouse/powerRight", o.mouse.right);
    o.mouse.hoverSelect = qBound(0, settings.value("mouse/hoverSelect", o.mouse.hoverSelect).toInt(), 5000);
    o.mouse.hoverUnderline = settings.value("mouse/hoverUnderline", o.mouse.hoverUnderline).toBool();
    o.mouse.lassoNames = settings.value("mouse/lassoNames", o.mouse.lassoNames).toBool();
    o.detailTips = settings.value("list/detailTips", o.detailTips).toBool();
    o.startupOpens = settings.value("startup/opens", o.startupOpens).toString();
    if (o.startupOpens != "all" && o.startupOpens != "layout")
        o.startupOpens = QStringLiteral("last");
    o.startupLayout = settings.value("startup/layout").toString();
    o.historyRecord = settings.value("history/record", o.historyRecord).toBool();
    o.historyArchives = settings.value("history/archives", o.historyArchives).toBool();
    o.historySkipTransit = settings.value("history/skipTransit", o.historySkipTransit).toBool();
    o.recentSize = qBound(1, settings.value("history/recentSize", o.recentSize).toInt(), 100);
    o.logOperations = settings.value("log/operations", o.logOperations).toBool();
    o.logLimit = qBound(10, settings.value("log/limit", o.logLimit).toInt(), 100000);
    o.frequentShow = settings.value("history/frequent", o.frequentShow).toBool();
    o.rootMenuFavorites = settings.value("location/rootFavorites", o.rootMenuFavorites).toBool();
    o.rootMenuDrives = settings.value("location/rootDrives", o.rootMenuDrives).toBool();
    o.rootMenuEmptyDrives = settings.value("location/rootEmptyDrives", o.rootMenuEmptyDrives).toBool();
    o.rootMenuSystem = settings.value("location/rootSystem", o.rootMenuSystem).toBool();
    if (settings.contains("location/buttons")) {
        // Kept as one line, so turning them all off is kept too.
        const QStringList ids = locationButtonIds();
        o.locationButtons = settings.value("location/buttons").toString().split(',', Qt::SkipEmptyParts);
        o.locationButtons.removeIf([&ids](const QString &id) { return !ids.contains(id); });
    }
    o.frequentMinimum = qBound(1, settings.value("history/frequentMinimum", o.frequentMinimum).toInt(), 100);
    o.frequentExclusions = settings.value("history/frequentExclusions").toStringList();
    o.imageViewerEnlarge = settings.value("imageViewer/enlarge", o.imageViewerEnlarge).toBool();
    o.soundVolume = qBound(0, settings.value("soundPlayer/volume", o.soundVolume).toInt(), 100);
    o.soundsInPlayer = settings.value("soundPlayer/openSounds", o.soundsInPlayer).toBool();
    o.textInQuickShow = settings.value("viewer/unknownText", o.textInQuickShow).toBool();
    o.viewerLinked = settings.value("imageViewer/linked", o.viewerLinked).toBool();
    o.viewerWheelSteps = settings.value("imageViewer/wheelSteps", o.viewerWheelSteps).toBool();
    o.viewerEdgeClicks = settings.value("imageViewer/edgeClicks", o.viewerEdgeClicks).toBool();
    o.viewerDoubleClick = settings.value("imageViewer/doubleClick", o.viewerDoubleClick).toString();
    o.viewerMiddleClick = settings.value("imageViewer/middleClick", o.viewerMiddleClick).toString();
    o.viewerInfo = settings.value("imageViewer/info", o.viewerInfo).toBool();
    o.viewerHistogram = settings.value("imageViewer/histogram", o.viewerHistogram).toBool();
    o.slideSeconds = qBound(1, settings.value("imageViewer/slideSeconds", o.slideSeconds).toInt(), 3600);
    o.slidesRandom = settings.value("imageViewer/slidesRandom", o.slidesRandom).toBool();
    o.slidesRepeat = settings.value("imageViewer/slidesRepeat", o.slidesRepeat).toBool();
    o.slidesFade = settings.value("imageViewer/slidesFade", o.slidesFade).toBool();
    o.imageConverters = settings.value("viewer/converters").toStringList();
    o.useImageMagick = settings.value("viewer/imageMagick", o.useImageMagick).toBool();
    o.viewerExclusions = settings.value("viewer/exclusions", o.viewerExclusions).toStringList();
    o.viewerSkipNetwork = settings.value("viewer/skipNetwork", o.viewerSkipNetwork).toBool();
    const int aliases = settings.beginReadArray("aliases");
    for (int i = 0; i < aliases; ++i) {
        settings.setArrayIndex(i);
        const FolderAliases::Alias alias{settings.value("name").toString(), settings.value("path").toString()};
        if (FolderAliases::nameError(alias.name).isEmpty() && !alias.path.isEmpty())
            o.aliases << alias;
    }
    settings.endArray();
    o.folderPairs = FolderPairs::load(settings);
    o.createThen = settings.value("createFolder/then", o.createThen).toString();
    o.createSeveral = settings.value("createFolder/several", o.createSeveral).toBool();
    o.createNames = settings.value("createFolder/names").toStringList();
    o.copyNamesOneLine = settings.value("clipboard/oneLine", o.copyNamesOneLine).toBool();
    o.nameFormats = settings.value("clipboard/nameFormats").toStringList();
    const int rules = settings.beginReadArray("tabColorRules");
    for (int i = 0; i < rules; ++i) {
        settings.setArrayIndex(i);
        const ColorRule rule{settings.value("pattern").toString(), settings.value("color").toString()};
        if (!rule.pattern.isEmpty() && !rule.color.isEmpty())
            o.colorRules << rule;
    }
    settings.endArray();
    const int icons = settings.beginReadArray("fileIcons");
    for (int i = 0; i < icons; ++i) {
        settings.setArrayIndex(i);
        const FileIcons::Rule rule{settings.value("kind").toString(), settings.value("icon").toString()};
        if (!rule.kind.isEmpty() && !rule.icon.isEmpty())
            o.fileIcons << rule;
    }
    settings.endArray();
    return o;
}

void TabOptions::save(QSettings &settings) const {
    settings.setValue("tabs/position", kPositions[int(position)]);
    sizing.save(settings);
    settings.setValue("tabs/folderIcons", tabFolderIcons);
    settings.setValue("tabs/updateBackground", updateBackgroundTabs);
    settings.setValue("tabs/dragSwitchMs", tabDragSwitchMs);
    settings.setValue("tabs/numbers", tabNumbers);
    settings.setValue("tabs/driveNames", tabDriveNames);
    settings.setValue("tabs/shorten", tabShortening == FolderTabBar::Shortening::End    ? "end"
                                      : tabShortening == FolderTabBar::Shortening::Fade ? "fade"
                                                                                        : "middle");
    settings.setValue("tabs/newTabButton", newTabButton);
    settings.setValue("tabs/openNextToCurrent", openNextToCurrent);
    settings.setValue("tabs/closeButtons", closeButtons);
    settings.setValue("tabs/doubleClickCloses", doubleClickCloses);
    settings.setValue("tabs/closeWindowWithLastTab", closeWindowWithLastTab);
    settings.setValue("tabs/closeOnEject", closeTabsOnEject);
    settings.setValue("tabs/ctrlTabSwitcher", ctrlTabSwitcher);
    settings.setValue("window/tabMovesThroughWindow", tabMovesThroughWindow);
    settings.setValue("window/title", windowTitle);
    settings.setValue("window/titleShowsLayout", titleShowsLayout);
    settings.setValue("window/statusBar", statusBar);
    settings.setValue("window/appearance", appearance);
    settings.setValue("window/textSize", textSize);
    settings.setValue("dual/opens", dualOpens);
    settings.setValue("dual/folder", dualFolder);
    settings.setValue("dual/group", dualGroup);
    settings.setValue("dual/newSource", dualNewSource);
    settings.setValue("tabs/findExistingTab", findExistingTab);
    if (!defaultFormat.isEmpty())
        settings.setValue("format/default", defaultFormat);
    folderFormats.save(settings);
    windowStyles.save(settings);
    settings.setValue("sorting/natural", naturalSort);
    settings.setValue("sorting/wordSort", wordSort);
    settings.setValue("sorting/extensionsSeparately", extensionsSeparately);
    settings.setValue("sorting/foldersAlphabetical", foldersAlphabetical);
    settings.setValue("sorting/skipWords", sortSkipsWords);
    settings.setValue("sorting/skippedWords", sortSkippedWords);
    settings.setValue("names/copyHeadings", copyHeadings);
    look.save(settings);
    settings.setValue("files/whenExists", whenExists);
    settings.setValue("files/flatSubFolders", flatSubFolders);
    settings.setValue("files/dropAction", dropAction);
    settings.setValue("files/useTrash", useTrash);
    settings.setValue("select/patterns", selectPatterns);
    settings.setValue("files/askMerge", askBeforeMerging);
    settings.setValue("files/skipIdentical", skipIdentical);
    settings.setValue("files/onePerDrive", onePerDrive);
    settings.setValue("files/soundWhenDone", soundWhenDone);
    settings.setValue("files/soundOnProblem", soundOnProblem);
    settings.setValue("files/dragOpenMs", folderDragOpenMs);
    settings.setValue("files/dropIntoFolders", dropIntoFolders);
    settings.setValue("files/keepNotes", keepNotes);
    settings.setValue("files/keepOwner", keepOwner);
    settings.setValue("files/duplicateNames", duplicateNames);
    settings.setValue("files/datedFolders", datedFolders);
    settings.setValue("files/countFirst", countFirst);
    settings.setValue("files/checkRoom", checkRoom);
    settings.setValue("thumbnails/cache", thumbnailCache);
    settings.setValue("network/recent", recentServers);
    settings.setValue("thumbnails/thumbnailers", thumbnailers);
    settings.setValue("files/progressWindows", progressWindows);
    settings.setValue("files/askReadOnly", askBeforeReplacingReadOnly);
    settings.setValue("delete/confirmTrash", confirmTrash);
    settings.setValue("delete/confirmDelete", confirmDelete);
    settings.setValue("delete/eachFile", confirmEachFile);
    settings.setValue("delete/eachFolder", confirmEachFolder);
    settings.setValue("delete/readOnlyWithoutAsking", deleteReadOnlyWithoutAsking);
    settings.setValue("delete/fullFolders", fullFolders);
    settings.setValue("delete/selectNext", selectNextAfterDelete);
    settings.setValue("rename/select", renameSelect);
    for (const char *key : {"mode", "script", "matchCase", "ignoreExtension", "applyWithoutMatch", "case", "extensionCase"})
        settings.remove(QStringLiteral("rename/") + key);
    BatchRename last = renameRules;
    last.find.clear();
    last.replace.clear();
    for (BatchRename &step : last.earlier) {
        step.find.clear();
        step.replace.clear();
    }
    settings.setValue("rename/rules", last.toMap());
    QVariantMap presets;
    for (auto it = renamePresets.begin(); it != renamePresets.end(); ++it)
        presets.insert(it.key(), it.value().toMap());
    settings.setValue("rename/presets", presets);
    QVariantList recent;
    for (const BatchRename &rules : renameRecent)
        recent << rules.toMap();
    settings.setValue("rename/recent", recent);
    settings.setValue("filters/showHidden", filter.showHidden);
    settings.setValue("filters/hideListed", filter.hideListed);
    settings.setValue("filters/hideNames", filter.hideNames);
    settings.setValue("filters/files", filter.files);
    settings.setValue("filters/filesRegex", filter.filesRegex);
    settings.setValue("filters/folders", filter.folders);
    settings.setValue("filters/foldersRegex", filter.foldersRegex);
    settings.setValue("filters/never", filter.never);
    settings.setValue("filterBar/ignoreAccents", filterMode.ignoreAccents);
    settings.setValue("filterBar/ignoreExtensions", filterMode.ignoreExtensions);
    settings.setValue("filterBar/anyWord", filterMode.anyWord);
    settings.setValue("filterBar/partial", filterMode.partial);
    settings.setValue("filterBar/regex", filterMode.regex);
    settings.setValue("filterBar/realTime", filterRealTime);
    settings.setValue("filterBar/clearOnNavigate", filterClearOnNavigate);
    settings.setValue("filterBar/selectFirst", filterSelectFirst);
    settings.setValue("find/anywhere", findAnywhere);
    settings.setValue("find/ignoreAccents", findIgnoreAccents);
    settings.setValue("find/ignoreExtensions", findIgnoreExtensions);
    settings.setValue("find/preferShorter", findPreferShorter);
    settings.setValue("find/repeatFirst", findRepeatFirst);
    settings.setValue("find/highlight", findHighlight);
    settings.setValue("find/scrollMarks", findScrollMarks);
    settings.setValue("find/keepHighlights", findKeepHighlights);
    settings.setValue("find/enterOpens", findEnterOpens);
    settings.setValue("find/quickKeys", findQuickKeys);
    tree.save(settings);
    settings.setValue("favorites/list", QString::fromUtf8(favorites.toJson()));
    settings.setValue("favorites/bar", favoritesBar);
    settings.setValue("favorites/autoSort", favoritesAutoSort);
    settings.setValue("completion/enabled", completePaths);
    settings.setValue("completion/localOnly", completeLocalOnly);
    settings.setValue("completion/popup", completePopup);
    settings.setValue("completion/onArrows", completeOnArrows);
    settings.setValue("viewer/keepLast", viewerKeepLast);
    settings.setValue("viewer/wrap", viewerWrap);
    settings.setValue("viewer/grid", viewerGrid);
    settings.setValue("viewer/autoPlay", viewerAutoPlay);
    settings.setValue("viewer/quickShow", quickShowOnSpace);
    settings.setValue("imageViewer/openPictures", picturesInViewer);
    settings.setValue("archives/browse", browseArchives);
    settings.setValue("list/autoFolderSizes", autoFolderSizes);
    settings.setValue("list/shiftWheelHistory", shiftWheelHistory);
    settings.setValue("list/parentItem", parentItem);
    settings.setValue("rename/onClick", clickToRename);
    settings.setValue("rename/numbers", renameNumbers);
    settings.setValue("labels", Labels::toText(labels));
    settings.setValue("rename/suggests", renameSuggests);
    settings.setValue("select/first", selectFirst);
    settings.setValue("select/arrivals", selectArrivals);
    settings.setValue("sort/newAtEnd", newAtEnd);
    settings.setValue("mouse/singleClick", singleClickOpens);
    settings.setValue("mouse/powerLeft", ListMouseOptions::id(mouse.left));
    settings.setValue("mouse/powerMiddle", ListMouseOptions::id(mouse.middle));
    settings.setValue("mouse/powerRight", ListMouseOptions::id(mouse.right));
    settings.setValue("mouse/hoverSelect", mouse.hoverSelect);
    settings.setValue("mouse/hoverUnderline", mouse.hoverUnderline);
    settings.setValue("mouse/lassoNames", mouse.lassoNames);
    settings.setValue("list/detailTips", detailTips);
    settings.setValue("startup/opens", startupOpens);
    settings.setValue("startup/layout", startupLayout);
    settings.setValue("history/record", historyRecord);
    settings.setValue("history/archives", historyArchives);
    settings.setValue("history/skipTransit", historySkipTransit);
    settings.setValue("history/recentSize", recentSize);
    settings.setValue("log/operations", logOperations);
    settings.setValue("log/limit", logLimit);
    settings.setValue("history/frequent", frequentShow);
    settings.setValue("location/buttons", locationButtons.join(','));
    settings.setValue("location/rootFavorites", rootMenuFavorites);
    settings.setValue("location/rootDrives", rootMenuDrives);
    settings.setValue("location/rootEmptyDrives", rootMenuEmptyDrives);
    settings.setValue("location/rootSystem", rootMenuSystem);
    settings.setValue("history/frequentMinimum", frequentMinimum);
    settings.setValue("history/frequentExclusions", frequentExclusions);
    settings.setValue("imageViewer/enlarge", imageViewerEnlarge);
    settings.setValue("soundPlayer/volume", soundVolume);
    settings.setValue("soundPlayer/openSounds", soundsInPlayer);
    settings.setValue("viewer/unknownText", textInQuickShow);
    settings.setValue("imageViewer/linked", viewerLinked);
    settings.setValue("imageViewer/wheelSteps", viewerWheelSteps);
    settings.setValue("imageViewer/edgeClicks", viewerEdgeClicks);
    settings.setValue("imageViewer/doubleClick", viewerDoubleClick);
    settings.setValue("imageViewer/middleClick", viewerMiddleClick);
    settings.setValue("imageViewer/info", viewerInfo);
    settings.setValue("imageViewer/histogram", viewerHistogram);
    settings.setValue("imageViewer/slideSeconds", slideSeconds);
    settings.setValue("imageViewer/slidesRandom", slidesRandom);
    settings.setValue("imageViewer/slidesRepeat", slidesRepeat);
    settings.setValue("imageViewer/slidesFade", slidesFade);
    settings.setValue("viewer/converters", imageConverters);
    settings.setValue("viewer/imageMagick", useImageMagick);
    settings.setValue("viewer/exclusions", viewerExclusions);
    settings.setValue("viewer/skipNetwork", viewerSkipNetwork);
    settings.remove("aliases");
    settings.beginWriteArray("aliases", int(aliases.size()));
    for (int i = 0; i < aliases.size(); ++i) {
        settings.setArrayIndex(i);
        settings.setValue("name", aliases.at(i).name);
        settings.setValue("path", aliases.at(i).path);
    }
    settings.endArray();
    FolderPairs::save(settings, folderPairs);
    settings.setValue("createFolder/then", createThen);
    settings.setValue("createFolder/several", createSeveral);
    settings.setValue("createFolder/names", createNames);
    settings.setValue("clipboard/oneLine", copyNamesOneLine);
    settings.setValue("clipboard/nameFormats", nameFormats);
    settings.remove("tabColorRules");
    settings.beginWriteArray("tabColorRules", int(colorRules.size()));
    for (int i = 0; i < colorRules.size(); ++i) {
        settings.setArrayIndex(i);
        settings.setValue("pattern", colorRules.at(i).pattern);
        settings.setValue("color", colorRules.at(i).color);
    }
    settings.endArray();
    settings.remove("fileIcons");
    settings.beginWriteArray("fileIcons", int(fileIcons.size()));
    for (int i = 0; i < fileIcons.size(); ++i) {
        settings.setArrayIndex(i);
        settings.setValue("kind", fileIcons.at(i).kind);
        settings.setValue("icon", fileIcons.at(i).icon);
    }
    settings.endArray();
}

bool TabOptions::ColorRule::matches(const QString &path) const {
    return matchesFolder(pattern, path);
}

QString TabOptions::expandPattern(const QString &pattern) {
    QString base = pattern.trimmed();
    base = base.startsWith('~') ? FolderAliases::expand(base) : base;
    if (base.endsWith('/') && base.size() > 1)
        base.chop(1);
    return base;
}

bool TabOptions::isUnder(const QString &base, const QString &path) {
    if (base.isEmpty())
        return false;
    // * may cross folder boundaries, so "~/Work/*" covers everything below.
    const auto options = QRegularExpression::NonPathWildcardConversion;
    for (const QString &candidate : {base, base == "/" ? QString("/*") : base + "/*"}) {
        const QRegularExpression re(QRegularExpression::wildcardToRegularExpression(candidate, options));
        if (re.match(path).hasMatch())
            return true;
    }
    return false;
}

bool TabOptions::matchesFolder(const QString &pattern, const QString &path) {
    return isUnder(expandPattern(pattern), path);
}

QString TabOptions::colorFor(const QString &path) const {
    for (const ColorRule &rule : colorRules)
        if (rule.matches(path))
            return rule.color;
    return {};
}

void TabOptions::setColorRule(const QString &pattern, const QString &color) {
    colorRules.removeIf([&](const ColorRule &rule) { return rule.pattern == pattern; });
    if (!color.isEmpty())
        colorRules.prepend({pattern, color});
}

RenameDelegate::Selection TabOptions::renameSelection() const {
    for (int i = 0; i < 5; ++i)
        if (renameSelect == kRenameSelections[i])
            return RenameDelegate::Selection(i);
    return RenameDelegate::Selection::Stem;
}

QString TabOptions::renameSelectId(RenameDelegate::Selection selection) {
    return kRenameSelections[int(selection)];
}

FindOptions TabOptions::findOptions() const {
    FindOptions f;
    f.anywhere = findAnywhere;
    f.ignoreAccents = findIgnoreAccents;
    f.ignoreExtensions = findIgnoreExtensions;
    f.preferShorter = findPreferShorter;
    f.repeatFirst = findRepeatFirst;
    f.highlight = findHighlight;
    f.scrollMarks = findScrollMarks;
    f.keepHighlights = findKeepHighlights;
    f.enterOpens = findEnterOpens;
    f.quickKeys = findQuickKeys;
    return f;
}

void TabOptions::rememberRename(const BatchRename &rules) {
    const QVariantMap key = rules.toMap();
    renameRecent.removeIf([&](const BatchRename &r) { return r.toMap() == key; });
    renameRecent.prepend(rules);
    while (renameRecent.size() > 10)
        renameRecent.removeLast();
}

QStringList TabOptions::locationButtonIds() {
    return {QStringLiteral("back"),  QStringLiteral("forward"), QStringLiteral("up"),
            QStringLiteral("other"), QStringLiteral("swap"),    QStringLiteral("dual"),
            QStringLiteral("close")};
}
