#include "helphere.h"

#include "preferencesdialog.h"

#include <QHash>
#include <QWidget>

namespace HelpHere {

QList<QPair<QString, QString>> sections() {
    // The guide is in English only, so the headings are too.
    return {
        {"MainWindow", "The window"},
        {"FolderTab", "Seeing your files"},
        {"Breadcrumb", "The location bar"},
        {"FilterBar", "The filter bar"},
        {"FindBar", "Find as you type"},
        {"FolderTree", "The folder tree"},
        {"ViewerPane", "The viewer pane"},
        {"FindPanel", "Finding files"},
        {"SyncPanel", "Synchronising folders"},
        {"DuplicatesPanel", "Finding duplicates"},
        {"LogPanel", "Undo and the log"},
        {"TagsPanel", "Tags in files"},
        {"JobsBar", "The jobs bar and the progress window"},
        {"ProgressWindow", "The jobs bar and the progress window"},
        {"TabSwitcher", "Tabs"},
        {"QuickGo", "Quick Go"},
        {"QuickShow", "QuickShow"},
        {"SoundPlayer", "Playing sounds"},
        {"LabelsDialog", "Labels and comments"},
        {"CommentDialog", "Labels and comments"},
        {"SplitDialog", "Splitting and joining files"},
        {"JoinDialog", "Splitting and joining files"},
        {"TypeSummaryDialog", "What kinds of files take up the space"},
        {"ListingDialog", "Columns"},
        {"ImageViewer", "The image viewer"},
        {"PreferencesDialog", "Settings"},
        {"RenameDialog", "Several items: Rename Several"},
        {"ReplaceDialog", "When a name is taken"},
        {"PropertiesDialog", "Properties"},
        {"FavoritesDialog", "Favourites"},
        {"FolderPairsDialog", "Paired folders"},
        {"FilterDialog", "Filters"},
        {"FormatFilterDialog", "Folder formats"},
        {"GlobalFilterDialog", "Hidden files"},
        {"SelectPatternDialog", "Selecting"},
        {"WindowStylesDialog", "Window styles"},
        {"ColumnLooksDialog", "Columns"},
        {"DetailFieldsDialog", "Columns"},
        {"FileIconsDialog", "Icons for kinds of files"},
        {"ThemeIconDialog", "Icons for kinds of files"},
        {"NameFormatDialog", "The clipboard"},
        {"ViewerExclusionsDialog", "The viewer pane"},
        {"TreeOptionsDialog", "The folder tree"},
        {"UpdateCopyDialog", "Only what's new or changed"},
        {"ImageConvertersDialog", "Kinds of pictures"},
        {"ConvertDialog", "Converting pictures"},
        {"FolderFormatsDialog", "Folder formats"},
        {"FormatPatternDialog", "Folder formats"},
        {"FormatContentDialog", "Folder formats"},
        {"TabSizeDialog", "Tab groups"},
        {"TabColorsDialog", "Naming and colouring tabs"},
        {"CreateFolderDialog", "Creating folders and files, and opening a terminal"},
        {"TrashDialog", "Deleting"},
        {"ChecksumDialog", "Checksums"},
        {"AliasDialog", "Folder aliases"},
        {"AliasEditDialog", "Folder aliases"},
        {"ArchiveDialog", "Making archives"},
        {"OpenWithDialog", "Opening things"},
        {"ChooseFolderDialog", "To the other side, or anywhere"},
        {"ShortcutsDialog", "The keyboard in the window"},
    };
}

QString headingFor(const QWidget *widget) {
    static const QHash<QString, QString> byClass = [] {
        QHash<QString, QString> table;
        for (const auto &[name, heading] : sections())
            table.insert(name, heading);
        return table;
    }();
    for (const QWidget *w = widget; w; w = w->parentWidget()) {
        if (auto *prefs = qobject_cast<const PreferencesDialog *>(w)) {
            const QString page = prefs->guideHeading();
            if (!page.isEmpty())
                return page;
        }
        const QString heading = byClass.value(QString::fromLatin1(w->metaObject()->className()));
        if (!heading.isEmpty())
            return heading;
    }
    return {};
}

} // namespace HelpHere
