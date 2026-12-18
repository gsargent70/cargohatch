// Takes the itch.io page's screenshots (bin/itch-screenshots): the same
// made-up home folder as the README's, one scene to a picture.
//
//   itch OUT.png SCENE THEMEDIR
#include <QApplication>
#include <QLineEdit>
#include <QPainter>
#include <QTimer>
#include <QSettings>
#include <QTreeWidget>
#include "favorites.h"
#include "filedisplay.h"
#include "foldertab.h"
#include "foldertree.h"
#include "mainwindow.h"
#include "quickgo.h"
#include "renamedialog.h"
#include "syncpanel.h"
#include "theme.h"
#include "updatecopydialog.h"
#include "viewformat.h"

namespace {

const QString kHome = QStringLiteral("/home/sam");
const QString kPhotos = kHome + "/Photos/2026 Summer";

// The window with `dialog` over its middle, as the desktop would show it.
QPixmap withDialog(QWidget &window, QWidget &dialog) {
    QPixmap picture = window.grab();
    const QPixmap over = dialog.grab();
    QPainter p(&picture);
    p.fillRect(QRect(QPoint(0, 0), window.size()), QColor(0, 0, 0, 110));
    const QPoint at((window.width() - dialog.width()) / 2, (window.height() - dialog.height()) / 2);
    p.drawPixmap(at, over);
    p.setPen(QPen(window.palette().color(QPalette::Highlight), 2));
    p.drawRect(QRect(at, dialog.size()).adjusted(-1, -1, 0, 0));
    return picture;
}

// The window with a popup (a window of its own) where it opened.
QPixmap withPopup(QWidget &window, QWidget &popup) {
    QPixmap picture = window.grab();
    const QPixmap over = popup.grab();
    QPainter p(&picture);
    p.drawPixmap(window.mapFromGlobal(popup.pos()), over);
    return picture;
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    if (argc < 4)
        return 2;
    const QString out = QString::fromLocal8Bit(argv[1]), scene = QString::fromLocal8Bit(argv[2]);
    app.setStyle(createAppStyle());
    Theme theme(QString::fromLocal8Bit(argv[3]));
    Theme::setApp(&theme);
    app.setPalette(theme.palette());
    app.setFont(QFont("Adwaita Sans", 10));

    QSettings settings(kHome + "/.config/cargohatch/cargohatch.conf", QSettings::IniFormat);
    MainWindow w(kHome + "/Projects", &settings);
    w.resize(1440, scene == "two-sides" || scene == "quick-go" ? 620 : 810);
    TabOptions options = w.tabOptions();
    options.favoritesBar = true;
    options.tree.drives = false; // the real machine's mounts would show
    options.tree.favorites = false;
    options.tree.markTabs = true;
    options.historyRecord = false;
    options.thumbnailCache = false;
    options.favorites.bar = {Favorite::folder(kHome + "/Projects"), Favorite::folder(kHome + "/Photos"),
                             Favorite::folder(kHome + "/Documents"), Favorite::folder(kHome + "/Downloads"),
                             Favorite::folder(kHome + "/Music")};
    w.setTabOptions(options);
    w.show();
    w.setTreeShown(true);

    FileDisplay *left = w.display(0), *right = w.display(1);
    QWidget *dialog = nullptr;
    int wait = 1500;
    auto twoSides = [&] {
        left->currentTab()->setColorName("blue");
        left->addTab(kHome + "/Documents/Invoices")->setLock(FolderTab::Lock::Locked);
        left->addTab(kHome + "/Music/Albums")->setColorName("magenta");
        left->setCurrentIndex(0);
        w.setDual(true);
        right->currentTab()->openPath(kPhotos);
        right->currentTab()->setColorName("green");
        right->addTab(kHome + "/Recipes");
        right->setCurrentIndex(0);
        QTimer::singleShot(700, [&] {
            right->currentTab()->selectNames({"harbour.jpg", "lighthouse.jpg", "sunset.jpg"});
            left->currentTab()->selectNames({});
            left->currentTab()->sizeColumnsToFit();
            right->currentTab()->sizeColumnsToFit();
            w.activateSide(1);
            right->currentTab()->setFocus();
        });
    };

    if (scene == "two-sides") {
        twoSides();
    } else if (scene == "photos") {
        left->currentTab()->openPath(kPhotos);
        left->currentTab()->setColorName("green");
        left->addTab(kHome + "/Photos/Trips");
        left->setCurrentIndex(0);
        left->currentTab()->setViewMode(ViewFormat::Mode::Thumbnails);
        w.setViewerShown(true);
        QTimer::singleShot(900, [&] {
            left->currentTab()->selectNames({"lighthouse.jpg"});
            left->currentTab()->setFocus();
        });
        wait = 4000;
    } else if (scene == "quick-go") {
        twoSides();
        QTimer::singleShot(1000, [&] {
            QuickGo *go = w.quickGo();
            go->field()->setText("p");
        });
        wait = 1800;
    } else if (scene == "rename") {
        left->currentTab()->openPath(kPhotos);
        BatchRename rules;
        rules.replace = "Summer 2026 [##]";
        rules.numberFrom = 1;
        QList<QPair<QString, bool>> items;
        for (const char *name : {"beach.jpg", "harbour.jpg", "lighthouse.jpg", "market.jpg", "picnic.jpg", "sunset.jpg",
                                 "tide-pools.jpg", "village.jpg"})
            items.append({QString(name), false});
        dialog = new RenameDialog(rules, items, {}, &w);
        QTimer::singleShot(900, [&, dialog] {
            left->currentTab()->selectFiles();
            dialog->resize(860, 560);
            dialog->show();
        });
        wait = 1900;
    } else if (scene == "sync") {
        left->currentTab()->openPath(kHome + "/Projects/website");
        w.setDual(true);
        right->currentTab()->openPath(kHome + "/Backup/website");
        QTimer::singleShot(800, [&] {
            left->currentTab()->sizeColumnsToFit();
            right->currentTab()->sizeColumnsToFit();
            w.activateSide(0);
            w.synchroniseFolders()->compare();
        });
        wait = 2500;
    } else if (scene == "update") {
        // A project, and its backup brought up to date (Update Copy).
        left->currentTab()->openPath(kHome + "/Projects");
        left->currentTab()->setColorName("blue");
        w.setDual(true);
        right->currentTab()->openPath(kHome + "/Backup");
        right->currentTab()->setColorName("orange");
        dialog = new UpdateCopyDialog(QStringLiteral("“website”"), kHome + "/Backup", UpdateRule(), &w);
        QTimer::singleShot(800, [&, dialog] {
            left->currentTab()->selectNames({"website"});
            left->currentTab()->sizeColumnsToFit();
            right->currentTab()->sizeColumnsToFit();
            w.activateSide(0);
            dialog->show();
        });
        wait = 1900;
    } else {
        return 2;
    }

    QTimer::singleShot(wait, [&] {
        const QPixmap picture = dialog            ? withDialog(w, *dialog)
                                : w.quickGoPopup() ? withPopup(w, *w.quickGoPopup())
                                                   : w.grab();
        const bool saved = picture.save(out);
        app.exit(saved ? 0 : 1);
    });
    return app.exec();
}
