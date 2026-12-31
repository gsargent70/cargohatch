QT += core gui widgets printsupport concurrent dbus multimedia multimediawidgets qml gui-private network

CONFIG += c++17 release
TARGET = cargohatch
TEMPLATE = app

# Camera RAW files (VWR-08); the thread-safe build, as previews load on worker
# threads. libarchive reads archives as folders (ARC-01) and writes new ones (ARC-02).
# TagLib reads and changes the tags in music (FCMD-06).
CONFIG += link_pkgconfig
PKGCONFIG += libraw_r libarchive taglib zlib

HEADERS += \
    src/backgroundsave.h \
    src/settingsfile.h \
    src/breadcrumb.h \
    src/terminal.h \
    src/filedrag.h \
    src/filedisplay.h \
    src/filemodel.h \
    src/fileops.h \
    src/fileops_p.h \
    src/favoritesdialog.h \
    src/favoritesbar.h \
    src/favorites.h \
    src/treeoptions.h \
    src/tabsizedialog.h \
    src/updaterule.h \
    src/updatecopydialog.h \
    src/mountwatcher.h \
    src/drives.h \
    src/notify.h \
    src/sounds.h \
    src/afterjobs.h \
    src/viewerexclusions.h \
    src/foldertreemodel.h \
    src/foldertree.h \
    src/frozentreeview.h \
    src/updates.h \
    src/appimage.h \
    src/pathcompleter.h \
    src/preview.h src/officepages.h src/model3d.h src/zipdevice.h src/slicedfile.h src/modelpicture.h src/modelview.h \
    src/batchrename.h \
    src/nameparts.h \
    src/placeedit.h \
    src/renamedialog.h \
    src/viewerpane.h src/imageview.h src/imageviewer.h src/archives.h src/archivedialog.h src/checkouts.h src/zipdirectory.h src/devices.h src/foldersize.h src/networkplaces.h src/typesummary.h src/listing.h src/attributes.h src/checksums.h src/checksumdialog.h src/applications.h src/openwithdialog.h src/trash.h src/trashdialog.h src/instance.h src/propertiesdialog.h src/preferencesdialog.h src/folderhistory.h src/autostart.h src/tabcolorsdialog.h src/passwordprompt.h src/imageformats.h src/imageconvert.h src/convertdialog.h src/splitjoin.h src/splitdialog.h src/imageconverters.h src/soundplayer.h src/quickshow.h src/finder.h src/findpanel.h src/utilitypanel.h src/duplicates.h src/duplicatespanel.h src/sync.h src/syncpanel.h src/collections.h src/leftbehind.h src/operationlog.h src/logpanel.h src/jobs.h src/jobsbar.h src/thumbnails.h \
    src/folderaliases.h \
    src/aliasdialog.h src/folderpairs.h src/folderpairsdialog.h \
    src/aboutdialog.h \
    src/shortcutsdialog.h \
    src/guidewindow.h \
    src/quickfilter.h \
    src/copynames.h \
    src/namematch.h \
    src/findbar.h \
    src/nameformat.h \
    src/globalfilter.h \
    src/fileclipboard.h \
    src/createfolder.h \
    src/folderpicker.h \
    src/operationrunner.h \
    src/progresswindow.h \
    src/renamedelegate.h \
    src/replacedialog.h \
    src/selectpattern.h \
    src/filefilter.h \
    src/filtereditor.h \
    src/filterdialogs.h \
    src/filterscan.h \
    src/grouping.h \
    src/ownorder.h \
    src/textmatch.h \
    src/filesortproxy.h \
    src/tiledelegate.h \
    src/viewformat.h \
    src/windowstyle.h \
    src/formatfilter.h \
    src/folderformats.h \
    src/foldertab.h \
    src/listmouse.h src/listlook.h src/thumbmakers.h src/filefacts.h src/renamescope.h src/namecodes.h src/labels.h src/labelsdialog.h src/filetags.h src/tagspanel.h src/waveform.h src/thumbdelegate.h src/lookdialogs.h \
    src/history.h \
    src/icons.h src/fileicons.h src/fileiconsdialog.h \
    src/listermanager.h \
    src/listerstate.h \
    src/mainwindow.h \
    src/savedsets.h \
    src/tabbar.h \
    src/taboptions.h \
    src/tabswitcher.h \
    src/quickgo.h \
    src/helphere.h \
    src/helpsearch.h \
    src/textsize.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/backgroundsave.cpp \
    src/settingsfile.cpp \
    src/breadcrumb.cpp \
    src/terminal.cpp \
    src/filedrag.cpp \
    src/filedisplay.cpp \
    src/filemodel.cpp \
    src/fileops.cpp \
    src/fileops_archives.cpp \
    src/favoritesdialog.cpp \
    src/favoritesbar.cpp \
    src/favorites.cpp \
    src/treeoptions.cpp \
    src/tabsizedialog.cpp \
    src/updaterule.cpp \
    src/updatecopydialog.cpp \
    src/mountwatcher.cpp \
    src/drives.cpp \
    src/notify.cpp \
    src/sounds.cpp \
    src/afterjobs.cpp \
    src/viewerexclusions.cpp \
    src/foldertreemodel.cpp \
    src/foldertree.cpp \
    src/frozentreeview.cpp \
    src/updates.cpp \
    src/appimage.cpp \
    src/pathcompleter.cpp \
    src/preview.cpp src/officepages.cpp src/model3d.cpp src/zipdevice.cpp src/slicedfile.cpp src/modelpicture.cpp src/modelview.cpp \
    src/batchrename.cpp \
    src/nameparts.cpp \
    src/placeedit.cpp \
    src/renamedialog.cpp \
    src/viewerpane.cpp src/imageview.cpp src/imageviewer.cpp src/archives.cpp src/archivedialog.cpp src/checkouts.cpp src/zipdirectory.cpp src/devices.cpp src/foldersize.cpp src/networkplaces.cpp src/typesummary.cpp src/listing.cpp src/attributes.cpp src/checksums.cpp src/checksumdialog.cpp src/applications.cpp src/openwithdialog.cpp src/trash.cpp src/trashdialog.cpp src/instance.cpp src/propertiesdialog.cpp src/preferencesdialog.cpp src/folderhistory.cpp src/autostart.cpp src/tabcolorsdialog.cpp src/preferencepages.cpp src/passwordprompt.cpp src/imageformats.cpp src/imageconvert.cpp src/convertdialog.cpp src/splitjoin.cpp src/splitdialog.cpp src/imageconverters.cpp src/soundplayer.cpp src/quickshow.cpp src/finder.cpp src/findpanel.cpp src/utilitypanel.cpp src/duplicates.cpp src/duplicatespanel.cpp src/sync.cpp src/syncpanel.cpp src/collections.cpp src/leftbehind.cpp src/operationlog.cpp src/logpanel.cpp src/jobs.cpp src/jobsbar.cpp src/thumbnails.cpp \
    src/folderaliases.cpp \
    src/aliasdialog.cpp src/folderpairs.cpp src/folderpairsdialog.cpp \
    src/aboutdialog.cpp \
    src/shortcutsdialog.cpp \
    src/guidewindow.cpp \
    src/quickfilter.cpp \
    src/copynames.cpp \
    src/namematch.cpp \
    src/findbar.cpp \
    src/nameformat.cpp \
    src/globalfilter.cpp \
    src/fileclipboard.cpp \
    src/createfolder.cpp \
    src/folderpicker.cpp \
    src/operationrunner.cpp \
    src/progresswindow.cpp \
    src/renamedelegate.cpp \
    src/replacedialog.cpp \
    src/selectpattern.cpp \
    src/filefilter.cpp \
    src/filtereditor.cpp \
    src/filterdialogs.cpp \
    src/filterscan.cpp \
    src/grouping.cpp \
    src/ownorder.cpp \
    src/textmatch.cpp \
    src/filesortproxy.cpp \
    src/tiledelegate.cpp \
    src/viewformat.cpp \
    src/windowstyle.cpp \
    src/formatfilter.cpp \
    src/folderformats.cpp \
    src/foldertab.cpp \
    src/listmouse.cpp src/listlook.cpp src/thumbmakers.cpp src/filefacts.cpp src/renamescope.cpp src/namecodes.cpp src/labels.cpp src/labelsdialog.cpp src/filetags.cpp src/tagspanel.cpp src/waveform.cpp src/thumbdelegate.cpp src/lookdialogs.cpp \
    src/foldertab_view.cpp \
    src/history.cpp \
    src/icons.cpp src/fileicons.cpp src/fileiconsdialog.cpp \
    src/listermanager.cpp \
    src/listerstate.cpp \
    src/mainwindow.cpp \
    src/mainwindow_actions.cpp \
    src/mainwindow_files.cpp \
    src/mainwindow_panels.cpp \
    src/mainwindow_menus.cpp \
    src/mainwindow_drives.cpp \
    src/savedsets.cpp \
    src/tabbar.cpp \
    src/taboptions.cpp \
    src/tabswitcher.cpp \
    src/quickgo.cpp \
    src/helphere.cpp \
    src/helpsearch.cpp \
    src/textsize.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc

# The test-control channel (docs/TEST-CONTROL.md): only in builds made with
# `bin/build --test-control`, never in the package.
testcontrol {
    QT += testlib network
    DEFINES += CARGOHATCH_TEST_CONTROL
    HEADERS += src/testcontrol.h
    SOURCES += src/testcontrol.cpp
}
