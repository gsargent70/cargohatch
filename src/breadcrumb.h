#pragma once

#include <QList>
#include <QSet>
#include <QWidget>

#include "devices.h"
#include "favorites.h"
#include "globalfilter.h"
#include "pathcompleter.h"

class QHBoxLayout;
class QLineEdit;
class QMenu;
class QStackedLayout;
class QToolButton;

// One clickable piece of a path in the location bar.
struct Crumb {
    QString label;
    QString path;
    // A ghost crumb is a folder below the current one that the user came up
    // from; it stays visible, dimmed, so they can step back down (NAV-02).
    bool ghost = false;
};

// NAV-20: what the first › menu, the one for /, lists besides its folders.
struct RootMenuOptions {
    bool favorites = true;
    bool drives = true;
    // Phones and cameras not opened yet.
    bool emptyDrives = false;
    // /bin, /boot, /dev, /etc, /proc, /sys, /usr and the like.
    bool systemFolders = false;
};

// The breadcrumb location bar (NAV-02). Each folder in the path is a button;
// the arrow after it lists that folder's sub-folders. Clicking the empty part
// of the bar, or calling startEditing(), swaps it for a text field, where paths
// are completed (NAV-03) and may start with an alias (NAV-07).
class Breadcrumb : public QWidget {
    Q_OBJECT

public:
    explicit Breadcrumb(QWidget *parent = nullptr);

    void setPath(const QString &path, const QString &ghost = {});
    QString path() const { return m_path; }
    class FileDropTarget *dropTarget() const { return m_drops; }

    // Leaves hidden folders out of the sub-folder menus (FILT-03).
    void setGlobalFilter(const GlobalFilter &filter);
    // NAV-04: archive files in the folder menus too, to go into.
    void setArchivesShown(bool shown) { m_archivesShown = shown; }
    // NAV-20: what the menu for / lists, and the favourites it may list.
    void setRootMenu(const RootMenuOptions &options, const QList<Favorite> &favorites);
    struct Place {
        enum class Kind { Favorite, Drive, Device };
        Kind kind;
        QString label;
        QString path;
        // A device not opened yet, mounted when chosen.
        bool waiting = false;
    };
    // The favourites, drives and devices the menu for / lists before its
    // folders: folder favourites (from branches too) by their names, then
    // the `drives` (mount points), then the `devices` (those not opened yet
    // only with emptyDrives).
    static QList<Place> rootPlaces(const RootMenuOptions &options, const QList<Favorite> &favorites,
                                   const QStringList &drives, const QList<Devices::Device> &devices);
    // Whether `name`, a folder in /, is one the system is spread over.
    static bool isSystemFolder(const QString &name);
    // For tests: the mount points to list as drives, instead of the real ones.
    static void setDrivesForTests(const QStringList &drives);
    // Fills `menu` as the › after `folder` does; `highlight` is the name
    // shown bold (the next folder along the path).
    void fillFolderMenu(QMenu *menu, const QString &folder, const QString &highlight);
    void setCompletionOptions(const PathCompleter::Options &options) { m_completer->setOptions(options); }
    PathCompleter *completer() const { return m_completer; }

    void startEditing();
    // Starts editing with `text` in the field, the cursor after it, and
    // what it completes to listed (SEL-12: "~" lists the aliases).
    void startEditing(const QString &text);
    void stopEditing();
    bool isEditing() const;
    QLineEdit *editor() const { return m_edit; }

    // How many crumbs are shown, and whether the leading ones were folded into
    // the overflow menu because the bar is too narrow.
    int visibleCrumbCount() const;
    bool isOverflowing() const;

    static QList<Crumb> crumbs(const QString &path, const QString &ghost);
    // The sub-folders of `path`, naturally sorted: visible ones first, then
    // hidden ones (names starting with a dot).
    // Inside an archive, the folders in it. With `archives`, archive files
    // go there, apart (NAV-04).
    static QStringList subfolders(const QString &path, QStringList *hidden = nullptr, QStringList *archives = nullptr);

signals:
    void pathRequested(const QString &path);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct CrumbWidgets {
        Crumb crumb;
        QToolButton *name;
        QToolButton *arrow;
    };

    void rebuild();
    void fitToWidth();
    void fillOverflowMenu();
    void retranslate();

    QStackedLayout *m_stack;
    QWidget *m_crumbArea;
    FileDropTarget *m_drops;
    QHBoxLayout *m_crumbLayout;
    QToolButton *m_overflow;
    QLineEdit *m_edit;
    PathCompleter *m_completer;
    QList<CrumbWidgets> m_widgets;
    QString m_path;
    QString m_ghost;
    GlobalFilter m_filter;
    bool m_archivesShown = false;
    RootMenuOptions m_rootMenu;
    QList<Favorite> m_favorites;
};
