#include <QDir>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QCryptographicHash>
#include <QListView>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QBuffer>
#include <QScrollArea>
#include <QSaveFile>
#include <QSettings>
#include <QSignalSpy>
#include <QSplitter>
#include <QStorageInfo>
#include <QTabBar>
#include <QMenu>
#include <QMenuBar>
#include <QToolButton>
#include <QTemporaryDir>
#include <QStyleHints>
#include <QTreeView>
#include <QtTest>

#include "backgroundsave.h"
#include "settingsfile.h"
#include "filefacts.h"
#include "listlook.h"
#include "lookdialogs.h"
#include "thumbmakers.h"
#include "tiledelegate.h"
#include "waveform.h"
#include "aboutdialog.h"
#include "shortcutsdialog.h"
#include "breadcrumb.h"
#include "filedisplay.h"
#include "filemodel.h"
#include "fileops.h"
#include "copynames.h"
#include "createfolder.h"
#include "fileclipboard.h"
#include "filedrag.h"
#include "globalfilter.h"
#include "aliasdialog.h"
#include "favorites.h"
#include "favoritesbar.h"
#include "favoritesdialog.h"
#include "folderaliases.h"
#include "folderpairs.h"
#include "quickshow.h"
#include "imageviewer.h"
#include "archives.h"
#include "archivedialog.h"
#include "checkouts.h"
#include "devices.h"
#include "zipdirectory.h"
#include "viewformat.h"
#include "passwordprompt.h"

#include <archive.h>
#include <archive_entry.h>
#include "imageview.h"
#include "imageconverters.h"
#include "fileops_p.h"
#include "imageformats.h"
#include "foldertree.h"
#include "foldertreemodel.h"
#include "treeoptions.h"
#include "folderpicker.h"
#include "pathcompleter.h"
#include <QCompleter>
#include <QContextMenuEvent>
#include <QMessageBox>
#include <QtEndian>
#include <array>
#include <QInputDialog>
#include <QTreeWidget>
#include "findbar.h"
#include "namematch.h"
#include "quickfilter.h"
#include "nameformat.h"
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QRadioButton>
#include <QSpinBox>
#include <QStatusBar>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>
#include "operationrunner.h"
#include "progresswindow.h"
#include "propertiesdialog.h"
#include "preferencesdialog.h"
#include "autostart.h"
#include "folderhistory.h"
#include "tabcolorsdialog.h"
#include "foldersize.h"
#include "attributes.h"
#include "checksumdialog.h"
#include "openwithdialog.h"
#include "applications.h"
#include "trashdialog.h"
#include "instance.h"
#include <QDateTimeEdit>
#include "renamedelegate.h"
#include "replacedialog.h"
#include <QtConcurrent>
#include "selectpattern.h"
#include "filefilter.h"
#include "filtereditor.h"
#include "filterdialogs.h"
#include "updatecopydialog.h"
#include <QListWidget>
#include "filesortproxy.h"
#include "grouping.h"
#include "ownorder.h"
#include "viewformat.h"
#include "foldertab.h"
#include "frozentreeview.h"
#include "updates.h"
#include "appimage.h"
#include "history.h"
#include "leftbehind.h"
#include "listermanager.h"
#include "listerstate.h"
#include "savedsets.h"
#include "mainwindow.h"
#include "findpanel.h"
#include "duplicatespanel.h"
#include "syncpanel.h"
#include "collections.h"
#include "operationlog.h"
#include "logpanel.h"
#include "jobs.h"
#include "jobsbar.h"
#include "thumbnails.h"
#include "utilitypanel.h"
#include "tabbar.h"
#include "tabsizedialog.h"
#include "mountwatcher.h"
#include "drives.h"
#include "notify.h"
#include "sounds.h"
#include "afterjobs.h"
#include "textsize.h"
#include "viewerexclusions.h"
#include "taboptions.h"
#include "guidewindow.h"
#include <QScrollBar>
#include <QGlyphRun>
#include <QRawFont>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextLayout>
#include "tabswitcher.h"
#include "quickgo.h"
#include "terminal.h"
#include "theme.h"
#include "translator.h"
#include "preview.h"
#include "batchrename.h"
#include "renamedialog.h"
#include "viewerpane.h"
#include "testcontrol.h"
#include <QPainter>
#include <QPdfWriter>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

using Role = FileDisplay::Role;

// Writes an archive of `files` (a name ending in / is a folder) in the
// given libarchive format, compressed by `filter` if given (ARC-01 tests).
// The items a search finds in `folder`, by their paths inside it, sorted.
static QStringList foundNames(FindQuery query, const QString &folder)
{
    query.folders = {folder};
    QStringList names;
    for (const FindResult &r : Finder::findAll(query))
        names << r.path().mid(folder.size() + 1);
    names.sort();
    return names;
}

// One rule of a filter (FILT-06).
static FileFilter rule(FileFilter::What what, FileFilter::Op op, const QString &text = {}, qint64 number = 0,
                       bool negate = false)
{
    FileFilter r;
    r.what = what;
    r.op = op;
    r.text = text;
    r.number = number;
    r.negate = negate;
    return r;
}

static FileFilter group(FileFilter::Op op, const QList<FileFilter> &rules, bool negate = false)
{
    FileFilter g;
    g.op = op;
    g.rules = rules;
    g.negate = negate;
    return g;
}

// The groups of duplicates found, by their paths inside `base`.
static QList<QStringList> duplicateNames(const DuplicateQuery &query, const QString &base)
{
    QList<QStringList> groups;
    for (const DuplicateGroup &g : Duplicates::findAll(query)) {
        QStringList names;
        for (const FindResult &f : g.files)
            names << f.path().mid(base.size() + 1);
        groups << names;
    }
    return groups;
}

// Sets a file's modified date.
static void setDate(const QString &path, const QDateTime &when)
{
    QFile f(path);
    QVERIFY(f.open(QIODevice::ReadWrite));
    QVERIFY(f.setFileTime(when, QFileDevice::FileModificationTime));
}

static bool makeArchive(const QString &path, const char *format, const QList<QPair<QString, QByteArray>> &files,
                        const char *filter = nullptr, const char *password = nullptr,
                        const char *encryption = "aes256")
{
    archive *a = archive_write_new();
    archive_write_set_format_by_name(a, format);
    if (filter)
        archive_write_add_filter_by_name(a, filter);
    // A zip protected by a password (ARC-11).
    if (password) {
        archive_write_set_options(a, (QByteArray("zip:encryption=") + encryption).constData());
        archive_write_set_passphrase(a, password);
    }
    if (archive_write_open_filename(a, QFile::encodeName(path).constData()) != ARCHIVE_OK) {
        archive_write_free(a);
        return false;
    }
    for (const auto &file : files) {
        archive_entry *e = archive_entry_new();
        const bool folder = file.first.endsWith('/');
        archive_entry_set_pathname_utf8(e, file.first.toUtf8().constData());
        // Contents of "symlink:x" or "hardlink:x" make a link to x (ARC-04).
        const bool symlink = file.second.startsWith("symlink:");
        const bool hardlink = file.second.startsWith("hardlink:");
        if (symlink) {
            archive_entry_set_filetype(e, AE_IFLNK);
            archive_entry_set_symlink(e, file.second.mid(8).constData());
        } else if (hardlink) {
            archive_entry_set_filetype(e, AE_IFREG);
            archive_entry_set_hardlink(e, file.second.mid(9).constData());
        } else {
            archive_entry_set_filetype(e, folder ? AE_IFDIR : AE_IFREG);
        }
        const bool executable = file.first.endsWith(".sh");
        archive_entry_set_perm(e, folder || executable ? 0755 : 0644);
        archive_entry_set_size(e, folder || symlink || hardlink ? 0 : file.second.size());
        archive_entry_set_mtime(e, 1700000000, 0);
        archive_write_header(a, e);
        if (!folder && !symlink && !hardlink)
            archive_write_data(a, file.second.constData(), size_t(file.second.size()));
        archive_entry_free(e);
    }
    const bool ok = archive_write_close(a) == ARCHIVE_OK;
    archive_write_free(a);
    return ok;
}

// Made-up applications in a data folder of their own, and a config
// folder for mimeapps.list; what would be started is caught.
namespace {

void writeFile(const QString &path, const QByteArray &data)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(data);
}

struct FakeApps {
    QTemporaryDir data, config;
    QList<QPair<QStringList, QString>> started;
    FakeApps()
    {
        QDir().mkpath(data.path() + "/applications/kde");
        writeFile(data.path() + "/applications/viewer.desktop",
              "[Desktop Entry]\nType=Application\nName=Viewer\nName[de]=Betrachter\nExec=viewer --new %F\n"
              "MimeType=image/png;image/jpeg;\nIcon=viewer\n");
        writeFile(data.path() + "/applications/single.desktop",
              "[Desktop Entry]\nType=Application\nName=Single\nExec=\"single tool\" --open %f\n"
              "MimeType=image/png;text/plain;\n");
        writeFile(data.path() + "/applications/web.desktop",
              "[Desktop Entry]\nType=Application\nName=Web\nExec=web %U\nMimeType=text/html;image/png;\n");
        writeFile(data.path() + "/applications/editor.desktop",
              "[Desktop Entry]\nType=Application\nName=Editor\nExec=vim %F\nTerminal=true\nMimeType=text/plain;\n");
        writeFile(data.path() + "/applications/gone.desktop",
              "[Desktop Entry]\nType=Application\nName=Gone\nExec=gone %f\nHidden=true\nMimeType=image/png;\n");
        writeFile(data.path() + "/applications/quiet.desktop",
              "[Desktop Entry]\nType=Application\nName=Quiet\nExec=quiet %f\nNoDisplay=true\nMimeType=image/png;\n");
        writeFile(data.path() + "/applications/kde/tool.desktop",
              "[Desktop Entry]\nType=Application\nName=Tool\nExec=tool %f\n");
        writeFile(config.path() + "/mimeapps.list",
              "[Added Associations]\ntext/plain=viewer.desktop;\n\n[Default Applications]\nimage/png=single.desktop;\n");
        Applications::setFolders({data.path()}, config.path());
        Applications::setLauncher([this](const QStringList &command, const QString &folder) {
            started.append({command, folder});
            return true;
        });
    }
    ~FakeApps()
    {
        Applications::setFolders({}, {});
        Applications::setLauncher({});
    }
};

QStringList idsOf(const QList<Applications::App> &apps)
{
    QStringList ids;
    for (const auto &app : apps)
        ids << app.id;
    return ids;
}

} // namespace

// Notifications the tests have sent.
static QStringList s_notified;
// LOOK-05 and CFG-08: sounds made, and what the computer was told to do.
static QList<Sounds::Event> s_sounds;
static QList<QUrl> s_opened;
static bool s_browserOpens = true;
static QStringList s_power;
static QSet<int> s_cannot;

// Chooses the item called `text` from View → Folder Format, or from one of
// the menus in it, as it is now.
static QMenu *styleMenu(MainWindow &w) {
    for (QMenu *menu : w.findChildren<QMenu *>())
        if (menu->title() == "Window Style") {
            emit menu->aboutToShow();
            return menu;
        }
    return nullptr;
}

static void chooseStyle(MainWindow &w, const QString &text) {
    QMenu *menu = styleMenu(w);
    QVERIFY(menu);
    for (QAction *a : menu->actions())
        if (a->text() == text && a->isEnabled()) {
            a->trigger();
            return;
        }
    QFAIL(qPrintable("No style command: " + text));
}

static QString tickedStyle(MainWindow &w) {
    QStringList ticked;
    for (QAction *a : styleMenu(w)->actions())
        if (a->isChecked())
            ticked << a->text();
    return ticked.join('|');
}

static void chooseFormat(MainWindow &w, const QString &text) {
    QMenu *formats = nullptr;
    for (QMenu *menu : w.findChildren<QMenu *>())
        if (menu->title() == "Folder Format")
            formats = menu;
    QVERIFY(formats);
    emit formats->aboutToShow();
    QList<QAction *> actions = formats->actions();
    for (QAction *a : formats->actions())
        if (a->menu())
            actions << a->menu()->actions();
    for (QAction *a : std::as_const(actions))
        if (a->text() == text && a->isEnabled()) {
            a->trigger();
            return;
        }
    QFAIL(qPrintable("no such item to choose: " + text));
}

class CargoHatchTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        // As main() names it, for window titles.
        QApplication::setApplicationDisplayName(QStringLiteral("CargoHatch"));
        // Folders visited are never recorded in the real history.
        QVERIFY(m_state.isValid());
        FolderHistory::setFile(m_state.filePath("folders.json"));
        // Notifications never reach the desktop; they're noted here.
        Notify::setSender([](const QString &summary, const QString &, const QString &) { s_notified << summary; });
        // Nor is a sound made, or the computer put to sleep or shut down.
        Sounds::setPlayer([](Sounds::Event event) { s_sounds << event; });
        GuideWindow::setUrlOpener([](const QUrl &url) {
            s_opened << url;
            return s_browserOpens;
        });
        AfterJobs::setPower({[](AfterJobs::Afterwards what) { return !s_cannot.contains(int(what)); },
                             [](AfterJobs::Afterwards what) {
                                 s_power << (what == AfterJobs::Afterwards::Sleep ? "sleep" : "shut down");
                                 return QString();
                             }});
        AfterJobs::setQuitter([] { s_power << "quit"; });
        // Nor are collections made among the real ones.
        Collections::setRoot(m_state.filePath("collections"));
        // Nor is the real operations log written to.
        OperationLog::setFile(m_state.filePath("operations.json"));
        // Nor the real notes of unfinished copies, and they're kept, unasked.
        LeftBehind::setFile(m_state.filePath("left-behind.json"));
        ListerManager::setLeftoverAsker([](const QList<LeftBehind::Leftover> &, QWidget *) { return false; });
        // Nor the real thumbnail cache, nor the system's thumbnailers.
        Thumbnails::setCacheFolder(m_state.filePath("thumbnails"));
        Thumbnails::setThumbnailerFolders({m_state.filePath("no-thumbnailers")});
    }

    // --- Theme and language --------------------------------------------

    void themeFallsBack()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        // Light or dark as the desktop is, without Omarchy.
        QCOMPARE(theme.isDark(), QGuiApplication::styleHints()->colorScheme() != Qt::ColorScheme::Light);
        theme.setAppearance(Theme::Appearance::Dark);
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QVERIFY(theme.isDark());
    }

    void themeReadsColorsAndMode()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        write(dir.path() + "/theme/colors.toml",
              "mode = \"light\"\naccent = \"#112233\"\nselection = \"#445566\"\nbackground = \"#ffffff\"\n");

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QVERIFY(!theme.isDark());
        const QPalette palette = theme.palette();
        QCOMPARE(palette.color(QPalette::Highlight), QColor("#445566"));
        QCOMPARE(palette.color(QPalette::Window), QColor("#ffffff"));
        QCOMPARE(theme.color("foreground"), QColor("#e6e6e6"));
    }

    void themeCanStayDarkOrLight()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        write(dir.path() + "/theme/colors.toml",
              "mode = \"light\"\naccent = \"#112233\"\nbackground = \"#ffffff\"\n");
        Theme theme(dir.path());
        QSignalSpy changed(&theme, &Theme::changed);
        QVERIFY(!theme.isDark());

        // A light theme gives way to built-in dark colours, keeping its
        // accent.
        theme.setAppearance(Theme::Appearance::Dark);
        QCOMPARE(changed.count(), 1);
        QVERIFY(theme.isDark());
        QCOMPARE(theme.color("background"), Theme::fallbackColors().value("background"));
        QCOMPARE(theme.accent(), QColor("#112233"));

        // Light already: the theme's own colours.
        theme.setAppearance(Theme::Appearance::Light);
        QVERIFY(!theme.isDark());
        QCOMPARE(theme.palette().color(QPalette::Window), QColor("#ffffff"));

        // Without Omarchy, the built-in light colours.
        QTemporaryDir empty;
        Theme plain(empty.path());
        plain.setAppearance(Theme::Appearance::Light);
        QVERIFY(!plain.isDark());
        QCOMPARE(plain.color("background"), Theme::lightColors().value("background"));
        QCOMPARE(Theme::appearanceFromId(Theme::appearanceId(Theme::Appearance::Light)), Theme::Appearance::Light);
        QCOMPARE(Theme::appearanceFromId("nonsense"), Theme::Appearance::Follow);
    }

    void themeFollowsChanges()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        write(dir.path() + "/theme/colors.toml", "accent = \"#112233\"\n");
        Theme theme(dir.path());
        write(dir.path() + "/theme/colors.toml", "accent = \"#abcdef\"\n");
        QTRY_COMPARE(theme.accent(), QColor("#abcdef"));
    }

    void translatorFallsBackToEnglish()
    {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("MainWindow", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "pt-BR\n");
        write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})");
        write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("MainWindow", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("MainWindow", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("MainWindow", "Quit").isNull());
    }

    void translatorPicksPluralForms()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "ru\n");
        write(dir.path() + "/en.json", R"({"%n items": {"one": "%n item", "other": "%n items"}})");
        write(dir.path() + "/ru.json",
              R"({"%n items": {"one": "%n элемент", "few": "%n элемента", "many": "%n элементов", "other": "%n элемента"}})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("MainWindow", "%n items", nullptr, 21), QString("%n элемент"));
        QCOMPARE(translator.translate("MainWindow", "%n items", nullptr, 25), QString("%n элементов"));
    }

    void shippedCataloguesTranslate()
    {
        // Loading a language sets the default locale and direction for the
        // whole program; put them back for the tests after this one.
        const auto keepLanguage = qScopeGuard([locale = QLocale(), direction = QGuiApplication::layoutDirection()] {
            QLocale::setDefault(locale);
            QGuiApplication::setLayoutDirection(direction);
        });
        // LOOK-06: each language shipped loads from the program's resources
        // and turns the menus and counted strings into it.
        QTemporaryDir dir;
        const QStringList codes = QDir(":/i18n").entryList({"*.json"});
        QVERIFY(codes.contains("da.json"));
        for (const QString &file : codes) {
            const QString code = file.chopped(5);
            if (code == "en")
                continue;
            write(dir.path() + "/language", code.toUtf8() + "\n");
            Translator translator(dir.path() + "/language", ":/i18n");
            QCOMPARE(translator.language(), code);
            // Translated, if only to the same word ("&File" in Filipino).
            QVERIFY2(!translator.translate("MainWindow", "&File").isEmpty(), qPrintable(code));
            for (int n : {0, 1, 2, 5, 11, 21, 102}) {
                const QString items = translator.translate("FolderTab", "%n items", nullptr, n);
                QVERIFY2(!items.isEmpty(), qPrintable(code + ' ' + QString::number(n)));
            }
        }
    }

    // The underlined letters in one menu, or along the menu bar, that more
    // than one item uses.
    static QStringList clashingMenuLetters(const QList<QAction *> &actions, const QString &where)
    {
        QStringList clashes;
        QHash<QChar, QString> taken;
        for (QAction *a : actions) {
            if (a->isSeparator() || !a->isVisible())
                continue;
            const QString text = QString(a->text()).replace("&&", "");
            const int at = text.indexOf('&');
            if (at >= 0 && at + 1 < text.size()) {
                const QChar letter = text.at(at + 1).toLower();
                if (taken.contains(letter))
                    clashes << QString("%1: %2 / %3").arg(where, taken.value(letter), a->text());
                taken.insert(letter, a->text());
            }
            if (a->menu())
                clashes << clashingMenuLetters(a->menu()->actions(), where + " > " + a->text());
        }
        return clashes;
    }

    void menusKeepTheirLettersApart()
    {
        // Loading a language sets the default locale and direction for the
        // whole program; put them back for the tests after this one.
        const auto keepLanguage = qScopeGuard([locale = QLocale(), direction = QGuiApplication::layoutDirection()] {
            QLocale::setDefault(locale);
            QGuiApplication::setLayoutDirection(direction);
        });
        // LOOK-06: the menu bar's own letters (Alt+F and so on) don't clash in
        // English or in any language shipped. Letters inside menus are only
        // reported, as a clash there just means pressing the letter twice.
        QTemporaryDir dir;
        QStringList codes{"en"};
        for (const QString &file : QDir(":/i18n").entryList({"*.json"}))
            if (file != "en.json")
                codes << file.chopped(5);
        QStringList inside, bar;
        for (const QString &code : codes) {
            write(dir.path() + "/language", code.toUtf8() + "\n");
            Translator translator(dir.path() + "/language", ":/i18n");
            QCoreApplication::installTranslator(&translator);
            {
                MainWindow w(dir.path());
                const QStringList top = clashingMenuLetters(
                    [&] {
                        QList<QAction *> plain;
                        for (QAction *a : w.menuBar()->actions())
                            plain << new QAction(a->text(), &w);
                        return plain;
                    }(),
                    code);
                bar << top;
                for (QAction *a : w.menuBar()->actions())
                    if (a->menu())
                        inside << clashingMenuLetters(a->menu()->actions(), code + " " + a->text());
            }
            QCoreApplication::removeTranslator(&translator);
        }
        if (!inside.isEmpty())
            qInfo().noquote() << inside.size() << "menu letters used twice inside a menu:\n" + inside.join('\n');
        QVERIFY2(bar.isEmpty(), qPrintable(bar.join("\n")));
    }

    // The texts a window shows: menus, labels, buttons, tooltips, column
    // headings and the first rows of its lists and trees.
    static QSet<QString> visibleTexts(QWidget *window)
    {
        QSet<QString> texts;
        auto add = [&](const QString &t) {
            if (!t.trimmed().isEmpty())
                texts << t;
        };
        std::function<void(QMenu *)> menu = [&](QMenu *m) {
            add(m->title());
            for (QAction *a : m->actions()) {
                add(a->text());
                if (a->menu())
                    menu(a->menu());
            }
        };
        for (QAction *a : window->findChild<QMenuBar *>()->actions())
            if (a->menu())
                menu(a->menu());
        for (QWidget *child : window->findChildren<QWidget *>()) {
            if (!child->isVisibleTo(window))
                continue;
            add(child->toolTip());
            if (auto *label = qobject_cast<QLabel *>(child))
                add(label->text());
            else if (auto *button = qobject_cast<QAbstractButton *>(child))
                add(button->text());
            else if (auto *view = qobject_cast<QAbstractItemView *>(child)) {
                QAbstractItemModel *model = view->model();
                if (!model)
                    continue;
                for (int c = 0; c < model->columnCount(); ++c)
                    add(model->headerData(c, Qt::Horizontal).toString());
                for (int r = 0; r < qMin(model->rowCount(), 30); ++r)
                    for (int c = 0; c < model->columnCount(); ++c)
                        add(model->index(r, c).data().toString());
            }
        }
        return texts;
    }

    void languageChangesWhileRunning()
    {
        // Loading a language sets the default locale and direction for the
        // whole program; put them back for the tests after this one.
        const auto keepLanguage = qScopeGuard([locale = QLocale(), direction = QGuiApplication::layoutDirection()] {
            QLocale::setDefault(locale);
            QGuiApplication::setLayoutDirection(direction);
        });
        QTemporaryDir dir;
        write(dir.path() + "/language", "en\n");
        Translator translator(dir.path() + "/language", ":/i18n");
        QCoreApplication::installTranslator(&translator);
        const auto uninstall = qScopeGuard([&] { QCoreApplication::removeTranslator(&translator); });
        // As main() does, so widgets hear of the change.
        connect(&translator, &Translator::changed, this, [&] {
            QCoreApplication::removeTranslator(&translator);
            QCoreApplication::installTranslator(&translator);
        });
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        // Into Arabic and back, as `omarchy language` does: the window
        // turns round (this crashed in 0.9.8) and back.
        for (const QByteArray code : {"ar", "de", "en"}) {
            QSignalSpy changed(&translator, &Translator::changed);
            write(dir.path() + "/language", code + "\n");
            QVERIFY2(changed.wait(5000), code.constData());
            QCoreApplication::processEvents();
            QCOMPARE(w.isRightToLeft(), code == "ar");
            // The tree's own items are named again (they stayed English).
            QStringList names;
            for (FolderTree *tree : w.findChildren<FolderTree *>())
                for (int row = 0; row < tree->model()->rowCount(); ++row)
                    names << tree->model()->index(row, 0).data().toString();
            QVERIFY(!names.isEmpty());
            QVERIFY2(names.contains(QCoreApplication::translate("FolderTreeModel", "Home")) &&
                         names.contains(QCoreApplication::translate("FolderTreeModel", "File System")),
                     qPrintable(code + ": " + names.join(", ")));
            if (code != "en")
                QVERIFY2(!names.contains("Home"), qPrintable(code + ": " + names.join(", ")));
            // Every text in the window is what a window opened in that
            // language shows: nothing left in the language before.
            MainWindow fresh(dir.path());
            fresh.show();
            QVERIFY(QTest::qWaitForWindowExposed(&fresh));
            QCoreApplication::processEvents();
            const QSet<QString> now = visibleTexts(&w), want = visibleTexts(&fresh);
            QStringList stale = QStringList(now.begin(), now.end());
            stale.removeIf([&](const QString &t) { return want.contains(t); });
            stale.sort();
            QVERIFY2(stale.isEmpty(), qPrintable(code + " left over: " + stale.join(" | ")));
            // The tabs' close buttons are on the side they'd start on.
            auto closeSides = [](QWidget *window) {
                QString sides;
                for (QTabBar *bar : window->findChildren<QTabBar *>())
                    for (int i = 0; i < bar->count(); ++i)
                        for (auto side : {QTabBar::LeftSide, QTabBar::RightSide})
                            if (QWidget *button = bar->tabButton(i, side))
                                sides += button->geometry().center().x() < bar->tabRect(i).center().x() ? 'L' : 'R';
                return sides;
            };
            QCoreApplication::processEvents();
            QVERIFY(!closeSides(&w).isEmpty());
            QCOMPARE(closeSides(&w), closeSides(&fresh));
        }
    }

    void breadcrumbArrowsPointTheWayTheLanguageReads()
    {
        // Loading a language sets the default locale and direction for the
        // whole program; put them back for the tests after this one.
        const auto keepLanguage = qScopeGuard([locale = QLocale(), direction = QGuiApplication::layoutDirection()] {
            QLocale::setDefault(locale);
            QGuiApplication::setLayoutDirection(direction);
        });
        QTemporaryDir dir;
        auto arrows = [&](const QByteArray &code) {
            write(dir.path() + "/language", code + "\n");
            Translator translator(dir.path() + "/language", ":/i18n");
            Breadcrumb crumbs;
            crumbs.setPath(dir.path());
            // What's drawn, not just the text: bidi mirroring can flip
            // the glyph on screen.
            for (QToolButton *button : crumbs.findChildren<QToolButton *>())
                if (button->text() == "›" || button->text() == "‹") {
                    button->resize(24, 24);
                    return button->grab().toImage().convertToFormat(QImage::Format_RGB32);
                }
            return QImage();
        };
        const QImage arabic = arrows("ar");
        const QImage english = arrows("en");
        QVERIFY(!arabic.isNull() && !english.isNull());
        // Much nearer the English arrow mirrored than as it is (the glyph
        // can sit a pixel off centre, so not exactly equal).
        auto distance = [](const QImage &a, const QImage &b) {
            qint64 sum = 0;
            for (int y = 0; y < a.height(); ++y)
                for (int x = 0; x < a.width(); ++x)
                    sum += qAbs(qGray(a.pixel(x, y)) - qGray(b.pixel(x, y)));
            return sum;
        };
        QVERIFY2(distance(arabic, english.mirrored(true, false)) * 2 < distance(arabic, english),
                 qPrintable(QString("%1 mirrored, %2 not").arg(distance(arabic, english.mirrored(true, false))).arg(distance(arabic, english))));
    }

    void preferencesFindEnglishWordsInAnyLanguage()
    {
        // Loading a language sets the default locale and direction for the
        // whole program; put them back for the tests after this one.
        const auto keepLanguage = qScopeGuard([locale = QLocale(), direction = QGuiApplication::layoutDirection()] {
            QLocale::setDefault(locale);
            QGuiApplication::setLayoutDirection(direction);
        });
        QTemporaryDir dir;
        write(dir.path() + "/language", "da\n");
        Translator translator(dir.path() + "/language", ":/i18n");
        QCoreApplication::installTranslator(&translator);
        {
            MainWindow w(dir.path());
            w.showPreferences();
            PreferencesDialog *prefs = w.preferences();
            QVERIFY(prefs);
            const int all = int(prefs->pages().size());
            // "privacy" is a keyword; Danish for it is "privatliv".
            prefs->setSearch("privacy");
            QVERIFY(prefs->pages().size() < all && !prefs->pages().isEmpty());
            const QStringList english = prefs->pages();
            prefs->setSearch(QCoreApplication::translate("PreferencesDialog", "privacy history recent").section(' ', 0, 0));
            QCOMPARE(prefs->pages(), english);
        }
        QCoreApplication::removeTranslator(&translator);
    }

    // Whether the fonts here have the letters of `text`. Without them boxes
    // are drawn instead, whose widths say nothing about the real ones.
    static bool canDraw(const QString &text)
    {
        QTextLayout layout(text, QApplication::font());
        layout.beginLayout();
        layout.createLine();
        layout.endLayout();
        const QList<QGlyphRun> runs = layout.glyphRuns();
        return std::all_of(text.begin(), text.end(), [&](QChar c) {
            return !c.isLetter() || std::any_of(runs.begin(), runs.end(), [c](const QGlyphRun &run) {
                // Qt's stand-in that draws boxes claims every letter, but
                // has no tables, as a real font does.
                return !run.rawFont().fontTable("cmap").isEmpty() && run.rawFont().supportsCharacter(c);
            });
        });
    }

    // CFG-24: long words don't make a page wider than the window.
    void preferencesPagesFitInEveryLanguage()
    {
        const auto keepLanguage = qScopeGuard([locale = QLocale(), direction = QGuiApplication::layoutDirection()] {
            QLocale::setDefault(locale);
            QGuiApplication::setLayoutDirection(direction);
        });
        QStringList wide, boxes;
        int seen = 0;
        for (const QString &file : QDir(":/i18n").entryList({"*.json"})) {
            const QString code = file.chopped(5);
            QTemporaryDir dir;
            write(dir.path() + "/language", code.toUtf8() + "\n");
            Translator translator(dir.path() + "/language", ":/i18n");
            QCoreApplication::installTranslator(&translator);
            {
                // With settings, as some pages have more on them then.
                QSettings settings(dir.path() + "/test.ini", QSettings::IniFormat);
                ListerManager manager(&settings);
                MainWindow *w = manager.openDefault(dir.path());
                w->showPreferences();
                PreferencesDialog *prefs = w->preferences();
                QVERIFY(prefs);
                if (!canDraw(prefs->pages().join(' '))) {
                    boxes << code;
                    delete prefs;
                    QCoreApplication::removeTranslator(&translator);
                    continue;
                }
                for (const QString &page : prefs->pages()) {
                    prefs->showPage(page);
                    QCoreApplication::processEvents();
                    for (QScrollArea *area : prefs->findChildren<QScrollArea *>())
                        if (area->isVisible()) {
                            ++seen;
                            if (area->horizontalScrollBar()->maximum() > 0)
                                wide << QString("%1/%2 by %3").arg(code, page).arg(area->horizontalScrollBar()->maximum());
                        }
                }
                delete prefs;
            }
            QCoreApplication::removeTranslator(&translator);
        }
        if (!boxes.isEmpty())
            qInfo("No font here for %s", qPrintable(boxes.join(' ')));
        QVERIFY2(seen >= 35 * 13, qPrintable(QString::number(seen))); // most need no more than DejaVu
        QVERIFY2(wide.isEmpty(), qPrintable(wide.join(", ")));
    }

    // --- History (NAV-01) ------------------------------------------------

    void historyGoesBackAndForward()
    {
        History h;
        h.visit("/a");
        h.visit("/b");
        h.visit("/c");
        QVERIFY(h.canGoBack());
        QVERIFY(!h.canGoForward());
        QCOMPARE(h.peek(-2), QString("/a"));
        QCOMPARE(h.current(), QString("/c")); // peek doesn't move
        h.go(-2);
        QCOMPARE(h.current(), QString("/a"));
        QCOMPARE(h.forwardList(), (QStringList{"/b", "/c"}));
        h.go(1);
        QCOMPARE(h.backList(), QStringList{"/a"});
        QCOMPARE(h.forwardList(), QStringList{"/c"});
        QVERIFY(h.peek(5).isEmpty());
    }

    void historyVisitDropsTheForwardEntries()
    {
        History h;
        h.visit("/a");
        h.visit("/b");
        h.visit("/c");
        h.go(-2);
        h.visit("/d");
        QCOMPARE(h.backList(), QStringList{"/a"});
        QVERIFY(!h.canGoForward());
        h.visit("/d"); // revisiting the current folder adds nothing
        QCOMPARE(h.size(), 2);
    }

    void historyIsCapped()
    {
        History h(3);
        for (const char *p : {"/1", "/2", "/3", "/4"})
            h.visit(p);
        QCOMPARE(h.size(), 3);
        QCOMPARE(h.backList(), (QStringList{"/3", "/2"}));
    }

    // --- Breadcrumb (NAV-02) ---------------------------------------------

    void crumbsSplitThePath()
    {
        const auto list = Breadcrumb::crumbs("/home/u/docs", {});
        QCOMPARE(list.size(), 4);
        QCOMPARE(list.at(0).path, QString("/"));
        QCOMPARE(list.at(2).label, QString("u"));
        QCOMPARE(list.at(3).path, QString("/home/u/docs"));
        QVERIFY(!list.at(3).ghost);
        QCOMPARE(Breadcrumb::crumbs("/", {}).size(), 1);
    }

    void crumbsAddGhostsBelowThePath()
    {
        const auto list = Breadcrumb::crumbs("/home/u", "/home/u/a/b");
        QCOMPARE(list.size(), 5);
        QVERIFY(list.at(3).ghost);
        QCOMPARE(list.at(4).path, QString("/home/u/a/b"));
        // A ghost that isn't below the path is ignored.
        QCOMPARE(Breadcrumb::crumbs("/home/u", "/etc/x").size(), 3);
        QCOMPARE(Breadcrumb::crumbs("/home/u", "/home/user2").size(), 3);
    }

    void ghostRulesFollowNavigation()
    {
        // Going up leaves the deeper folder as a ghost.
        QCOMPARE(FolderTab::nextGhost("/a/b/c", {}, "/a"), QString("/a/b/c"));
        // Going up further keeps the deepest one.
        QCOMPARE(FolderTab::nextGhost("/a", "/a/b/c", "/"), QString("/a/b/c"));
        // Stepping back down part of the way keeps it; all the way clears it.
        QCOMPARE(FolderTab::nextGhost("/a", "/a/b/c", "/a/b"), QString("/a/b/c"));
        QVERIFY(FolderTab::nextGhost("/a/b", "/a/b/c", "/a/b/c").isEmpty());
        // Going somewhere else clears it.
        QVERIFY(FolderTab::nextGhost("/a", "/a/b/c", "/x").isEmpty());
        QVERIFY(FolderTab::nextGhost("/a", "/a/b/c", "/a/z").isEmpty());
    }

    void locationMenusReachIntoArchives()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/folder");
        QVERIFY(makeArchive(dir.path() + "/b.zip", "zip", {{"docs/", {}}, {"docs/a.txt", "a"}, {"top.txt", "t"},
                                                         {"pics/x.png", "x"}}));
        QVERIFY(makeArchive(dir.path() + "/a.tar.gz", "pax", {{"t.txt", "t"}}, "gzip"));
        write(dir.path() + "/notes.txt", "n");
        // Folders inside an archive, implied ones too.
        QCOMPARE(Breadcrumb::subfolders(dir.path() + "/b.zip"), QStringList({"docs", "pics"}));
        QCOMPARE(Breadcrumb::subfolders(dir.path() + "/b.zip/docs"), QStringList());
        // Archives among the folders, when asked for, apart.
        QStringList hidden, archives;
        QCOMPARE(Breadcrumb::subfolders(dir.path(), &hidden, &archives), QStringList{"folder"});
        QCOMPARE(archives, QStringList({"a.tar.gz", "b.zip"}));
        QCOMPARE(Breadcrumb::subfolders(dir.path()), QStringList{"folder"});
    }

    void subfoldersSortNaturallyWithHiddenLast()
    {
        QTemporaryDir dir;
        QDir d(dir.path());
        for (const char *n : {"b", "a10", "a9", ".cache", "A1"})
            d.mkdir(n);
        write(dir.path() + "/file.txt", "x");
        QStringList hidden;
        QCOMPARE(Breadcrumb::subfolders(dir.path(), &hidden), (QStringList{"A1", "a9", "a10", "b"}));
        QCOMPARE(hidden, QStringList{".cache"});
        QCOMPARE(Breadcrumb::subfolders(dir.path()).last(), QString(".cache"));
    }

    void breadcrumbFoldsLeadingFoldersWhenNarrow()
    {
        Breadcrumb bar;
        bar.resize(2000, 30);
        bar.show(); // hidden widgets get no resize events
        bar.setPath("/one/two/three/four/five/six");
        QCOMPARE(bar.visibleCrumbCount(), 7);
        QVERIFY(!bar.isOverflowing());
        bar.resize(120, 30);
        QVERIFY(bar.isOverflowing());
        QVERIFY(bar.visibleCrumbCount() >= 1);
        QVERIFY(bar.visibleCrumbCount() < 7);
    }

    void breadcrumbRootMenuListsPlaces()
    {
        // Folder favourites, from branches too, then drives, then devices;
        // those not opened yet only when asked for.
        RootMenuOptions o;
        const QList<Favorite> favorites{Favorite::folder("/data/photos", "Photos"),
                                        Favorite::branch("Work", {Favorite::folder("/work/cargo")}),
                                        Favorite::separator()};
        Devices::Device phone{"Pixel", "mtp://Pixel/", "/run/user/1/gvfs/mtp:host=Pixel", "phone", false};
        Devices::Device camera{"Camera", "gphoto2://cam/", "/run/user/1/gvfs/gphoto2:host=cam", "camera", true};
        auto labels = [](const QList<Breadcrumb::Place> &places) {
            QStringList out;
            for (const auto &p : places)
                out << p.label;
            return out;
        };
        QCOMPARE(labels(Breadcrumb::rootPlaces(o, favorites, {"/run/media/sam/STICK"}, {phone, camera})),
                 (QStringList{"Photos", "cargo", "STICK", "Camera"}));
        o.emptyDrives = true;
        const auto all = Breadcrumb::rootPlaces(o, favorites, {"/run/media/sam/STICK"}, {phone, camera});
        QCOMPARE(labels(all), (QStringList{"Photos", "cargo", "STICK", "Pixel", "Camera"}));
        QVERIFY(all.at(3).waiting);
        o.favorites = false;
        o.drives = false;
        QVERIFY(Breadcrumb::rootPlaces(o, favorites, {"/mnt/x"}, {camera}).isEmpty());

        // The menu itself: places first, then the folders of /, without
        // the system's own unless asked for; the next folder along stays.
        Breadcrumb::setDrivesForTests({"/run/media/sam/STICK"});
        Breadcrumb bar;
        bar.setRootMenu(RootMenuOptions(), favorites);
        QMenu menu;
        bar.fillFolderMenu(&menu, "/", "usr");
        QStringList texts;
        for (QAction *a : menu.actions())
            if (!a->isSeparator())
                texts << a->text();
        QCOMPARE(texts.mid(0, 3), (QStringList{"Photos", "cargo", "STICK"}));
        QVERIFY(texts.contains("usr"));
        QVERIFY(!texts.contains("proc"));
        QVERIFY(!texts.contains("etc"));
        QSignalSpy requested(&bar, &Breadcrumb::pathRequested);
        for (QAction *a : menu.actions())
            if (a->text() == "STICK")
                a->trigger();
        QCOMPARE(requested.value(0).value(0).toString(), QString("/run/media/sam/STICK"));
        RootMenuOptions system;
        system.systemFolders = true;
        system.favorites = system.drives = false;
        bar.setRootMenu(system, favorites);
        bar.fillFolderMenu(&menu, "/", "usr");
        // Not "bin comes first": CI's container has a /__e before it.
        texts.clear();
        for (QAction *a : menu.actions())
            texts << a->text();
        QVERIFY(texts.contains("bin"));
        QVERIFY(texts.contains("proc"));
        QVERIFY(!texts.contains("Photos"));
        QVERIFY(!texts.contains("STICK"));
        // Other folders' menus are as they were.
        bar.setRootMenu(RootMenuOptions(), favorites);
        bar.fillFolderMenu(&menu, "/usr", {});
        QVERIFY(menu.actions().first()->text() != "Photos");
        Breadcrumb::setDrivesForTests({});
    }

    void breadcrumbEditsAndEscapes()
    {
        Breadcrumb bar;
        QSignalSpy requested(&bar, &Breadcrumb::pathRequested);
        bar.setPath("/tmp");
        bar.startEditing();
        QVERIFY(bar.isEditing());
        QCOMPARE(bar.editor()->text(), QString("/tmp"));
        bar.editor()->setText("/usr");
        QTest::keyClick(bar.editor(), Qt::Key_Return);
        QCOMPARE(requested.count(), 1);
        QCOMPARE(requested.at(0).at(0).toString(), QString("/usr"));
        QTest::keyClick(bar.editor(), Qt::Key_Escape);
        QVERIFY(!bar.isEditing());
    }

    // --- Folder tab ------------------------------------------------------

    void tabListsAFolder()
    {
        QTemporaryDir dir;
        write(dir.path() + "/a.txt", "a");
        write(dir.path() + "/.hidden", "h");
        QDir(dir.path()).mkdir("sub");

        FolderTab tab(dir.path());
        QCOMPARE(tab.currentPath(), canonical(dir.path()));
        QTRY_COMPARE(tab.itemCount(), 2);
        QCOMPARE(tab.statusText(), QString("2 items  ·  1 hidden"));
    }

    void tabRefusesMissingPaths()
    {
        QTemporaryDir dir;
        FolderTab tab(dir.path());
        const QString before = tab.currentPath();
        QVERIFY(!tab.openPath(dir.path() + "/nope"));
        QVERIFY(tab.statusText().contains("does not exist"));
        QCOMPARE(tab.currentPath(), before);
        QCOMPARE(tab.history().size(), 1);
    }

    void filePathsOpenTheirFolderWithTheFileSelected()
    {
        // IDEA-12.
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        QDir().mkpath(base + "/sub");
        write(base + "/sub/a.txt", "a");
        write(base + "/sub/b.txt", "b");
        write(base + "/sub/.secret", "s");
        FolderTab tab(base);
        QVERIFY(tab.openPath(base + "/sub/b.txt"));
        QCOMPARE(tab.currentPath(), base + "/sub");
        QTRY_COMPARE(tab.selectedPaths(), QStringList{base + "/sub/b.txt"});
        // In the folder already, it is only selected.
        QVERIFY(tab.openPath(base + "/sub/a.txt"));
        QTRY_COMPARE(tab.selectedPaths(), QStringList{base + "/sub/a.txt"});
        // Typed in the location bar, with the folder's own relative path.
        tab.editPath();
        tab.breadcrumb()->editor()->setText("b.txt");
        QTest::keyClick(tab.breadcrumb()->editor(), Qt::Key_Return);
        QTRY_COMPARE(tab.selectedPaths(), QStringList{base + "/sub/b.txt"});
        // A hidden one says why it can't be seen.
        QVERIFY(tab.openPath(base + "/sub/.secret"));
        QTRY_VERIFY(tab.statusText().contains("hidden"));
        // A new window given a file starts there too.
        FolderTab fresh(base + "/sub/a.txt");
        QCOMPARE(fresh.currentPath(), base + "/sub");
        QTRY_COMPARE(fresh.selectedPaths(), QStringList{base + "/sub/a.txt"});
    }

    void goingUpLandsOnTheFolderLeft()
    {
        // NAV-08: by the Up key, the location bar, or Back.
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        QDir().mkpath(base + "/a/deep/er");
        QDir().mkpath(base + "/b");
        FolderTab tab(base + "/a/deep/er");
        auto current = [&] { return tab.fileView()->currentIndex().data().toString(); };
        tab.goUp();
        QTRY_COMPARE(current(), QString("er"));
        // Marked, not selected, so nothing acts on it by surprise.
        QCOMPARE(tab.selectedCount(), 0);
        QVERIFY(tab.openPath(base));
        QTRY_COMPARE(current(), QString("a"));
        QVERIFY(tab.goBack());
        QTRY_COMPARE(tab.currentPath(), base + "/a/deep");
        QVERIFY(tab.openPath(base + "/b"));
        QVERIFY(tab.goBack());
        QTRY_COMPARE(current(), QString());
    }

    void tabStartingInAMissingFolderFallsBackHomeAndSaysWhy()
    {
        FolderTab tab("/definitely/not/here");
        QCOMPARE(tab.currentPath(), canonical(QDir::homePath()));
        QVERIFY(tab.statusText().contains("/definitely/not/here"));
    }

    void tabNavigatesThroughHistory()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("a/b");
        const QString root = canonical(dir.path());

        FolderTab tab(root);
        QVERIFY(tab.openPath(root + "/a"));
        QVERIFY(tab.openPath(root + "/a/b"));
        QVERIFY(tab.goBack(2));
        QCOMPARE(tab.currentPath(), root);
        QVERIFY(tab.goForward());
        QCOMPARE(tab.currentPath(), root + "/a");
        QVERIFY(!tab.goBack(5));
        QCOMPARE(tab.currentPath(), root + "/a");
    }

    void tabHistorySkipsFoldersThatWereDeleted()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkdir("gone");
        const QString root = canonical(dir.path());

        FolderTab tab(root + "/gone");
        QVERIFY(tab.openPath(root));
        QVERIFY(QDir(root + "/gone").removeRecursively());
        QVERIFY(!tab.goBack());
        QCOMPARE(tab.currentPath(), root);
        QVERIFY(tab.history().canGoBack()); // history wasn't moved
    }

    void tabGoesUpLeavingAGhostAndSelectingTheChild()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("a/b");
        const QString root = canonical(dir.path());

        FolderTab tab(root + "/a/b");
        tab.goUp();
        QCOMPARE(tab.currentPath(), root + "/a");
        QCOMPARE(tab.ghostPath(), root + "/a/b");
        QTRY_VERIFY(tab.fileView()->currentIndex().isValid());
        QCOMPARE(tab.fileView()->currentIndex().data().toString(), QString("b"));
        tab.goUp();
        QCOMPARE(tab.ghostPath(), root + "/a/b");
        QVERIFY(tab.openPath(root + "/a/b"));
        QVERIFY(tab.ghostPath().isEmpty());
    }

    void tabGoesToTheRootOfItsFilesystem()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkdir("x");
        const QString start = canonical(dir.path() + "/x");
        const QString mountRoot = QStorageInfo(start).rootPath();

        FolderTab tab(start);
        tab.goRoot();
        QCOMPARE(tab.currentPath(), mountRoot);
        tab.goRoot(); // already at the top of this filesystem: go to /
        QCOMPARE(tab.currentPath(), QString("/"));
    }

    void tabBreadcrumbRequestsNavigate()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkdir("a");
        const QString root = canonical(dir.path());
        FolderTab tab(root);
        emit tab.breadcrumb()->pathRequested(root + "/a");
        QCOMPARE(tab.currentPath(), root + "/a");
        QCOMPARE(tab.breadcrumb()->path(), root + "/a");
    }

    // --- File display tabs (TAB-01) --------------------------------------

    void displayAddsDuplicatesAndClosesTabs()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkdir("a");
        const QString root = canonical(dir.path());

        FileDisplay display;
        display.addTab(root);
        QVERIFY(!display.closeTab(0)); // the last tab stays
        display.currentTab()->openPath(root + "/a");

        FolderTab *copy = display.duplicateTab(0);
        QCOMPARE(display.tabCount(), 2);
        QCOMPARE(display.currentIndex(), 1);
        QCOMPARE(copy->currentPath(), root + "/a");
        QVERIFY(copy->history().canGoBack()); // the copy keeps the history
        QCOMPARE(display.tabText(1), QString("a"));

        display.addTab(root);
        QCOMPARE(display.tabCount(), 3);
        QCOMPARE(display.currentIndex(), 2);
        display.cycleTab(1);
        QCOMPARE(display.currentIndex(), 0);
        display.cycleTab(-1);
        QCOMPARE(display.currentIndex(), 2);

        QVERIFY(display.closeTab(0));
        QCOMPARE(display.tabCount(), 2);
    }

    void displayTabLabelFollowsTheFolder()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkdir("R&D");
        FileDisplay display;
        display.addTab(dir.path());
        display.currentTab()->openPath(dir.path() + "/R&D");
        QCOMPARE(display.tabText(0), QString("R&&D"));
        QCOMPARE(display.tabToolTip(0), canonical(dir.path() + "/R&D"));
    }

    // --- Lister: dual display and source/destination (LST-02, LST-03) -----

    void roleAssignment()
    {
        int s, d;
        MainWindow::assignRoles(false, 1, -1, Role::None, &s, &d);
        QCOMPARE(s, 1);
        QCOMPARE(d, -1);
        MainWindow::assignRoles(true, 1, -1, Role::None, &s, &d);
        QCOMPARE(s, 1);
        QCOMPARE(d, 0);
        MainWindow::assignRoles(true, 1, 0, Role::Source, &s, &d);
        QCOMPARE(s, 0);
        QCOMPARE(d, 1);
        MainWindow::assignRoles(true, 0, 0, Role::Destination, &s, &d);
        QCOMPARE(s, 1);
        QCOMPARE(d, 0);
    }

    void listerStartsSingle()
    {
        QTemporaryDir dir;
        MainWindow w(dir.path());
        QVERIFY(!w.isDual());
        QVERIFY(w.display(1)->isHidden());
        QCOMPARE(w.sourceTab()->currentPath(), canonical(dir.path()));
        QCOMPARE(w.destinationTab(), nullptr);
        QCOMPARE(w.display(0)->role(), Role::None);
    }

    void listerTogglesDual()
    {
        QTemporaryDir dir;
        MainWindow w(dir.path());
        w.setDual(true);
        QVERIFY(!w.display(1)->isHidden());
        QCOMPARE(w.display(1)->currentTab()->currentPath(), canonical(dir.path()));
        QCOMPARE(w.sourceSide(), 0);
        QCOMPARE(w.destinationSide(), 1);
        QCOMPARE(w.display(0)->role(), Role::Source);
        QCOMPARE(w.display(1)->role(), Role::Destination);

        // Clicking the other side makes it the source.
        w.activateSide(1);
        QCOMPARE(w.sourceSide(), 1);
        QCOMPARE(w.display(0)->role(), Role::Destination);

        // Going single keeps the side in use; its partner keeps its tabs.
        w.display(0)->addTab(dir.path());
        w.setDual(false);
        QVERIFY(w.display(0)->isHidden());
        QVERIFY(!w.display(1)->isHidden());
        QCOMPARE(w.display(1)->role(), Role::None);
        w.setDual(true);
        QCOMPARE(w.display(0)->tabCount(), 2);
    }

    void listerLocksRoles()
    {
        QTemporaryDir dir;
        MainWindow w(dir.path());
        w.setDual(true);
        w.lockActiveSide(Role::Source); // side 0
        w.activateSide(1);
        QCOMPARE(w.activeSide(), 1);
        QCOMPARE(w.sourceSide(), 0); // still the source
        QVERIFY(w.display(0)->isRoleLocked());

        w.lockActiveSide(Role::Destination); // side 1 is now locked as destination
        w.activateSide(0);
        w.activateSide(1);
        QCOMPARE(w.sourceSide(), 0);
        QCOMPARE(w.destinationSide(), 1);

        w.lockActiveSide(Role::None);
        QCOMPARE(w.sourceSide(), 1);
        QVERIFY(!w.display(1)->isRoleLocked());

        // A single display can't be locked, and leaving dual clears locks.
        w.lockActiveSide(Role::Source);
        w.setDual(false);
        w.setDual(true);
        QVERIFY(!w.display(0)->isRoleLocked() && !w.display(1)->isRoleLocked());
    }

    void listerSplitsTabsToTheOtherSide()
    {
        QTemporaryDir dir;
        for (const char *n : {"a", "b", "c", "d"})
            QDir(dir.path()).mkdir(n);
        MainWindow w(dir.path() + "/a");
        FileDisplay *left = w.display(0);
        for (const char *n : {"b", "c", "d"})
            left->addTab(dir.path() + '/' + n);
        left->tab(2)->setLabel("Third");
        left->tab(2)->setLock(FolderTab::Lock::Locked);
        left->tab(3)->openPath(dir.path());
        QVERIFY(left->tab(3)->history().canGoBack());

        w.splitTabs(0, 0, false); // the first tab would leave none behind
        QCOMPARE(left->tabCount(), 4);
        QVERIFY(!w.isDual());

        w.splitTabs(0, 2, false);
        QVERIFY(w.isDual());
        QCOMPARE(left->tabCount(), 2);
        FileDisplay *right = w.display(1);
        // Only the split tabs: turning on the dual display added none.
        QCOMPARE(right->tabCount(), 2);
        QCOMPARE(right->tab(0)->displayName(), QString("Third"));
        QVERIFY(right->tab(0)->isLocked());
        QVERIFY(right->tab(1)->history().canGoBack());
        QCOMPARE(right->currentIndex(), 0);
        QCOMPARE(w.activeSide(), 1);
        QCOMPARE(left->tab(1)->currentPath(), canonical(dir.path() + "/b"));

        // Already dual: added after the other side's own tabs, and links
        // that would no longer face each other are dropped.
        w.toggleLink(1, 1); // right's d with left's current tab
        QVERIFY(right->tab(1)->linkedTab());
        w.splitTabs(1, 1, false);
        QCOMPARE(right->tabCount(), 1);
        QCOMPARE(left->tabCount(), 3);
        QCOMPARE(left->currentIndex(), 2);
        QVERIFY(!left->tab(2)->linkedTab());
        for (int i = 0; i < left->tabCount(); ++i)
            QVERIFY(!left->tab(i)->linkedTab());
    }

    void listerSplitsTabsToANewWindow()
    {
        QTemporaryDir dir;
        for (const char *n : {"a", "b", "c"})
            QDir(dir.path()).mkdir(n);
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        ListerManager manager(&settings);
        MainWindow *first = manager.openDefault(dir.path() + "/a");
        FileDisplay *display = first->display(0);
        display->addTab(dir.path() + "/b");
        display->addTab(dir.path() + "/c");
        display->tab(1)->setColorName("blue");
        display->tab(2)->openPath(dir.path());
        display->setCurrentIndex(2);

        first->splitTabs(0, 1, true);
        QCOMPARE(manager.windows().size(), 2);
        QCOMPARE(display->tabCount(), 1);
        QCOMPARE(display->currentTab()->currentPath(), canonical(dir.path() + "/a"));
        MainWindow *second = manager.windows().at(1);
        QVERIFY(second != first);
        QVERIFY(!second->isDual());
        FileDisplay *moved = second->display(0);
        QCOMPARE(moved->tabCount(), 2);
        QCOMPARE(moved->tab(0)->currentPath(), canonical(dir.path() + "/b"));
        QCOMPARE(moved->tab(0)->colorName(), QString("blue"));
        QCOMPARE(moved->tab(1)->currentPath(), canonical(dir.path()));
        QVERIFY(moved->tab(1)->history().canGoBack());
        // The tab that was current is current there.
        QCOMPARE(moved->currentIndex(), 1);
        // Moved, not closed: nothing to reopen.
        QVERIFY(first->closedTabs().isEmpty());
    }

    void listerMovesTabsBetweenSides()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkdir("moving");
        MainWindow w(dir.path());
        w.moveTabToOtherSide(0, 0); // nowhere to go in a single display
        QCOMPARE(w.display(0)->tabCount(), 1);

        w.setDual(true);
        w.moveTabToOtherSide(0, 0); // the last tab on a side can't leave it
        QCOMPARE(w.display(0)->tabCount(), 1);

        w.display(0)->addTab(dir.path() + "/moving");
        w.moveTabToOtherSide(0, 1);
        QCOMPARE(w.display(0)->tabCount(), 1);
        QCOMPARE(w.display(1)->tabCount(), 2);
        QCOMPARE(w.display(1)->currentTab()->currentPath(), canonical(dir.path() + "/moving"));
        QCOMPARE(w.activeSide(), 1);

        // The moved tab still reports to its new side.
        QSignalSpy spy(w.display(1), &FileDisplay::tabPathChanged);
        w.display(1)->currentTab()->openPath(dir.path());
        QCOMPARE(spy.count(), 1);
    }

    void listerActivatesSidesByClickAndTab()
    {
        QTemporaryDir dir;
        MainWindow w(dir.path());
        w.setDual(true);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));

        // Clicking the right side's tab bar (which takes no focus) activates it.
        QTabBar *rightTabs = w.display(1)->tabBar();
        QTest::mouseClick(rightTabs, Qt::LeftButton, {}, rightTabs->tabRect(0).center());
        QCOMPARE(w.activeSide(), 1);
        QCOMPARE(w.sourceSide(), 1);

        // Tab in a file list jumps to the other side's list.
        QAbstractItemView *rightView = w.display(1)->currentTab()->fileView();
        rightView->setFocus();
        QTRY_VERIFY(rightView->hasFocus());
        QTest::keyClick(rightView, Qt::Key_Tab);
        QTRY_VERIFY(w.display(0)->currentTab()->fileView()->hasFocus());
        QCOMPARE(w.activeSide(), 0);
        QCOMPARE(w.sourceSide(), 0);
    }

    void listerMovesKeyboardToParts()
    {
        QTemporaryDir dir;
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));

        // Asking for the right files turns on the dual display.
        QVERIFY(w.focusPart(MainWindow::Part::RightFiles));
        QVERIFY(w.isDual());
        QTRY_VERIFY(w.display(1)->currentTab()->fileView()->hasFocus());
        QCOMPARE(w.activeSide(), 1);
        QVERIFY(w.focusPart(MainWindow::Part::LeftFiles));
        QTRY_VERIFY(w.display(0)->currentTab()->fileView()->hasFocus());

        // The viewer pane shows if it wasn't.
        QVERIFY(w.focusPart(MainWindow::Part::Viewer));
        QVERIFY(w.isViewerShown());
        QTRY_VERIFY(w.viewerPane()->isAncestorOf(QApplication::focusWidget()) ||
                    w.viewerPane()->hasFocus());

        // Ctrl+F6 goes round: tree, left, right, viewer, from the viewer to
        // the tree.
        w.setTreeShown(true);
        const QList<QWidget *> parts = w.focusParts();
        QVERIFY(parts.size() >= 4);
        QCOMPARE(parts.last(), w.viewerPane());
        w.cycleFocus(1);
        QTRY_VERIFY(parts.first()->isAncestorOf(QApplication::focusWidget()) || parts.first()->hasFocus());
        w.cycleFocus(-1);
        QTRY_VERIFY(w.viewerPane()->isAncestorOf(QApplication::focusWidget()) || w.viewerPane()->hasFocus());

        // The location bar is edited in place.
        QVERIFY(w.focusPart(MainWindow::Part::Location));
        QTRY_VERIFY(qobject_cast<QLineEdit *>(QApplication::focusWidget()));
    }

    void listerTabKeyMovesThroughWindow()
    {
        QTemporaryDir dir;
        MainWindow w(dir.path());
        w.setDual(true);
        w.setTreeShown(true);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        TabOptions options = w.tabOptions();
        options.tabMovesThroughWindow = true;
        w.setTabOptions(options);

        // From the left files, Tab goes to the right side's tree rather than
        // straight to its files, and Shift+Tab comes back.
        QAbstractItemView *left = w.display(0)->currentTab()->fileView();
        left->setFocus();
        QTRY_VERIFY(left->hasFocus());
        const QList<QWidget *> parts = w.focusParts();
        const int at = int(parts.indexOf(w.display(0)->currentTab()));
        QVERIFY(at >= 0);
        QTest::keyClick(left, Qt::Key_Tab);
        QWidget *next = parts.at(at + 1);
        QTRY_VERIFY(next->isAncestorOf(QApplication::focusWidget()) || next->hasFocus());
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Backtab, Qt::ShiftModifier);
        QTRY_VERIFY(left->hasFocus());
    }

    void listerStatusBarChoices()
    {
        QTemporaryDir dir;
        write(dir.path() + "/a.txt", "a");
        MainWindow w(dir.path());
        w.setDual(true);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        QTRY_VERIFY(w.activeTab()->itemCount() == 1);
        QVERIFY(w.statusBar()->isVisible());
        QVERIFY(!w.display(0)->statusLine()->isVisible());

        // A line for each side, each with its own count.
        TabOptions options = w.tabOptions();
        options.statusBar = "sides";
        w.setTabOptions(options);
        QVERIFY(!w.statusBar()->isVisible());
        QVERIFY(w.display(0)->statusLine()->isVisible());
        QVERIFY(w.display(1)->statusLine()->isVisible());
        QTRY_VERIFY(w.display(1)->statusLine()->text().contains("1 item"));
        // A message still shows, in the window's bar, while it lasts.
        w.statusBar()->showMessage("Hello");
        QVERIFY(w.statusBar()->isVisible());
        w.statusBar()->clearMessage();
        QVERIFY(!w.statusBar()->isVisible());

        // Off: nothing, until there's an error.
        options.statusBar = "off";
        w.setTabOptions(options);
        QVERIFY(!w.statusBar()->isVisible());
        QVERIFY(!w.display(0)->statusLine()->isVisible());
        w.activeTab()->showError("Something went wrong");
        QTRY_VERIFY(w.statusBar()->isVisible());
    }

    void listerTurnsOnDualAsChosen()
    {
        QTemporaryDir dir;
        for (auto name : {"a", "b", "set"})
            QDir(dir.path()).mkpath(name);
        const QString root = canonical(dir.path());
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        MainWindow w(ListerState::startingIn(ListerState(), root + "/a"), &settings, nullptr);
        auto pathOf = [&w](int side) { return w.display(side)->currentTab()->currentPath(); };

        // Usually the other side keeps the tabs it had.
        w.turnOnDual();
        QCOMPARE(pathOf(1), root + "/a");
        w.display(1)->currentTab()->openPath(root + "/b");
        w.setDual(false);
        w.turnOnDual();
        QCOMPARE(pathOf(1), root + "/b");
        QCOMPARE(w.activeSide(), 0);

        // The same folder, and the new side as the source.
        TabOptions options = w.tabOptions();
        options.dualOpens = "same";
        options.dualNewSource = true;
        w.setTabOptions(options);
        w.setDual(false);
        w.turnOnDual();
        QCOMPARE(pathOf(1), root + "/a");
        QCOMPARE(w.activeSide(), 1);
        QCOMPARE(w.sourceSide(), 1);
        QCOMPARE(w.display(1)->tabCount(), 1);

        // A set folder, with ~ allowed; one that's gone says so.
        options.dualNewSource = false;
        options.dualOpens = "folder";
        options.dualFolder = root + "/set";
        w.setTabOptions(options);
        w.setDual(false);
        w.turnOnDual();
        QCOMPARE(pathOf(0), root + "/set");
        options.dualFolder = root + "/gone";
        w.setTabOptions(options);
        w.setDual(false);
        w.activeTab()->clearError();
        w.turnOnDual();
        QVERIFY(w.isDual());
        QVERIFY(w.activeTab()->errorId());

        // A tab group's tabs replace the side's.
        ListerState group;
        group.sides[0].tabs << ListerState::Tab::at(root + "/b") << ListerState::Tab::at(root + "/set");
        group.sides[0].current = 1;
        SavedSets::saveTabGroup(settings, "Pair", group);
        options.dualOpens = "group";
        options.dualGroup = "Pair";
        w.setTabOptions(options);
        w.setDual(false);
        const int other = 1 - w.activeSide();
        w.turnOnDual();
        QCOMPARE(w.display(other)->tabCount(), 2);
        QCOMPARE(pathOf(other), root + "/set");
    }

    void navigationLockMapsPaths()
    {
        QString a = "/work/site", b = "/backup/site";
        QCOMPARE(MainWindow::lockedPath(&a, &b, "/work/site/css"), QString("/backup/site/css"));
        QCOMPARE(MainWindow::lockedPath(&a, &b, "/work/site"), QString("/backup/site"));
        // Above where it started, both go up, and down again from there.
        QCOMPARE(MainWindow::lockedPath(&a, &b, "/work/other/x"), QString("/backup/other/x"));
        QCOMPARE(a, QString("/work"));
        QCOMPARE(b, QString("/backup"));
        QCOMPARE(MainWindow::lockedPath(&a, &b, "/"), QString("/"));
        QString c = "/a/b/c", d = "/z";
        QCOMPARE(MainWindow::lockedPath(&c, &d, "/a"), QString("/"));
        QCOMPARE(MainWindow::lockedPath(&c, &d, "/a/q"), QString("/q"));
    }

    void navigationLockMovesBothSides()
    {
        QTemporaryDir dir;
        for (auto name : {"one/src/lib", "one/docs", "one/only", "two/src/lib", "two/docs", "two/src/locked"})
            QDir(dir.path()).mkpath(name);
        const QString root = canonical(dir.path());
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        MainWindow w(ListerState::startingIn(ListerState(), root + "/one"), &settings, nullptr);
        auto pathOf = [&w](int side) { return w.display(side)->currentTab()->currentPath(); };

        // Turning it on turns on the dual display.
        w.setNavigationLock(true);
        QVERIFY(w.isDual());
        QVERIFY(w.isNavigationLocked());
        w.setNavigationLock(false);
        w.display(1)->currentTab()->openPath(root + "/two");
        QCOMPARE(pathOf(0), root + "/one");
        w.setNavigationLock(true);
        FolderTab *left = w.display(0)->currentTab();
        FolderTab *right = w.display(1)->currentTab();

        left->openPath(root + "/one/src/lib");
        QCOMPARE(pathOf(1), root + "/two/src/lib");
        left->goUp();
        QCOMPARE(pathOf(1), root + "/two/src");
        // Either side leads.
        right->openPath(root + "/two/docs");
        QCOMPARE(pathOf(0), root + "/one/docs");
        QVERIFY(!w.isOutOfStep());

        // A folder only one side has leaves the other where it is, and says so.
        left->openPath(root + "/one/only");
        QCOMPARE(pathOf(1), root + "/two/docs");
        QVERIFY(w.isOutOfStep());
        QVERIFY(left->errorId());
        QVERIFY(left->statusText().contains("only"));
        // Coming back puts them in step again.
        left->openPath(root + "/one/src");
        QCOMPARE(pathOf(1), root + "/two/src");
        QVERIFY(!w.isOutOfStep());
        QVERIFY(w.display(0)->statusLine()->text().endsWith("Navigation Lock"));

        // Back follows too.
        left->goBack();
        QCOMPARE(pathOf(0), root + "/one/only");
        QCOMPARE(pathOf(1), root + "/two/src");

        // It's kept with the window, and goes when the dual display does.
        QVERIFY(w.state().navLock);
        w.setDual(false);
        QVERIFY(!w.isNavigationLocked());
        QVERIFY(!w.state().navLock);
    }

    void folderPairsMatch()
    {
        using FolderPairs::Pair;
        Pair plain;
        plain.folder = "/work/site";
        plain.partner = "/backup/site";
        QVERIFY(FolderPairs::error(plain).isEmpty());
        QCOMPARE(FolderPairs::partnerOf({plain}, "/work/site"), QString("/backup/site"));
        QCOMPARE(FolderPairs::partnerOf({plain}, "/work/site/css/"), QString("/backup/site/css"));
        // Both ways.
        QCOMPARE(FolderPairs::partnerOf({plain}, "/backup/site/js"), QString("/work/site/js"));
        QVERIFY(FolderPairs::partnerOf({plain}, "/work/sites").isEmpty());
        QVERIFY(FolderPairs::partnerOf({plain}, "/work").isEmpty());

        Pair pattern;
        pattern.pattern = true;
        pattern.folder = "/home/(\\w+)/src/(.*)";
        pattern.partner = "/mnt/mirror/\\1/\\2";
        QVERIFY(FolderPairs::error(pattern).isEmpty());
        int which = -1;
        QCOMPARE(FolderPairs::partnerOf({plain, pattern}, "/home/kim/src/app/ui", &which),
                 QString("/mnt/mirror/kim/app/ui"));
        QCOMPARE(which, 1);
        // Patterns work one way.
        QVERIFY(FolderPairs::partnerOf({pattern}, "/mnt/mirror/kim/app").isEmpty());

        Pair bad = plain;
        bad.partner = "/work/site/inside";
        QVERIFY(!FolderPairs::error(bad).isEmpty());
        bad = plain;
        bad.partner = "relative";
        QVERIFY(!FolderPairs::error(bad).isEmpty());
        bad = pattern;
        bad.folder = "(unclosed";
        QVERIFY(!FolderPairs::error(bad).isEmpty());

        // Kept in the settings.
        QTemporaryDir dir;
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        pattern.automatic = true;
        pattern.locks = true;
        FolderPairs::save(settings, {plain, pattern});
        QCOMPARE(FolderPairs::load(settings), (QList<Pair>{plain, pattern}));
    }

    void pairedFoldersOpenTogether()
    {
        QTemporaryDir dir;
        for (auto name : {"work/site/css", "backup/site/css", "elsewhere"})
            QDir(dir.path()).mkpath(name);
        const QString root = canonical(dir.path());
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        MainWindow w(ListerState::startingIn(ListerState(), root + "/elsewhere"), &settings, nullptr);
        auto pathOf = [&w](int side) { return w.display(side)->currentTab()->currentPath(); };
        FolderTab *tab = w.activeTab();

        FolderPairs::Pair pair;
        pair.folder = root + "/work/site";
        pair.partner = root + "/backup/site";
        TabOptions options = w.tabOptions();
        options.folderPairs = {pair};
        w.setTabOptions(options);

        // Asked for, from the Go menu.
        tab->openPath(root + "/work/site/css");
        QVERIFY(!w.isDual());
        QVERIFY(w.showPairedFolder());
        QVERIFY(w.isDual());
        QCOMPARE(w.activeSide(), 0);
        QCOMPARE(pathOf(1), root + "/backup/site/css");
        tab->openPath(root + "/elsewhere");
        QVERIFY(!w.showPairedFolder());
        w.setDual(false);

        // By itself, turning on the dual display and the lock.
        options.folderPairs[0].automatic = true;
        options.folderPairs[0].locks = true;
        w.setTabOptions(options);
        tab->openPath(root + "/work/site");
        QVERIFY(w.isDual());
        QCOMPARE(pathOf(1), root + "/backup/site");
        QVERIFY(w.isNavigationLocked());
        tab->openPath(root + "/work/site/css");
        QCOMPARE(pathOf(1), root + "/backup/site/css");

        // Moving about inside the pair doesn't open it again.
        w.setNavigationLock(false);
        w.display(1)->currentTab()->openPath(root + "/elsewhere");
        tab->goUp();
        QCOMPARE(pathOf(1), root + "/elsewhere");

        // Without the dual display, a pair that mustn't turn it on waits.
        w.setDual(false);
        options.folderPairs[0].turnsOnDual = false;
        w.setTabOptions(options);
        tab->openPath(root + "/elsewhere");
        tab->openPath(root + "/work/site");
        QVERIFY(!w.isDual());
    }

    void listerSwitchesLayout()
    {
        QTemporaryDir dir;
        MainWindow w(dir.path());
        auto *splitter = w.findChild<QSplitter *>("sides");
        QCOMPARE(splitter->orientation(), Qt::Horizontal);
        w.setLayout(MainWindow::Layout::Stacked);
        QCOMPARE(splitter->orientation(), Qt::Vertical);
    }

    void listerRemembersDualAndLayout()
    {
        QTemporaryDir dir;
        const QString file = dir.path() + "/cargohatch.conf";
        {
            QSettings settings(file, QSettings::IniFormat);
            MainWindow w(dir.path(), &settings);
            w.setDual(true);
            w.setLayout(MainWindow::Layout::Stacked);
            w.saveSettings();
        }
        QSettings settings(file, QSettings::IniFormat);
        MainWindow w(dir.path(), &settings);
        QVERIFY(w.isDual());
        QCOMPARE(w.layout(), MainWindow::Layout::Stacked);
        QCOMPARE(w.display(1)->currentTab()->currentPath(), canonical(dir.path()));
    }

    // --- Tab bar options (TAB-02, TAB-04, TAB-05, TAB-07) ----------------

    void tabOptionsRoundTrip()
    {
        QTemporaryDir dir;
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        const TabOptions defaults = TabOptions::load(settings);
        QCOMPARE(defaults.position, TabOptions::Position::Top);
        QVERIFY(defaults.closeButtons && defaults.ctrlTabSwitcher && !defaults.closeWindowWithLastTab);

        TabOptions o;
        o.position = TabOptions::Position::Right;
        o.newTabButton = false;
        o.openNextToCurrent = true;
        o.closeButtons = false;
        o.doubleClickCloses = true;
        o.closeWindowWithLastTab = true;
        o.ctrlTabSwitcher = false;
        o.save(settings);
        const TabOptions back = TabOptions::load(settings);
        QCOMPARE(back.position, TabOptions::Position::Right);
        QVERIFY(!back.newTabButton && back.openNextToCurrent && !back.closeButtons && back.doubleClickCloses);
        QVERIFY(back.closeWindowWithLastTab && !back.ctrlTabSwitcher);
    }

    void displayOpensNewTabsNextToCurrent()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkdir("b");
        FileDisplay display;
        display.addTab(dir.path());
        display.addTab(dir.path());
        display.addTab(dir.path());
        display.setCurrentIndex(0);
        display.addTab(dir.path() + "/b"); // at the end by default
        QCOMPARE(display.currentIndex(), 3);

        TabOptions o;
        o.openNextToCurrent = true;
        display.setOptions(o);
        display.setCurrentIndex(0);
        FolderTab *tab = display.addTab(dir.path() + "/b");
        QCOMPARE(display.currentIndex(), 1);
        QCOMPARE(display.indexOf(tab), 1);
        QCOMPARE(display.currentTab(), tab);
    }

    void displayKeepsPagesInStepWithMovedTabs()
    {
        QTemporaryDir dir;
        for (auto name : {"a", "b", "c"})
            QDir(dir.path()).mkdir(name);
        FileDisplay display;
        for (auto name : {"a", "b", "c"})
            display.addTab(dir.path() + "/" + name);
        display.setCurrentIndex(0);
        display.tabBar()->moveTab(0, 2); // as a drag would
        QCOMPARE(display.tab(2)->title(), QString("a"));
        QCOMPARE(display.tabText(2), QString("a"));
        QCOMPARE(display.currentIndex(), 2);
        QCOMPARE(display.currentTab()->title(), QString("a"));

        display.closeTab(0); // "b"
        QCOMPARE(display.tabCount(), 2);
        QCOMPARE(display.currentTab()->title(), QString("a"));
        QCOMPARE(display.tab(0)->title(), QString("c"));
    }

    void displayCloseButtons()
    {
        QTemporaryDir dir;
        FileDisplay display;
        display.addTab(dir.path());
        auto closeButton = [&](int i) {
            const auto side = QTabBar::ButtonPosition(display.style()->styleHint(
                QStyle::SH_TabBar_CloseButtonPosition, nullptr, display.tabBar()));
            return qobject_cast<QToolButton *>(display.tabBar()->tabButton(i, side));
        };
        QVERIFY(closeButton(0));
        QVERIFY(closeButton(0)->isHidden()); // a lone tab can't be closed
        display.setLastTabClosable(true);
        QVERIFY(!closeButton(0)->isHidden());
        display.setLastTabClosable(false);

        display.addTab(dir.path());
        QVERIFY(!closeButton(0)->isHidden());
        closeButton(0)->click();
        QCOMPARE(display.tabCount(), 1);

        TabOptions o;
        o.closeButtons = false;
        display.setOptions(o);
        QVERIFY(!closeButton(0));
        o.closeButtons = true;
        display.setOptions(o);
        QVERIFY(closeButton(0));
    }

    void displayAsksTheWindowAboutTheLastTab()
    {
        QTemporaryDir dir;
        FileDisplay display;
        display.addTab(dir.path());
        QSignalSpy spy(&display, &FileDisplay::lastTabCloseRequested);
        QVERIFY(!display.closeTab(0));
        QCOMPARE(spy.count(), 1);
        QCOMPARE(display.tabCount(), 1);
    }

    void displayPutsTabsOnAnySide()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkdir("a folder with a long name");
        FileDisplay display;
        display.addTab(dir.path() + "/a folder with a long name");
        display.resize(800, 400);
        display.show();
        QVERIFY(QTest::qWaitForWindowExposed(&display));

        TabOptions o;
        o.position = TabOptions::Position::Left;
        display.setOptions(o);
        QCOMPARE(display.tabBar()->shape(), QTabBar::RoundedWest);
        QTRY_VERIFY(display.tabBar()->mapTo(&display, QPoint()).x() < display.currentTab()->mapTo(&display, QPoint()).x());
        // Level text: a vertical tab is wider than it is tall.
        const QRect r = display.tabBar()->tabRect(0);
        QVERIFY2(r.width() > r.height(), qPrintable(QString("%1x%2").arg(r.width()).arg(r.height())));
        QVERIFY(r.width() <= FolderTabBar::kMaxVerticalWidth);

        o.position = TabOptions::Position::Right;
        display.setOptions(o);
        QCOMPARE(display.tabBar()->shape(), QTabBar::RoundedEast);
        QTRY_VERIFY(display.tabBar()->mapTo(&display, QPoint()).x() > display.currentTab()->mapTo(&display, QPoint()).x());

        o.position = TabOptions::Position::Bottom;
        display.setOptions(o);
        QCOMPARE(display.tabBar()->shape(), QTabBar::RoundedSouth);
        QTRY_VERIFY(display.tabBar()->mapTo(&display, QPoint()).y() > display.currentTab()->mapTo(&display, QPoint()).y());
    }

    void tabSizingFollowsItsRules()
    {
        TabSizing s; // as tabs were sized before there was a choice
        QCOMPARE(s.width(100, 300), 100);
        QCOMPARE(s.width(400, 400), 220);
        QCOMPARE(s.shrunk(200), TabSizing::kShrinkFloor);
        QCOMPARE(s.shrunk(90), 90);
        QCOMPARE(s.shrunk(200, true), TabSizing::kSmallest); // a lone tab
        QCOMPARE(s.verticalTabWidth(500), TabSizing::kMaxVerticalWidth);

        s.sameSize = true;
        QCOMPARE(s.width(100, 180), 180);
        s.maxOn = false;
        QCOMPARE(s.width(100, 400), 400);
        s.fixed = true;
        s.fixedWidth = 120;
        s.minOn = true;
        s.minWidth = 200;
        QCOMPARE(s.width(300, 400), 120); // a set width ignores the limits
        QCOMPARE(s.shrunk(120), 120);

        s = TabSizing();
        s.minOn = true;
        s.minWidth = 90;
        QCOMPARE(s.width(40, 0), 90);
        QCOMPARE(s.shrunk(220), 90);
        QCOMPARE(s.shrunk(220, true), 90); // a set minimum holds for a lone tab too
        s.shrinkToFit = false;
        QCOMPARE(s.shrunk(220), 220);
        QCOMPARE(s.shrunk(220, true), 220);

        s.verticalFixed = true;
        s.verticalWidth = 150;
        QCOMPARE(s.verticalTabWidth(20), 150);

        QTemporaryDir dir;
        {
            QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
            TabOptions o;
            o.sizing = s;
            o.save(settings);
        }
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        QVERIFY(TabOptions::load(settings).sizing == s);
        settings.setValue("tabs/maxWidth", 5); // out of range: kept sensible
        QCOMPARE(TabOptions::load(settings).sizing.maxWidth, TabSizing::kSmallest);
    }

    void displaySizesTabs()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkdir("a");
        QDir(dir.path()).mkdir("a folder with a name long enough to be cut short");
        FileDisplay display;
        display.addTab(dir.path() + "/a");
        display.addTab(dir.path() + "/a folder with a name long enough to be cut short");
        display.resize(900, 400);
        display.show();
        QVERIFY(QTest::qWaitForWindowExposed(&display));
        FolderTabBar *bar = display.tabBar();
        auto width = [bar](int i) { return bar->tabRect(i).width(); };
        QTRY_VERIFY(width(0) < width(1));
        QCOMPARE(width(1), 220);

        TabOptions o;
        o.sizing.sameSize = true;
        display.setOptions(o);
        QTRY_COMPARE(width(0), 220);
        QCOMPARE(width(1), 220);

        o.sizing.fixed = true;
        o.sizing.fixedWidth = 160;
        display.setOptions(o);
        QTRY_COMPARE(width(0), 160);
        QCOMPARE(width(1), 160);

        o.sizing = TabSizing();
        o.sizing.minOn = true;
        o.sizing.minWidth = 180;
        display.setOptions(o);
        QTRY_COMPARE(width(0), 180);

        // Short of room, tabs shrink before the bar scrolls; or, told not
        // to, they keep their size.
        for (int i = 0; i < 6; ++i)
            display.addTab(dir.path() + "/a folder with a name long enough to be cut short");
        o.sizing = TabSizing();
        display.setOptions(o);
        QTRY_VERIFY(width(1) < 220);
        QVERIFY(width(1) >= TabSizing::kShrinkFloor);
        o.sizing.shrinkToFit = false;
        display.setOptions(o);
        QTRY_COMPARE(width(1), 220);

        o.sizing = TabSizing();
        o.position = TabOptions::Position::Left;
        o.sizing.verticalFixed = true;
        o.sizing.verticalWidth = 150;
        display.setOptions(o);
        QTRY_COMPARE(width(0), 150);
        QCOMPARE(width(1), 150);
    }

    void tabLabelsShowWhatTheyAreTold()
    {
        QTemporaryDir dir;
        for (const char *n : {"one", "two", "a folder with a name long enough to be cut short"})
            QDir(dir.path()).mkdir(n);
        FileDisplay display;
        display.addTab(dir.path() + "/one");
        display.addTab(dir.path() + "/two");
        display.addTab(dir.path() + "/a folder with a name long enough to be cut short");
        display.resize(900, 400);
        display.show();
        QVERIFY(QTest::qWaitForWindowExposed(&display));
        FolderTabBar *bar = display.tabBar();
        QCOMPARE(display.tabText(0), QString("one"));
        QVERIFY(bar->tabIcon(0).isNull());
        QCOMPARE(bar->elideMode(), Qt::ElideMiddle);

        TabOptions o;
        o.tabNumbers = true;
        o.tabFolderIcons = true;
        display.setOptions(o);
        QCOMPARE(display.tabText(0), QString("1: one"));
        QCOMPARE(display.tabText(1), QString("2: two"));
        QVERIFY(!bar->tabIcon(0).isNull());
        // Numbers follow the tabs as they move, open and close.
        bar->moveTab(0, 1);
        QCOMPARE(display.tabText(0), QString("1: two"));
        QCOMPARE(display.tabText(1), QString("2: one"));
        display.closeTab(0);
        QCOMPARE(display.tabText(0), QString("1: one"));
        display.addTab(dir.path() + "/two");
        QCOMPARE(display.tabText(2), QString("3: two"));
        // A lock shows instead of the folder.
        display.tab(0)->setLock(FolderTab::Lock::Locked);
        QVERIFY(bar->tabIcon(0).cacheKey() != FileDisplay::folderIcon(dir.path() + "/one").cacheKey());

        // The system's and home's drives aren't named.
        o.tabDriveNames = true;
        display.setOptions(o);
        QCOMPARE(FileDisplay::driveName(dir.path()), QString());
        QCOMPARE(FileDisplay::driveName(QDir::homePath()), QString());
        QCOMPARE(FileDisplay::driveName("/proc"), QString());
        QCOMPARE(display.tabText(0), QString("1: one"));

        o.tabShortening = FolderTabBar::Shortening::End;
        display.setOptions(o);
        QCOMPARE(bar->elideMode(), Qt::ElideRight);
        o.tabShortening = FolderTabBar::Shortening::Fade;
        display.setOptions(o);
        QCOMPARE(bar->elideMode(), Qt::ElideNone);
        // The long name is drawn faded rather than shortened with "…".
        QVERIFY(!bar->grab().toImage().isNull());

        QTemporaryDir conf;
        {
            QSettings settings(conf.path() + "/c.conf", QSettings::IniFormat);
            o.save(settings);
        }
        QSettings settings(conf.path() + "/c.conf", QSettings::IniFormat);
        const TabOptions back = TabOptions::load(settings);
        QVERIFY(back.tabNumbers && back.tabFolderIcons && back.tabDriveNames);
        QCOMPARE(back.tabShortening, FolderTabBar::Shortening::Fade);
    }

    void pausedListsCatchUpWhenResumed()
    {
        QTemporaryDir dir;
        FileModel model;
        model.setFolder(dir.path());
        QTRY_VERIFY(!model.isLoading());
        model.setPaused(true);
        write(dir.path() + "/new.txt", "x");
        QTRY_VERIFY(model.isStale());
        QTest::qWait(400); // longer than the gathering of changes
        QCOMPARE(model.rowCount(), 0);
        model.setPaused(false);
        QVERIFY(!model.isStale());
        QTRY_COMPARE(model.rowCount(), 1);
    }

    void backgroundTabsUpdateOrWait()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkdir("a");
        QDir(dir.path()).mkdir("b");
        FileDisplay display;
        display.addTab(dir.path() + "/a");
        display.addTab(dir.path() + "/b");
        display.show();
        QVERIFY(QTest::qWaitForWindowExposed(&display));
        FolderTab *a = display.tab(0);
        QTRY_VERIFY(!a->model()->isLoading());

        // As before: a tab out of sight keeps up.
        write(dir.path() + "/a/one.txt", "x");
        QTRY_COMPARE(a->model()->rowCount(), 1);

        TabOptions o;
        o.updateBackgroundTabs = false;
        display.setOptions(o);
        QVERIFY(a->model()->isPaused());
        QVERIFY(!display.tab(1)->model()->isPaused());
        write(dir.path() + "/a/two.txt", "x");
        QTRY_VERIFY(a->model()->isStale());
        QCOMPARE(a->model()->rowCount(), 1);
        display.setCurrentIndex(0);
        QVERIFY(!a->model()->isPaused());
        QTRY_COMPARE(a->model()->rowCount(), 2);
        QVERIFY(display.tab(1)->model()->isPaused());

        // A side out of sight waits as a whole.
        display.hide();
        QVERIFY(a->model()->isPaused());
        display.show();
        QVERIFY(!a->model()->isPaused());
        o.updateBackgroundTabs = true;
        display.setOptions(o);
        QVERIFY(!display.tab(1)->model()->isPaused());
    }

    void holdingFilesOverATabSwitchesToIt()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkdir("a");
        QDir(dir.path()).mkdir("b");
        write(dir.path() + "/file.txt", "x");
        FileDisplay display;
        display.addTab(dir.path() + "/a");
        display.addTab(dir.path() + "/b");
        display.resize(800, 300);
        display.show();
        QVERIFY(QTest::qWaitForWindowExposed(&display));
        FolderTabBar *bar = display.tabBar();
        auto hold = [&](int ms) {
            QMimeData mime;
            mime.setUrls({QUrl::fromLocalFile(dir.path() + "/file.txt")});
            const QPoint pos = bar->tabRect(0).center();
            const auto actions = Qt::CopyAction | Qt::MoveAction;
            QDragEnterEvent enter(pos, actions, &mime, Qt::LeftButton, {});
            QApplication::sendEvent(bar, &enter);
            QDragMoveEvent move(pos, actions, &mime, Qt::LeftButton, {});
            QApplication::sendEvent(bar, &move);
            QTest::qWait(ms);
            QDragLeaveEvent leave;
            QApplication::sendEvent(bar, &leave);
        };
        TabOptions o;
        o.tabDragSwitchMs = 0;
        display.setOptions(o);
        hold(900);
        QCOMPARE(display.currentIndex(), 1);

        o.tabDragSwitchMs = 400;
        display.setOptions(o);
        hold(150);
        QCOMPARE(display.currentIndex(), 1); // not yet
        hold(700);
        QCOMPARE(display.currentIndex(), 0);

        QTemporaryDir conf;
        {
            QSettings settings(conf.path() + "/c.conf", QSettings::IniFormat);
            o.updateBackgroundTabs = false;
            o.save(settings);
        }
        QSettings settings(conf.path() + "/c.conf", QSettings::IniFormat);
        QCOMPARE(TabOptions::load(settings).tabDragSwitchMs, 400);
        QVERIFY(!TabOptions::load(settings).updateBackgroundTabs);
    }

    void mountWatcherSeesDrivesGo()
    {
        const QByteArray before = "/dev/nvme0n1p2 / ext4 rw 0 0\n"
                                  "/dev/sdb1 /run/media/me/MY\\040STICK vfat rw 0 0\n"
                                  "//nas/share /mnt/nas cifs rw 0 0\n";
        QCOMPARE(MountWatcher::mountPoints(before),
                 QSet<QString>({"/", "/run/media/me/MY STICK", "/mnt/nas"}));
        MountWatcher *watcher = MountWatcher::instance();
        QSignalSpy spy(watcher, &MountWatcher::removed);
        watcher->update(before); // the machine's own mounts "go" here
        spy.clear();
        watcher->update(before);
        QCOMPARE(spy.count(), 0); // nothing changed
        watcher->update("/dev/nvme0n1p2 / ext4 rw 0 0\n");
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toStringList(), QStringList({"/mnt/nas", "/run/media/me/MY STICK"}));
        // And what comes back (IDEA-37 looks for leftovers then).
        QSignalSpy came(watcher, &MountWatcher::added);
        watcher->update("/dev/nvme0n1p2 / ext4 rw 0 0\n/dev/sdb1 /run/media/me/MY\\040STICK vfat rw 0 0\n");
        QCOMPARE(came.count(), 1);
        QCOMPARE(came.at(0).at(0).toStringList(), QStringList({"/run/media/me/MY STICK"}));
        // Put back what the machine really has, for the tests after.
        QFile real("/proc/self/mounts");
        QVERIFY(real.open(QIODevice::ReadOnly));
        watcher->update(real.readAll());
    }

    // --- Unfinished copies left on a drive that went away (IDEA-37) ------

    void leftoversAreFoundWhenTheDriveIsBack()
    {
        QTemporaryDir dir;
        const QString stick = dir.path() + "/stick", target = stick + "/photos.zip";
        LeftBehind *left = LeftBehind::instance();
        LeftBehind::setFile(dir.filePath("left-behind.json"));
        QSignalSpy found(left, &LeftBehind::found);

        // The names Qt gives what it writes beside a file.
        QVERIFY(LeftBehind::isTemporaryFor("photos.zip.Ab12Cd", target));
        QVERIFY(LeftBehind::isTemporaryFor("photos.zip.000000", target));
        for (const char *name : {"photos.zip", "photos.zip.bak", "photos.zip.Ab12Cd7", "photos.zip-Ab12Cd",
                                 "photos.zip.Ab-2Cd", "other.zip.Ab12Cd", "photos.zipAb12Cd"})
            QVERIFY2(!LeftBehind::isTemporaryFor(name, target), name);
        // Qt's own: a file written beside its target whose folder goes away
        // part way can't be cleaned up, and is there when it's back. (On
        // drives that can make files without names, nothing is left.)
        {
            const QString folder = dir.path() + "/real";
            QDir().mkpath(folder);
            {
                QSaveFile save(folder + "/big.bin");
                save.setDirectWriteFallback(false);
                QVERIFY(save.open(QIODevice::WriteOnly));
                save.write(QByteArray(1000, 'x'));
                save.flush();
                QVERIFY(QDir().rename(folder, folder + "-away"));
            }
            QVERIFY(QDir().rename(folder + "-away", folder));
            const QStringList there = QDir(folder).entryList(QDir::Files | QDir::Hidden);
            // bin/test runs this again where files can't be made without a
            // name (tests/notmpfile.c), so the check below always runs once.
            if (qEnvironmentVariableIsSet("CARGOHATCH_NAMED_TEMPS"))
                QVERIFY(!there.isEmpty());
            if (!there.isEmpty()) {
                QCOMPARE(there.size(), 1);
                QVERIFY2(LeftBehind::isTemporaryFor(there.first(), folder + "/big.bin"), qPrintable(there.first()));
            }
        }

        // A write that fails because its folder went away is noted, and
        // kept while the drive is away.
        QVERIFY(FileOpsDetail::orGone("No such file or directory", target).contains("isn't there any more"));
        QCOMPARE(left->pending(), QStringList({target}));
        QVERIFY(FileOpsDetail::orGone("Disk full", dir.path() + "/here.txt") == "Disk full");
        QCOMPARE(left->pending(), QStringList({target}));
        left->check();
        QCOMPARE(found.count(), 0);
        LeftBehind::setFile(LeftBehind::file());
        QCOMPARE(left->pending(), QStringList({target}));

        // Back: only what was being written then is offered.
        QDir().mkpath(stick);
        write(stick + "/photos.zip.Ab12Cd", "half an archive");
        write(stick + "/photos.zip", "the archive");
        write(stick + "/photos.zip.bak", "the user's");
        write(stick + "/other.zip.Xy34Zw", "another file's");
        write(stick + "/photos.zip.Old999", "from long before");
        {
            QFile old(stick + "/photos.zip.Old999");
            QVERIFY(old.open(QIODevice::ReadWrite));
            QVERIFY(old.setFileTime(QDateTime::currentDateTime().addSecs(-3600), QFileDevice::FileModificationTime));
        }
        left->check();
        QCOMPARE(found.count(), 1);
        auto leftovers = found.at(0).at(0).value<QList<LeftBehind::Leftover>>();
        QCOMPARE(leftovers.size(), 1);
        QCOMPARE(leftovers.first().path, stick + "/photos.zip.Ab12Cd");
        QCOMPARE(leftovers.first().size, qint64(15));
        // Asked once, not again while the question is open.
        left->check();
        QCOMPARE(found.count(), 1);
        QVERIFY(left->remove(leftovers).isEmpty());
        QVERIFY(!QFileInfo::exists(stick + "/photos.zip.Ab12Cd"));
        for (const char *name : {"photos.zip", "photos.zip.bak", "other.zip.Xy34Zw", "photos.zip.Old999"})
            QVERIFY2(QFileInfo::exists(stick + '/' + name), name);
        QVERIFY(left->pending().isEmpty());
        BackgroundSave::flush();
        QVERIFY(!QFileInfo::exists(LeftBehind::file()));

        // Kept: left where it is, and not asked about again.
        left->note(target);
        write(stick + "/photos.zip.Cd34Ef", "half");
        left->check();
        QCOMPARE(found.count(), 2);
        left->keep(found.at(1).at(0).value<QList<LeftBehind::Leftover>>());
        QVERIFY(QFileInfo::exists(stick + "/photos.zip.Cd34Ef"));
        left->check();
        QCOMPARE(found.count(), 2);
        QVERIFY(left->pending().isEmpty());

        // Written to since it was found: it's left alone.
        QFile::remove(stick + "/photos.zip.Cd34Ef");
        left->note(target);
        write(stick + "/photos.zip.Gh56Ij", "half");
        left->check();
        QCOMPARE(found.count(), 3);
        write(stick + "/photos.zip.Gh56Ij", "now something else");
        const QStringList problems = left->remove(found.at(2).at(0).value<QList<LeftBehind::Leftover>>());
        QCOMPARE(problems.size(), 1);
        QVERIFY(problems.first().contains("changed since"));
        QVERIFY(QFileInfo::exists(stick + "/photos.zip.Gh56Ij"));

        // Back with nothing left: the note just goes.
        left->note(stick + "/clean.txt");
        left->check();
        QCOMPARE(found.count(), 3);
        QVERIFY(left->pending().isEmpty());

        // In the program: a drive coming back makes it look, and the user
        // is asked.
        QFile::remove(stick + "/photos.zip.Gh56Ij");
        left->note(target);
        write(stick + "/photos.zip.Kl78Mn", "half");
        QList<QString> asked;
        ListerManager::setLeftoverAsker([&](const QList<LeftBehind::Leftover> &list, QWidget *) {
            for (const LeftBehind::Leftover &l : list)
                asked << QFileInfo(l.path).fileName();
            return true;
        });
        {
            ListerManager manager;
            QFile real("/proc/self/mounts");
            QVERIFY(real.open(QIODevice::ReadOnly));
            const QByteArray mounts = real.readAll();
            MountWatcher::instance()->update(mounts + "/dev/sdz1 /run/media/me/LEFTOVERS vfat rw 0 0\n");
            MountWatcher::instance()->update(mounts);
        }
        ListerManager::setLeftoverAsker([](const QList<LeftBehind::Leftover> &, QWidget *) { return false; });
        QCOMPARE(asked, QStringList({"photos.zip.Kl78Mn"}));
        QVERIFY(!QFileInfo::exists(stick + "/photos.zip.Kl78Mn"));
        QVERIFY(left->pending().isEmpty());
        LeftBehind::setFile(m_state.filePath("left-behind.json"));
    }

    void tabsCloseWhenTheirDriveGoes()
    {
        QTemporaryDir dir;
        const QString drive = canonical(dir.path()) + "/stick";
        for (const char *n : {"stick/photos", "stick/music", "stickers", "other"})
            QDir(dir.path()).mkpath(n);
        MainWindow w(drive + "/photos");
        FileDisplay *left = w.display(0);
        left->addTab(dir.path() + "/other");
        left->addTab(drive + "/music");
        left->tab(2)->setLock(FolderTab::Lock::Locked);
        left->addTab(dir.path() + "/stickers"); // only starts the same
        w.setDual(true);
        FileDisplay *right = w.display(1);
        right->tab(0)->openPath(drive);
        QTRY_COMPARE(right->tab(0)->currentPath(), drive);

        TabOptions o;
        o.closeTabsOnEject = false;
        w.setTabOptions(o);
        w.closeTabsOn({drive});
        QCOMPARE(left->tabCount(), 4);

        o.closeTabsOnEject = true;
        w.setTabOptions(o);
        w.closeTabsOn({drive});
        QCOMPARE(left->tabCount(), 2);
        QCOMPARE(left->tab(0)->currentPath(), canonical(dir.path() + "/other"));
        QCOMPARE(left->tab(1)->currentPath(), canonical(dir.path() + "/stickers"));
        // Ready to come back when the drive does.
        QCOMPARE(w.closedTabs().size(), 2);
        // A side's only tab goes home instead, lock or not.
        QCOMPARE(right->tabCount(), 1);
        QTRY_COMPARE(right->tab(0)->currentPath(), canonical(QDir::homePath()));
    }

    void dragTheEdgeOfSideTabs()
    {
        QTemporaryDir dir;
        FileDisplay display;
        display.addTab(dir.path());
        TabOptions o;
        o.position = TabOptions::Position::Left;
        display.setOptions(o);
        display.resize(800, 400);
        display.show();
        QVERIFY(QTest::qWaitForWindowExposed(&display));
        QWidget *edge = display.tabEdge();
        QTRY_VERIFY(edge->isVisible());
        QVERIFY(edge->x() > display.tabBar()->mapTo(&display, QPoint()).x());
        const int before = display.tabBar()->tabRect(0).width();
        QSignalSpy spy(&display, &FileDisplay::optionsChangeRequested);

        auto drag = [&](int dx) {
            const QPoint at = edge->rect().center();
            QTest::mousePress(edge, Qt::LeftButton, {}, at);
            QMouseEvent move(QEvent::MouseMove, QPointF(at + QPoint(dx, 0)), edge->mapToGlobal(QPointF(at + QPoint(dx, 0))),
                             Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(edge, &move);
            QTest::mouseRelease(edge, Qt::LeftButton, {}, at + QPoint(dx, 0));
        };
        drag(60);
        QCOMPARE(spy.count(), 1);
        TabSizing sizing = spy.last().at(0).value<TabOptions>().sizing;
        QVERIFY(sizing.verticalFixed);
        QCOMPARE(sizing.verticalWidth, before + 60);

        // On the right, the inner edge is the left one: dragging left widens.
        o.position = TabOptions::Position::Right;
        o.sizing = sizing;
        display.setOptions(o);
        QTRY_VERIFY(edge->x() < display.tabBar()->mapTo(&display, QPoint()).x());
        drag(-30);
        QCOMPARE(spy.last().at(0).value<TabOptions>().sizing.verticalWidth, before + 90);

        QTest::mouseDClick(edge, Qt::LeftButton);
        QVERIFY(!spy.last().at(0).value<TabOptions>().sizing.verticalFixed);

        o.position = TabOptions::Position::Top;
        display.setOptions(o);
        QVERIFY(!edge->isVisible());
    }

    void onlyDrivesOfTheirOwnCanBeEjected()
    {
        using Drives::isEjectable;
        QVERIFY(isEjectable("/run/media/me/STICK", "/dev/sdc1", "/"));
        QVERIFY(isEjectable("/media/STICK", "/dev/sdc1", "/"));
        QVERIFY(isEjectable("/mnt/data", "/dev/sda1", "/"));
        QVERIFY(isEjectable("/data", "/dev/sdb1", "/"));
        QVERIFY(!isEjectable("/", "/dev/nvme0n1p2", "/"));
        QVERIFY(!isEjectable("/home", "/dev/sda1", "/home"));
        QVERIFY(!isEjectable("/boot", "/dev/nvme0n1p1", "/"));
        QVERIFY(!isEjectable("/srv/files", "/dev/sdb1", "/"));
        QVERIFY(!isEjectable("/run/user/1000/gvfs", "gvfsd-fuse", "/"));
        QVERIFY(!isEjectable("/mnt/nas", "//nas/share", "/"));
        QVERIFY(!isEjectable("/mnt/image", "/dev/loop0", "/"));
        // Disk images the desktop mounted are ejected like sticks; snaps
        // aren't.
        QVERIFY(isEjectable("/run/media/me/ISO", "/dev/loop0", "/"));
        QVERIFY(isEjectable("/media/me/IMAGE", "/dev/loop3", "/"));
        QVERIFY(!isEjectable("/var/lib/snapd/snap/core/1", "/dev/loop2", "/"));
        // Where the tests run is no drive of its own.
        QTemporaryDir dir;
        QVERIFY(Drives::ejectableMount(dir.path()).isEmpty());
    }

    void busyDrivesSayWhoIsUsingThem()
    {
        QTemporaryDir dir;
        QFile open(dir.path() + "/held.txt");
        QVERIFY(open.open(QIODevice::WriteOnly));
        const QString me = QStringLiteral("(%1)").arg(QCoreApplication::applicationPid());
        const QStringList users = Drives::usersOf(canonical(dir.path()));
        QVERIFY2(std::any_of(users.cbegin(), users.cend(), [&](const QString &u) { return u.endsWith(me); }),
                 qPrintable(users.join(", ")));
        open.close();
        QVERIFY(!Drives::usersOf(canonical(dir.path())).contains(me));
    }

    void ejectingTellsHowItWent()
    {
        struct Fake : DriveEjector {
            QString device;
            Result result;
            void eject(const QString &d, QObject *context, std::function<void(const Result &)> done) override {
                device = d;
                QTimer::singleShot(0, context, [done, r = result] { done(r); });
            }
        } fake;
        QTemporaryDir dir;
        const QString drive = canonical(dir.path());
        write(drive + "/song.txt", "la");
        MainWindow w(drive);
        w.setDriveEjector(&fake);
        w.viewerPane()->showPath(drive + "/song.txt");

        w.setSwapFolders({drive + "/no-swaps-here"});
        fake.result.ok = fake.result.removable = true;
        w.ejectMount(drive, "/dev/sdz1", "STICK");
        QTRY_COMPARE(fake.device, QString("/dev/sdz1"));
        // The viewer lets go of what it was showing from the drive.
        QVERIFY(w.viewerPane()->path().isEmpty());
        QTRY_COMPARE(w.statusBar()->currentMessage(), QString("STICK can be removed safely"));
        // Said on the desktop too, where it isn't missed.
        QVERIFY(s_notified.contains("STICK can be removed safely"));
        // Its tabs closing afterwards is expected, so that isn't explained
        // over the message.
        emit MountWatcher::instance()->removed({drive});
        QTRY_VERIFY(w.activeTab()->currentPath() != drive);
        QCOMPARE(w.statusBar()->currentMessage(), QString("STICK can be removed safely"));

        fake.result.removable = false;
        w.ejectMount(drive, "/dev/sdz1", "DATA");
        QTRY_COMPARE(w.statusBar()->currentMessage(), QString("DATA is unmounted"));

        // Busy: a message says which programs still have it open.
        fake.result = {};
        fake.result.busy = true;
        QFile held(drive + "/song.txt");
        QVERIFY(held.open(QIODevice::ReadOnly));
        QString said;
        QTimer::singleShot(300, &w, [&] {
            if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                said = box->text() + '\n' + box->informativeText();
                box->accept();
            }
        });
        w.ejectMount(drive, "/dev/sdz1", "STICK");
        QTRY_VERIFY(!said.isEmpty());
        QVERIFY2(said.contains("still using it"), qPrintable(said));
        QVERIFY2(said.contains(QStringLiteral("(%1)").arg(QCoreApplication::applicationPid())), qPrintable(said));
    }

    void editorsWorkOnADriveIsFound()
    {
        QTemporaryDir dir;
        const QString drive = canonical(dir.path());
        QDir(drive).mkpath("docs");
        QDir(drive).mkpath("swaps");
        for (const char *n : {"docs/a.txt", "docs/b.txt", "docs/c.txt", "docs/d.odt", "docs/e.txt", "docs/f.txt"})
            write(drive + '/' + n, "x");
        const int me = int(QCoreApplication::applicationPid());
        auto swap = [](int pid, bool dirty) {
            QByteArray b(4096, '\0');
            b.replace(0, 12, QByteArray("b0VIM 8.1", 12));
            qToLittleEndian<quint32>(quint32(pid), b.data() + 24);
            b[1007] = char(dirty ? 0x55 : 0);
            return b;
        };
        QCOMPARE(Drives::readVimSwap(swap(1234, true)).pid, 1234);
        QVERIFY(Drives::readVimSwap(swap(1234, true)).dirty);
        QVERIFY(!Drives::readVimSwap(swap(1234, false)).dirty);
        QVERIFY(!Drives::readVimSwap("not a swap file").valid);

        // Neovim's own swap folder: names are the path with "/" as "%".
        QString encoded = drive + "/docs/a.txt";
        encoded.replace('/', '%');
        write(drive + "/swaps/" + encoded + ".swp", swap(me, true));
        // An editor that has gone leaves its swap file behind: ignored.
        QString stale = drive + "/docs/b.txt";
        stale.replace('/', '%');
        write(drive + "/swaps/" + stale + ".swp", swap(999999, true));
        // Vim's swap file beside the file.
        write(drive + "/docs/.c.txt.swp", swap(me, false));
        // Emacs's lock link.
        QVERIFY(QFile::link(QStringLiteral("me@host.%1:1700000000").arg(me), drive + "/docs/.#e.txt"));
        // A program started with a file from the drive.
        QProcess started;
        started.start("sh", {"-c", "sleep 30; true", "sh", drive + "/docs/f.txt"});
        QVERIFY(started.waitForStarted());
        auto stop = qScopeGuard([&] { started.kill(); started.waitForFinished(); });

        const QList<Drives::OpenWork> work = Drives::openWork(drive, {drive + "/swaps"});
        auto find = [&](const QString &name) -> const Drives::OpenWork * {
            for (const Drives::OpenWork &w : work)
                if (w.file == drive + "/docs/" + name)
                    return &w;
            return nullptr;
        };
        QVERIFY(find("a.txt") && find("a.txt")->known && find("a.txt")->unsaved);
        QCOMPARE(find("a.txt")->pid, me);
        QVERIFY(!find("b.txt"));
        QVERIFY(find("c.txt") && find("c.txt")->known && !find("c.txt")->unsaved);
        QVERIFY(find("e.txt") && !find("e.txt")->known);
        QVERIFY(find("f.txt") && !find("f.txt")->known);
        QCOMPARE(find("f.txt")->pid, int(started.processId()));
        QVERIFY(!find("d.odt")); // no lock file

        // Ejecting asks first, and Cancel keeps the drive.
        struct Fake : DriveEjector {
            int calls = 0;
            void eject(const QString &, QObject *context, std::function<void(const Result &)> done) override {
                ++calls;
                Result r;
                r.ok = r.removable = true;
                QTimer::singleShot(0, context, [done, r] { done(r); });
            }
        } fake;
        MainWindow w(drive);
        w.setDriveEjector(&fake);
        w.setSwapFolders({drive + "/swaps"});
        auto answer = [&](bool ejectAnyway, QString *said) {
            QTimer::singleShot(300, &w, [=] {
                auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                if (!box)
                    return;
                *said = box->text() + '\n' + box->informativeText();
                for (QAbstractButton *b : box->buttons())
                    if ((box->buttonRole(b) == QMessageBox::DestructiveRole) == ejectAnyway &&
                        (ejectAnyway || box->standardButton(b) == QMessageBox::Cancel))
                        b->click();
            });
        };
        QString said;
        answer(false, &said);
        w.ejectMount(drive, "/dev/sdz1", "STICK");
        QTRY_VERIFY(!said.isEmpty());
        QVERIFY2(said.contains("changes not saved") && said.contains("docs/a.txt"), qPrintable(said));
        QVERIFY2(!said.contains("c.txt"), qPrintable(said)); // saved: nothing to lose
        QTRY_COMPARE(w.statusBar()->currentMessage(), QString("STICK wasn't ejected"));
        QCOMPARE(fake.calls, 0);

        said.clear();
        answer(true, &said);
        w.ejectMount(drive, "/dev/sdz1", "STICK");
        QTRY_COMPARE(fake.calls, 1);
    }

    void aLoneTabShortensItsNameRatherThanScroll()
    {
        QTemporaryDir dir;
        const QString name = "a folder with a name long enough to be cut short";
        QDir(dir.path()).mkdir(name);
        FileDisplay display;
        display.addTab(dir.path() + "/" + name);
        display.resize(400, 300);
        display.show();
        QVERIFY(QTest::qWaitForWindowExposed(&display));
        FolderTabBar *bar = display.tabBar();
        // As squeezed by a narrow side with its Source label.
        bar->setMaximumWidth(100);
        // The one tab fits in the bar whole, so there's nothing to scroll to.
        QTRY_VERIFY(bar->tabRect(0).width() < TabSizing::kShrinkFloor);
        QVERIFY(bar->rect().contains(bar->tabRect(0)));
        QVERIFY(bar->tabRect(0).width() >= TabSizing::kSmallest);

        // With a second tab, both keep the usual floor.
        display.addTab(dir.path() + "/" + name);
        QTRY_VERIFY(bar->tabRect(0).width() >= TabSizing::kShrinkFloor);
    }

    void tabSizesShowAsTheyChange()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkdir("a");
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        MainWindow w(dir.path() + "/a", &settings);
        w.resize(900, 500);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTabBar *bar = w.display(0)->tabBar();
        const int before = bar->tabRect(0).width();
        QVERIFY(before != 200);

        // Cancel puts the tabs back.
        bool previewed = false;
        QTimer::singleShot(200, &w, [&] {
            auto *d = qobject_cast<TabSizeDialog *>(QApplication::activeModalWidget());
            QVERIFY(d);
            QVERIFY(!d->fixedButton()->isEnabled());
            d->sameSizeBox()->setChecked(true);
            d->fixedButton()->setChecked(true);
            QVERIFY(!d->maxBox()->isEnabled());
            d->fixedWidthBox()->setValue(200);
            QTRY_COMPARE(bar->tabRect(0).width(), 200);
            previewed = true;
            d->reject();
        });
        w.editTabSizes();
        QVERIFY(previewed);
        QTRY_COMPARE(bar->tabRect(0).width(), before);
        QVERIFY(w.tabOptions().sizing == TabSizing());

        // OK keeps them.
        QTimer::singleShot(200, &w, [&] {
            auto *d = qobject_cast<TabSizeDialog *>(QApplication::activeModalWidget());
            QVERIFY(d);
            d->sameSizeBox()->setChecked(true);
            d->fixedButton()->setChecked(true);
            d->fixedWidthBox()->setValue(200);
            d->accept();
        });
        w.editTabSizes();
        QTRY_COMPARE(bar->tabRect(0).width(), 200);
        QCOMPARE(w.tabOptions().sizing.fixedWidth, 200);
        QVERIFY(TabOptions::load(settings).sizing.fixed);
    }

    void displayDoubleClicks()
    {
        QTemporaryDir dir;
        FileDisplay display;
        display.addTab(dir.path());
        display.resize(800, 400);
        display.show();
        QVERIFY(QTest::qWaitForWindowExposed(&display));

        // Empty space beside the tabs opens a new one.
        QWidget *header = display.tabBar()->parentWidget();
        QTest::mouseDClick(header, Qt::LeftButton, {}, QPoint(header->width() / 2, header->height() / 2));
        QCOMPARE(display.tabCount(), 2);

        // On a tab it only closes it when asked to.
        QTabBar *bar = display.tabBar();
        QTest::mouseDClick(bar, Qt::LeftButton, {}, bar->tabRect(0).center());
        QCOMPARE(display.tabCount(), 2);
        TabOptions o;
        o.doubleClickCloses = true;
        display.setOptions(o);
        QTest::mouseDClick(bar, Qt::LeftButton, {}, bar->tabRect(0).center());
        QCOMPARE(display.tabCount(), 1);
    }

    void displayListsTabsWhenTheyOverflow()
    {
        QTemporaryDir dir;
        for (int i = 0; i < 12; ++i)
            QDir(dir.path()).mkdir(QString("folder number %1").arg(i));
        FileDisplay display;
        display.resize(900, 300);
        display.show();
        QVERIFY(QTest::qWaitForWindowExposed(&display));
        display.addTab(dir.path() + "/folder number 0");
        display.addTab(dir.path() + "/folder number 1");
        QTRY_VERIFY(!display.isOverflowing());

        for (int i = 2; i < 12; ++i)
            display.addTab(dir.path() + QString("/folder number %1").arg(i));
        QTRY_VERIFY(display.isOverflowing());

        QMenu *menu = display.tabListMenu();
        QCOMPARE(menu->actions().size(), 12);
        QVERIFY(menu->actions().at(11)->isChecked());
        menu->actions().at(3)->trigger();
        QCOMPARE(display.currentIndex(), 3);

        while (display.tabCount() > 2)
            display.closeTab(0);
        QTRY_VERIFY(!display.isOverflowing());
    }

    // --- Closed tabs, last tab and the tab switcher (TAB-07/12/19, LST-26) --

    void listerReopensClosedTabs()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("a/b");
        MainWindow w(dir.path());
        FileDisplay *display = w.display(0);
        display->addTab(dir.path());
        display->currentTab()->openPath(dir.path() + "/a");
        display->currentTab()->openPath(dir.path() + "/a/b");
        display->addTab(dir.path());
        QVERIFY(w.closedTabs().isEmpty());

        QVERIFY(display->closeTab(1));
        QCOMPARE(w.closedTabs().size(), 1);
        QCOMPARE(w.closedTabs().first().tab.path, canonical(dir.path() + "/a/b"));

        FolderTab *back = w.reopenClosedTab();
        QVERIFY(back);
        QCOMPARE(display->indexOf(back), 1);
        QCOMPARE(back->currentPath(), canonical(dir.path() + "/a/b"));
        QVERIFY(back->goBack()); // with its history
        QCOMPARE(back->currentPath(), canonical(dir.path() + "/a"));
        QVERIFY(w.closedTabs().isEmpty());
        QCOMPARE(w.reopenClosedTab(), nullptr);

        // Only so many are kept.
        for (int i = 0; i < MainWindow::kMaxClosedTabs + 5; ++i) {
            display->addTab(dir.path());
            display->closeTab(display->currentIndex());
        }
        QCOMPARE(w.closedTabs().size(), MainWindow::kMaxClosedTabs);
    }

    void listerClosesWithTheLastTabWhenAsked()
    {
        QTemporaryDir dir;
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.display(0)->closeTab(0); // off by default: nothing happens
        QVERIFY(w.isVisible());

        TabOptions o;
        o.closeWindowWithLastTab = true;
        w.setTabOptions(o);

        // In a dual display only that side goes.
        w.setDual(true);
        w.display(1)->addTab(dir.path());
        w.display(1)->closeTab(1);
        w.display(1)->closeTab(0);
        QVERIFY(!w.isDual());
        QCOMPARE(w.activeSide(), 0);
        QCOMPARE(w.display(1)->tabCount(), 0);
        QCOMPARE(w.closedTabs().size(), 2);
        w.setDual(true); // comes back fresh
        QCOMPARE(w.display(1)->tabCount(), 1);
        w.setDual(false);

        w.display(0)->closeTab(0);
        QVERIFY(!w.isVisible());
    }

    void listerOrdersTabsByRecentUse()
    {
        QTemporaryDir dir;
        for (auto name : {"a", "b", "c"})
            QDir(dir.path()).mkdir(name);
        MainWindow w(dir.path() + "/a");
        FolderTab *a = w.activeTab();
        FolderTab *b = w.display(0)->addTab(dir.path() + "/b");
        w.setDual(true);
        FolderTab *right = w.display(1)->currentTab();
        FolderTab *c = w.display(1)->addTab(dir.path() + "/c");

        // b was current last on the active side; the right side has never
        // been used, so its tabs follow in screen order.
        QCOMPARE(w.tabsByRecentUse(), (QList<FolderTab *>{b, a, right, c}));

        w.activateSide(1);
        QCOMPARE(w.tabsByRecentUse().first(), c);
        w.display(1)->setCurrentIndex(0);
        QCOMPARE(w.tabsByRecentUse(), (QList<FolderTab *>{right, c, b, a}));

        // Tabs on a hidden side aren't offered.
        w.setDual(false);
        QVERIFY(!w.tabsByRecentUse().contains(a));
    }

    void listerSwitchesTabsWithCtrlTab()
    {
        QTemporaryDir dir;
        for (auto name : {"a", "b", "c"})
            QDir(dir.path()).mkdir(name);
        MainWindow w(dir.path() + "/a");
        w.display(0)->addTab(dir.path() + "/b");
        w.setDual(true);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTab *a = w.display(0)->tab(0);

        // Ctrl+Tab highlights the previous tab; another Tab moves on, and
        // letting go of Ctrl switches.
        w.openTabSwitcher(1);
        TabSwitcher *switcher = w.tabSwitcher();
        QVERIFY(switcher->isVisible());
        QCOMPARE(switcher->currentRow(), 1);
        switcher->step(1);
        QCOMPARE(switcher->currentRow(), 2);
        switcher->step(-1);
        QKeyEvent release(QEvent::KeyRelease, Qt::Key_Control, Qt::NoModifier);
        QApplication::sendEvent(switcher, &release);
        QVERIFY(!switcher->isVisible());
        QCOMPARE(w.activeTab(), a);

        // Escape leaves everything as it was.
        w.openTabSwitcher(-1);
        QVERIFY(switcher->isVisible());
        QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QApplication::sendEvent(switcher, &escape);
        QVERIFY(!switcher->isVisible());
        QCOMPARE(w.activeTab(), a);

        // Picking a tab on the other side moves there.
        w.openTabSwitcher(-1);
        switcher->commit();
        QCOMPARE(w.activeSide(), 1);
        QCOMPARE(w.sourceSide(), 1);
    }

    void quickGoRanksPlaces()
    {
        using P = QuickGo::Place;
        using K = QuickGo::Kind;
        const QList<P> places{
            {"/data/photos/Holiday 2024", "Holiday 2024", K::Recent},
            {"/home/sam/Documents", "Documents", K::Tab},
            {"/home/sam/Downloads", "~downloads", K::Alias},
            {"/home/sam/Documents", "Documents", K::Recent},
            {"/work/docs-old", "docs-old", K::Frequent},
            {"/home/sam/Music/Résumé tapes", "Résumé tapes", K::Favorite},
        };
        auto paths = [](const QList<P> &list) {
            QStringList out;
            for (const P &p : list)
                out << p.path;
            return out;
        };
        // Nothing typed: as given, each folder once, from its first kind.
        const QList<P> all = QuickGo::rank(places, QString());
        QCOMPARE(all.size(), 5);
        QCOMPARE(all.at(1).kind, K::Tab);
        // A name starting with the text beats one with it inside; the
        // path's other parts count last.
        QCOMPARE(paths(QuickGo::rank(places, "doc")),
                 (QStringList{"/home/sam/Documents", "/work/docs-old"}));
        QCOMPARE(paths(QuickGo::rank(places, "old")), QStringList{"/work/docs-old"});
        // The label counts as the name: an alias by its ~name.
        QCOMPARE(paths(QuickGo::rank(places, "downl")), QStringList{"/home/sam/Downloads"});
        // Every word must be there, in any order, any case, any accents.
        QCOMPARE(paths(QuickGo::rank(places, "2024 HOLI")), QStringList{"/data/photos/Holiday 2024"});
        QCOMPARE(paths(QuickGo::rank(places, "resume")), QStringList{"/home/sam/Music/Résumé tapes"});
        // A word only in the path still finds it, after the name matches.
        QCOMPARE(paths(QuickGo::rank(places, "sam")).size(), 3);
        QVERIFY(QuickGo::rank(places, "nothing here").isEmpty());
        // A word's start inside a name beats a match in its middle.
        const QList<P> two{{"/a/xtapes", "xtapes", K::Tab}, {"/a/old tapes", "old tapes", K::Recent}};
        QCOMPARE(paths(QuickGo::rank(two, "tap")), (QStringList{"/a/old tapes", "/a/xtapes"}));
        QCOMPARE(QuickGo::rank(places, QString(), 2).size(), 2);
    }

    void listerQuickGoesToFolders()
    {
        QTemporaryDir dir;
        for (auto name : {"start", "Projects/alpha", "Projects/beta", "Music"})
            QDir(dir.path()).mkpath(name);
        QTemporaryDir config;
        QSettings settings(config.filePath("cargohatch.conf"), QSettings::IniFormat);
        MainWindow w(dir.path() + "/start", &settings);
        TabOptions o = w.tabOptions();
        o.favorites.items = {Favorite::folder(dir.path() + "/Projects/alpha", "Alpha work")};
        o.historyRecord = false;
        w.setTabOptions(o);
        w.display(0)->addTab(dir.path() + "/Music");
        w.display(0)->setCurrentIndex(0);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));

        // The open tabs and favourites are offered (and the aliases).
        QStringList offered;
        for (const QuickGo::Place &p : w.quickGoPlaces())
            offered << p.path;
        QVERIFY(offered.contains(dir.path() + "/Music"));
        QVERIFY(offered.contains(dir.path() + "/Projects/alpha"));
        QVERIFY(offered.contains(QDir::homePath()));

        // Ctrl+G opens it; typing narrows it, Enter goes there.
        QuickGo *go = w.quickGo();
        QVERIFY(go->isVisible());
        QVERIFY(go->field()->hasFocus());
        QTest::keyClicks(go->field(), "alpha");
        QCOMPARE(go->shown().size(), 1);
        QCOMPARE(go->shown().first().label, QString("Alpha work"));
        QTest::keyClick(go->field(), Qt::Key_Return);
        QVERIFY(!go->isVisible());
        QCOMPARE(w.activeTab()->currentPath(), dir.path() + "/Projects/alpha");

        // A path typed in full is offered first; Ctrl+Enter opens a new tab.
        w.quickGo();
        QTest::keyClicks(go->field(), dir.path() + "/Projects/beta");
        QCOMPARE(go->shown().first().kind, QuickGo::Kind::Typed);
        const int tabs = w.display(0)->tabCount();
        QTest::keyClick(go->field(), Qt::Key_Return, Qt::ControlModifier);
        QCOMPARE(w.display(0)->tabCount(), tabs + 1);
        QCOMPARE(w.activeTab()->currentPath(), dir.path() + "/Projects/beta");

        // Shift+Enter shows it on the other side, turning it on.
        w.quickGo();
        QTest::keyClicks(go->field(), "music");
        QTest::keyClick(go->field(), Qt::Key_Return, Qt::ShiftModifier);
        QVERIFY(w.isDual());
        QCOMPARE(w.display(1)->currentTab()->currentPath(), dir.path() + "/Music");

        // Escape leaves everything as it was.
        const QString before = w.activeTab()->currentPath();
        w.quickGo();
        QTest::keyClicks(go->field(), "start");
        QTest::keyClick(go->field(), Qt::Key_Escape);
        QVERIFY(!go->isVisible());
        QCOMPARE(w.activeTab()->currentPath(), before);
    }

    void listerShowsLocationBarButtons()
    {
        QTemporaryDir dir;
        for (auto name : {"a", "b"})
            QDir(dir.path()).mkdir(name);
        MainWindow w(dir.path() + "/a");
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTab *tab = w.activeTab();
        auto shown = [](FolderTab *t) {
            QStringList ids;
            for (const QString &id : TabOptions::locationButtonIds())
                if (t->locationButton(id)->isVisibleTo(t))
                    ids << id;
            return ids;
        };
        // Back, forward and up to start with.
        QCOMPARE(shown(tab), (QStringList{"back", "forward", "up"}));

        // Turned on from the View menu, in every tab, new ones too.
        TabOptions o = w.tabOptions();
        o.locationButtons = TabOptions::locationButtonIds();
        o.locationButtons.removeAll("back");
        w.setTabOptions(o);
        QCOMPARE(shown(tab), (QStringList{"forward", "up", "other", "swap", "dual", "close"}));
        FolderTab *second = w.display(0)->addTab(dir.path() + "/b");
        QCOMPARE(shown(second), shown(tab));
        w.display(0)->setCurrentIndex(0);

        // This folder to the other side turns the dual display on.
        tab->locationButton("other")->click();
        QVERIFY(w.isDual());
        QCOMPARE(w.display(1)->currentTab()->currentPath(), dir.path() + "/a");
        // Swap, from the right side's own bar.
        w.display(1)->currentTab()->openPath(dir.path() + "/b");
        w.display(1)->currentTab()->locationButton("swap")->click();
        QCOMPARE(w.display(0)->currentTab()->currentPath(), dir.path() + "/b");
        QCOMPARE(w.display(1)->currentTab()->currentPath(), dir.path() + "/a");
        // Dual Display turns it off again.
        tab->locationButton("dual")->click();
        QVERIFY(!w.isDual());
        // Close closes the tab it's on.
        QCOMPARE(w.display(0)->tabCount(), 2);
        w.display(0)->setCurrentIndex(1);
        second->locationButton("close")->click();
        QCOMPARE(w.display(0)->tabCount(), 1);

        // Kept in the settings, all off too.
        QTemporaryDir config;
        QSettings settings(config.filePath("c.conf"), QSettings::IniFormat);
        TabOptions none;
        none.locationButtons.clear();
        none.save(settings);
        QVERIFY(TabOptions::load(settings).locationButtons.isEmpty());
        o.save(settings);
        QCOMPARE(TabOptions::load(settings).locationButtons, o.locationButtons);
        QSettings empty(config.filePath("d.conf"), QSettings::IniFormat);
        QCOMPARE(TabOptions::load(empty).locationButtons, (QStringList{"back", "forward", "up"}));
    }

    void tabKeepsInsideAFolder()
    {
        QTemporaryDir dir;
        for (auto name : {"top/inner/deep", "elsewhere"})
            QDir(dir.path()).mkpath(name);
        const QString top = dir.path() + "/top";
        FolderTab tab(top + "/inner");
        tab.setLimit(top);
        QVERIFY(tab.isInsideLimit(top + "/inner/deep"));
        QVERIFY(!tab.isInsideLimit(dir.path() + "/topper"));

        // Inside is fine; outside is refused, saying why.
        QVERIFY(tab.openPath(top + "/inner/deep"));
        QVERIFY(!tab.openPath(dir.path() + "/elsewhere"));
        QCOMPARE(tab.currentPath(), top + "/inner/deep");
        QVERIFY(tab.statusText().contains("kept inside"));
        // A file's path outside too.
        QVERIFY(!tab.openPath("/etc/hostname"));
        // Up stops at the folder; Root goes to it.
        tab.goUp();
        tab.goUp();
        QCOMPARE(tab.currentPath(), top);
        QVERIFY(!tab.locationButton("up")->isEnabled());
        tab.goUp();
        QCOMPARE(tab.currentPath(), top);
        tab.openPath(top + "/inner/deep");
        tab.goRoot();
        QCOMPARE(tab.currentPath(), top);

        // Back into somewhere outside is refused too.
        FolderTab other(dir.path() + "/elsewhere");
        other.openPath(top);
        other.setLimit(top);
        QVERIFY(!other.goBack());
        QCOMPARE(other.currentPath(), top);

        // Kept with the window, and off again.
        ListerState state;
        state.sides[0].tabs << FileDisplay::tabState(&tab);
        QTemporaryDir config;
        QSettings settings(config.filePath("c.conf"), QSettings::IniFormat);
        state.save(settings, "w");
        QCOMPARE(ListerState::load(settings, "w").sides[0].tabs.value(0).limit, top);
        tab.setLimit({});
        QVERIFY(tab.openPath(dir.path() + "/elsewhere"));
    }

    void typingQuickKeysGoesFiltersAndFinds()
    {
        QTemporaryDir dir;
        write(dir.path() + "/notes.txt", "n");
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTab *tab = w.activeTab();
        tab->fileView()->setFocus();

        // / starts the path with ~, listing the aliases.
        QTest::keyClick(tab->fileView(), '/');
        QVERIFY(tab->breadcrumb()->isEditing());
        QCOMPARE(tab->breadcrumb()->editor()->text(), QString("~"));
        QVERIFY(tab->findBar()->isHidden());
        // Escape closes the list of aliases, then the field.
        QTest::keyClick(tab->breadcrumb()->editor(), Qt::Key_Escape);
        QTest::keyClick(tab->breadcrumb()->editor(), Qt::Key_Escape);
        QVERIFY(!tab->breadcrumb()->isEditing());

        // \ opens the filter.
        tab->fileView()->setFocus();
        QTest::keyClick(tab->fileView(), '\\');
        QVERIFY(tab->filterBar()->isVisible());
        QVERIFY(tab->findBar()->isHidden());
        tab->filterBar()->close();

        // ? opens Find for this folder.
        tab->fileView()->setFocus();
        QTest::keyClick(tab->fileView(), '?');
        QVERIFY(w.isUtilityShown());
        QVERIFY(w.findPanel()->isVisible());

        // Typed first after emptying the field, too.
        w.setUtilityShown(false);
        tab->fileView()->setFocus();
        QTest::keyClick(tab->fileView(), 'n');
        QVERIFY(tab->findBar()->isVisible());
        QTest::keyClick(tab->findBar()->editor(), Qt::Key_Backspace);
        QTest::keyClick(tab->findBar()->editor(), '\\');
        QVERIFY(tab->findBar()->isHidden());
        QVERIFY(tab->filterBar()->isVisible());
        tab->filterBar()->close();

        // Off, they're found like any other letter.
        TabOptions o = w.tabOptions();
        o.findQuickKeys = false;
        w.setTabOptions(o);
        tab->fileView()->setFocus();
        QTest::keyClick(tab->fileView(), '/');
        QVERIFY(tab->findBar()->isVisible());
        QCOMPARE(tab->findBar()->text(), QString("/"));
        QVERIFY(!tab->breadcrumb()->isEditing());
    }

    void listerRemembersTabOptions()
    {
        QTemporaryDir dir;
        const QString file = dir.path() + "/cargohatch.conf";
        {
            QSettings settings(file, QSettings::IniFormat);
            MainWindow w(dir.path(), &settings);
            TabOptions o;
            o.position = TabOptions::Position::Bottom;
            w.setTabOptions(o);
        }
        QSettings settings(file, QSettings::IniFormat);
        MainWindow w(dir.path(), &settings);
        QCOMPARE(w.tabOptions().position, TabOptions::Position::Bottom);
        QCOMPARE(w.display(0)->tabBar()->shape(), QTabBar::RoundedSouth);
    }

    // --- Windows: state, default, reopen, pairing (LST-01/04/20/21) -------

    void historyRoundTrips()
    {
        History h;
        for (auto p : {"/a", "/b", "/c"})
            h.visit(p);
        h.go(-1);
        const History back = History::fromEntries(h.entries(), h.index());
        QCOMPARE(back.current(), QString("/b"));
        QVERIFY(back.canGoBack() && back.canGoForward());

        const History clamped = History::fromEntries({"/a", "/b"}, 7);
        QCOMPARE(clamped.current(), QString("/b"));
        const History capped = History::fromEntries({"/a", "/b", "/c", "/d"}, 3, 2);
        QCOMPARE(capped.entries(), (QStringList{"/c", "/d"}));
        QCOMPARE(capped.current(), QString("/d"));
        QCOMPARE(History::fromEntries({}, 0).current(), QString());
    }

    void listerStateStartsInAFolder()
    {
        const ListerState empty = ListerState::startingIn(ListerState(), "/x");
        QCOMPARE(empty.tabCount(), 1);
        QCOMPARE(empty.activePath(), QString("/x"));

        ListerState state;
        History h;
        h.visit("/old");
        state.sides[1].tabs << ListerState::Tab::at("/other") << ListerState::Tab::at("/old", h);
        state.sides[1].current = 1;
        state.active = 0; // empty side: the folder goes where the tabs are
        const ListerState moved = ListerState::startingIn(state, "/new");
        QCOMPARE(moved.active, 1);
        QCOMPARE(moved.tabCount(), 2);
        QCOMPARE(moved.activePath(), QString("/new"));
        QCOMPARE(moved.sides[1].tabs.at(1).history.peek(-1), QString("/old"));
    }

    void listerStateRestoresTabsBothSides()
    {
        QTemporaryDir dir;
        for (auto name : {"a/deep", "b", "c"})
            QDir(dir.path()).mkpath(name);
        const QString root = canonical(dir.path());
        ListerState saved;
        {
            MainWindow w(root + "/a");
            w.activeTab()->openPath(root + "/a/deep");
            w.display(0)->addTab(root + "/b");
            w.display(0)->setCurrentIndex(0);
            w.setDual(true);
            w.display(1)->currentTab()->openPath(root + "/c");
            w.activateSide(1);
            w.setLayout(MainWindow::Layout::Stacked);
            saved = w.state();
        }
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        saved.save(settings, "lister");
        const ListerState loaded = ListerState::load(settings, "lister");

        MainWindow w(loaded);
        QVERIFY(w.isDual());
        QCOMPARE(w.layout(), MainWindow::Layout::Stacked);
        QCOMPARE(w.activeSide(), 1);
        QCOMPARE(w.display(0)->tabCount(), 2);
        QCOMPARE(w.display(0)->currentIndex(), 0);
        QCOMPARE(w.display(0)->currentTab()->currentPath(), root + "/a/deep");
        QVERIFY(w.display(0)->currentTab()->goBack()); // the history came too
        QCOMPARE(w.display(0)->currentTab()->currentPath(), root + "/a");
        QCOMPARE(w.display(0)->tab(1)->currentPath(), root + "/b");
        QCOMPARE(w.display(1)->currentTab()->currentPath(), root + "/c");
    }

    void listerStateSkipsFoldersThatAreGone()
    {
        QTemporaryDir dir;
        ListerState state;
        state.sides[0].tabs << ListerState::Tab::at(dir.path() + "/gone");
        MainWindow w(state);
        QCOMPARE(w.display(0)->tabCount(), 1);
        QCOMPARE(w.activeTab()->currentPath(), canonical(QDir::homePath()));
    }

    void newWindowsShowTheTreeUntilADefaultIsSaved()
    {
        QTemporaryDir dir;
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        ListerManager manager(&settings);
        MainWindow *first = manager.openDefault(dir.path());
        QVERIFY(first->isTreeShown());
        // A default saved without it is what new windows follow from then on.
        first->setTreeShown(false);
        manager.saveAsDefault(first);
        QVERIFY(!manager.openDefault(dir.path())->isTreeShown());
    }

    void windowsComeBackAfterARestart()
    {
        QTemporaryDir dir;
        for (const char *n : {"a", "b", "c"})
            QDir(dir.path()).mkdir(n);
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        {
            ListerManager manager(&settings);
            manager.openDefault(dir.path() + "/a");
            manager.openDefault(dir.path() + "/b");
            MainWindow *third = manager.openDefault(dir.path() + "/c");
            third->close();
            QCOMPARE(manager.closedWindows().size(), 1);
            manager.quit(manager.windows().constFirst());
        }
        // LST-36: the closed list is kept.
        {
            ListerManager manager(&settings);
            QCOMPARE(manager.closedWindows().size(), 1);
            QCOMPARE(manager.closedWindows().first().sides[0].tabs.first().path, canonical(dir.path() + "/c"));
            // At first, a start opens the one window last closed.
            QCOMPARE(manager.openAtStart().size(), 1);
            QCOMPARE(manager.windows().size(), 1);
            // CFG-03: or every window open when it last ended.
            TabOptions options = manager.tabOptions();
            options.startupOpens = "all";
            manager.setTabOptions(options);
            // Gone with the manager, without being remembered.
        }
        {
            ListerManager manager(&settings);
            const QList<MainWindow *> opened = manager.openAtStart();
            QCOMPARE(opened.size(), 2);
            QStringList paths;
            for (MainWindow *w : opened)
                paths << w->activeTab()->currentPath();
            QCOMPARE(paths, QStringList({canonical(dir.path() + "/a"), canonical(dir.path() + "/b")}));
            // Or a layout.
            manager.saveLayout("Work");
            TabOptions options = manager.tabOptions();
            options.startupOpens = "layout";
            options.startupLayout = "Work";
            manager.setTabOptions(options);
            manager.quit(nullptr);
            QVERIFY(manager.windows().isEmpty());
            QCOMPARE(manager.openAtStart().size(), 2);
            QCOMPARE(manager.windows().constFirst()->layoutName(), QString("Work"));
            // One that's gone opens the last window closed instead.
            manager.quit(nullptr);
            options.startupLayout = "Gone";
            manager.setTabOptions(options);
            QCOMPARE(manager.openAtStart().size(), 1);
        }
    }

    void endingTheSessionSavesTheWindows()
    {
        // LST-37: logging out (SIGTERM) saves what quitting would.
        QTemporaryDir dir;
        for (const char *n : {"a", "b"})
            QDir(dir.path()).mkdir(n);
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        ListerManager manager(&settings);
        TabOptions options = manager.tabOptions();
        options.startupOpens = "all";
        manager.setTabOptions(options);
        manager.openDefault(dir.path() + "/a");
        MainWindow *b = manager.openDefault(dir.path() + "/b");
        manager.windowActivated(b);
        manager.endSession();
        QTRY_VERIFY(manager.windows().isEmpty());
        QCOMPARE(SavedSets::loadWindows(settings, "session").size(), 2);
        // The active one is the default for new windows.
        QCOMPARE(manager.defaultState().sides[0].tabs.first().path, canonical(dir.path() + "/b"));
        // The last window closing by itself leaves just that one.
        MainWindow *only = manager.openDefault(dir.path() + "/a");
        only->close();
        QTRY_VERIFY(manager.windows().isEmpty());
        QCOMPARE(SavedSets::loadWindows(settings, "session").size(), 1);
        // And every few minutes, in case of a crash.
        QVERIFY(ListerManager::kSessionSaveMs <= 5 * 60 * 1000);
        manager.openDefault(dir.path() + "/a");
        manager.openDefault(dir.path() + "/b");
        manager.saveSession();
        QCOMPARE(SavedSets::loadWindows(settings, "session").size(), 2);
    }

    void theAppImageFitsIntoTheDesktop()
    {
        // CFG-18: its variables kept from other programs, its file started
        // at login, and a launcher entry of its own to be the folder default.
        qputenv("APPIMAGE", "/opt/My Apps/CargoHatch-1.1.0-x86_64.AppImage");
        qputenv("APPDIR", "/tmp/.mount_CargoXYZ");
        qputenv("ARGV0", "CargoHatch");
        qputenv("OWD", "/home/me");
        AppImage::takeEnvironment();
        auto restore = qScopeGuard([] {
            AppImage::setForTests({});
            Applications::setFolders({}, {});
        });
        for (const char *name : {"APPIMAGE", "APPDIR", "ARGV0", "OWD"})
            QVERIFY2(qEnvironmentVariableIsEmpty(name), name);
        QCOMPARE(AppImage::file(), QString("/opt/My Apps/CargoHatch-1.1.0-x86_64.AppImage"));
        QCOMPARE(AppImage::folder(), QString("/tmp/.mount_CargoXYZ"));
        QCOMPARE(AppImage::program(), AppImage::file());
        QCOMPARE(Instance::program(), AppImage::file());
        QVERIFY(Updates::isOffered());

        FakeHome home;
        QVERIFY(Autostart::setOn(true));
        QVERIFY2(read(Autostart::file()).contains("\nExec=\"/opt/My Apps/CargoHatch-1.1.0-x86_64.AppImage\"\n"),
                 read(Autostart::file()).constData());

        // The entry, with the icon from inside the AppImage.
        QTemporaryDir dir;
        const QString data = dir.path() + "/data";
        const QString mount = dir.path() + "/mount";
        QDir().mkpath(mount + "/usr/share/icons/hicolor/256x256/apps");
        write(mount + "/usr/share/icons/hicolor/256x256/apps/cargohatch.png", "png");
        AppImage::setForTests("/opt/My Apps/CargoHatch.AppImage", mount);
        Applications::setFolders({data}, dir.path() + "/config");
        QCOMPARE(AppImage::desktopEntryFile(), data + "/applications/cargohatch.desktop");
        QVERIFY(AppImage::installDesktopEntry());
        const QByteArray entry = read(AppImage::desktopEntryFile());
        QVERIFY2(entry.contains("\nExec=\"/opt/My Apps/CargoHatch.AppImage\" %U\n"), entry.constData());
        QVERIFY(entry.contains("\nMimeType=inode/directory;\n"));
        QCOMPARE(read(data + "/icons/hicolor/256x256/apps/cargohatch.png"), QByteArray("png"));
        QVERIFY(Applications::byId("cargohatch.desktop").isValid());
        // Moved: written again.
        AppImage::setForTests("/home/me/Apps/CargoHatch.AppImage", mount);
        QVERIFY(AppImage::installDesktopEntry());
        QVERIFY(read(AppImage::desktopEntryFile()).contains("\nExec=/home/me/Apps/CargoHatch.AppImage %U\n"));
        // One the user (or a package) put there is left alone.
        write(AppImage::desktopEntryFile(), "[Desktop Entry]\nType=Application\nName=Mine\nExec=mine %U\n");
        Applications::reread();
        QVERIFY(AppImage::installDesktopEntry());
        QVERIFY(read(AppImage::desktopEntryFile()).contains("Name=Mine"));
        // Not an AppImage, and no entry: it says so.
        QFile::remove(AppImage::desktopEntryFile());
        Applications::reread();
        AppImage::setForTests({});
        QString error;
        QVERIFY(!AppImage::installDesktopEntry(&error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!Updates::isOffered());
    }

    void startsAtLogin()
    {
        FakeHome home;
        const QString file = home.path() + "/.config/autostart/cargohatch.desktop";
        QCOMPARE(Autostart::file(), file);
        QVERIFY(!Autostart::isOn());
        QVERIFY(Autostart::setOn(true, {"--config", "/my files/c.ini"}));
        QVERIFY(Autostart::isOn());
        const QByteArray entry = read(file);
        QVERIFY(entry.startsWith("[Desktop Entry]\n"));
        QVERIFY(entry.contains("\nExec=cargohatch --config \"/my files/c.ini\"\n"));
        QVERIFY(entry.contains("\nType=Application\n"));
        // Turned off elsewhere (Hidden=true), it counts as off.
        {
            QFile f(file);
            QVERIFY(f.open(QIODevice::Append));
            f.write("Hidden=true\n");
        }
        QVERIFY(!Autostart::isOn());
        QVERIFY(Autostart::setOn(true));
        QVERIFY(read(file).contains("\nExec=cargohatch\n"));
        QVERIFY(Autostart::setOn(false));
        QVERIFY(!QFile::exists(file));
        QVERIFY(Autostart::setOn(false)); // nothing to do
    }

    void managerOpensAndReopensWindows()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("a");
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        ListerManager manager(&settings);
        MainWindow *first = manager.openDefault(dir.path());
        QCOMPARE(manager.windows().size(), 1);
        QCOMPARE(first->activeTab()->currentPath(), canonical(dir.path()));

        MainWindow *second = manager.duplicateWindow(first);
        second->activeTab()->openPath(dir.path() + "/a");
        second->display(0)->addTab(dir.path());
        QCOMPARE(manager.windows().size(), 2);

        second->close();
        QCOMPARE(manager.windows().size(), 1);
        QCOMPARE(manager.closedWindows().size(), 1);
        QCOMPARE(manager.closedWindows().first().tabCount(), 2);
        // Closing remembered it as the default for new windows.
        QCOMPARE(manager.defaultState().tabCount(), 2);

        MainWindow *back = manager.reopenClosedWindow();
        QVERIFY(back);
        QCOMPARE(manager.closedWindows().size(), 0);
        QCOMPARE(back->display(0)->tabCount(), 2);
        QCOMPARE(back->display(0)->tab(0)->currentPath(), canonical(dir.path() + "/a"));

        // New windows open the default.
        MainWindow *fresh = manager.openDefault();
        QCOMPARE(fresh->display(0)->tabCount(), 2);
        QCOMPARE(manager.windows().size(), 3);
    }

    void managerForgetsWhenAsked()
    {
        QTemporaryDir dir;
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        ListerManager manager(&settings);
        manager.setRemembersOnClose(false);
        MainWindow *w = manager.openDefault(dir.path());
        w->display(0)->addTab(dir.path());
        w->close();
        QVERIFY(manager.defaultState().isEmpty());
        QVERIFY(manager.closedWindows().isEmpty()); // the last window isn't listed
        QVERIFY(!ListerManager(&settings).remembersOnClose());
    }

    void managerQuitsRememberingTheWindowQuitFrom()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("a");
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        ListerManager manager(&settings);
        MainWindow *a = manager.openDefault(dir.path() + "/a");
        manager.openDefault(dir.path());
        manager.quit(a);
        QVERIFY(manager.windows().isEmpty());
        QVERIFY(manager.closedWindows().isEmpty());
        QCOMPARE(manager.defaultState().activePath(), canonical(dir.path() + "/a"));
    }

    void managerSharesTabOptions()
    {
        QTemporaryDir dir;
        ListerManager manager;
        MainWindow *a = manager.openDefault(dir.path());
        MainWindow *b = manager.openDefault(dir.path());
        TabOptions o;
        o.position = TabOptions::Position::Bottom;
        a->setTabOptions(o);
        QCOMPARE(b->display(0)->tabBar()->shape(), QTabBar::RoundedSouth);
        QCOMPARE(b->tabOptions().position, TabOptions::Position::Bottom);
    }

    void managerPairsSingleWindows()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("b");
        ListerManager manager;
        MainWindow *a = manager.openDefault(dir.path());
        QCOMPARE(a->display(0)->role(), Role::None); // alone: no roles
        QCOMPARE(a->destinationTab(), nullptr);

        MainWindow *b = manager.openDefault(dir.path() + "/b");
        QCOMPARE(manager.sourceWindow(), b); // the newest is the source
        QCOMPARE(manager.destinationWindow(), a);
        QCOMPARE(b->display(0)->role(), Role::Source);
        QCOMPARE(a->display(0)->role(), Role::Destination);
        QCOMPARE(b->destinationTab(), a->activeTab());
        // The destination copies from the source into itself (IDEA-17).
        QCOMPARE(a->sourceTab(), b->activeTab());
        QCOMPARE(a->destinationTab(), a->activeTab());
        QCOMPARE(a->partnerTab(), b->activeTab());

        manager.windowActivated(a);
        QCOMPARE(manager.sourceWindow(), a);
        QCOMPARE(manager.destinationWindow(), b);

        // Locked as the source, a stays it when b is used.
        a->lockActiveSide(Role::Source);
        QVERIFY(a->display(0)->isRoleLocked());
        manager.windowActivated(b);
        QCOMPARE(manager.sourceWindow(), a);
        QCOMPARE(manager.destinationWindow(), b);
        a->lockActiveSide(Role::None);
        manager.windowActivated(b);
        QCOMPARE(manager.sourceWindow(), b);

        // A dual display is its own pair.
        b->setDual(true);
        QCOMPARE(a->display(0)->role(), Role::None);
        QCOMPARE(b->display(0)->role(), Role::Source); // its own sides
        b->setDual(false);
        QCOMPARE(a->display(0)->role(), Role::Destination);

        manager.setPairsWindows(false);
        QCOMPARE(a->display(0)->role(), Role::None);
        QCOMPARE(b->destinationTab(), nullptr);
    }

    void destinationWindowCopiesFromTheSource()
    {
        // IDEA-17: in the window locked as the destination, F5 takes what the
        // source window has selected.
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        QDir().mkpath(base + "/here");
        QDir().mkpath(base + "/there");
        write(base + "/there/t.txt", "t");
        ListerManager manager;
        MainWindow *dest = manager.openDefault(base + "/here");
        MainWindow *source = manager.openDefault(base + "/there");
        dest->lockActiveSide(Role::Destination);
        manager.windowActivated(dest);
        QCOMPARE(manager.destinationWindow(), dest);
        QAction *copy = nullptr;
        for (QAction *a : dest->findChildren<QAction *>())
            if (a->shortcut() == QKeySequence(Qt::Key_F5))
                copy = a;
        QVERIFY(copy);
        QTRY_COMPARE(source->activeTab()->itemCount(), 1);
        QVERIFY(!copy->isEnabled());
        // Selecting in the source window is heard of in the destination.
        source->activeTab()->selectNames({"t.txt"});
        QVERIFY(copy->isEnabled());
        QCOMPARE(copy->text(), QString("Copy from Source Window"));
        OperationRunner *runner = dest->copySelection(false);
        QVERIFY(runner);
        QSignalSpy done(runner, &OperationRunner::finished);
        QVERIFY(done.wait());
        QCOMPARE(read(base + "/here/t.txt"), QByteArray("t"));
        // The source window still copies to the destination as before.
        QCOMPARE(source->destinationTab(), dest->activeTab());
    }

    // --- The other side and the split (LST-06, LST-07) ------------------

    void listerSwapsAndCopiesFolders()
    {
        QTemporaryDir dir;
        for (auto name : {"a", "b"})
            QDir(dir.path()).mkpath(name);
        const QString root = canonical(dir.path());
        MainWindow w(root + "/a");
        w.swapFolders(); // nothing to swap with
        QCOMPARE(w.activeTab()->currentPath(), root + "/a");

        // With no other side, showing the folder there turns dual on.
        w.showFolderOnOtherSide();
        QVERIFY(w.isDual());
        QCOMPARE(w.partnerTab()->currentPath(), root + "/a");

        w.partnerTab()->openPath(root + "/b");
        w.swapFolders();
        QCOMPARE(w.activeTab()->currentPath(), root + "/b");
        QCOMPARE(w.partnerTab()->currentPath(), root + "/a");
        QVERIFY(w.activeTab()->goBack()); // swapping is ordinary navigation
    }

    void listerOpensTheHighlightedFolderOnTheOtherSide()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("inner");
        write(dir.path() + "/file.txt", "x");
        MainWindow w(dir.path());
        FolderTab *tab = w.activeTab();
        QTRY_VERIFY(tab->itemCount() == 2);

        // Nothing highlighted: it says so instead of doing nothing.
        w.openInOtherSide();
        QVERIFY(!w.isDual());
        QVERIFY(tab->statusText().contains("folder"));

        auto *model = tab->fileView()->model();
        const QModelIndex root = tab->fileView()->rootIndex();
        for (int row = 0; row < model->rowCount(root); ++row)
            if (model->index(row, 0, root).data().toString() == "inner")
                tab->fileView()->setCurrentIndex(model->index(row, 0, root));
        w.openInOtherSide();
        QVERIFY(w.isDual());
        QCOMPARE(w.partnerTab()->currentPath(), canonical(dir.path() + "/inner"));
        QCOMPARE(w.activeTab(), tab); // the user stays where they were
    }

    void listerSizesTheSplit()
    {
        QTemporaryDir dir;
        MainWindow w(dir.path());
        w.resize(1000, 600);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.setSplitRatio(0.7); // single display: nothing to split
        w.setDual(true);
        QTRY_VERIFY(qAbs(w.splitRatio() - 0.5) < 0.02);
        w.setSplitRatio(0.7);
        QVERIFY(qAbs(w.splitRatio() - 0.7) < 0.02);
        w.setSplitRatio(0.99);
        // Never squeezed away: at most 90%, less if the other side needs
        // more room.
        QVERIFY(w.splitRatio() > 0.7 && w.splitRatio() < 0.92);

        // Widening works from whichever side is active.
        w.setSplitRatio(0.5);
        w.activateSide(1);
        QTest::keyClick(&w, Qt::Key_BracketRight, Qt::AltModifier);
        QTRY_VERIFY(qAbs(w.splitRatio() - 0.4) < 0.02);
    }

    // --- Tab names, locks, home, colours, links (TAB-08/09/10/11/15/18) ---

    void tabLabelReplacesTheFolderName()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkdir("src");
        FileDisplay display;
        FolderTab *tab = display.addTab(dir.path() + "/src");
        tab->setLabel("  Code & stuff ");
        QCOMPARE(tab->label(), QString("Code & stuff"));
        QCOMPARE(display.tabText(0), QString("Code && stuff"));
        tab->setLabel("");
        QCOMPARE(display.tabText(0), QString("src"));
    }

    void lockedTabOpensOtherFoldersInNewTabs()
    {
        QTemporaryDir dir;
        for (auto name : {"a/inner", "b", "c"})
            QDir(dir.path()).mkpath(name);
        const QString root = canonical(dir.path());
        FileDisplay display;
        FolderTab *locked = display.addTab(root + "/a");
        display.addTab(root); // something after it, to see where new tabs go
        display.setCurrentIndex(0);
        locked->setLock(FolderTab::Lock::Locked);
        QCOMPARE(display.tabBar()->tabIcon(0).isNull(), false); // the padlock

        QVERIFY(!locked->openPath(root + "/b"));
        QCOMPARE(locked->currentPath(), root + "/a");
        QCOMPARE(display.tabCount(), 3);
        QCOMPARE(display.tab(1)->currentPath(), root + "/b"); // right beside it
        QCOMPARE(display.currentIndex(), 1);

        locked->goUp();
        QCOMPARE(locked->currentPath(), root + "/a");
        QCOMPARE(display.tabCount(), 4);
        QVERIFY(locked->openPath(root + "/a") || locked->currentPath() == root + "/a");

        // Locked tabs can't be closed until unlocked.
        QVERIFY(!display.closeTab(0));
        QCOMPARE(display.tab(0), locked);
        QVERIFY(locked->statusText().contains("locked"));
        locked->setLock(FolderTab::Lock::None);
        QVERIFY(display.closeTab(0));
    }

    void reuseLockSendsFoldersToOneTab()
    {
        QTemporaryDir dir;
        for (auto name : {"a", "b", "c"})
            QDir(dir.path()).mkpath(name);
        const QString root = canonical(dir.path());
        FileDisplay display;
        FolderTab *locked = display.addTab(root + "/a");
        locked->setLock(FolderTab::Lock::Reuse);
        locked->openPath(root + "/b");
        locked->openPath(root + "/c");
        QCOMPARE(display.tabCount(), 2);
        QCOMPARE(display.tab(1)->currentPath(), root + "/c");
        QVERIFY(display.tab(1)->goBack()); // the reused tab keeps a history
        QCOMPARE(display.tab(1)->currentPath(), root + "/b");
    }

    void allowChangesLockBrowsesAndReturns()
    {
        QTemporaryDir dir;
        for (auto name : {"a", "b"})
            QDir(dir.path()).mkpath(name);
        const QString root = canonical(dir.path());
        FileDisplay display;
        FolderTab *tab = display.addTab(root + "/a");
        display.addTab(root);
        tab->setLock(FolderTab::Lock::AllowChanges);
        QVERIFY(tab->openPath(root + "/b"));
        QCOMPARE(display.tabCount(), 2);
        QCOMPARE(tab->lockedPath(), root + "/a");
        tab->returnToLockedFolder();
        QCOMPARE(tab->currentPath(), root + "/a");
        QVERIFY(!display.closeTab(display.indexOf(tab)));
    }

    void newTabsCanSwitchToAnOpenTab()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("a");
        FileDisplay display;
        FolderTab *a = display.addTab(dir.path() + "/a");
        display.addTab(dir.path());
        display.openInNewTab(dir.path() + "/a");
        QCOMPARE(display.tabCount(), 3); // off by default

        TabOptions o;
        o.findExistingTab = true;
        display.setOptions(o);
        QCOMPARE(display.openInNewTab(dir.path() + "/a"), a);
        QCOMPARE(display.tabCount(), 3);
        QCOMPARE(display.currentTab(), a);
    }

    void tabGoesHome()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("a/b");
        const QString root = canonical(dir.path());
        FolderTab tab(root + "/a");
        QCOMPARE(tab.homePath(), root + "/a"); // the first folder it opened
        tab.openPath(root + "/a/b");
        tab.openPath(root);
        tab.goHome();
        QCOMPARE(tab.currentPath(), root + "/a");
        tab.setHomePath(root + "/a/b");
        tab.goHome();
        QCOMPARE(tab.currentPath(), root + "/a/b");
    }

    void colorRulesMatchFoldersAndBelow()
    {
        const TabOptions::ColorRule exact{"/home/me/Work", "blue"};
        QVERIFY(exact.matches("/home/me/Work"));
        QVERIFY(exact.matches("/home/me/Work/cargo/src"));
        QVERIFY(!exact.matches("/home/me/Workshop"));
        const TabOptions::ColorRule wild{"/mnt/*/Photos", "green"};
        QVERIFY(wild.matches("/mnt/usb/Photos"));
        QVERIFY(wild.matches("/mnt/usb/Photos/2026"));
        QVERIFY(!wild.matches("/mnt/usb/Music"));
        QVERIFY((TabOptions::ColorRule{"/", "red"}.matches("/etc")));

        TabOptions o;
        o.setColorRule("/a", "red");
        o.setColorRule("/a/b", "green"); // newest first, so the deeper rule wins
        QCOMPARE(o.colorFor("/a/b/c"), QString("green"));
        QCOMPARE(o.colorFor("/a/x"), QString("red"));
        o.setColorRule("/a/b", "");
        QCOMPARE(o.colorFor("/a/b/c"), QString("red"));
        QCOMPARE(o.colorRules.size(), 1);

        QTemporaryDir dir;
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        o.save(settings);
        QCOMPARE(TabOptions::load(settings).colorFor("/a/q"), QString("red"));
    }

    void tabColorsComeFromTheTabOrItsFolder()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("work/deep");
        const QString root = canonical(dir.path());
        FileDisplay display;
        FolderTab *tab = display.addTab(root);
        QVERIFY(!display.tabBar()->tabColor(0).isValid());

        TabOptions o;
        o.setColorRule(root + "/work", "green");
        display.setOptions(o);
        tab->openPath(root + "/work/deep");
        QVERIFY(display.tabBar()->tabColor(0).isValid());
        const QColor ruled = display.tabBar()->tabColor(0);

        tab->setColorName("red"); // the tab's own colour wins
        QVERIFY(display.tabBar()->tabColor(0) != ruled);
        tab->setColorName("");
        tab->openPath(root);
        QVERIFY(!display.tabBar()->tabColor(0).isValid());
    }

    void linkedTabsShowTogether()
    {
        QTemporaryDir dir;
        for (auto name : {"l1", "l2", "r1", "r2"})
            QDir(dir.path()).mkpath(name);
        MainWindow w(dir.path() + "/l1");
        w.display(0)->addTab(dir.path() + "/l2");
        w.setDual(true);
        w.display(1)->currentTab()->openPath(dir.path() + "/r1");
        w.display(1)->addTab(dir.path() + "/r2");
        // l1 with r1.
        w.display(0)->setCurrentIndex(0);
        w.display(1)->setCurrentIndex(0);
        w.toggleLink(0, 0);
        FolderTab *l1 = w.display(0)->tab(0);
        FolderTab *r1 = w.display(1)->tab(0);
        QCOMPARE(l1->linkedTab(), r1);
        QCOMPARE(r1->linkedTab(), l1);

        w.display(1)->setCurrentIndex(1);
        w.display(0)->setCurrentIndex(1);
        w.display(0)->setCurrentIndex(0); // choosing l1 brings r1 forward
        QCOMPARE(w.display(1)->currentTab(), r1);

        // Saved and restored with the window.
        MainWindow back(w.state());
        QCOMPARE(back.display(0)->tab(0)->linkedTab(), back.display(1)->tab(0));

        // Moving a tab to the same side as its partner unlinks them.
        w.moveTabToOtherSide(0, 0);
        QCOMPARE(r1->linkedTab(), nullptr);
    }

    void tabDetailsSurviveSavingAndReopening()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("a/b");
        const QString root = canonical(dir.path());
        MainWindow w(root + "/a");
        FolderTab *tab = w.activeTab();
        tab->setLabel("Alpha");
        tab->setColorName("cyan");
        tab->setLock(FolderTab::Lock::AllowChanges);
        tab->openPath(root + "/a/b");
        tab->setHomePath(root);

        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        w.state().save(settings, "lister");
        MainWindow back(ListerState::load(settings, "lister"));
        FolderTab *t = back.activeTab();
        QCOMPARE(t->label(), QString("Alpha"));
        QCOMPARE(t->colorName(), QString("cyan"));
        QCOMPARE(t->lock(), FolderTab::Lock::AllowChanges);
        QCOMPARE(t->lockedPath(), root + "/a");
        QCOMPARE(t->currentPath(), root + "/a/b");
        QCOMPARE(t->homePath(), root);

        // A reopened tab keeps them too.
        w.display(0)->addTab(root);
        FolderTab *other = w.display(0)->addTab(root);
        other->setLabel("Beta");
        w.display(0)->closeTab(w.display(0)->indexOf(other));
        QCOMPARE(w.reopenClosedTab()->label(), QString("Beta"));
    }

    // --- Tab groups and layouts (TAB-13, LST-19) -------------------------

    void tabGroupsSaveAndOpen()
    {
        QTemporaryDir dir;
        for (auto name : {"a", "b", "c", "keep"})
            QDir(dir.path()).mkpath(name);
        const QString root = canonical(dir.path());
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);

        MainWindow w(root + "/a");
        w.display(0)->addTab(root + "/b");
        w.setDual(true);
        w.display(1)->currentTab()->openPath(root + "/c");
        SavedSets::saveTabGroup(settings, "Work / 2026", w.tabGroup());
        SavedSets::saveTabGroup(settings, "alpha", w.tabGroup());
        QCOMPARE(SavedSets::tabGroupNames(settings), (QStringList{"alpha", "Work / 2026"}));

        MainWindow v(root + "/keep");
        v.activeTab()->setLock(FolderTab::Lock::Locked);
        v.display(0)->addTab(root);
        v.openTabGroup(SavedSets::loadTabGroup(settings, "Work / 2026"), true);
        QVERIFY(v.isDual());
        // The locked tab stays; the other one made way for the group's.
        QCOMPARE(v.display(0)->tabCount(), 3);
        QCOMPARE(v.display(0)->tab(0)->currentPath(), root + "/keep");
        QCOMPARE(v.display(0)->tab(1)->currentPath(), root + "/a");
        QCOMPARE(v.display(0)->tab(2)->currentPath(), root + "/b");
        QCOMPARE(v.display(1)->tabCount(), 1);
        QCOMPARE(v.display(1)->currentTab()->currentPath(), root + "/c");

        v.openTabGroup(SavedSets::loadTabGroup(settings, "alpha"), false);
        QCOMPARE(v.display(0)->tabCount(), 5);

        SavedSets::removeTabGroup(settings, "alpha");
        QCOMPARE(SavedSets::tabGroupNames(settings), QStringList{"Work / 2026"});
    }

    void layoutsSaveAndReopenEveryWindow()
    {
        QTemporaryDir dir;
        for (auto name : {"a", "b", "c"})
            QDir(dir.path()).mkpath(name);
        const QString root = canonical(dir.path());
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        ListerManager manager(&settings);
        manager.openDefault(root + "/a");
        MainWindow *b = manager.openDefault(root + "/b");
        b->setDual(true);
        manager.saveLayout("Two windows");
        QCOMPARE(SavedSets::layoutNames(settings), QStringList{"Two windows"});

        MainWindow *c = manager.openDefault(root + "/c");
        Q_UNUSED(c);
        QCOMPARE(manager.windows().size(), 3);
        QVERIFY(manager.openLayout("Two windows"));
        const QList<MainWindow *> now = manager.windows();
        QCOMPARE(now.size(), 2);
        QCOMPARE(now.at(0)->activeTab()->currentPath(), root + "/a");
        QVERIFY(now.at(1)->isDual());
        QCOMPARE(manager.closedWindows().size(), 3); // the replaced ones
        QVERIFY(!manager.openLayout("missing"));
    }

    void layoutsGoInFoldersAndHide()
    {
        QCOMPARE(SavedSets::layoutFolders("Work/ Photos /Edit"), (QStringList{"Work", "Photos"}));
        QCOMPARE(SavedSets::layoutTitle("Work/ Photos /Edit"), QString("Edit"));
        QCOMPARE(SavedSets::layoutFolders("Plain"), QStringList());
        QCOMPARE(SavedSets::layoutTitle("Plain"), QString("Plain"));

        QTemporaryDir dir;
        const QString root = canonical(dir.path());
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        ListerManager manager(&settings);
        MainWindow *w = manager.openDefault(root);
        manager.saveLayout("Work/Photos");
        manager.saveLayout("Home");
        // The window is that layout now, and says so.
        QCOMPARE(w->layoutName(), QString("Home"));
        QVERIFY(w->windowTitle().startsWith("Home — "));

        SavedSets::setLayoutHidden(settings, "Home", true);
        QVERIFY(SavedSets::isLayoutHidden(settings, "Home"));
        // Saving over it keeps it hidden.
        manager.saveLayout("Home");
        QVERIFY(SavedSets::isLayoutHidden(settings, "Home"));

        // Open Layout has the folder, and leaves the hidden one out.
        QMenu *open = nullptr;
        for (QMenu *menu : w->findChildren<QMenu *>())
            if (menu->title() == "Open Layout")
                open = menu;
        QVERIFY(open);
        emit qobject_cast<QMenu *>(open->parent())->aboutToShow();
        QStringList texts;
        for (QAction *a : open->actions())
            texts << a->text();
        QCOMPARE(texts.join(","), QString("Work"));
        QMenu *work = open->actions().first()->menu();
        QVERIFY(work);
        QCOMPARE(work->actions().size(), 1);
        QCOMPARE(work->actions().first()->text(), QString("Photos"));
        // Still opened by name.
        QVERIFY(manager.openLayout("Home"));
        QCOMPARE(manager.windows().first()->layoutName(), QString("Home"));
    }

    void windowTitleShowsFolderOrPath()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("inner");
        const QString inner = canonical(dir.path()) + "/inner";
        MainWindow w(inner);
        QCOMPARE(w.windowTitle(), QString("inner — CargoHatch"));
        TabOptions options = w.tabOptions();
        options.windowTitle = "path";
        w.setTabOptions(options);
        QCOMPARE(w.windowTitle(), inner + " — CargoHatch");
        w.setLayoutName("Mine");
        QCOMPARE(w.windowTitle(), "Mine — " + inner + " — CargoHatch");
        options.titleShowsLayout = false;
        w.setTabOptions(options);
        QCOMPARE(w.windowTitle(), inner + " — CargoHatch");
        // Kept with the window.
        QCOMPARE(w.state().layoutName, QString("Mine"));
    }

    void theAppImageTellsOfNewVersions()
    {
        // CFG-09: GitHub's answer, read from a file in place of the network.
        using namespace Updates;
        const QByteArray release = "{\"tag_name\":\"v1.2.0\",\"html_url\":\"https://x/r/v1.2.0\"}";
        QCOMPARE(parse(release)->version, QString("1.2.0"));
        QCOMPARE(parse(release)->page, QString("https://x/r/v1.2.0"));
        QVERIFY(!parse("{\"tag_name\":\"v1.2.0\",\"prerelease\":true}"));
        QVERIFY(!parse("{\"tag_name\":\"v1.2.0\",\"draft\":true}"));
        QVERIFY(!parse("{\"tag_name\":\"nightly\"}"));
        QVERIFY(!parse("not json"));
        QVERIFY(compare("1.10.0", "1.9.3") > 0);
        QVERIFY(compare("1.0", "1.0.0") == 0);
        QVERIFY(compare("1.0.0", "1.0.1") < 0);
        const QDateTime now = QDateTime::currentDateTimeUtc();
        QVERIFY(isDue(Cadence::EachStart, now, now));
        QVERIFY(!isDue(Cadence::Daily, now.addSecs(-3600), now));
        QVERIFY(isDue(Cadence::Daily, now.addDays(-1), now));
        QVERIFY(!isDue(Cadence::Weekly, now.addDays(-6), now));
        QVERIFY(isDue(Cadence::Weekly, now.addDays(-8), now));
        QVERIFY(isDue(Cadence::Weekly, QDateTime(), now));
        QVERIFY(isDue(Cadence::Weekly, now.addDays(3), now)); // a clock put back
        QVERIFY(!isDue(Cadence::Never, QDateTime(), now));
        QVERIFY(!isDue(Cadence::Unasked, QDateTime(), now));

        const QString version = QApplication::applicationVersion();
        QApplication::setApplicationVersion("1.1.0");
        auto restoreVersion = qScopeGuard([version] { QApplication::setApplicationVersion(version); });
        QTemporaryDir dir;
        const QString feed = dir.path() + "/latest.json";
        qputenv("CARGOHATCH_UPDATE_URL", QUrl::fromLocalFile(feed).toString().toUtf8());
        auto restore = qScopeGuard([] {
            qunsetenv("CARGOHATCH_UPDATE_URL");
            Updates::setOffered(std::nullopt);
            Updates::setAsker({});
        });
        QSettings settings(dir.path() + "/s.ini", QSettings::IniFormat);
        const QString newer = QString::number(QApplication::applicationVersion().section('.', 0, 0).toInt() + 1) + ".0.0";
        const QString newerJson = "{\"tag_name\":\"v%1\",\"html_url\":\"https://example.org/v%1\"}";
        write(feed, newerJson.arg(newer).toUtf8());

        // Not an AppImage: nothing is asked or looked for, and there's no menu item.
        Updates::setOffered(false);
        int asked = 0;
        Updates::setAsker([&] { ++asked; return Cadence::Weekly; });
        Updates::atStart(&settings, nullptr, true);
        QCOMPARE(asked, 0);
        QCOMPARE(cadence(settings), Cadence::Unasked);
        {
            MainWindow w(dir.path());
            bool listed = false;
            for (QAction *a : w.menuBar()->actions().last()->menu()->actions())
                listed = listed || (a->text() == "Check for Updates…" && a->isVisible());
            QVERIFY(!listed);
        }

        // An AppImage started to open a folder: not asked this time.
        Updates::setOffered(true);
        Updates::atStart(&settings, nullptr, false);
        QCOMPARE(asked, 0);
        // Started plainly: asked once, and the look finds the new version.
        QWidget parent;
        Updates::atStart(&settings, &parent, true);
        QCOMPARE(asked, 1);
        QCOMPARE(cadence(settings), Cadence::Weekly);
        Dialog *news = nullptr;
        QTRY_VERIFY((news = parent.findChild<Dialog *>()));
        QVERIFY2(news->statusText().contains(newer + " is out"), qPrintable(news->statusText()));
        QVERIFY(news->pageButton()->isVisibleTo(news) && news->skipButton()->isVisibleTo(news));
        QVERIFY(settings.value("updates/lastCheck").toDateTime().isValid());
        news->skipButton()->click();
        QCOMPARE(settings.value("updates/skipped").toString(), newer);
        delete news;
        // Not asked again; a week isn't up, so no look either.
        Updates::atStart(&settings, &parent, true);
        QCOMPARE(asked, 1);
        QTest::qWait(300);
        QVERIFY(!parent.findChild<Dialog *>());
        // Each start: it looks, but the skipped version isn't told of again.
        setCadence(settings, Cadence::EachStart);
        Updates::atStart(&settings, &parent, true);
        QTest::qWait(500);
        QVERIFY(!parent.findChild<Dialog *>());

        // Help → Check for Updates: the cadence, and Check Now.
        {
            MainWindow w(dir.path());
            QAction *item = nullptr;
            for (QAction *a : w.menuBar()->actions().last()->menu()->actions())
                if (a->text() == "Check for Updates…")
                    item = a;
            QVERIFY(item && item->isVisible());
        }
        Dialog dialog(&settings);
        QCOMPARE(dialog.cadenceBox()->currentText(), QString("Each time CargoHatch starts"));
        dialog.cadenceBox()->setCurrentIndex(dialog.cadenceBox()->findData(int(Cadence::Daily)));
        emit dialog.cadenceBox()->activated(dialog.cadenceBox()->currentIndex());
        QCOMPARE(cadence(settings), Cadence::Daily);
        dialog.checkNow();
        QTRY_VERIFY2(dialog.statusText().contains(newer + " is out"), qPrintable(dialog.statusText()));
        const QString sameJson = "{\"tag_name\":\"v%1\"}";
        write(feed, sameJson.arg(QApplication::applicationVersion()).toUtf8());
        dialog.checkNow();
        QTRY_VERIFY2(dialog.statusText().contains("is the newest version"), qPrintable(dialog.statusText()));
        QVERIFY(!dialog.skipButton()->isVisibleTo(&dialog));
        QFile::remove(feed);
        dialog.checkNow();
        QTRY_VERIFY2(dialog.statusText().startsWith("Couldn't find out"), qPrintable(dialog.statusText()));
    }

    void aShareIsShownByItsName()
    {
        // NET-15: gvfs's folder name stays out of tabs, titles and the
        // location bar.
        QCOMPARE(Devices::nameFromFolder("smb-share:server=nas,share=photos"), QString("photos on nas"));
        QCOMPARE(Devices::nameFromFolder("smb-share:domain=WORK,server=nas,share=my%20docs,user=me"),
                 QString("my docs on nas"));
        QCOMPARE(Devices::nameFromFolder("sftp:host=box,user=me"), QString("box"));
        QCOMPARE(Devices::nameFromFolder("dav:host=web,ssl=true,prefix=%2Fdav"), QString("web"));
        QCOMPARE(Devices::nameFromFolder("mtp:host=Google_Pixel_7_1234"), QString("Google Pixel 7 1234"));
        QCOMPARE(Devices::nameFromFolder("gphoto2:host=%5Busb%3A001%2C004%5D"), QString());
        QCOMPARE(Devices::nameFromFolder("photos"), QString());

        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        const QString gvfs = base + "/gvfs";
        const QString share = gvfs + "/smb-share:server=nas,share=photos";
        QDir().mkpath(share + "/2024/june");
        Devices::setGvfsFolder(gvfs);
        auto restore = qScopeGuard([] { Devices::setGvfsFolder({}); });
        QCOMPARE(Devices::rootOf(share + "/2024/june"), share);
        QCOMPARE(Devices::rootOf(share), share);
        QCOMPARE(Devices::rootOf(gvfs), QString());
        QCOMPARE(Devices::rootOf(base), QString());
        QCOMPARE(Devices::shownPath(share + "/2024"), QString("photos on nas/2024"));
        QCOMPARE(Devices::shownPath(base), base);

        const auto crumbs = Breadcrumb::crumbs(share + "/2024/june", share + "/2024/june");
        QCOMPARE(crumbs.size(), 3);
        QCOMPARE(crumbs.at(0).label, QString("photos on nas"));
        QCOMPARE(crumbs.at(0).path, share);
        QCOMPARE(crumbs.at(1).path, share + "/2024");
        QCOMPARE(crumbs.at(2).label, QString("june"));
        QCOMPARE(Breadcrumb::crumbs(base, {}).first().label, QString("/"));

        MainWindow w(share);
        QTRY_COMPARE(w.activeTab()->currentPath(), share);
        QCOMPARE(w.activeTab()->title(), QString("photos on nas"));
        QCOMPARE(w.windowTitle(), QString("photos on nas — CargoHatch"));
        TabOptions options = w.tabOptions();
        options.windowTitle = "path";
        w.setTabOptions(options);
        w.activeTab()->openPath(share + "/2024");
        QTRY_COMPARE(w.windowTitle(), QString("photos on nas/2024 — CargoHatch"));
        QCOMPARE(w.activeTab()->title(), QString("2024"));
    }

    // --- File model, view modes, columns and sorting (VIEW-01/02, SORT-01..03)

    void viewFormatRoundTrips()
    {
        ViewFormat f;
        f.mode = ViewFormat::Mode::Tiles;
        f.columns = {{Column::Name, 250}, {Column::Modified, 140}, {Column::Extension, 60}};
        f.sortColumn = Column::Modified;
        f.reverse = true;
        f.folderOrder = ViewFormat::FolderOrder::Mixed;
        const ViewFormat back = ViewFormat::fromString(f.toString());
        QCOMPARE(back.toString(), f.toString());
        QCOMPARE(back.columns.at(2).column, Column::Extension);

        // Rubbish is ignored, a missing Name column comes back first, and
        // a column listed twice counts once.
        const ViewFormat odd = ViewFormat::fromString("mode=nope;columns=size:x,bogus:5,size:70;sort=zzz;junk");
        QCOMPARE(odd.mode, ViewFormat::Mode::Details);
        QCOMPARE(odd.columns.size(), 2);
        QCOMPARE(odd.columns.at(0).column, Column::Name);
        QCOMPARE(odd.columns.at(1).width, Columns::defaultWidth(Column::Size));
        QCOMPARE(odd.sortColumn, Column::Name);
    }

    void fileModelReadsAFolder()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkdir("sub");
        write(dir.path() + "/notes.txt", QByteArray(2048, 'x'));
        write(dir.path() + "/.hidden", "h");
        write(dir.path() + "/archive.tar.gz", "z");
        QFile::link(dir.path() + "/notes.txt", dir.path() + "/shortcut");

        FileModel model;
        QSignalSpy loaded(&model, &FileModel::loaded);
        model.setFolder(dir.path());
        QVERIFY(model.isLoading());
        QTRY_COMPARE(loaded.count(), 1);
        QCOMPARE(model.rowCount(), 5);

        const int notes = model.rowOf("notes.txt");
        QCOMPARE(model.entry(notes).size, 2048);
        QCOMPARE(model.text(notes, Column::Extension), QString("txt"));
        QCOMPARE(model.entry(notes).mimeName, QString("text/plain"));
        QVERIFY(!model.text(notes, Column::Size).isEmpty());
        QVERIFY(model.text(notes, Column::Permissions).startsWith("-rw"));
        QVERIFY(!model.text(notes, Column::Owner).isEmpty());
        QCOMPARE(model.text(notes, Column::FullPath), dir.path() + "/notes.txt");

        const int sub = model.rowOf("sub");
        QVERIFY(model.entry(sub).isDir);
        QCOMPARE(model.text(sub, Column::Size), QString());
        QVERIFY(model.text(sub, Column::Permissions).startsWith('d'));
        QCOMPARE(model.text(model.rowOf("archive.tar.gz"), Column::Extension), QString("gz"));
        QCOMPARE(model.entry(model.rowOf(".hidden")).extension(), QString()); // a dot file has no extension
        QVERIFY(model.entry(model.rowOf(".hidden")).isHidden);
        const int link = model.rowOf("shortcut");
        QVERIFY(model.entry(link).isLink);
        QCOMPARE(model.text(link, Column::LinkTarget), dir.path() + "/notes.txt");
        QCOMPARE(model.headerData(int(Column::Size), Qt::Horizontal).toString(), QString("Size"));
    }

    void fileModelMergesChangesKeepingRows()
    {
        QTemporaryDir dir;
        write(dir.path() + "/keep", "1");
        write(dir.path() + "/change", "1");
        write(dir.path() + "/gone", "1");
        FileModel model;
        QSignalSpy loaded(&model, &FileModel::loaded);
        model.setFolder(dir.path());
        QTRY_COMPARE(loaded.count(), 1);
        const QPersistentModelIndex keep = model.index(model.rowOf("keep"), 0);

        QFile::remove(dir.path() + "/gone");
        write(dir.path() + "/change", "grown");
        write(dir.path() + "/new", "1");
        model.refresh();
        QTRY_COMPARE(model.rowOf("new") >= 0 && model.rowOf("gone") < 0, true);
        QCOMPARE(model.rowCount(), 3);
        QVERIFY(keep.isValid()); // an unchanged item keeps its place
        QCOMPARE(keep.data().toString(), QString("keep"));
        QCOMPARE(model.entry(model.rowOf("change")).size, 5);
        QCOMPARE(loaded.count(), 1); // merged, not reloaded
    }

    void fileModelNoticesChangesOnDisk()
    {
        QTemporaryDir dir;
        FileModel model;
        QSignalSpy loaded(&model, &FileModel::loaded);
        model.setFolder(dir.path());
        QTRY_COMPARE(loaded.count(), 1);
        write(dir.path() + "/appeared", "1");
        QTRY_COMPARE(model.rowCount(), 1);
    }

    void sortingFollowsTheRules()
    {
        QTemporaryDir dir;
        for (auto name : {"file10", "file2", "File1", "zeta", "alpha"})
            write(dir.path() + "/" + name, QByteArray(QByteArray(name).size() * 100, 'x'));
        QDir(dir.path()).mkdir("Beta");
        QDir(dir.path()).mkdir("omega");
        FileModel model;
        FileSortProxy proxy(&model);
        QSignalSpy loaded(&model, &FileModel::loaded);
        model.setFolder(dir.path());
        QTRY_COMPARE(loaded.count(), 1);
        auto order = [&] {
            QStringList names;
            for (int r = 0; r < proxy.rowCount(); ++r)
                names << proxy.index(r, 0).data().toString();
            return names;
        };

        proxy.sort(int(Column::Name), Qt::AscendingOrder);
        QCOMPARE(order(), (QStringList{"Beta", "omega", "alpha", "File1", "file2", "file10", "zeta"}));

        // Reversed, folders still come first.
        proxy.sort(int(Column::Name), Qt::DescendingOrder);
        QCOMPARE(order(), (QStringList{"omega", "Beta", "zeta", "file10", "file2", "File1", "alpha"}));

        proxy.setFolderOrder(ViewFormat::FolderOrder::FilesFirst);
        proxy.sort(int(Column::Name), Qt::AscendingOrder);
        QCOMPARE(order().last(), QString("omega"));
        proxy.setFolderOrder(ViewFormat::FolderOrder::Mixed);
        QCOMPARE(order(), (QStringList{"alpha", "Beta", "File1", "file2", "file10", "omega", "zeta"}));

        // Without natural numbers, 10 comes before 2.
        FileModel::SortOptions plain;
        plain.natural = false;
        model.setSortOptions(plain);
        proxy.resort();
        QVERIFY(order().indexOf("file10") < order().indexOf("file2"));

        // By size, biggest first, folders kept in name order if asked.
        model.setSortOptions(FileModel::SortOptions());
        proxy.setFolderOrder(ViewFormat::FolderOrder::FoldersFirst);
        proxy.setKeepFoldersAlphabetical(true);
        proxy.sort(int(Column::Size), Qt::DescendingOrder);
        QCOMPARE(order().mid(0, 2), (QStringList{"Beta", "omega"}));
        QCOMPARE(order().mid(2, 3), (QStringList{"file10", "alpha", "File1"}));
    }

    void wordSortAndExtensionsSeparately()
    {
        QTemporaryDir dir;
        for (auto name : {"co-op", "cook", "a-b.c", "a.c"})
            write(dir.path() + "/" + name, "x");
        FileModel model;
        FileSortProxy proxy(&model);
        QSignalSpy loaded(&model, &FileModel::loaded);
        model.setFolder(dir.path());
        QTRY_COMPARE(loaded.count(), 1);
        auto before = [&](const char *a, const char *b) {
            return model.compareNames(model.rowOf(a), model.rowOf(b)) < 0;
        };
        QVERIFY(before("co-op", "cook")); // the hyphen counts
        FileModel::SortOptions word;
        word.wordSort = true;
        model.setSortOptions(word);
        QVERIFY(before("cook", "co-op")); // read as "coop"

        QVERIFY(before("a-b.c", "a.c") != before("a.c", "a-b.c"));
        const bool wholeName = before("a-b.c", "a.c");
        FileModel::SortOptions separate;
        separate.extensionsSeparately = true;
        model.setSortOptions(separate);
        QVERIFY(before("a.c", "a-b.c")); // "a" before "a-b"
        Q_UNUSED(wholeName);
    }

    void headingClicksSortSmartly()
    {
        QTemporaryDir dir;
        FolderTab tab(dir.path());
        QCOMPARE(tab.format().sortColumn, Column::Name);
        tab.sortByHeading(Column::Size);
        QVERIFY(tab.format().reverse); // biggest first
        QCOMPARE(tab.detailsView()->header()->sortIndicatorOrder(), Qt::DescendingOrder);
        tab.sortByHeading(Column::Size);
        QVERIFY(!tab.format().reverse);
        tab.sortByHeading(Column::Name);
        QVERIFY(!tab.format().reverse); // A to Z first
        tab.sortByHeading(Column::Name);
        QVERIFY(tab.format().reverse);
        // Clicking the real heading does the same.
        QSignalSpy changed(&tab, &FolderTab::formatChanged);
        emit tab.detailsView()->header()->sectionClicked(int(Column::Modified));
        QCOMPARE(tab.format().sortColumn, Column::Modified);
        QVERIFY(tab.format().reverse);
        QVERIFY(changed.count() > 0);
    }

    void columnsCanBeShownMovedAndRestored()
    {
        QTemporaryDir dir;
        FolderTab tab(dir.path());
        QHeaderView *header = tab.detailsView()->header();
        QVERIFY(header->isSectionHidden(int(Column::Extension)));
        tab.setColumnVisible(Column::Extension, true);
        QVERIFY(!header->isSectionHidden(int(Column::Extension)));
        QVERIFY(tab.format().hasColumn(Column::Extension));
        tab.setColumnVisible(Column::Name, false); // Name always stays
        QVERIFY(!header->isSectionHidden(int(Column::Name)));

        ViewFormat f;
        f.columns = {{Column::Name, 200}, {Column::Owner, 77}, {Column::Size, 66}};
        tab.setFormat(f);
        const ViewFormat now = tab.format();
        QCOMPARE(now.columns.size(), 3);
        QCOMPARE(now.columns.at(1).column, Column::Owner);
        QCOMPARE(now.columns.at(1).width, 77);
        QCOMPARE(now.columns.at(2).column, Column::Size);
        QVERIFY(header->isSectionHidden(int(Column::Extension)));
    }

    void theNameColumnGivesWayInANarrowList()
    {
        QTemporaryDir dir;
        QFile(dir.path() + "/notes.txt").open(QIODevice::WriteOnly);
        FolderTab tab(dir.path());
        ViewFormat f;
        f.columns = {{Column::Name, 320}, {Column::Size, 90}, {Column::Type, 160}, {Column::Modified, 150}};
        tab.setFormat(f);
        tab.resize(1000, 400);
        tab.show();
        QVERIFY(QTest::qWaitForWindowExposed(&tab));
        QHeaderView *header = tab.detailsView()->header();
        QTRY_COMPARE(header->sectionSize(int(Column::Name)), 320);

        // Narrow: Name shrinks so the other columns stay in view, but the
        // width saved with the format is still the one that was set.
        tab.resize(560, 400);
        const int room = tab.detailsView()->viewport()->width();
        QTRY_VERIFY(header->sectionSize(int(Column::Name)) < 320);
        QVERIFY(header->length() <= room);
        QCOMPARE(tab.format().columns.at(0).width, 320);

        // Very narrow: it stops at about 12 characters.
        tab.resize(250, 400);
        QTRY_VERIFY(header->sectionSize(int(Column::Name)) < 200);
        QVERIFY(header->sectionSize(int(Column::Name)) >= tab.detailsView()->fontMetrics().averageCharWidth() * 12);

        // A width set by hand while narrow is the one kept.
        header->resizeSection(int(Column::Name), 150);
        QCOMPARE(tab.format().columns.at(0).width, 150);

        // Room again: back to the width set.
        tab.resize(1000, 400);
        QTRY_COMPARE(header->sectionSize(int(Column::Name)), 150);
        tab.setFormat(f);
        QTRY_COMPARE(header->sectionSize(int(Column::Name)), 320);
    }

    void theNameColumnCanBeDraggedWiderThanFits()
    {
        QTemporaryDir dir;
        write(dir.path() + "/notes.txt", "x");
        FolderTab tab(dir.path());
        ViewFormat f;
        f.columns = {{Column::Name, 320}, {Column::Size, 90}, {Column::Type, 160}, {Column::Modified, 150}};
        tab.setFormat(f);
        tab.resize(800, 400);
        tab.show();
        QVERIFY(QTest::qWaitForWindowExposed(&tab));
        QHeaderView *header = tab.detailsView()->header();
        const int name = int(Column::Name);
        auto width = [&] { return header->sectionSize(name); };
        QTRY_COMPARE(width(), 320);
        auto drag = [&](int by) {
            const QPoint from(header->sectionViewportPosition(name) + width() - 2, header->height() / 2);
            auto mouse = [&](QEvent::Type type, QPoint at, Qt::MouseButton button, Qt::MouseButtons buttons) {
                QMouseEvent e(type, at, header->viewport()->mapToGlobal(at), button, buttons, Qt::NoModifier);
                QApplication::sendEvent(header->viewport(), &e);
            };
            mouse(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
            mouse(QEvent::MouseMove, from + QPoint(by / 2, 0), Qt::NoButton, Qt::LeftButton);
            mouse(QEvent::MouseMove, from + QPoint(by, 0), Qt::NoButton, Qt::LeftButton);
            mouse(QEvent::MouseButtonRelease, from + QPoint(by, 0), Qt::LeftButton, Qt::NoButton);
        };

        // Past the room there is: as wide as dragged, and the others can be
        // scrolled to.
        drag(300);
        QCOMPARE(width(), 620);
        QVERIFY(header->length() > tab.detailsView()->viewport()->width());
        QTRY_VERIFY(tab.detailsView()->horizontalScrollBar()->maximum() > 0);
        // Scrolled, its heading keeps to the part that stays put, so the
        // other headings beside it show, and move.
        {
            tab.resize(700, 400);
            QCoreApplication::processEvents();
            QScrollBar *bar = tab.detailsView()->horizontalScrollBar();
            const int frozen = static_cast<FrozenTreeView *>(tab.detailsView())->frozenWidth();
            QCOMPARE(frozen, 0);
            auto beside = [&](int value) {
                bar->setValue(value);
                const int edge = static_cast<FrozenTreeView *>(tab.detailsView())->frozenWidth();
                const QImage image = header->viewport()->grab().toImage();
                const double scale = image.devicePixelRatio();
                return edge > 0 && edge < 600
                           ? image.copy(qRound((edge + 2) * scale), 0, qRound((600 - edge) * scale), image.height())
                           : QImage();
            };
            const QImage half = beside(bar->maximum() / 2), end = beside(bar->maximum());
            QVERIFY(!half.isNull() && !end.isNull());
            QVERIFY(half != end);
            bar->setValue(0);
        }
        // It stays so when the list or another column changes size.
        tab.resize(700, 400);
        QCoreApplication::processEvents();
        QCOMPARE(width(), 620);
        header->resizeSection(int(Column::Size), 100);
        QCOMPARE(width(), 620);

        // And is kept with the tab's format.
        const ViewFormat saved = ViewFormat::fromString(tab.format().toString());
        QVERIFY(saved.wideName);
        QCOMPARE(saved.columns.at(0).width, 620);
        FolderTab other(dir.path());
        other.setFormat(saved);
        other.resize(700, 400);
        other.show();
        QVERIFY(QTest::qWaitForWindowExposed(&other));
        QCOMPARE(other.detailsView()->header()->sectionSize(name), 620);
        // One saved without it gives way as before.
        QVERIFY(!ViewFormat::fromString(f.toString()).wideName);
        QVERIFY(!f.toString().contains("wideName"));

        // Dragged back to where everything fits, it gives way again.
        tab.resize(800, 400);
        QCoreApplication::processEvents();
        drag(-300);
        QCOMPARE(width(), 320);
        QVERIFY(!tab.format().wideName);
        tab.resize(560, 400);
        QTRY_VERIFY(width() < 320);
        QVERIFY(header->length() <= tab.detailsView()->viewport()->width());
        // Sizes that weren't dragged don't push the others out of view.
        header->resizeSection(name, 900);
        QVERIFY(header->length() <= tab.detailsView()->viewport()->width());
    }

    void shiftAndTheWheelScrollTheListSideways()
    {
        // VIEW-27: Shift and the wheel move the list sideways where there's
        // more beside it, and are left alone where there isn't. Turned on,
        // "Shift+wheel goes back and forward" still has them.
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        for (const char *name : {"alpha.txt", "beta.txt"})
            write(base + "/" + name, "x");
        QDir().mkpath(base + "/sub");
        MainWindow w(base);
        w.resize(700, 400);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 3);
        ViewFormat f = tab->format();
        f.columns = {{Column::Name, 300}, {Column::Size, 300}, {Column::Type, 400}, {Column::Modified, 400}};
        tab->setFormat(f);
        QAbstractItemView *view = tab->fileView();
        QScrollBar *bar = view->horizontalScrollBar();
        QTRY_VERIFY(bar->maximum() > 200);
        QCOMPARE(bar->value(), 0);
        QWidget *list = view->viewport();
        const QPointF at(20, 20);
        auto wheel = [&](int delta, Qt::KeyboardModifiers held) {
            QWheelEvent event(at, list->mapToGlobal(at), {}, QPoint(0, delta), Qt::NoButton, held, Qt::NoScrollPhase,
                              false);
            QApplication::sendEvent(list, &event);
        };
        // Down is to the right, as a vertical wheel turned on its side.
        wheel(-120, Qt::ShiftModifier);
        QTRY_VERIFY(bar->value() > 0);
        const int moved = bar->value();
        // Less than a page: the bar's usual steps, not Shift's pages.
        QVERIFY(moved < bar->pageStep());
        QVERIFY(view->verticalScrollBar()->value() == 0);
        wheel(120, Qt::ShiftModifier);
        QTRY_COMPARE(bar->value(), 0);
        // The plain wheel still goes up and down, never sideways.
        wheel(-120, Qt::NoModifier);
        QTest::qWait(50);
        QCOMPARE(bar->value(), 0);
        // With history on the wheel, Shift goes back instead.
        tab->openPath(base + "/sub");
        QTRY_COMPARE(tab->currentPath(), base + "/sub");
        TabOptions options = w.tabOptions();
        options.shiftWheelHistory = true;
        w.setTabOptions(options);
        list = tab->fileView()->viewport();
        wheel(120, Qt::ShiftModifier);
        QTRY_COMPARE(tab->currentPath(), base);
    }

    void theNameColumnStaysPutScrollingSideways()
    {
        // VIEW-25: scrolled sideways, the Name column is where it was. The
        // frozen strip is checked against the list's own picture of it
        // before scrolling, so it's the same cells, selection and all.
        QTemporaryDir dir;
        for (const char *name : {"alpha.txt", "beta.txt", "gamma.txt"})
            write(dir.path() + "/" + name, "x");
        FolderTab tab(dir.path());
        ViewFormat f;
        f.columns = {{Column::Name, 200}, {Column::Size, 200}, {Column::Type, 300}, {Column::Modified, 300},
                     {Column::Permissions, 300}};
        tab.setFormat(f);
        tab.resize(700, 300);
        tab.show();
        QVERIFY(QTest::qWaitForWindowExposed(&tab));
        auto *view = qobject_cast<FrozenTreeView *>(tab.detailsView());
        QVERIFY(view);
        QTRY_COMPARE(tab.itemCount(), 3);
        QHeaderView *header = view->header();
        const int name = header->sectionSize(int(Column::Name));
        QVERIFY(name >= 100);
        QModelIndex beta;
        for (int r = 0; r < view->model()->rowCount(); ++r)
            if (view->model()->index(r, 0).data().toString() == "beta.txt")
                beta = view->model()->index(r, 0);
        QVERIFY(beta.isValid());
        view->selectionModel()->select(beta, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        QCOMPARE(view->frozenWidth(), 0);
        QApplication::processEvents();
        const QImage before = view->viewport()->grab().toImage();
        const QImage headerBefore = header->viewport()->grab().toImage();

        QScrollBar *bar = view->horizontalScrollBar();
        QVERIFY(bar->maximum() > 300);
        bar->setValue(300);
        QApplication::processEvents();
        QCOMPARE(view->frozenWidth(), name);
        const QImage after = view->viewport()->grab().toImage();
        const QImage headerAfter = header->viewport()->grab().toImage();
        // The last pixel is the line between the frozen and moving parts.
        const QRect strip(0, 0, name - 1, before.height());
        if (before.copy(strip) != after.copy(strip)) {
            before.save(QDir::tempPath() + "/frozen-before.png");
            after.save(QDir::tempPath() + "/frozen-after.png");
        }
        QVERIFY(before.copy(strip) == after.copy(strip));
        QVERIFY(headerBefore.copy(QRect(0, 0, name - 1, headerBefore.height())) ==
                headerAfter.copy(QRect(0, 0, name - 1, headerAfter.height())));
        // And the moving part did move: what's beside it is another column.
        const QRect beside(name + 5, 0, 100, before.height());
        QVERIFY(before.copy(beside) != after.copy(beside));

        // Clicks there are on Name, and the rename editor opens there.
        const QRect rect = view->visualRect(beta);
        QCOMPARE(rect.left(), 0);
        QCOMPARE(view->indexAt(rect.center()), beta);
        QCOMPARE(view->indexAt(QPoint(name + 20, rect.center().y())).column(),
                 header->logicalIndexAt(name + 20));
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, QPoint(10, rect.center().y()));
        QCOMPARE(view->currentIndex().row(), beta.row());
        tab.startRename();
        QLineEdit *editor = nullptr;
        QTRY_VERIFY((editor = view->viewport()->findChild<QLineEdit *>()) && editor->isVisible());
        QVERIFY2(editor->geometry().left() >= 0 && editor->geometry().right() <= name + 5,
                 qPrintable(QString::number(editor->geometry().left())));
        QTest::keyClick(editor, Qt::Key_Escape);

        // Sorting by Name from its frozen heading.
        const Qt::SortOrder order = header->sortIndicatorOrder();
        const int sorted = header->sortIndicatorSection();
        QTest::mouseClick(header->viewport(), Qt::LeftButton, {}, QPoint(20, header->height() / 2));
        QCOMPARE(header->sortIndicatorSection(), int(Column::Name));
        if (sorted == int(Column::Name))
            QVERIFY(header->sortIndicatorOrder() != order);

        // Back at the left edge, nothing is frozen.
        bar->setValue(0);
        QCOMPARE(view->frozenWidth(), 0);
        QCOMPARE(view->visualRect(beta).left(), header->sectionViewportPosition(int(Column::Name)));
    }

    void viewModesShareTheSelection()
    {
        QTemporaryDir dir;
        for (auto name : {"a", "b", "c"})
            write(dir.path() + "/" + name, "x");
        FolderTab tab(dir.path());
        QTRY_COMPARE(tab.itemCount(), 3);
        QCOMPARE(tab.fileView(), static_cast<QAbstractItemView *>(tab.detailsView()));
        tab.fileView()->setCurrentIndex(tab.proxy()->index(1, 0));

        const std::pair<ViewFormat::Mode, QListView::ViewMode> modes[] = {
            {ViewFormat::Mode::LargeIcons, QListView::IconMode}, {ViewFormat::Mode::SmallIcons, QListView::ListMode},
            {ViewFormat::Mode::List, QListView::ListMode},       {ViewFormat::Mode::Thumbnails, QListView::IconMode},
            {ViewFormat::Mode::Tiles, QListView::ListMode}};
        for (const auto &[mode, listMode] : modes) {
            tab.setViewMode(mode);
            QCOMPARE(tab.fileView(), static_cast<QAbstractItemView *>(tab.iconView()));
            QCOMPARE(tab.iconView()->viewMode(), listMode);
            QCOMPARE(tab.fileView()->currentIndex().data().toString(), QString("b"));
        }
        QCOMPARE(tab.iconView()->flow(), QListView::LeftToRight);
        tab.setViewMode(ViewFormat::Mode::List);
        QCOMPARE(tab.iconView()->flow(), QListView::TopToBottom);
        tab.setViewMode(ViewFormat::Mode::Power);
        QCOMPARE(tab.detailsView()->selectionMode(), QAbstractItemView::MultiSelection);
        tab.setViewMode(ViewFormat::Mode::Details);
        QCOMPARE(tab.detailsView()->selectionMode(), QAbstractItemView::ExtendedSelection);
        QCOMPARE(tab.fileView()->currentIndex().data().toString(), QString("b"));

        // Every mode draws without trouble.
        tab.resize(600, 400);
        for (int m = 0; m < int(ViewFormat::Mode::Count); ++m) {
            tab.setViewMode(ViewFormat::Mode(m));
            QVERIFY(!tab.grab().isNull());
        }
    }

    void thumbnailsShowImages()
    {
        QTemporaryDir dir;
        QImage image(400, 200, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(dir.path() + "/red.png"));
        FolderTab tab(dir.path());
        QTRY_COMPARE(tab.itemCount(), 1);
        const QModelIndex index = tab.model()->index(0, 0);
        const QIcon plain = index.data(Qt::DecorationRole).value<QIcon>();
        tab.setViewMode(ViewFormat::Mode::Thumbnails);
        index.data(Qt::DecorationRole); // asks for the thumbnail
        QTRY_VERIFY(index.data(Qt::DecorationRole).value<QIcon>().cacheKey() != plain.cacheKey());
        const QIcon thumbnail = index.data(Qt::DecorationRole).value<QIcon>();
        QCOMPARE(thumbnail.availableSizes().value(0), QSize(128, 128));
        // Fitted inside keeping its shape (128x64), centred on the square.
        const QImage shown = thumbnail.pixmap(128, 128).toImage();
        QCOMPARE(shown.pixelColor(64, 64), QColor(Qt::red));
        QCOMPARE(shown.pixelColor(64, 10).alpha(), 0);
    }

    void tabFormatsAreKeptAndDefaulted()
    {
        QTemporaryDir dir;
        MainWindow w(dir.path());
        FolderTab *tab = w.activeTab();
        tab->setViewMode(ViewFormat::Mode::Tiles);
        tab->sortByHeading(Column::Modified);

        // Saved with the window, copied by duplicating.
        MainWindow back(w.state());
        QCOMPARE(back.activeTab()->format().mode, ViewFormat::Mode::Tiles);
        QCOMPARE(back.activeTab()->format().sortColumn, Column::Modified);
        FolderTab *copy = w.display(0)->duplicateTab(0);
        QCOMPARE(copy->format().mode, ViewFormat::Mode::Tiles);

        // New tabs start from the default format.
        QCOMPARE(w.display(0)->addTab(dir.path())->format().mode, ViewFormat::Mode::Details);
        TabOptions o = w.tabOptions();
        o.defaultFormat = tab->format().toString();
        w.setTabOptions(o);
        QCOMPARE(w.display(0)->addTab(dir.path())->format().mode, ViewFormat::Mode::Tiles);
    }

    // --- Folder formats (v1.6) ------------------------------------------

    void formatsKeepFiltersAndTextSize()
    {
        ViewFormat f;
        f.mode = ViewFormat::Mode::Thumbnails;
        f.textSize = 125;
        // Every sign the text form uses itself.
        f.filter.text = QStringLiteral("a;b=1,c%20:*|\u00e9 \u4e2d.jpg");
        f.filter.mode.partial = false;
        f.filter.mode.anyWord = true;
        f.types = {"type:picture", "ext:jpg", "ext:", "ext:a,b"};
        const ViewFormat back = ViewFormat::fromString(f.toString());
        QCOMPARE(back.toString(), f.toString());
        QVERIFY(back.filter == f.filter);
        QCOMPARE(back.types, f.types);
        QCOMPARE(back.textSize, 125);
        QVERIFY(!back.look().filter.isActive());
        QVERIFY(back.look().types.isEmpty());
        QCOMPARE(back.look().textSize, 125);
        // Plain formats are written as they always were, and nonsense is
        // left out.
        QCOMPARE(ViewFormat().toString(),
                 QString("mode=details;columns=name:320,size:90,type:160,modified:150;sort=name;reverse=0;folders=folders-first"));
        QCOMPARE(ViewFormat::fromString("text=9000").textSize, 200);
        QCOMPARE(ViewFormat::fromString("text=big").textSize, 0);
    }

    void savedFormatsGoWithTheNearestFolder()
    {
        FolderFormats f;
        auto found = [&](const QString &path) {
            const FolderFormats::Entry *e = f.find(path);
            return e ? e->format : QString("none");
        };
        QCOMPARE(found("/a"), QString("none"));
        f.set("/a", true, "tree");
        f.set("/a/b", false, "own");
        f.set("/a/b/c", true, "deep");
        QCOMPARE(found("/"), QString("none"));
        QCOMPARE(found("/a"), QString("tree"));
        QCOMPARE(found("/a/x/y"), QString("tree"));
        QCOMPARE(found("/a/b"), QString("own"));
        QCOMPARE(found("/a/b/x"), QString("tree")); // not the one for b alone
        QCOMPARE(found("/a/b/c/d"), QString("deep"));
        QCOMPARE(found("/ab"), QString("none")); // begins the same, isn't inside
        // A folder's own goes before the one for it and its sub-folders,
        // whichever was saved first.
        f.set("/a", false, "alone");
        QCOMPARE(found("/a"), QString("alone"));
        QCOMPARE(found("/a/x"), QString("tree"));
        f.remove("/a", true);
        f.set("/a", true, "again");
        QCOMPARE(found("/a"), QString("alone"));
        QCOMPARE(found("/a/x"), QString("again"));
        f.set("/", true, "root");
        QCOMPARE(found("/z/z"), QString("root"));
        QCOMPARE(found("/a/x"), QString("again"));

        // Renamed folders take theirs along, in place of any old ones there.
        f.set("/q/b", false, "stale");
        f.follow("/a", "/q");
        QCOMPARE(found("/q"), QString("alone"));
        QCOMPARE(found("/q/b"), QString("own"));
        QCOMPARE(found("/q/b/c/d"), QString("deep"));
        QCOMPARE(found("/a"), QString("root"));

        // Kept in the settings, with favourites; removing them all too.
        QTemporaryDir dir;
        QSettings settings(dir.path() + "/s.ini", QSettings::IniFormat);
        QVERIFY(TabOptions::load(settings).folderFormats == FolderFormats());
        f.setFavourite("Photos", "one");
        f.setFavourite("Photos", "two");
        f.setFavourite("", "three");
        QCOMPARE(f.favouriteNames(), QStringList{"Photos"});
        TabOptions options;
        options.folderFormats = f;
        options.save(settings);
        QVERIFY(TabOptions::load(settings).folderFormats == f);
        options.folderFormats = {};
        options.save(settings);
        QVERIFY(TabOptions::load(settings).folderFormats == FolderFormats());
    }

    void foldersShowTheirSavedFormat()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        for (const char *name : {"/photos/june/raw", "/music", "/docs"})
            QDir().mkpath(base + name);
        for (const char *name : {"/photos/a.jpg", "/photos/b.txt", "/photos/june/c.jpg", "/photos/june/d.txt", "/music/e.txt"})
            write(base + name, "x");
        MainWindow w(base);
        w.show();
        FolderTab *tab = w.activeTab();
        auto mode = [&] { return tab->format().mode; };
        using Mode = ViewFormat::Mode;

        // With nothing saved, a tab's format goes along, as ever.
        tab->setViewMode(Mode::Tiles);
        tab->openPath(base + "/docs");
        QCOMPARE(mode(), Mode::Tiles);
        QVERIFY(!tab->showsFolderFormat());

        // Changed in the folder and saved for it: elsewhere it's as before.
        tab->openPath(base + "/photos");
        tab->setViewMode(Mode::Details);
        tab->sortBy(Column::Size, true);
        tab->setGrouping(true, Column::Type);
        tab->setOwnTextSize(150);
        const QString saved = tab->format().toString();
        chooseFormat(w, "Save for This Folder and Its Sub-folders");
        QVERIFY(tab->showsFolderFormat());
        QCOMPARE(tab->format().toString(), saved); // nothing moved
        tab->openPath(base + "/music");
        QCOMPARE(mode(), Mode::Tiles);
        QCOMPARE(tab->ownTextSize(), 0);
        QVERIFY(!tab->format().grouped);
        tab->openPath(base + "/photos/june");
        QCOMPARE(mode(), Mode::Details);
        QCOMPARE(tab->format().sortColumn, Column::Size);
        QVERIFY(tab->format().reverse && tab->format().grouped);
        QCOMPARE(tab->detailsView()->font().pointSizeF(), QApplication::font().pointSizeF() * 1.5);

        // Changes last while looking round in there, and no longer.
        tab->setViewMode(Mode::List);
        tab->openPath(base + "/photos/june/raw");
        QCOMPARE(mode(), Mode::List);
        chooseFormat(w, "Go Back to This Folder's Format");
        QCOMPARE(mode(), Mode::Details);
        tab->setViewMode(Mode::List);
        tab->goBack(2);
        QCOMPARE(tab->currentPath(), base + "/music");
        QCOMPARE(mode(), Mode::Tiles);
        tab->openPath(base + "/photos");
        QCOMPARE(mode(), Mode::Details);

        // One of june's own, over the one it was getting.
        tab->openPath(base + "/photos/june");
        tab->setViewMode(Mode::SmallIcons);
        chooseFormat(w, "Save for This Folder");
        tab->openPath(base + "/photos/june/raw");
        QCOMPARE(mode(), Mode::Details);
        tab->openPath(base + "/photos/june");
        QCOMPARE(mode(), Mode::SmallIcons);
        // Other tabs, new or already there, show it too.
        FolderTab *other = w.display(0)->addTab(base + "/photos/june");
        QCOMPARE(other->format().mode, Mode::SmallIcons);
        other->openPath(base);
        QCOMPARE(other->format().mode, Mode::Details); // the default
        other->openPath(base + "/photos/june");
        chooseFormat(w, "Forget This Folder's Format");
        for (FolderTab *t : {tab, other}) {
            QCOMPARE(t->format().mode, Mode::Details);
            QCOMPARE(t->format().sortColumn, Column::Size);
        }
        chooseFormat(w, "Forget the Format of “photos” and Its Sub-folders");
        QCOMPARE(mode(), Mode::Tiles);
        QVERIFY(!tab->showsFolderFormat());
        QVERIFY(w.tabOptions().folderFormats == FolderFormats());

        // Saved as it was when the tab arrived: the default elsewhere.
        tab->openPath(base + "/docs");
        w.display(0)->setCurrentIndex(0);
        chooseFormat(w, "Save for This Folder");
        QCOMPARE(mode(), Mode::Tiles);
        tab->openPath(base);
        QCOMPARE(mode(), Mode::Details);

        // Renaming a folder keeps its format.
        QVERIFY(QDir().rename(base + "/docs", base + "/papers"));
        w.followRename(base + "/docs", base + "/papers");
        tab->openPath(base + "/papers");
        QCOMPARE(mode(), Mode::Tiles);
    }

    void savedFormatsBringTheirFilters()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        for (const char *name : {"/photos/june", "/music"})
            QDir().mkpath(base + name);
        for (const char *name : {"/photos/a.jpg", "/photos/b.txt", "/photos/june/c.jpg", "/photos/june/d.txt",
                                 "/music/e.txt", "/music/f.jpg"})
            write(base + name, "x");
        for (bool clears : {true, false}) {
            MainWindow w(base);
            TabOptions options = w.tabOptions();
            options.filterClearOnNavigate = clears;
            w.setTabOptions(options);
            w.show();
            FolderTab *tab = w.activeTab();
            tab->openPath(base + "/photos");
            QTRY_COMPARE(tab->itemCount(), 3);
            tab->openFilterBar();
            QTest::keyClicks(tab->filterBar()->editor(), "*.jpg");
            QCOMPARE(tab->itemCount(), 1);
            chooseFormat(w, "Save for This Folder and Its Sub-folders");
            QCOMPARE(tab->itemCount(), 1);
            tab->openPath(base + "/photos/june");
            QTRY_COMPARE(tab->itemCount(), 1);
            QVERIFY(tab->filterBar()->isVisible());
            QCOMPARE(tab->filterBar()->editor()->text(), QString("*.jpg"));
            QVERIFY(tab->selectedPaths().isEmpty()); // a filter typed selects; this doesn't
            // It goes with the folder, whatever typed ones do.
            tab->openPath(base + "/music");
            QTRY_COMPARE(tab->itemCount(), 2);
            QVERIFY(tab->filterBar()->isHidden());
            // The default never has one, and neither do windows kept.
            tab->openPath(base + "/photos");
            QTRY_COMPARE(tab->itemCount(), 1);
            chooseFormat(w, "Make This Format the Default");
            QVERIFY(!w.tabOptions().defaultFormat.contains("filter"));
            QVERIFY(!w.state().sides[0].tabs.first().format.contains("filter"));
            // Forgotten, all shows again.
            chooseFormat(w, "Forget the Format of “photos” and Its Sub-folders");
            QTRY_COMPARE(tab->itemCount(), 3);
            QVERIFY(tab->filterBar()->isHidden());
            // The kinds of file shown, the same way.
            tab->setTypeFilter({"ext:txt"});
            chooseFormat(w, "Save for This Folder");
            tab->openPath(base + "/music");
            QTRY_COMPARE(tab->itemCount(), 2);
            tab->openPath(base + "/photos");
            QTRY_COMPARE(tab->itemCount(), 2); // june and b.txt
            QCOMPARE(tab->typeFilter(), QStringList{"ext:txt"});
        }
    }

    void lockedFormatsStayPut()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        for (const char *name : {"/photos", "/music"})
            QDir().mkpath(base + name);
        MainWindow w(base);
        w.show();
        using Mode = ViewFormat::Mode;
        TabOptions options = w.tabOptions();
        ViewFormat thumbs;
        thumbs.mode = Mode::Thumbnails;
        options.folderFormats.set(base + "/photos", false, thumbs.toString());
        w.setTabOptions(options);
        FolderTab *tab = w.activeTab();
        tab->setViewMode(Mode::List);
        chooseFormat(w, "Keep This Format in This Tab");
        QVERIFY(tab->statusText().contains("Format locked") || tab->itemCount() < 0);
        tab->openPath(base + "/photos");
        QCOMPARE(tab->format().mode, Mode::List);
        // Another change of settings doesn't let it through.
        options = w.tabOptions();
        options.textSize = 110;
        w.setTabOptions(options);
        QCOMPARE(tab->format().mode, Mode::List);
        // The saved one can still be asked for, and then that's kept.
        chooseFormat(w, "Go Back to This Folder's Format");
        tab->openPath(base + "/music");
        QCOMPARE(tab->format().mode, Mode::Thumbnails);
        tab->setViewMode(Mode::List);
        tab->openPath(base + "/photos");
        // A copy of the tab, and the window opened again, are locked too.
        QVERIFY(w.display(0)->duplicateTab(0)->hasFormatLock());
        QSettings settings(dir.path() + "/s.ini", QSettings::IniFormat);
        w.state().save(settings, "w");
        MainWindow back(ListerState::load(settings, "w"));
        QVERIFY(back.display(0)->tab(0)->hasFormatLock());
        QCOMPARE(back.display(0)->tab(0)->format().mode, Mode::List);
        // Unlocked, the folder's shows; and what the tab had comes back.
        tab->setFormatLocked(false);
        QCOMPARE(tab->format().mode, Mode::Thumbnails);
        tab->openPath(base + "/music");
        QCOMPARE(tab->format().mode, Mode::List);

        // The whole side: every tab, and new ones; not the other side's.
        w.display(0)->setCurrentIndex(0);
        chooseFormat(w, "Keep Formats on This Side");
        tab->openPath(base + "/photos");
        QCOMPARE(tab->format().mode, Mode::List);
        QCOMPARE(w.display(0)->addTab(base + "/photos")->format().mode, Mode::Details);
        QCOMPARE(w.display(1)->addTab(base + "/photos")->format().mode, Mode::Thumbnails);
        w.state().save(settings, "side");
        MainWindow again(ListerState::load(settings, "side"));
        QVERIFY(again.display(0)->isFormatLocked());
        QVERIFY(!again.display(1)->isFormatLocked());
        // Off, with one tab's own lock still on.
        tab->setFormatLocked(true);
        w.display(0)->setFormatLocked(false);
        QCOMPARE(tab->format().mode, Mode::List);
        QCOMPARE(w.display(0)->tab(w.display(0)->tabCount() - 1)->format().mode, Mode::Thumbnails);
    }

    void folderFormatsSurviveARestart()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        for (const char *name : {"/photos", "/music"})
            QDir().mkpath(base + name);
        QSettings settings(dir.path() + "/s.ini", QSettings::IniFormat);
        using Mode = ViewFormat::Mode;
        {
            MainWindow w(base + "/music", &settings);
            FolderTab *tab = w.activeTab();
            tab->setViewMode(Mode::Tiles);
            tab->openPath(base + "/photos");
            tab->setViewMode(Mode::Thumbnails);
            chooseFormat(w, "Save for This Folder");
            tab->setThumbnailSize(256); // changed since, not saved
            w.state().save(settings, "w");
        }
        {
            MainWindow w(ListerState::load(settings, "w"), &settings);
            FolderTab *tab = w.activeTab();
            QVERIFY(tab->showsFolderFormat());
            QCOMPARE(tab->thumbnailSize(), 256);
            FolderTab *copy = w.display(0)->duplicateTab(0);
            tab->openPath(base + "/music");
            QCOMPARE(tab->format().mode, Mode::Tiles);
            copy->openPath(base + "/music");
            QCOMPARE(copy->format().mode, Mode::Tiles);
            tab->openPath(base + "/photos");
            QCOMPARE(tab->thumbnailSize(), 128);
            // Forgotten while the window was closed.
            w.state().save(settings, "w");
            TabOptions options = w.tabOptions();
            options.folderFormats = {};
            w.setTabOptions(options);
        }
        MainWindow w(ListerState::load(settings, "w"), &settings);
        QCOMPARE(w.display(0)->tab(0)->format().mode, Mode::Tiles);
        QVERIFY(!w.display(0)->tab(0)->showsFolderFormat());
    }

    void savedFlatViewReadsTheFolderOnce()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        QDir().mkpath(base + "/tree/in");
        QDir().mkpath(base + "/plain");
        write(base + "/tree/in/a.txt", "x");
        write(base + "/plain/b.txt", "x");
        MainWindow w(base + "/plain");
        ViewFormat flat;
        flat.flat = ViewFormat::Flat::FilesOnly;
        TabOptions options = w.tabOptions();
        options.folderFormats.set(base + "/tree", false, flat.toString());
        w.setTabOptions(options);
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 1);
        QSignalSpy resets(tab->model(), &QAbstractItemModel::modelReset);
        QSignalSpy loads(tab, &FolderTab::folderLoaded);
        tab->openPath(base + "/tree");
        QCOMPARE(resets.count(), 1);
        QTRY_COMPARE(loads.count(), 1);
        QCOMPARE(tab->model()->rowOf("in/a.txt"), 0);
        QVERIFY(!tab->detailsView()->isColumnHidden(int(Column::Location)));
        tab->openPath(base + "/plain");
        QTRY_COMPARE(loads.count(), 2);
        QCOMPARE(tab->flat(), ViewFormat::Flat::Off);
        QVERIFY(tab->detailsView()->isColumnHidden(int(Column::Location)));
        QVERIFY(tab->model()->rowOf("b.txt") >= 0);
    }

    void textSizeOfATabsOwn()
    {
        QTemporaryDir dir;
        MainWindow w(dir.path());
        w.show();
        FolderTab *tab = w.activeTab();
        FolderTab *other = w.display(0)->addTab(dir.path());
        w.display(0)->setCurrentIndex(0);
        const qreal normal = QApplication::font().pointSizeF();
        const int nameWidth = tab->format().columns.first().width;
        tab->setOwnTextSize(125);
        QCOMPARE(tab->detailsView()->font().pointSizeF(), normal * 1.25);
        QCOMPARE(other->detailsView()->font().pointSizeF(), normal);
        QVERIFY(tab->format().columns.first().width > nameWidth);
        // Bigger, Smaller and Normal act on it, and on every list otherwise.
        auto press = [&](int key) { QTest::keyClick(tab->fileView(), Qt::Key(key), Qt::ControlModifier); };
        QVERIFY(QTest::qWaitForWindowActive(&w));
        tab->setFocus();
        press(Qt::Key_Equal);
        QCOMPARE(tab->ownTextSize(), 150);
        QCOMPARE(w.tabOptions().textSize, 100);
        press(Qt::Key_Minus);
        QCOMPARE(tab->ownTextSize(), 125);
        press(Qt::Key_0);
        QCOMPARE(tab->ownTextSize(), 0);
        QCOMPARE(tab->detailsView()->font().pointSizeF(), normal);
        press(Qt::Key_Equal);
        QCOMPARE(w.tabOptions().textSize, 110);
        QCOMPARE(other->detailsView()->font().pointSizeF(), normal * 1.1);
        press(Qt::Key_0);
        QCOMPARE(w.tabOptions().textSize, 100);
    }

    void favouriteFormats()
    {
        QTemporaryDir dir;
        MainWindow w(dir.path());
        w.show();
        FolderTab *tab = w.activeTab();
        tab->setViewMode(ViewFormat::Mode::Tiles);
        QTimer::singleShot(0, &w, [] {
            auto *d = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
            QVERIFY(d);
            d->setTextValue("Big & bold");
            d->accept();
        });
        chooseFormat(w, "Add This Format…");
        QCOMPARE(w.tabOptions().folderFormats.favouriteNames(), QStringList{"Big & bold"});
        tab->setViewMode(ViewFormat::Mode::List);
        chooseFormat(w, "Big && bold");
        QCOMPARE(tab->format().mode, ViewFormat::Mode::Tiles);

        // The list of what's saved: renaming a favourite, and deleting.
        FolderFormats formats = w.tabOptions().folderFormats;
        formats.setFavourite("Second", ViewFormat().toString());
        formats.set("/somewhere", true, ViewFormat().toString());
        FolderFormatsDialog dialog(formats);
        auto *list = dialog.findChild<QTreeWidget *>("savedFormats");
        QCOMPARE(list->topLevelItemCount(), 3);
        QCOMPARE(list->topLevelItem(1)->text(2), QString("Tiles, by Name"));
        auto button = [&](const QString &text) {
            for (QPushButton *b : dialog.findChildren<QPushButton *>())
                if (b->text() == text)
                    return b;
            return static_cast<QPushButton *>(nullptr);
        };
        list->setCurrentItem(list->topLevelItem(0));
        QVERIFY(!button("&Rename")->isEnabled()); // a folder's
        list->setCurrentItem(list->topLevelItem(1));
        QVERIFY(button("&Rename")->isEnabled());
        list->topLevelItem(1)->setText(0, "Second"); // taken
        QCOMPARE(list->topLevelItem(1)->text(0), QString("Big & bold"));
        list->topLevelItem(1)->setText(0, " Cards ");
        QCOMPARE(dialog.formats().favouriteNames(), (QStringList{"Cards", "Second"}));
        list->setCurrentItem(list->topLevelItem(0));
        button("&Delete")->click();
        QVERIFY(dialog.formats().folders.isEmpty());
        button("&Delete")->click(); // and on to the next
        QCOMPARE(dialog.formats().favouriteNames(), QStringList{"Second"});
    }

    void patternsFitFolders()
    {
        auto fits = [](const QString &path, const QString &pattern, bool regex = false) {
            return FolderFormats::fits(path, pattern, regex);
        };
        QVERIFY(fits("/home/x/Photos", "*/Photos*"));
        QVERIFY(fits("/home/x/photos 2024/june/raw", "*/Photos*")); // any case, and what's inside
        QVERIFY(!fits("/home/x/My Photos", "*/Photos*"));
        // Without a slash, the folder's name alone.
        QVERIFY(fits("/home/x/Photos", "photos"));
        QVERIFY(fits("/home/x/DCIM", "Photos; dcim"));
        QVERIFY(!fits("/home/x/Photos/june", "Photos"));
        QVERIFY(fits("/a/b/", "*/b/") == false); // paths never end in one
        QVERIFY(fits("/a/b", "*/b/"));           // but a pattern may
        QVERIFY(fits("/media/stick/a/b", "/media/*/b"));
        QVERIFY(fits("/a/s1/b", "/a/s?/b"));
        QVERIFY(fits("/a/s1", "/a/s[12]"));
        QVERIFY(!fits("/a/s3", "/a/s[12]"));
        QVERIFY(fits(QDir::homePath() + "/Pictures/x", "~/Pictures/*"));
        QVERIFY(!fits("/elsewhere/Pictures/x", "~/Pictures/*"));
        QVERIFY(fits(QDir::homePath(), "~"));
        QVERIFY(!fits(QDir::homePath() + "/x", "~"));
        // A regular expression is for the whole path.
        QVERIFY(fits("/data/2024", "/data/\\d{4}", true));
        QVERIFY(!fits("/data/2024/x", "/data/\\d{4}", true));
        QVERIFY(!fits("/data/(", "/data/(", true)); // broken: fits nothing
        QVERIFY(!FolderFormats::patternError("/data/(", true).isEmpty());
        QVERIFY(!FolderFormats::patternError(" ", false).isEmpty());
        QCOMPARE(FormatPatternDialog::suggestion("/a/b[1];c"), QString("*/b?1??c*"));
        QVERIFY(fits("/a/b[1];c", FormatPatternDialog::suggestion("/a/b[1];c")));
        QVERIFY(FormatPatternDialog::suggestion("/").isEmpty());

        // What was remembered, its own, the first pattern, the folder above.
        FolderFormats f;
        auto found = [&](const QString &path) {
            const FolderFormats::Entry *e = f.find(path);
            return e ? e->format : QString("none");
        };
        f.set("/p", true, "above");
        f.setPattern("*/x*", false, "second");
        f.setPattern("*/xy", false, "first");
        f.setPattern("(", true, "broken");
        QCOMPARE(f.patterns.size(), 2);
        QCOMPARE(found("/p/a"), QString("above"));
        QCOMPARE(found("/p/xy"), QString("first"));
        QCOMPARE(found("/p/xz"), QString("second"));
        f.set("/p/xy", true, "own");
        QCOMPARE(found("/p/xy"), QString("own"));
        QCOMPARE(found("/p/xy/xz"), QString("second"));
        f.rememberFor("/p/xy", "seen");
        QCOMPARE(found("/p/xy"), QString("own")); // not turned on
        f.remember = true;
        QCOMPARE(found("/p/xy"), QString("seen"));
        QCOMPARE(f.findSaved("/p/xy")->format, QString("own"));
        // Renamed, those come too, and a pattern stays as it is.
        f.follow("/p", "/q");
        QCOMPARE(found("/q/xy"), QString("seen"));
        QCOMPARE(found("/p/xy"), QString("first"));

        // Kept, and the oldest dropped when there are too many.
        f.rememberFor("/odd;\nname, \"x\"", "mode=tiles;filter=a%3Bb");
        QTemporaryDir dir;
        QSettings settings(dir.path() + "/s.ini", QSettings::IniFormat);
        TabOptions options;
        options.folderFormats = f;
        options.save(settings);
        settings.sync();
        {
            QSettings again(dir.path() + "/s.ini", QSettings::IniFormat);
            QVERIFY(TabOptions::load(again).folderFormats == f);
        }
        options.folderFormats = {};
        options.save(settings);
        QVERIFY(TabOptions::load(settings).folderFormats == FolderFormats());
        for (int i = 0; i < FolderFormats::kMaxRemembered; ++i)
            f.rememberFor("/n/" + QString::number(i), "x");
        QCOMPARE(f.remembered.size(), FolderFormats::kMaxRemembered);
        QCOMPARE(found("/q/xy"), QString("own"));
        QCOMPARE(found("/n/0"), QString("x"));
    }

    void matchingFoldersShareAFormat()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        for (const char *name : {"/trip/Photos", "/work/Photos old", "/music"})
            QDir().mkpath(base + name);
        MainWindow w(base + "/music");
        w.show();
        FolderTab *tab = w.activeTab();
        auto mode = [&] { return tab->format().mode; };
        using Mode = ViewFormat::Mode;
        tab->openPath(base + "/trip/Photos");
        tab->setViewMode(Mode::Thumbnails);
        QString note, suggested;
        QTimer::singleShot(0, &w, [&] {
            auto *d = qobject_cast<FormatPatternDialog *>(QApplication::activeModalWidget());
            QVERIFY(d);
            auto *edit = d->findChild<QLineEdit *>();
            auto *ok = d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
            suggested = d->pattern();
            edit->setText("*/nothing");
            for (QLabel *label : d->findChildren<QLabel *>())
                if (label->text().contains("doesn't match."))
                    note = label->text();
            d->findChild<QCheckBox *>()->setChecked(true); // "*/…" isn't one
            QVERIFY(!ok->isEnabled());
            d->findChild<QCheckBox *>()->setChecked(false);
            edit->setText(suggested);
            QVERIFY(ok->isEnabled());
            d->accept();
        });
        chooseFormat(w, "Save for Matching Folders…");
        QCOMPARE(suggested, QString("*/Photos*"));
        QVERIFY(!note.isEmpty());
        QVERIFY(tab->showsFolderFormat());
        tab->openPath(base + "/music");
        QCOMPARE(mode(), Mode::Details);
        tab->openPath(base + "/work/Photos old");
        QCOMPARE(mode(), Mode::Thumbnails);
        chooseFormat(w, "Forget the Format of Folders Matching “*/Photos*”");
        QCOMPARE(mode(), Mode::Details);
        QVERIFY(w.tabOptions().folderFormats == FolderFormats());
    }

    void changesAreRememberedForEachFolder()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        for (const char *name : {"/photos", "/music", "/docs"})
            QDir().mkpath(base + name);
        write(base + "/photos/a.jpg", "x");
        write(base + "/photos/b.txt", "x");
        QSettings settings(dir.path() + "/s.ini", QSettings::IniFormat);
        using Mode = ViewFormat::Mode;
        auto remembered = [](const MainWindow &w) { return w.tabOptions().folderFormats.remembered.size(); };
        {
            MainWindow w(base + "/docs", &settings);
            w.resize(900, 600);
            w.show();
            FolderTab *tab = w.activeTab();
            auto mode = [&] { return tab->format().mode; };
            // Off, as it starts: the format goes along.
            tab->setViewMode(Mode::Tiles);
            tab->openPath(base + "/music");
            QCOMPARE(mode(), Mode::Tiles);
            QCOMPARE(remembered(w), 0);
            chooseFormat(w, "Remember Changes for Each Folder");
            QCOMPARE(remembered(w), 0); // what was changed before isn't

            // Each folder keeps its own, and others show what the tab had.
            tab->setViewMode(Mode::List);
            tab->openPath(base + "/photos");
            QCOMPARE(remembered(w), 1);
            QCOMPARE(mode(), Mode::Tiles);
            tab->setViewMode(Mode::Details);
            tab->sortBy(Column::Size, true);
            // By itself after a moment, as one.
            QTRY_COMPARE(remembered(w), 2);
            FolderTab *other = w.display(0)->addTab(base + "/photos");
            QCOMPARE(other->format().sortColumn, Column::Size);
            tab->openPath(base + "/music");
            QCOMPARE(mode(), Mode::List);
            tab->openPath(base + "/docs");
            QCOMPARE(mode(), Mode::Tiles);

            // A second tab in the folder stays as it is until it's back.
            tab->openPath(base + "/photos");
            tab->setViewMode(Mode::Power);
            tab->rememberFormat();
            QCOMPARE(other->format().mode, Mode::Details);
            other->openPath(base + "/docs");
            QCOMPARE(other->format().mode, Mode::Details); // a new tab's own
            QCOMPARE(other->format().sortColumn, Column::Name);
            other->openPath(base + "/photos");
            QCOMPARE(other->format().mode, Mode::Power);

            // Things that aren't changes made here: the window's and the
            // text's size, going around, a filter.
            const FolderFormats before = w.tabOptions().folderFormats;
            w.resize(700, 500);
            QCoreApplication::processEvents();
            TabOptions options = w.tabOptions();
            options.textSize = 150;
            w.setTabOptions(options);
            tab->setTypeFilter({"image"});
            for (const char *name : {"/docs", "/music", "/photos", "/docs"})
                tab->openPath(base + name);
            for (FolderTab *t : {tab, other})
                t->rememberFormat();
            QVERIFY(w.tabOptions().folderFormats == before);
            options.textSize = 100;
            w.setTabOptions(options);

            // Nor those in a locked tab.
            w.display(0)->setCurrentIndex(0);
            tab->openPath(base + "/docs");
            tab->setFormatLocked(true);
            tab->setViewMode(Mode::SmallIcons);
            tab->openPath(base + "/music");
            QCOMPARE(mode(), Mode::SmallIcons);
            tab->setFormatLocked(false);
            QCOMPARE(mode(), Mode::List);
            QVERIFY(w.tabOptions().folderFormats == before);

            // Forgotten, the tab's own comes back.
            chooseFormat(w, "Forget This Folder's Format");
            QCOMPARE(remembered(w), 1);
            QCOMPARE(mode(), Mode::SmallIcons);
            // Closed right after a change: not lost.
            tab->setViewMode(Mode::LargeIcons);
            w.close();
        }
        MainWindow w(base + "/docs", &settings);
        FolderTab *tab = w.activeTab();
        QCOMPARE(remembered(w), 2);
        tab->openPath(base + "/music");
        QCOMPARE(tab->format().mode, Mode::LargeIcons);
        // Turned off, they aren't used, but kept for when it's on again.
        // The tab's own is the last window's.
        chooseFormat(w, "Remember Changes for Each Folder");
        QCOMPARE(tab->format().mode, Mode::SmallIcons);
        QCOMPARE(remembered(w), 2);
        tab->openPath(base + "/photos");
        QCOMPARE(tab->format().mode, Mode::SmallIcons);
        chooseFormat(w, "Remember Changes for Each Folder");
        tab->openPath(base + "/music");
        QCOMPARE(tab->format().mode, Mode::LargeIcons);
    }

    void rememberedChangesGoOverSavedFormats()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        for (const char *name : {"/photos/june", "/music"})
            QDir().mkpath(base + name);
        write(base + "/photos/a.jpg", "x");
        write(base + "/photos/b.txt", "x");
        MainWindow w(base + "/music");
        w.show();
        FolderTab *tab = w.activeTab();
        auto mode = [&] { return tab->format().mode; };
        using Mode = ViewFormat::Mode;
        TabOptions options = w.tabOptions();
        ViewFormat saved;
        saved.mode = Mode::Thumbnails;
        saved.types = {"image"};
        options.folderFormats.set(base + "/photos", true, saved.toString());
        options.folderFormats.remember = true;
        w.setTabOptions(options);

        // Only where the change was made; the saved filter stays with it.
        tab->openPath(base + "/photos");
        tab->setViewMode(Mode::Tiles);
        tab->openPath(base + "/photos/june");
        QCOMPARE(mode(), Mode::Thumbnails);
        tab->openPath(base + "/music");
        QCOMPARE(mode(), Mode::Details);
        tab->openPath(base + "/photos");
        QCOMPARE(mode(), Mode::Tiles);
        QCOMPARE(tab->typeFilter(), QStringList{"image"});
        // Changed back by hand, there's nothing to remember.
        tab->setViewMode(Mode::Thumbnails);
        tab->rememberFormat();
        QVERIFY(w.tabOptions().folderFormats.remembered.isEmpty());
        // Back to the saved one from the menu.
        tab->setViewMode(Mode::List);
        chooseFormat(w, "Go Back to This Folder's Format");
        QCOMPARE(mode(), Mode::Thumbnails);
        QVERIFY(w.tabOptions().folderFormats.remembered.isEmpty());
        tab->rememberFormat();
        QVERIFY(w.tabOptions().folderFormats.remembered.isEmpty());
        // Saving takes the place of what was remembered.
        tab->setViewMode(Mode::SmallIcons);
        tab->rememberFormat();
        QCOMPARE(w.tabOptions().folderFormats.remembered.size(), 1);
        chooseFormat(w, "Save for This Folder and Its Sub-folders");
        QVERIFY(w.tabOptions().folderFormats.remembered.isEmpty());
        tab->openPath(base + "/photos/june");
        QCOMPARE(mode(), Mode::SmallIcons);
        tab->openPath(base + "/music");
        QCOMPARE(mode(), Mode::Details);
    }

    void savedFormatsListHasEveryKind()
    {
        const QString tiles = [] {
            ViewFormat f;
            f.mode = ViewFormat::Mode::Tiles;
            return f.toString();
        }();
        FolderFormats formats;
        formats.set("/one", false, tiles);
        formats.setPattern("*/b", false, tiles);
        formats.setPattern("*/a", false, tiles);
        formats.setFavourite("Fav", tiles);
        formats.rememberFor("/seen/1", tiles);
        formats.rememberFor("/seen/2", tiles);
        formats.remember = true;
        FolderFormatsDialog dialog(formats);
        auto *list = dialog.findChild<QTreeWidget *>("savedFormats");
        auto rows = [&] {
            QStringList names;
            for (int i = 0; i < list->topLevelItemCount(); ++i)
                names << list->topLevelItem(i)->text(0);
            return names;
        };
        auto button = [&](const QString &text) {
            for (QPushButton *b : dialog.findChildren<QPushButton *>())
                if (b->text() == text)
                    return b;
            return static_cast<QPushButton *>(nullptr);
        };
        QCOMPARE(rows(), (QStringList{"/one", "*/a", "*/b", "Fav", "/seen/2", "/seen/1"}));
        list->setCurrentItem(list->topLevelItem(1));
        QVERIFY(!button("Move &Up")->isEnabled());
        button("Move Do&wn")->click();
        QCOMPARE(rows().mid(1, 2), (QStringList{"*/b", "*/a"}));
        QVERIFY(!button("Move Do&wn")->isEnabled()); // still on */a
        QTimer::singleShot(0, &dialog, [] {
            auto *d = qobject_cast<FormatPatternDialog *>(QApplication::activeModalWidget());
            QVERIFY(d);
            d->findChild<QLineEdit *>()->setText(".*/a\\d");
            d->findChild<QCheckBox *>()->setChecked(true);
            d->accept();
        });
        button("&Edit…")->click();
        QCOMPARE(dialog.formats().patterns.last().path, QString(".*/a\\d"));
        QVERIFY(dialog.formats().patterns.last().regex);
        list->setCurrentItem(list->topLevelItem(5));
        button("&Delete")->click();
        QCOMPARE(dialog.formats().remembered.size(), 1);
        QCOMPARE(dialog.formats().remembered.first().path, QString("/seen/2"));
        button("&Clear Remembered")->click();
        QCOMPARE(rows(), (QStringList{"/one", "*/b", ".*/a\\d", "Fav"}));
        QVERIFY(!button("&Clear Remembered")->isEnabled());
    }

    void foldersOfOneKindShareAFormat()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        const auto make = [&](const QString &folder, const QStringList &names) {
            QDir().mkpath(base + folder);
            for (const QString &name : names)
                write(base + folder + '/' + name, "x");
        };
        make("/june", {"1.jpg", "2.png", "3.jpg", "notes.txt", ".a.txt", ".b.txt", ".c.txt"});
        make("/june/in/side", {"a.txt", "b.txt"});
        make("/july", {"1.jpg", "2.jpg"});
        make("/mixed", {"1.jpg", "2.jpg", "a.txt", "b.txt"});
        make("/songs", {"1.mp3", "2.ogg", "cover.jpg"});
        make("/empty", {});
        using Mode = ViewFormat::Mode;
        QSettings settings(dir.path() + "/s.ini", QSettings::IniFormat);
        const auto go = [](FolderTab *tab, const QString &path) {
            QSignalSpy loads(tab, &FolderTab::folderLoaded);
            tab->openPath(path);
            QTRY_VERIFY(loads.count() > 0);
        };
        {
            MainWindow w(base + "/mixed", &settings);
            w.show();
            FolderTab *tab = w.activeTab();
            QTRY_COMPARE(tab->itemCount(), 4);
            auto mode = [&] { return tab->format().mode; };
            tab->setViewMode(Mode::Tiles); // the tab's own
            go(tab, base + "/june");
            QCOMPARE(tab->content().files, 4); // no hidden ones, no folders
            tab->setViewMode(Mode::Thumbnails);
            QStringList notes;
            QTimer::singleShot(0, &w, [&] {
                auto *d = qobject_cast<FormatContentDialog *>(QApplication::activeModalWidget());
                QVERIFY(d);
                QCOMPARE(d->kind(), QString("picture")); // what there's most of
                QCOMPARE(d->percent(), 75);
                const QList<QSpinBox *> spins = d->findChildren<QSpinBox *>();
                QSpinBox *percent = spins.at(0)->maximum() == 100 ? spins.at(0) : spins.at(1);
                for (int value : {76, 75}) {
                    percent->setValue(value);
                    for (QLabel *label : d->findChildren<QLabel *>())
                        if (label->text().contains("3 of 4"))
                            notes << label->text();
                }
                d->accept();
            });
            chooseFormat(w, "Save for Folders of One Kind of File…");
            QCOMPARE(notes.size(), 2);
            QVERIFY(notes.at(0).contains("doesn't match"));
            QVERIFY(!notes.at(1).contains("doesn't match"));
            QVERIFY(tab->showsFolderFormat());
            QCOMPARE(mode(), Mode::Thumbnails);
            go(tab, base + "/mixed"); // half isn't enough
            QCOMPARE(mode(), Mode::Tiles);
            QVERIFY(!tab->showsFolderFormat());
            go(tab, base + "/empty");
            QCOMPARE(mode(), Mode::Tiles);
            // Already so when the list first shows: no look at the other.
            QList<Mode> seen;
            connect(tab, &FolderTab::folderLoaded, &w, [&] { seen << mode(); });
            go(tab, base + "/july");
            QCOMPARE(seen, QList<Mode>{Mode::Thumbnails});
            // And from one to the next it doesn't change in between.
            QList<Mode> between;
            connect(tab, &FolderTab::formatChanged, &w, [&] { between << mode(); });
            go(tab, base + "/june");
            QVERIFY(!between.contains(Mode::Tiles));
            QCOMPARE(mode(), Mode::Thumbnails);
            go(tab, base + "/songs");
            QCOMPARE(mode(), Mode::Tiles);

            // Files coming and going don't change it while it's shown.
            go(tab, base + "/july");
            for (int i = 0; i < 5; ++i)
                write(base + "/july/" + QString::number(i) + ".txt", "x");
            QTRY_COMPARE(tab->itemCount(), 7);
            QCOMPARE(mode(), Mode::Thumbnails);
            for (int i = 0; i < 5; ++i)
                QFile::remove(base + "/july/" + QString::number(i) + ".txt");
            QTRY_COMPARE(tab->itemCount(), 2);

            // One by the path goes first, and the fewest files count.
            TabOptions options = w.tabOptions();
            ViewFormat list;
            list.mode = Mode::List;
            options.folderFormats.set(base, true, list.toString());
            w.setTabOptions(options);
            QCOMPARE(mode(), Mode::List);
            options.folderFormats.remove(base, true);
            options.folderFormats.contents.first().atLeast = 3;
            w.setTabOptions(options);
            QCOMPARE(mode(), Mode::Tiles);
            options.folderFormats.contents.first().atLeast = 2;
            w.setTabOptions(options);
            QCOMPARE(mode(), Mode::Thumbnails);

            // A locked tab isn't changed, until it's unlocked.
            go(tab, base + "/mixed");
            tab->setFormatLocked(true);
            go(tab, base + "/june");
            QCOMPARE(mode(), Mode::Tiles);
            tab->setFormatLocked(false);
            QCOMPARE(mode(), Mode::Thumbnails);
            tab->setThumbnailSize(256); // a change that isn't saved
            w.state().save(settings, "w");
        }
        MainWindow w(ListerState::load(settings, "w"), &settings);
        w.show();
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->thumbnailSize(), 256);
        QVERIFY(tab->showsFolderFormat());
        go(tab, base + "/mixed");
        QCOMPARE(tab->format().mode, Mode::Tiles);
        QCOMPARE(tab->thumbnailSize(), 128);
        go(tab, base + "/june");
        // Remembering goes over it for the one folder.
        chooseFormat(w, "Remember Changes for Each Folder");
        tab->setViewMode(Mode::SmallIcons);
        go(tab, base + "/july");
        QCOMPARE(tab->format().mode, Mode::Thumbnails);
        go(tab, base + "/june");
        QCOMPARE(tab->format().mode, Mode::SmallIcons);
        chooseFormat(w, "Go Back to This Folder's Format");
        QCOMPARE(tab->format().mode, Mode::Thumbnails);
        chooseFormat(w, "Forget the Format for Folders of Pictures");
        QCOMPARE(tab->format().mode, Mode::Tiles);
        QVERIFY(w.tabOptions().folderFormats.contents.isEmpty());
    }

    void contentFormatsWithFlatViewAndFilters()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        for (const char *name : {"/a/in", "/b", "/plain"})
            QDir().mkpath(base + name);
        for (const char *name : {"/a/1.jpg", "/a/2.jpg", "/a/3.jpg", "/a/n.txt", "/a/in/x.jpg", "/b/1.jpg", "/b/2.jpg",
                                 "/b/3.jpg", "/b/n.txt", "/plain/n.txt"})
            write(base + name, "x");
        MainWindow w(base + "/plain");
        w.show();
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 1);
        TabOptions options = w.tabOptions();
        ViewFormat flat;
        flat.flat = ViewFormat::Flat::FilesOnly;
        flat.types = {"type:picture"};
        options.folderFormats.setContent("picture", 70, 1, flat.toString());
        w.setTabOptions(options);
        tab->openPath(base + "/a");
        QTRY_COMPARE(tab->itemCount(), 4);
        QCOMPARE(tab->flat(), ViewFormat::Flat::FilesOnly);
        // The next one has the filter too.
        tab->openPath(base + "/b");
        QTRY_COMPARE(tab->itemCount(), 3);
        QCOMPARE(tab->typeFilter(), QStringList{"type:picture"});
        tab->openPath(base + "/plain");
        QTRY_COMPARE(tab->flat(), ViewFormat::Flat::Off);
        QTRY_COMPARE(tab->itemCount(), 1);
        QVERIFY(tab->typeFilter().isEmpty());
    }

    void contentFormatsAreKept()
    {
        FolderContent c;
        QVERIFY(!c.fits("picture", 1, 1)); // nothing there
        QCOMPARE(c.mostly(), QString());
        c.add("image/png", 2);
        c.add("audio/mpeg", 1);
        QCOMPARE(c.files, 3);
        QCOMPARE(c.mostly(), QString("picture"));
        QVERIFY(c.fits("picture", 66, 3));
        QVERIFY(!c.fits("picture", 67, 3)); // 66.7 isn't 67
        QVERIFY(c.fits("picture", 66, 1) && !c.fits("picture", 66, 4));

        FolderFormats f;
        f.setContent("music", 30, 2, "songs");
        f.setContent("picture", 60, 1, "old");
        f.setContent("nonsense", 60, 1, "x");
        f.setContent("picture", 50, 1, "pictures");
        QCOMPARE(f.contents.size(), 2);
        QCOMPARE(f.findContent(c)->format, QString("pictures")); // the first that fits
        f.contents.swapItemsAt(0, 1);
        QCOMPARE(f.findContent(c)->format, QString("songs"));
        QTemporaryDir dir;
        QSettings settings(dir.path() + "/s.ini", QSettings::IniFormat);
        TabOptions options;
        options.folderFormats = f;
        options.save(settings);
        QVERIFY(TabOptions::load(settings).folderFormats == f);
        options.folderFormats = {};
        options.save(settings);
        QVERIFY(TabOptions::load(settings).folderFormats == FolderFormats());

        // In the list, after the patterns.
        f.setPattern("*/a", false, "x");
        FolderFormatsDialog dialog(f);
        auto *list = dialog.findChild<QTreeWidget *>("savedFormats");
        QCOMPARE(list->topLevelItem(1)->text(0), QString("Music"));
        QCOMPARE(list->topLevelItem(1)->text(1), QString("Folders with 30% of these, from 2 files"));
        QCOMPARE(list->topLevelItem(2)->text(1), QString("Folders with 50% of these"));
        auto button = [&](const QString &text) {
            for (QPushButton *b : dialog.findChildren<QPushButton *>())
                if (b->text() == text)
                    return b;
            return static_cast<QPushButton *>(nullptr);
        };
        list->setCurrentItem(list->topLevelItem(1));
        QVERIFY(!button("Move &Up")->isEnabled());
        button("Move Do&wn")->click();
        QCOMPARE(dialog.formats().contents.first().path, QString("picture"));
        QTimer::singleShot(0, &dialog, [] {
            auto *d = qobject_cast<FormatContentDialog *>(QApplication::activeModalWidget());
            QVERIFY(d);
            QCOMPARE(d->kind(), QString("music"));
            QVERIFY(!d->findChild<QComboBox *>()->isEnabled());
            for (QSpinBox *spin : d->findChildren<QSpinBox *>())
                spin->setValue(spin->maximum() == 100 ? 90 : 7);
            d->accept();
        });
        button("&Edit…")->click();
        QCOMPARE(dialog.formats().contents.last().percent, 90);
        QCOMPARE(dialog.formats().contents.last().atLeast, 7);
        button("&Delete")->click();
        QCOMPARE(dialog.formats().contents.size(), 1);
    }

    void formatsAreCopiedAsText()
    {
        ViewFormat format;
        format.mode = ViewFormat::Mode::Tiles;
        format.sortColumn = Column::Size;
        format.filter.text = "a; b=\"c\" <d>";
        const QString text = format.toString();
        QCOMPARE(ViewFormat::findIn(text)->toString(), text);
        // In a message, with quotes or on a line of its own.
        for (const QString &around : {QString("Try this: %1 it's good"), QString("\n  \"%1\"\n"), QString("<p>%1</p>")})
            QCOMPARE(ViewFormat::findIn(around.arg(text))->toString(), text);
        for (const QString &not_ : {QString(), QString("hello"), QString("mode=tiles"), QString("mode=sideways;columns=name:9"),
                                    QString("/home/x/mode=list")})
            QVERIFY(!ViewFormat::findIn(not_));
        QVERIFY(ViewFormat::findIn("mode=list;columns=name:2000000000")->columns.first().width <= 10000);

        QTemporaryDir dir;
        write(dir.path() + "/a.txt", "x");
        MainWindow w(dir.path());
        w.show();
        FolderTab *tab = w.activeTab();
        tab->setViewMode(ViewFormat::Mode::Tiles);
        tab->setTypeFilter({"type:text"});
        chooseFormat(w, "Copy Format");
        const QString copied = QGuiApplication::clipboard()->text();
        QCOMPARE(copied, tab->formatToSave().toString());
        FolderTab *other = w.display(0)->addTab(dir.path());
        w.display(0)->setCurrentIndex(1);
        QCOMPARE(w.activeTab(), other);
        chooseFormat(w, "Paste Format");
        QCOMPARE(other->formatToSave().toString(), copied);
        // Anything else leaves it be.
        QGuiApplication::clipboard()->setText("nothing of use");
        chooseFormat(w, "Paste Format");
        QCOMPARE(other->formatToSave().toString(), copied);
    }

    void formatFiltersMatch()
    {
        auto entry = [](const QString &name, bool dir = false) {
            FileEntry e;
            e.name = name;
            e.isDir = dir;
            e.size = 5;
            e.permissions = QFile::ReadUser | QFile::WriteUser | QFile::ReadOwner | QFile::WriteOwner;
            return e;
        };
        auto hides = [](const FormatFilter &f, const FileEntry &e) { return FormatFilter::Matcher(f).hides(e, false); };
        FormatFilter f;
        QVERIFY(!f.isActive() && !hides(f, entry("a")));
        f.showFiles = {"*.jpg;*.png", false};
        f.hideFiles = {"draft.*", false};
        QVERIFY(!hides(f, entry("A.JPG")));
        QVERIFY(hides(f, entry("a.txt")));
        QVERIFY(hides(f, entry("draft.png"))); // hidden, even so
        QVERIFY(!hides(f, entry("a.txt", true))); // folders are apart
        f = {};
        f.showFolders = {"\\d{4}", true};
        f.hideFolders = {"tmp", false};
        QVERIFY(!hides(f, entry("2024", true)) && hides(f, entry("x2024", true)) && !hides(f, entry("a.txt")));
        // What's in a folder goes or stays with it.
        QVERIFY(!hides(f, entry("2024/june", true)) && !hides(f, entry("2024/june/a.txt")));
        QVERIFY(hides(f, entry("old/a.txt")));
        QVERIFY(hides(f, entry("2024/tmp/a.txt")) && hides(f, entry("2024/tmp", true)));
        // Broken ones do nothing.
        f = {};
        f.showFiles = {"(", true};
        f.hideFiles = {"(", true};
        QVERIFY(!hides(f, entry("a.txt")));
        FileEntry up = entry("..", true);
        up.isParent = true;
        f.showFolders = {"x", false};
        QVERIFY(!hides(f, up));

        using Attribute = FormatFilter::Attribute;
        using Want = FormatFilter::Want;
        QList<FileEntry> special{entry("link"), entry("read"), entry("run"), entry("none")};
        special[0].isLink = true;
        special[1].permissions = QFile::ReadUser | QFile::ReadOwner;
        special[2].permissions |= QFile::ExeOwner;
        special[3].size = 0;
        for (int i = 0; i < int(Attribute::Count); ++i)
            for (int j = 0; j < special.size(); ++j) {
                FormatFilter one;
                one.attributes[i] = Want::Hidden;
                QCOMPARE(hides(one, special.at(j)), i == j);
                one.attributes[i] = Want::Only;
                QCOMPARE(hides(one, special.at(j)), i != j);
                QVERIFY(!hides(one, entry("dir", true)));
            }

        // With the rest of the format, as text.
        ViewFormat format;
        format.names.showFiles = {"a=1;b,c \"%\"", false};
        format.names.hideFiles = {"^x|y;$", true};
        format.names.hideFolders = {"tmp", false};
        format.names.attributes = {Want::Only, Want::Shown, Want::Hidden, Want::Hidden};
        const ViewFormat again = ViewFormat::fromString(format.toString());
        QVERIFY(again.names == format.names);
        QCOMPARE(ViewFormat::findIn("see " + format.toString() + " ok")->toString(), format.toString());
        QVERIFY(!format.look().names.isActive());
        QVERIFY(FolderFormats::describe(format.toString()).endsWith("filtered"));
        QCOMPARE(ViewFormat().toString(), format.look().toString()); // nothing added when not in use
    }

    void formatFiltersGoWithTheFolder()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        for (const char *name : {"/code/build/deep", "/code/src", "/other/build"})
            QDir().mkpath(base + name);
        for (const char *name : {"/code/a.cpp", "/code/a.o", "/code/b.o", "/code/build/x.cpp", "/code/src/c.cpp", "/other/z.o"})
            write(base + name, "x");
        MainWindow w(base + "/code");
        w.show();
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 5);
        auto setFilters = [&](const QString &files, const QString &folders) {
            QTimer::singleShot(0, &w, [files, folders] {
                auto *d = qobject_cast<FormatFilterDialog *>(QApplication::activeModalWidget());
                QVERIFY(d);
                auto *ok = d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
                auto *box = d->findChild<QLineEdit *>("hideFiles");
                d->findChild<QLineEdit *>("hideFolders")->setText(folders);
                box->setText("(");
                QVERIFY(ok->isEnabled()); // a wildcard can have one
                for (QCheckBox *regex : d->findChildren<QCheckBox *>())
                    regex->setChecked(true);
                QVERIFY(!ok->isEnabled());
                for (QCheckBox *regex : d->findChildren<QCheckBox *>())
                    regex->setChecked(false);
                box->setText(files);
                d->accept();
            });
            chooseFormat(w, "Filters of This Format…");
        };
        setFilters("*.o", "build");
        QCOMPARE(tab->itemCount(), 2);
        QCOMPARE(tab->bannerText(), QString("This format's filters leave out 3 items."));
        QVERIFY(tab->proxy()->isLeftOut(tab->model()->rowOf("a.o")));
        // Not saved: gone on leaving.
        tab->openPath(base + "/other");
        QTRY_COMPARE(tab->itemCount(), 2);
        QVERIFY(tab->bannerText().isEmpty());
        tab->openPath(base + "/code");
        QTRY_COMPARE(tab->itemCount(), 5);

        setFilters("*.o", "build");
        chooseFormat(w, "Save for This Folder");
        QCOMPARE(tab->itemCount(), 2);
        tab->openPath(base + "/other");
        QTRY_COMPARE(tab->itemCount(), 2);
        tab->openPath(base + "/code");
        QTRY_COMPARE(tab->itemCount(), 2);
        // Flat View leaves out what's in the folder too.
        tab->setFlat(ViewFormat::Flat::FilesOnly);
        QTRY_COMPARE(tab->itemCount(), 2);
        QVERIFY(tab->proxy()->isLeftOut(tab->model()->rowOf("build/x.cpp")));
        QVERIFY(!tab->proxy()->isLeftOut(tab->model()->rowOf("src/c.cpp")));
        tab->setFlat(ViewFormat::Flat::Off);
        QTRY_COMPARE(tab->itemCount(), 2);
        // Show All is for now, and so is Show Everything.
        tab->unhide();
        QCOMPARE(tab->itemCount(), 5);
        QVERIFY(tab->bannerText().isEmpty());
        QVERIFY(tab->formatFilter().isActive());
        chooseFormat(w, "Go Back to This Folder's Format");
        QCOMPARE(tab->itemCount(), 2);
        tab->setShowEverything(true);
        QCOMPARE(tab->itemCount(), 5);
        tab->setShowEverything(false);
        QCOMPARE(tab->itemCount(), 2);
        // The default never has them.
        chooseFormat(w, "Make This Format the Default");
        QVERIFY(!ViewFormat::fromString(w.tabOptions().defaultFormat).isFiltered());
        chooseFormat(w, "Forget This Folder's Format");
        QCOMPARE(tab->itemCount(), 5);

        // Remembered, unlike a filter that's typed; Show All isn't.
        chooseFormat(w, "Remember Changes for Each Folder");
        setFilters("*.o", "");
        tab->openPath(base + "/other");
        tab->openPath(base + "/code");
        QTRY_COMPARE(tab->itemCount(), 3);
        tab->unhide();
        QCOMPARE(tab->itemCount(), 5);
        tab->setThumbnailSize(256);
        tab->openPath(base + "/other");
        QTRY_COMPARE(tab->itemCount(), 2);
        tab->openPath(base + "/code");
        QTRY_COMPARE(tab->itemCount(), 3);
        QCOMPARE(tab->thumbnailSize(), 256);
        // Just coming and going remembers nothing more.
        const FolderFormats before = w.tabOptions().folderFormats;
        tab->rememberFormat();
        QVERIFY(w.tabOptions().folderFormats == before);
        setFilters("", "");
        QCOMPARE(tab->itemCount(), 5);
        tab->openPath(base + "/other");
        tab->openPath(base + "/code");
        QTRY_COMPARE(tab->itemCount(), 5);
    }

    void windowStylesAreText()
    {
        WindowStyle s;
        s.name = "Mine; a=b";
        s.dual = s.stacked = s.tree = s.viewer = s.viewerBelow = s.utility = s.setsLocks = true;
        s.locked[1] = true;
        s.split = 300;
        s.treeWidth = 222;
        s.viewerSize = 400;
        s.utilitySize = 250;
        s.utilityPage = "find";
        const WindowStyle again = WindowStyle::fromString(s.toString(), s.name);
        QVERIFY(again == s);
        QVERIFY(again.locked[1] && !again.locked[0] && again.viewerBelow && again.split == 300 && again.treeWidth == 222);
        QCOMPARE(s.describe(), QString("Two sides, stacked, folder tree, viewer pane below, utility panel, formats kept"));
        // Sizes don't count for which style a window has; nor does how the
        // sides lie when there's one.
        WindowStyle now = s;
        now.split = 500;
        QVERIFY(now.fits(s));
        now.stacked = false;
        QVERIFY(!now.fits(s));
        WindowStyle one, other;
        other.stacked = other.viewerBelow = true;
        QVERIFY(one.fits(other));
        // One that leaves the locks alone fits either way.
        now.locked[0] = true;
        other = now;
        other.setsLocks = false;
        other.locked[0] = false;
        QVERIFY(now.fits(other));

        QTemporaryDir dir;
        QSettings settings(dir.filePath("s.ini"), QSettings::IniFormat);
        WindowStyles styles = WindowStyles::load(settings);
        QCOMPARE(styles.names(), QStringList({"One Side", "Two Sides", "Tree and Files", "Tree, Files and Viewer"}));
        styles.save(settings);
        QVERIFY(!settings.contains("window/styles"));
        styles.set(s);
        styles.save(settings);
        settings.sync();
        QSettings reread(dir.filePath("s.ini"), QSettings::IniFormat);
        QVERIFY(WindowStyles::load(reread) == styles);
        QCOMPARE(styles.names().size(), 5);
        s.split = 600;
        styles.set(s); // in place
        QCOMPARE(styles.names().size(), 5);
        QCOMPARE(styles.all().last().split, 600);
        // With every one deleted, they don't come back.
        styles.setAll({});
        styles.save(settings);
        settings.sync();
        QSettings empty(dir.filePath("s.ini"), QSettings::IniFormat);
        QVERIFY(WindowStyles::load(empty).names().isEmpty());
    }

    void windowStylesArrangeTheWindow()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        QDir().mkpath(base + "/a");
        QDir().mkpath(base + "/b");
        QSettings settings(dir.filePath("s.ini"), QSettings::IniFormat);
        {
            ListerManager manager(&settings);
            MainWindow *w = manager.openWindow(ListerState::startingIn({}, base + "/a"));
            w->resize(1200, 900);
            w->show();
            QVERIFY(QTest::qWaitForWindowExposed(w));
            QCOMPARE(tickedStyle(*w), QString("One Side"));
            chooseStyle(*w, "Tree, Files and Viewer");
            QVERIFY(w->isTreeShown() && w->isViewerShown() && !w->isDual());
            QCOMPARE(tickedStyle(*w), QString("Tree, Files and Viewer"));
            chooseStyle(*w, "Two Sides");
            QVERIFY(!w->isTreeShown() && !w->isViewerShown() && w->isDual());

            // One of one's own, with sizes and a lock.
            w->activeTab()->openPath(base + "/b");
            w->setLayout(MainWindow::Layout::Stacked);
            w->setSplitRatio(0.3);
            w->setTreeShown(true);
            w->setViewerBelow(true);
            w->setViewerShown(true);
            chooseFormat(*w, "Keep Formats on This Side");
            QTest::qWait(50);
            const WindowStyle mine = w->windowStyle();
            QVERIFY(mine.locked[0] != mine.locked[1]);
            QTimer::singleShot(0, w, [] {
                auto *d = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
                QVERIFY(d);
                d->setTextValue("Work");
                d->accept();
            });
            chooseStyle(*w, "Save Window as Style…");
            QCOMPARE(tickedStyle(*w), QString("Work"));
            const int tabs = w->state().tabCount();

            chooseStyle(*w, "One Side");
            QVERIFY(!w->isDual() && !w->isTreeShown() && !w->isViewerShown());
            // That one leaves the formats' locks alone.
            QVERIFY(w->windowStyle().locked[0] == mine.locked[0] && w->windowStyle().locked[1] == mine.locked[1]);
            chooseFormat(*w, "Keep Formats on This Side");
            w->setLayout(MainWindow::Layout::SideBySide);
            w->setViewerBelow(false);
            chooseStyle(*w, "Work");
            QTest::qWait(50);
            const WindowStyle back = w->windowStyle();
            QVERIFY2(back.fits(mine), qPrintable(back.toString() + " / " + mine.toString()));
            auto near = [&](int x, int y) { return qAbs(x - y) <= 15; };
            QVERIFY2(near(back.split, mine.split) && near(back.viewerSize, mine.viewerSize) &&
                         near(back.treeWidth, mine.treeWidth),
                     qPrintable(back.toString() + " / " + mine.toString()));
            // The folders and tabs are as they were.
            QCOMPARE(w->state().tabCount(), tabs);
            QCOMPARE(w->activeTab()->currentPath(), base + "/b");

            // Every size, with the panels hidden before and then showing.
            for (const char *text : {"sides=one", "sides=one;tree=300;viewer=500;utility=400;page=find",
                                     "sides=two;split=350;tree=200;viewerBelow=300;utility=450;page=find",
                                     "sides=two;split=600;tree=280;viewer=250;utility=390;page=find"}) {
                const WindowStyle wanted = WindowStyle::fromString(text, "x");
                w->applyStyle(wanted);
                QTest::qWait(50);
                const WindowStyle got = w->windowStyle();
                const QString both = got.toString() + " / " + text;
                QVERIFY2(got.fits(wanted), qPrintable(both));
                if (wanted.tree)
                    QVERIFY2(near(got.treeWidth, wanted.treeWidth) && near(got.viewerSize, wanted.viewerSize) &&
                                 near(got.utilitySize, wanted.utilitySize) && (!wanted.dual || near(got.split, wanted.split)),
                             qPrintable(both));
            }

            // Another window has it too, and takes it at its own size.
            MainWindow *second = manager.openWindow(ListerState::startingIn({}, base + "/a"));
            second->resize(1000, 1100);
            second->show();
            QVERIFY(QTest::qWaitForWindowExposed(second));
            chooseStyle(*second, "Work");
            QTest::qWait(50);
            QVERIFY2(near(second->windowStyle().split, mine.split), qPrintable(second->windowStyle().toString()));
            QVERIFY(second->isDual() && second->isTreeShown());

            // Renamed, moved and deleted in its window.
            QTimer::singleShot(0, w, [] {
                auto *d = qobject_cast<WindowStylesDialog *>(QApplication::activeModalWidget());
                QVERIFY(d);
                auto *list = d->findChild<QTreeWidget *>("windowStyles");
                QCOMPARE(list->topLevelItemCount(), 5);
                auto press = [d](const QString &text) {
                    for (QPushButton *b : d->findChildren<QPushButton *>())
                        if (b->text() == text) {
                            QVERIFY(b->isEnabled());
                            b->click();
                        }
                };
                press("&Delete");
                list->setCurrentItem(list->topLevelItem(3));
                list->topLevelItem(3)->setText(0, "Two Sides"); // taken
                QCOMPARE(list->topLevelItem(3)->text(0), QString("Work"));
                list->topLevelItem(3)->setText(0, "Job & Co");
                press("Move &Up");
                d->accept();
            });
            chooseStyle(*w, "Edit Styles…");
            QCOMPARE(w->tabOptions().windowStyles.names(),
                     QStringList({"Two Sides", "Tree and Files", "Job & Co", "Tree, Files and Viewer"}));
            chooseStyle(*second, "Job && Co");
        }
        QCOMPARE(WindowStyles::load(settings).names().value(2), QString("Job & Co"));
    }

    void formatsColourTheirTabs()
    {
        // As text: known colours only, and no part of the look.
        ViewFormat f;
        QVERIFY(!f.toString().contains("tabColor"));
        f.tabColor = "green";
        QCOMPARE(ViewFormat::fromString(f.toString()).tabColor, QString("green"));
        QVERIFY(f.look().tabColor.isEmpty() && !f.isFiltered());
        QVERIFY(ViewFormat::fromString("mode=details;tabColor=plaid").tabColor.isEmpty());
        QCOMPARE(FolderFormats::describe(f.toString()), QString("Details, by Name, tab colour: Green"));

        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        for (const char *name : {"/a/in", "/b", "/pics1", "/pics2"})
            QDir().mkpath(base + name);
        for (const char *name : {"/pics1/1.png", "/pics1/2.png", "/pics2/3.png", "/b/z.txt"})
            write(base + name, "x");
        MainWindow w(base + "/a");
        w.show();
        FolderTab *tab = w.activeTab();
        FileDisplay *display = w.display(0);
        QTRY_COMPARE(tab->itemCount(), 1);
        auto color = [&] { return display->tabBar()->tabColor(0); };
        // What a tab coloured by hand looks like, to compare with.
        QHash<QString, QColor> hues;
        for (const QString &name : Theme::hueNames()) {
            tab->setColorName(name);
            hues[name] = color();
            QVERIFY(hues[name].isValid());
        }
        tab->setColorName({});
        QVERIFY(!color().isValid());

        // Not saved: gone on leaving.
        chooseFormat(w, "Green");
        QCOMPARE(color(), hues["green"]);
        tab->openPath(base + "/b");
        QVERIFY(!color().isValid());

        // Saved with the sub-folders, it's there and in them, and no further.
        tab->openPath(base + "/a");
        chooseFormat(w, "Green");
        chooseFormat(w, "Save for This Folder and Its Sub-folders");
        QCOMPARE(color(), hues["green"]);
        tab->openPath(base + "/a/in");
        QCOMPARE(color(), hues["green"]);
        tab->openPath(base + "/b");
        QVERIFY(!color().isValid());
        QVERIFY(!tab->format().toString().contains("tabColor"));

        // It goes before a rule's, and the tab's own before both.
        TabOptions options = w.tabOptions();
        options.setColorRule(base, "red");
        w.setTabOptions(options);
        QCOMPARE(color(), hues["red"]);
        tab->openPath(base + "/a");
        QCOMPARE(color(), hues["green"]);
        tab->setColorName("blue");
        QCOMPARE(color(), hues["blue"]);
        tab->setColorName({});
        options = w.tabOptions();
        options.setColorRule(base, {});
        w.setTabOptions(options);

        // Changed and put back; the default never has one.
        chooseFormat(w, "No Colour");
        QVERIFY(!color().isValid());
        chooseFormat(w, "Go Back to This Folder's Format");
        QCOMPARE(color(), hues["green"]);
        chooseFormat(w, "Make This Format the Default");
        QVERIFY(!w.tabOptions().defaultFormat.contains("tabColor"));

        // A new tab there has it, and loses it with the format.
        FolderTab *copy = display->duplicateTab(0);
        QCOMPARE(copy->formatColor(), QString("green"));
        QCOMPARE(display->tabBar()->tabColor(1), hues["green"]);
        chooseFormat(w, "Forget the Format of “a” and Its Sub-folders");
        QVERIFY(!color().isValid());
        QVERIFY(!display->tabBar()->tabColor(1).isValid());
        display->closeTab(1);

        // By what's in the folder: it stays from one to the next.
        options = w.tabOptions();
        f.tabColor = "cyan";
        options.folderFormats.setContent("picture", 75, 1, f.toString());
        w.setTabOptions(options);
        tab->openPath(base + "/pics1");
        QTRY_COMPARE(color(), hues["cyan"]);
        chooseFormat(w, "Magenta"); // not saved
        tab->openPath(base + "/pics2");
        QVERIFY(color().isValid());
        QTRY_COMPARE(tab->itemCount(), 1);
        QTRY_COMPARE(color(), hues["cyan"]);
        tab->openPath(base + "/b");
        QTRY_VERIFY(!color().isValid());

        // Remembered.
        chooseFormat(w, "Remember Changes for Each Folder");
        chooseFormat(w, "Yellow");
        tab->openPath(base + "/a");
        QVERIFY(!color().isValid());
        tab->openPath(base + "/b");
        QCOMPARE(color(), hues["yellow"]);
    }

    // --- Thumbnails and the look of the list (v1.4) ---------------------

    void listLooksAreKept()
    {
        QTemporaryDir dir;
        QSettings settings(dir.path() + "/s.ini", QSettings::IniFormat);
        QCOMPARE(ListLook::load(settings), ListLook());
        ListLook look;
        look.thumbNames = false;
        look.thumbBorders = look.thumbBadges = look.thumbDimensions = look.thumbFilm = true;
        look.thumbFit = ListLook::Fit::Pixels;
        look.folderPicture = ListLook::FolderPicture::One;
        look.folderPictureNames = "poster.*";
        look.textThumbs = look.waveforms = false;
        ColumnLook size;
        size.title = "Bytes";
        size.color = Theme::hueNames().first();
        size.bold = size.italic = size.middleElide = size.reverseFirst = true;
        size.align = ColumnLook::Align::Centre;
        size.width = 222;
        look.columns.insert(Column::Size, size);
        look.graphs = look.friendlyDates = look.shadeRows = look.tickBoxes = true;
        look.seconds = ListLook::Seconds::Thousandths;
        look.rowLines = ListLook::Line::Dots;
        look.columnLines = ListLook::Line::Dashes;
        look.lineStrength = 60;
        look.fullRow = false;
        look.hideExtensions = ListLook::HideExtensions::Listed;
        look.hiddenExtensions = "txt; md";
        look.tameCapitals = look.stripMarks = true;
        look.tileFields.insert("music", {"artist", "album"});
        look.tipFields.insert("folder", {});
        TabOptions options;
        options.look = look;
        options.sortSkipsWords = true;
        options.sortSkippedWords = "Der, Die; Das";
        options.copyHeadings = false;
        options.save(settings);
        const TabOptions back = TabOptions::load(settings);
        QVERIFY(back.look == look);
        QCOMPARE(back.skippedWords(), (QStringList{"Der", "Die", "Das"}));
        QVERIFY(!back.copyHeadings);
        // Damaged values leave the defaults.
        settings.setValue("columns/looks", "{nonsense");
        settings.setValue("thumbnails/fit", "sideways");
        settings.setValue("list/lineStrength", 5000);
        settings.setValue("details/tiles", "{\"music\":[\"nothing\",\"artist\",\"artist\"],\"aliens\":[]}");
        const ListLook damaged = ListLook::load(settings);
        QVERIFY(damaged.columns.isEmpty());
        QCOMPARE(damaged.thumbFit, ListLook::Fit::Reduce);
        QCOMPARE(damaged.lineStrength, 100);
        QCOMPARE(damaged.tileFields, (QMap<QString, QStringList>{{"music", {"artist"}}}));
    }

    void ctrlWheelChangesTheThumbnailSize()
    {
        QTemporaryDir dir;
        QImage image(800, 400, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(dir.path() + "/red.png"));
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 1);
        tab->setViewMode(ViewFormat::Mode::Thumbnails);
        auto wheel = [&](int delta) {
            QWidget *list = tab->fileView()->viewport();
            const QPointF at = list->rect().center();
            QWheelEvent event(at, list->mapToGlobal(at), {}, {0, delta}, Qt::NoButton, Qt::ControlModifier,
                              Qt::NoScrollPhase, false);
            QApplication::sendEvent(list, &event);
        };
        QCOMPARE(tab->thumbnailSize(), 128);
        wheel(120);
        QCOMPARE(tab->thumbnailSize(), 160);
        wheel(60);
        QCOMPARE(tab->thumbnailSize(), 160); // half a notch
        wheel(60);
        QCOMPARE(tab->thumbnailSize(), 192);
        QCOMPARE(w.tabOptions().textSize, 100);
        QCOMPARE(tab->fileView()->iconSize(), QSize(192, 192));
        // The new size's own picture, filling it, not the old one stretched.
        const QModelIndex index = tab->model()->index(0, 0);
        QTRY_COMPARE(index.data(Qt::DecorationRole).value<QIcon>().availableSizes().value(0).width(),
                     qRound(192 * tab->devicePixelRatioF()));
        QCOMPARE(index.data(FileModel::PictureRole).toSizeF(), QSizeF(1, 0.5));
        // As far as it goes, and kept with the tab.
        for (int i = 0; i < 20; ++i)
            wheel(120);
        QCOMPARE(tab->thumbnailSize(), 512);
        QCOMPARE(ViewFormat::fromString(tab->format().toString()).thumbnailSize, 512);
        MainWindow back(w.state());
        QCOMPARE(back.activeTab()->thumbnailSize(), 512);
        for (int i = 0; i < 20; ++i)
            wheel(-120);
        QCOMPARE(tab->thumbnailSize(), 48);
        // Elsewhere the wheel still changes the text.
        tab->setViewMode(ViewFormat::Mode::Details);
        wheel(120);
        QCOMPARE(tab->thumbnailSize(), 48);
        QCOMPARE(w.tabOptions().textSize, 110);
    }

    void thumbnailsCarryTheirExtras()
    {
        const LookGuard guard;
        QTemporaryDir dir;
        QImage image(256, 128, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(dir.path() + "/red.png"));
        FolderTab tab(dir.path());
        tab.resize(400, 400);
        tab.show();
        QVERIFY(QTest::qWaitForWindowExposed(&tab));
        tab.setViewMode(ViewFormat::Mode::Thumbnails);
        QTRY_COMPARE(tab.itemCount(), 1);
        const QModelIndex index = tab.model()->index(0, 0);
        QTRY_VERIFY(index.data(FileModel::PictureRole).isValid());
        // How many pixels of the item aren't the picture's red.
        auto grab = [&] {
            const QRect item = tab.fileView()->visualRect(tab.proxy()->index(0, 0));
            return tab.fileView()->viewport()->grab(item).toImage();
        };
        auto redOf = [](const QImage &shot) {
            int red = 0;
            for (int y = 0; y < shot.height(); ++y)
                for (int x = 0; x < shot.width(); ++x)
                    red += shot.pixelColor(x, y) == QColor(Qt::red);
            return red;
        };
        const int plain = redOf(grab());
        QVERIFY(plain >= 128 * 64);
        ListLook look;
        auto use = [&] {
            ListLook::setCurrent(look);
            tab.applyLook();
            QTRY_VERIFY(index.data(FileModel::PictureRole).isValid());
        };
        // A border covers the picture's outermost pixels: 2 × (128 + 64) − 4.
        look.thumbBorders = true;
        use();
        const double ratio = tab.devicePixelRatioF();
        QCOMPARE(plain - redOf(grab()), qRound(380 * ratio * ratio));
        look = {};
        look.thumbBadges = true;
        use();
        QVERIFY(redOf(grab()) < plain);
        look = {};
        look.thumbDimensions = true;
        use();
        QTRY_VERIFY(tab.model()->facts(0));
        QCOMPARE(tab.model()->facts(0)->text("dimensions"), QString("256 × 128"));
        QTRY_VERIFY(redOf(grab()) < plain);
        // Without names the items are only as big as their pictures.
        const QSize before = tab.fileView()->visualRect(tab.proxy()->index(0, 0)).size();
        look = {};
        look.thumbNames = false;
        use();
        QCOMPARE(redOf(grab()), plain);
        QVERIFY(tab.fileView()->visualRect(tab.proxy()->index(0, 0)).height() < before.height());
    }

    void onlyThumbnailsInViewAreMade()
    {
        QTemporaryDir dir;
        QImage image(200, 100, QImage::Format_RGB32);
        image.fill(Qt::red);
        for (int i = 0; i < 100; ++i)
            QVERIFY(image.save(dir.path() + QString("/p%1.png").arg(i)));
        FolderTab tab(dir.path());
        tab.resize(700, 500);
        tab.show();
        QVERIFY(QTest::qWaitForWindowExposed(&tab));
        tab.setViewMode(ViewFormat::Mode::Thumbnails);
        QTRY_COMPARE(tab.itemCount(), 100);
        auto made = [&] {
            int count = 0;
            for (int row = 0; row < 100; ++row)
                count += tab.model()->index(row, 0).data(FileModel::PictureRole).isValid();
            return count;
        };
        auto shows = [&](int row) {
            return tab.model()->index(tab.proxy()->mapToSource(tab.proxy()->index(row, 0)).row(), 0)
                .data(FileModel::PictureRole)
                .isValid();
        };
        QTRY_VERIFY(shows(0));
        QTest::qWait(300);
        QVERIFY2(made() >= 4 && made() < 50, qPrintable(QString::number(made())));
        QVERIFY(!shows(99));
        tab.fileView()->scrollToBottom();
        QTRY_VERIFY(shows(99));
    }

    void picturesFitTheirSquaresOrFillThem()
    {
        using Fit = ListLook::Fit;
        // Red on the left, blue on the right.
        auto wide = [](int width, int height) {
            QImage image(width, height, QImage::Format_RGB32);
            image.fill(Qt::red);
            QPainter(&image).fillRect(width / 2, 0, width, height, Qt::blue);
            return image;
        };
        QSize drawn;
        QImage square = ThumbMakers::inSquare(wide(40, 20), 100, Fit::Reduce, &drawn);
        QCOMPARE(square.size(), QSize(100, 100));
        QCOMPARE(drawn, QSize(40, 20));
        QCOMPARE(square.pixelColor(10, 50).alpha(), 0);
        ThumbMakers::inSquare(wide(400, 200), 100, Fit::Reduce, &drawn);
        QCOMPARE(drawn, QSize(100, 50));
        ThumbMakers::inSquare(wide(40, 20), 100, Fit::Enlarge, &drawn);
        QCOMPARE(drawn, QSize(100, 50));
        // Square pixels have no colours between.
        square = ThumbMakers::inSquare(wide(4, 2), 100, Fit::Pixels, &drawn);
        QCOMPARE(drawn, QSize(100, 50));
        for (int x = 0; x < 100; ++x)
            QCOMPARE(square.pixelColor(x, 50), x < 50 ? QColor(Qt::red) : QColor(Qt::blue));
        // Filled to the corners, the middle kept.
        square = ThumbMakers::inSquare(wide(400, 200), 100, Fit::Fill, &drawn);
        QCOMPARE(drawn, QSize(100, 100));
        QCOMPARE(square.pixelColor(1, 1), QColor(Qt::red));
        QCOMPARE(square.pixelColor(98, 98), QColor(Qt::blue));
        QVERIFY(ThumbMakers::inSquare({}, 100, Fit::Fill).isNull());
    }

    void foldersShowThePicturesInside()
    {
        const LookGuard guard;
        QTemporaryDir dir;
        auto picture = [](const QString &path, const QColor &color, int age) {
            QImage image(64, 64, QImage::Format_RGB32);
            image.fill(color);
            QVERIFY(image.save(path));
            setModified(path, QDateTime::currentDateTime().addDays(-age));
        };
        for (const char *name : {"photos", "album", "nested/inner", "empty"})
            QDir(dir.path()).mkpath(name);
        const QString photos = dir.path() + "/photos";
        for (int i = 0; i < 6; ++i)
            picture(photos + QString("/p%1.png").arg(i), Qt::green, i);
        picture(dir.path() + "/album/a.png", Qt::green, 0);
        picture(dir.path() + "/album/Cover.PNG", Qt::red, 9);
        picture(dir.path() + "/nested/inner/deep.png", Qt::red, 0);
        write(dir.path() + "/empty/notes.txt", "x");
        const QString names = ListLook::usualFolderPictureNames();
        // The newest; a cover alone; those a folder further down if need be.
        QCOMPARE(ThumbMakers::folderPictures(photos, names, 4),
                 (QStringList{photos + "/p0.png", photos + "/p1.png", photos + "/p2.png", photos + "/p3.png"}));
        QCOMPARE(ThumbMakers::folderPictures(dir.path() + "/album", names, 4),
                 QStringList{dir.path() + "/album/Cover.PNG"});
        QCOMPARE(ThumbMakers::folderPictures(dir.path() + "/nested", names, 4),
                 QStringList{dir.path() + "/nested/inner/deep.png"});
        QVERIFY(ThumbMakers::folderPictures(dir.path() + "/empty", names, 4).isEmpty());

        FileModel model;
        model.setThumbnailSize(128);
        model.setFolder(dir.path());
        QTRY_COMPARE(model.rowCount(), 4);
        auto middle = [&](const QString &name) {
            const QIcon icon = model.index(model.rowOf(name), 0).data(Qt::DecorationRole).value<QIcon>();
            return icon.pixmap(QSize(128, 128), 1.0).toImage().pixelColor(64, 72);
        };
        QTRY_COMPARE(middle("album"), QColor(Qt::red));
        QTRY_COMPARE(middle("nested"), QColor(Qt::red));
        QVERIFY(middle("empty") != QColor(Qt::red));
        ListLook look;
        look.folderPicture = ListLook::FolderPicture::Off;
        ListLook::setCurrent(look);
        model.lookChanged();
        QVERIFY(middle("album") != QColor(Qt::red));
        QTest::qWait(100);
        QVERIFY(middle("album") != QColor(Qt::red));
    }

    void textFilesShowTheirFirstLines()
    {
        const LookGuard guard;
        QCOMPARE(ThumbMakers::textPage("hello\nworld\n", 100).size(), QSize(80, 100));
        QVERIFY(ThumbMakers::textPage("   \n ", 100).isNull());
        QVERIFY(ThumbMakers::textPage(QByteArray("\x00\x01\x02\xff\x00\x00", 6), 100).isNull());
        QVERIFY(ThumbMakers::isText("text/x-python"));
        QVERIFY(ThumbMakers::isText("application/x-shellscript"));
        QVERIFY(!ThumbMakers::isText("application/zip"));
        QTemporaryDir dir;
        write(dir.path() + "/notes.txt", QByteArray("some words here\n").repeated(40));
        QVERIFY(makeArchive(dir.path() + "/box.zip", "zip", {{"inside.txt", QByteArray("packed words\n").repeated(40)}}));
        FileModel model;
        model.setThumbnailSize(128);
        for (const auto &[folder, name] : {std::pair{dir.path(), QString("notes.txt")},
                                           std::pair{dir.path() + "/box.zip", QString("inside.txt")}}) {
            model.setFolder(folder);
            QTRY_VERIFY(model.rowOf(name) >= 0);
            const QModelIndex index = model.index(model.rowOf(name), 0);
            index.data(Qt::DecorationRole);
            QTRY_COMPARE(index.data(FileModel::PictureRole).toSizeF(), QSizeF(102 / 128.0, 1));
        }
        ListLook look;
        look.textThumbs = false;
        ListLook::setCurrent(look);
        model.lookChanged();
        model.index(0, 0).data(Qt::DecorationRole);
        QTest::qWait(100);
        QVERIFY(!model.index(0, 0).data(FileModel::PictureRole).isValid());
    }

    // Waveforms and the facts of sounds and videos take seconds a file, so
    // they're made on the media pool, not where pictures' thumbnails are.
    void mediaWorkStaysOffThePicturesPool()
    {
        QThreadPool *pictures = FileModel::workPoolFor("image/jpeg");
        QVERIFY(pictures != MediaWork::pool());
        QCOMPARE(FileModel::workPoolFor("audio/mpeg"), MediaWork::pool());
        QCOMPARE(FileModel::workPoolFor("audio/ogg"), MediaWork::pool());
        QCOMPARE(FileModel::workPoolFor("video/mp4"), MediaWork::pool());
        QCOMPARE(FileModel::workPoolFor("text/plain"), pictures);
        QCOMPARE(FileModel::workPoolFor(QString()), pictures);
    }

    void soundsShowTheirWaveform()
    {
        const LookGuard guard;
        QTemporaryDir dir;
        const QString wav = dir.path() + "/tone.wav";
        writeWav(wav, 2.0); // silent, then loud
        const QList<uchar> peaks = Waveform::peaks(wav);
        if (peaks.isEmpty())
            QSKIP("Qt can't read sound here");
        QCOMPARE(peaks.size(), Waveform::kPeaks);
        QCOMPARE(int(peaks.at(100)), 0);
        QVERIFY(peaks.at(400) > 250);
        // Kept, though not among the thumbnails other programs share, and
        // not for a file that has changed since.
        QVERIFY(!Thumbnails::ownCached(wav, "waveforms").isNull());
        QCOMPARE(Waveform::peaks(wav), peaks);
        setModified(wav, QDateTime::currentDateTime().addDays(-3));
        QVERIFY(Thumbnails::ownCached(wav, "waveforms").isNull());

        const FileFacts facts = FileFacts::read(wav, "audio/x-wav");
        QCOMPARE(facts.text("length"), QString("0:02"));
        write(dir.path() + "/broken.wav", "not sound at all");
        QVERIFY(Waveform::peaks(dir.path() + "/broken.wav").isEmpty());

        FileModel model;
        model.setThumbnailSize(128);
        model.setFolder(dir.path());
        QTRY_COMPARE(model.rowCount(), 2);
        auto shown = [&] {
            const QIcon icon = model.index(model.rowOf("tone.wav"), 0).data(Qt::DecorationRole).value<QIcon>();
            return icon.pixmap(QSize(128, 128), 1.0).toImage();
        };
        // Bars high on the right, where it's loud, and not on the left.
        auto covered = [](const QImage &image, int from, int to) {
            int count = 0;
            for (int x = from; x < to; ++x)
                count += image.pixelColor(x, 40).alpha() > 0;
            return count;
        };

        QTRY_VERIFY(covered(shown(), 70, 118) > 20 && covered(shown(), 10, 58) == 0);

        // In the viewer pane, and a click goes there.
        ViewerPane pane;
        pane.resize(400, 400);
        pane.show();
        pane.showPath(wav);
        QTRY_VERIFY(pane.findChild<WaveformView *>() && pane.findChild<WaveformView *>()->isVisible());
        auto *view = pane.findChild<WaveformView *>();
        QCOMPARE(view->peaks(), peaks);
        QTRY_VERIFY(pane.detailsText().contains("0:02"));
        QSignalSpy seeks(view, &WaveformView::seekRequested);
        QTest::mouseClick(view, Qt::LeftButton, {}, QPoint(view->width() / 2, view->height() / 2));
        QCOMPARE(seeks.count(), 1);
        QVERIFY(qAbs(view->played() - 0.5) < 0.02);
        pane.stop();
    }

    void oggTagsAreRead()
    {
        auto number = [](quint32 value) {
            QByteArray bytes(4, 0);
            qToLittleEndian(value, bytes.data());
            return bytes;
        };
        auto line = [&](const QByteArray &text) { return number(quint32(text.size())) + text; };
        const QByteArray tags = line("maker") + number(4) + line("title=A Song") + line("ARTIST=Someone") +
                                line("TRACKNUMBER=7") + line("genre=Folk");
        for (const QByteArray &start : {QByteArray("\x03vorbis", 7), QByteArray("OpusTags")}) {
            FileFacts facts;
            FileFacts::readOggTags("OggS....." + start + tags, &facts);
            QCOMPARE(facts.title, QString("A Song"));
            QCOMPARE(facts.artist, QString("Someone"));
            QCOMPARE(facts.track, QString("7"));
            QCOMPARE(facts.genre, QString("Folk"));
        }
        // Cut short anywhere, it reads what's there and no further.
        const QByteArray whole = "OggS\x03vorbis" + tags;
        for (int size = 0; size < whole.size(); ++size) {
            FileFacts facts;
            FileFacts::readOggTags(whole.left(size), &facts);
            QVERIFY(facts.genre.isEmpty());
        }
        FileFacts facts;
        FileFacts::readOggTags("OggS\x03vorbis" + number(0xffffffff) + tags, &facts);
        QVERIFY(facts.isEmpty());
        QCOMPARE(FileFacts::lengthText(3765000), QString("1:02:45"));
        QCOMPARE(FileFacts::lengthText(-1), QString());
    }

    void columnsHaveLooksOfTheirOwn()
    {
        const LookGuard guard;
        QTemporaryDir dir;
        write(dir.path() + "/a.txt", "x");
        MainWindow w(dir.path());
        w.resize(1000, 500);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 1);
        QTimer::singleShot(0, &w, [] {
            auto *d = qobject_cast<ColumnLooksDialog *>(QApplication::activeModalWidget());
            QVERIFY(d);
            QCOMPARE(d->findChild<QListWidget *>("columns")->currentRow(), int(Column::Size));
            auto *title = d->findChild<QLineEdit *>("title");
            QTest::keyClicks(title, "Bytes");
            auto *color = d->findChild<QComboBox *>("color");
            color->setCurrentIndex(1);
            auto *align = d->findChild<QComboBox *>("align");
            align->setCurrentIndex(align->findData(int(ColumnLook::Align::Left)));
            d->findChild<QSpinBox *>("width")->setValue(5);
            // Another column shows its own, and this one's are kept.
            d->findChild<QListWidget *>("columns")->setCurrentRow(int(Column::Type));
            QCOMPARE(title->text(), QString());
            d->findChild<QListWidget *>("columns")->setCurrentRow(int(Column::Size));
            QCOMPARE(title->text(), QString("Bytes"));
            d->accept();
        });
        w.editColumnLooks(int(Column::Size));
        const ColumnLook look = w.tabOptions().look.column(Column::Size);
        QCOMPARE(look.title, QString("Bytes"));
        QCOMPARE(look.width, 20); // never too narrow to see
        QCOMPARE(w.tabOptions().look.columns.size(), 1);
        const FileModel *model = tab->model();
        QCOMPARE(model->headerData(int(Column::Size), Qt::Horizontal).toString(), QString("Bytes"));
        QCOMPARE(model->headerData(int(Column::Size), Qt::Horizontal, Qt::TextAlignmentRole).toInt(),
                 int(Qt::AlignLeft | Qt::AlignVCenter));
        // The text in the column takes the colour, at the left.
        const QColor color = Theme::hueColor(Theme::hueNames().first());
        const QModelIndex cell = tab->proxy()->index(0, int(Column::Size));
        const QRect r = tab->detailsView()->visualRect(cell);
        tab->selectNone();
        const QImage shot = tab->detailsView()->viewport()->grab(r).toImage();
        auto near = [&](const QColor &c) {
            return qAbs(c.red() - color.red()) + qAbs(c.green() - color.green()) + qAbs(c.blue() - color.blue()) < 90;
        };
        int left = 0, right = 0;
        for (int y = 0; y < shot.height(); ++y)
            for (int x = 0; x < shot.width(); ++x)
                if (near(shot.pixelColor(x, y)))
                    (x < shot.width() * 3 / 4 ? left : right)++;
        QVERIFY(left > 0);
        QCOMPARE(right, 0);
        // The first click sorts the other way round.
        TabOptions options = w.tabOptions();
        options.look.columns[Column::Size].reverseFirst = true;
        w.setTabOptions(options);
        tab->sortByHeading(Column::Size);
        QVERIFY(!tab->format().reverse);
        // Turned on afresh, it has the width asked for.
        options.look.columns[Column::Size].width = 222;
        w.setTabOptions(options);
        tab->setColumnVisible(Column::Size, false);
        tab->setColumnVisible(Column::Size, true);
        QCOMPARE(tab->detailsView()->header()->sectionSize(int(Column::Size)), 222);
    }

    void graphsCompareSizesAndDates()
    {
        QTemporaryDir dir;
        write(dir.path() + "/big.bin", QByteArray(1000, 'x'));
        write(dir.path() + "/half.bin", QByteArray(500, 'x'));
        write(dir.path() + "/none.bin", "");
        QDir(dir.path()).mkdir("folder");
        const QDateTime now = QDateTime::currentDateTime();
        setModified(dir.path() + "/big.bin", now.addDays(-10));
        setModified(dir.path() + "/half.bin", now.addDays(-5));
        setModified(dir.path() + "/none.bin", now);
        FileModel model;
        FileSortProxy proxy(&model);
        model.setFolder(dir.path());
        QTRY_COMPARE(proxy.rowCount(), 4);
        auto share = [&](const char *name, Column column) {
            return proxy.share(proxy.mapFromSource(model.index(model.rowOf(name), int(column))));
        };
        QCOMPARE(share("big.bin", Column::Size), 1.0);
        QCOMPARE(share("half.bin", Column::Size), 0.5);
        QCOMPARE(share("none.bin", Column::Size), 0.0);
        QCOMPARE(share("folder", Column::Size), -1.0); // not added up
        QCOMPARE(share("big.bin", Column::Type), -1.0);
        QVERIFY(qAbs(share("half.bin", Column::Modified) - 0.5) < 0.01);
        QCOMPARE(share("big.bin", Column::Modified), 0.02);
        // The scale follows the list.
        write(dir.path() + "/bigger.bin", QByteArray(2000, 'x'));
        model.refresh();
        QTRY_COMPARE(share("big.bin", Column::Size), 0.5);

        // Drawn behind the text, in proportion.
        const LookGuard guard;
        FolderTab tab(dir.path());
        tab.resize(900, 400);
        tab.show();
        QVERIFY(QTest::qWaitForWindowExposed(&tab));
        QTRY_COMPARE(tab.itemCount(), 5);
        tab.selectNone();
        tab.detailsView()->header()->resizeSection(int(Column::Size), 300);
        auto length = [&](const char *name) {
            const QModelIndex index =
                tab.proxy()->mapFromSource(tab.model()->index(tab.model()->rowOf(name), int(Column::Size)));
            const QImage shot = tab.detailsView()->viewport()->grab(tab.detailsView()->visualRect(index)).toImage();
            // From where the bar starts to where it ends; the text is at the
            // far right, whatever the font.
            const QColor background = shot.pixelColor(0, 3);
            const int start = int(3 * tab.devicePixelRatioF());
            int x = start;
            while (x < shot.width() && shot.pixelColor(x, 3) != background)
                ++x;
            return double(x - start) / shot.width();
        };
        QCOMPARE(length("bigger.bin"), 0.0);
        ListLook look;
        look.graphs = true;
        ListLook::setCurrent(look);
        tab.applyLook();
        QVERIFY(length("bigger.bin") > 0.9);
        QVERIFY(qAbs(length("big.bin") - 0.5) < 0.05);
    }

    void recentDaysHaveNames()
    {
        const LookGuard guard;
        const QLocale before;
        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedKingdom));
        ListLook look;
        const QDate today(2026, 12, 10); // a Thursday
        auto at = [&](int daysAgo) {
            return look.dateText(QDateTime(today.addDays(-daysAgo), QTime(9, 5, 7, 42)), today);
        };
        QCOMPARE(at(0), QString("10/12/2026 09:05"));
        look.friendlyDates = true;
        QCOMPARE(at(0), QString("Today 09:05"));
        QCOMPARE(at(1), QString("Yesterday 09:05"));
        QCOMPARE(at(2), QString("Tuesday 09:05"));
        QCOMPARE(at(6), QString("Friday 09:05"));
        QCOMPARE(at(7), QString("03/12/2026 09:05")); // Thursday would be unclear
        QCOMPARE(at(-1), QString("11/12/2026 09:05"));
        look.seconds = ListLook::Seconds::Whole;
        QCOMPARE(at(0), QString("Today 09:05:07"));
        look.friendlyDates = false;
        look.seconds = ListLook::Seconds::Thousandths;
        QCOMPARE(at(0), QString("10/12/2026 09:05:07.042"));
        QCOMPARE(look.dateText(QDateTime(), today), QString());
        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
        look.seconds = ListLook::Seconds::Whole;
        QVERIFY2(at(0).contains(":05:07") && at(0).contains("AM"), qPrintable(at(0)));
        QLocale::setDefault(before);

        // At midnight the lists write them again.
        QTemporaryDir dir;
        write(dir.path() + "/a.txt", "x");
        MainWindow w(dir.path());
        TabOptions options = w.tabOptions();
        options.look.friendlyDates = true;
        w.setTabOptions(options);
        QTRY_COMPARE(w.activeTab()->itemCount(), 1);
        QVERIFY(w.activeTab()->model()->text(0, Column::Modified).startsWith("Today "));
        QSignalSpy changed(w.activeTab()->model(), &FileModel::dataChanged);
        w.checkDay(QDate::currentDate());
        QCOMPARE(changed.count(), 0);
        w.checkDay(QDate::currentDate().addDays(1));
        QCOMPARE(changed.count(), 1);
    }

    void listsCanHaveLinesAndStripes()
    {
        const LookGuard guard;
        QTemporaryDir dir;
        for (const char *name : {"a", "b", "c", "d"})
            write(dir.path() + "/" + name, "");
        FolderTab tab(dir.path());
        tab.resize(900, 400);
        tab.show();
        QVERIFY(QTest::qWaitForWindowExposed(&tab));
        QTRY_COMPARE(tab.itemCount(), 4);
        tab.selectNone();
        // How many colours differ from the background along a row's bottom
        // edge and a column's right edge, where there's never any text.
        QHeaderView *header = tab.detailsView()->header();
        auto lines = [&] {
            const QImage shot = tab.detailsView()->viewport()->grab().toImage();
            const double ratio = tab.devicePixelRatioF();
            const QRect row = tab.detailsView()->visualRect(tab.proxy()->index(1, int(Column::Type)));
            const int right = header->sectionViewportPosition(int(Column::Type)) +
                              header->sectionSize(int(Column::Type)) - 1;
            const QColor background = shot.pixelColor(shot.width() - 1, shot.height() - 1);
            int along = 0, down = 0;
            for (int x = row.left() + 4; x < row.right() - 4; ++x)
                along += shot.pixelColor(int(x * ratio), int(row.bottom() * ratio)) != background;
            for (int y = row.top() + 2; y < row.bottom() - 2; ++y)
                down += shot.pixelColor(int(right * ratio), int(y * ratio)) != background;
            return std::pair(along, down);
        };
        QCOMPARE(lines(), std::pair(0, 0));
        ListLook look;
        look.rowLines = ListLook::Line::Solid;
        ListLook::setCurrent(look);
        tab.applyLook();
        const int width = lines().first;
        QVERIFY(width > 40);
        QCOMPARE(lines().second, 0);
        look.rowLines = ListLook::Line::Dots;
        look.columnLines = ListLook::Line::Solid;
        ListLook::setCurrent(look);
        tab.applyLook();
        QVERIFY(lines().first > 0 && lines().first < width);
        QVERIFY(lines().second > 8);
        look = {};
        look.shadeRows = true;
        ListLook::setCurrent(look);
        tab.applyLook();
        QVERIFY(tab.detailsView()->alternatingRowColors());
    }

    void namesAloneCanBeHighlighted()
    {
        const LookGuard guard;
        QTemporaryDir dir;
        for (const char *name : {"a", "b", "c"})
            write(dir.path() + "/" + name, "");
        FolderTab tab(dir.path());
        tab.resize(900, 400);
        tab.show();
        QVERIFY(QTest::qWaitForWindowExposed(&tab));
        QTRY_COMPARE(tab.itemCount(), 3);
        QWidget *list = tab.detailsView()->viewport();
        const auto place = [&](int row, Column column) {
            return tab.detailsView()->visualRect(tab.proxy()->index(row, int(column))).center();
        };
        tab.selectNone();
        QTest::mouseClick(list, Qt::LeftButton, {}, place(1, Column::Type));
        QCOMPARE(tab.selectedCount(), 1);
        ListLook look;
        look.fullRow = false;
        ListLook::setCurrent(look);
        tab.applyLook();
        QTest::mouseClick(list, Qt::LeftButton, {}, place(1, Column::Type));
        QCOMPARE(tab.selectedCount(), 0);
        const QRect name = tab.detailsView()->visualRect(tab.proxy()->index(1, 0));
        QTest::mouseClick(list, Qt::LeftButton, {}, QPoint(name.left() + 10, name.center().y()));
        QCOMPARE(tab.selectedCount(), 1);
        // The rest of the row stays unmarked.
        const QImage shot = list->grab().toImage();
        const double ratio = tab.devicePixelRatioF();
        auto colorAt = [&](int row, Column column) {
            const QRect r = tab.detailsView()->visualRect(tab.proxy()->index(row, int(column)));
            return shot.pixelColor(int((r.right() - 3) * ratio), int((r.top() + 3) * ratio));
        };
        QCOMPARE(colorAt(1, Column::Type), colorAt(2, Column::Type));
        QCOMPARE(colorAt(1, Column::Name), colorAt(2, Column::Name));
        QVERIFY(shot.pixelColor(int((name.left() + 8) * ratio), int((name.top() + 3) * ratio)) !=
                colorAt(2, Column::Name));
    }

    void boxesTickItems()
    {
        const LookGuard guard;
        QTemporaryDir dir;
        for (const char *name : {"a", "b", "c"})
            write(dir.path() + "/" + name, "");
        FileModel::setShowParent(true);
        const auto off = qScopeGuard([] { FileModel::setShowParent(false); });
        FolderTab tab(dir.path());
        tab.resize(700, 500);
        tab.show();
        QVERIFY(QTest::qWaitForWindowExposed(&tab));
        QTRY_COMPARE(tab.itemCount(), 3);
        ListLook look;
        look.tickBoxes = true;
        ListLook::setCurrent(look);
        tab.applyLook();
        for (int m = 0; m < int(ViewFormat::Mode::Count); ++m) {
            tab.setViewMode(ViewFormat::Mode(m));
            tab.selectNone();
            QAbstractItemView *view = tab.fileView();
            auto tick = [&](const char *name) {
                const QModelIndex index = tab.proxy()->mapFromSource(tab.model()->index(tab.model()->rowOf(name), 0));
                view->scrollTo(index);
                const QRect box = tab.tickRect(index);
                QVERIFY2(!box.isEmpty() && view->viewport()->rect().contains(box), qPrintable(QString::number(m)));
                QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, box.center());
            };
            // No Ctrl needed to add, nor to take away.
            tick("a");
            tick("c");
            QCOMPARE(namesOf(tab.selectedPaths()), toSet({"a", "c"}));
            tick("a");
            QCOMPARE(namesOf(tab.selectedPaths()), toSet({"c"}));
        }
        QVERIFY(tab.tickRect(tab.proxy()->mapFromSource(tab.model()->index(tab.model()->rowOf(".."), 0))).isEmpty());
    }

    void tilesShowTheDetailsChosen()
    {
        const LookGuard guard;
        QTemporaryDir dir;
        QImage image(30, 20, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(dir.path() + "/red.png"));
        write(dir.path() + "/notes.txt", "hello");
        QDir(dir.path()).mkdir("folder");
        FileModel model;
        FileSortProxy proxy(&model);
        TileDelegate delegate(&proxy);
        model.setFolder(dir.path());
        QTRY_COMPARE(model.rowCount(), 3);
        auto lines = [&](const char *name) { return delegate.lines(model.rowOf(name)); };
        QCOMPARE(lines("notes.txt"), (QStringList{"notes.txt", model.text(model.rowOf("notes.txt"), Column::Type),
                                                  FileModel::sizeText(5)}));
        QCOMPARE(lines("folder").size(), 3);
        const QFontMetrics metrics((QFont()));
        const int usual = TileDelegate::tileSize(metrics).height();

        QMap<QString, QStringList> fields;
        {
            DetailFieldsDialog dialog("Tiles", "About", {}, &DetailFields::usualTile, 5);
            QVERIFY(dialog.fields().isEmpty()); // only what differs is kept
            auto *kind = dialog.findChild<QComboBox *>("kind");
            kind->setCurrentIndex(kind->findData("picture"));
            auto *list = dialog.findChild<QListWidget *>("fields");
            int ticked = 0;
            for (int i = 0; i < list->count(); ++i) {
                QListWidgetItem *item = list->item(i);
                const QString id = item->data(Qt::UserRole).toString();
                if (id == "dimensions")
                    item->setCheckState(Qt::Checked);
                else if (id == "type")
                    item->setCheckState(Qt::Unchecked);
                ticked += item->checkState() == Qt::Checked;
            }
            QCOMPARE(ticked, 2);
            // No more than fit.
            for (int i = 0; i < list->count(); ++i)
                if (list->item(i)->flags() & Qt::ItemIsEnabled)
                    list->item(i)->setCheckState(Qt::Checked);
            fields = dialog.fields();
            QCOMPARE(fields.value("picture").size(), 5);
            kind->setCurrentIndex(kind->findData("folder"));
            for (int i = 0; i < list->count(); ++i)
                QVERIFY(!DetailFields::isFact(list->item(i)->data(Qt::UserRole).toString()));
        }
        ListLook look;
        look.tileFields = {{"picture", {"dimensions", "size", "artist", "type", "modified"}}, {"folder", {}}};
        ListLook::setCurrent(look);
        QTRY_COMPARE(lines("red.png").value(1), QString("30 × 20"));
        QCOMPARE(lines("red.png").size(), 5); // it has no artist
        QCOMPARE(lines("folder"), QStringList{"folder"});
        QVERIFY(TileDelegate::tileSize(metrics).height() > usual);
    }

    void tipsShowTheDetailsChosen()
    {
        const LookGuard guard;
        QTemporaryDir dir;
        QImage image(30, 20, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(dir.path() + "/red.png"));
        FileModel model;
        model.setFolder(dir.path());
        QTRY_COMPARE(model.rowCount(), 1);
        ListLook look;
        look.tipFields.insert("picture", {"dimensions"});
        ListLook::setCurrent(look);
        FileModel::setDetailTips(true);
        const auto off = qScopeGuard([] { FileModel::setDetailTips(false); });
        QSignalSpy read(&model, &FileModel::factsRead);
        QCOMPARE(model.index(0, 0).data(Qt::ToolTipRole).toString(), QString("red.png")); // still being read
        QTRY_COMPARE(read.count(), 1);
        QCOMPARE(model.index(0, 0).data(Qt::ToolTipRole).toString(), QString("red.png\nDimensions: 30 × 20"));
        // Read again once the file changes.
        QVERIFY(image.scaled(60, 40).save(dir.path() + "/red.png"));
        setModified(dir.path() + "/red.png", QDateTime::currentDateTime().addSecs(-100));
        model.refresh();
        QTRY_COMPARE(model.index(0, 0).data(Qt::ToolTipRole).toString(), QString("red.png\nDimensions: 60 × 40"));
    }

    void namesCanBeShownTidier()
    {
        const LookGuard guard;
        ListLook look;
        const QString text = "text/plain";
        QCOMPARE(look.shownName("HOLIDAY.JPG", false, "image/jpeg"), QString("HOLIDAY.JPG"));
        look.hideExtensions = ListLook::HideExtensions::All;
        QCOMPARE(look.shownName("notes.txt", false, text), QString("notes"));
        QCOMPARE(look.shownName("v1.2", true, "inode/directory"), QString("v1.2"));
        QCOMPARE(look.shownName(".bashrc", false, text), QString(".bashrc"));
        // A program can't pass for a picture.
        QCOMPARE(look.shownName("photo.jpg.sh", false, "application/x-shellscript"), QString("photo.jpg.sh"));
        QCOMPARE(look.shownName("photo.jpg.desktop", false, "application/x-desktop"), QString("photo.jpg.desktop"));
        look.hideExtensions = ListLook::HideExtensions::Listed;
        look.hiddenExtensions = "*.md, .TXT";
        QCOMPARE(look.shownName("notes.txt", false, text), QString("notes"));
        QCOMPARE(look.shownName("photo.jpg", false, "image/jpeg"), QString("photo.jpg"));
        look = {};
        look.tameCapitals = true;
        QCOMPARE(look.shownName("HOLIDAY.JPG", false, "image/jpeg"), QString("Holiday.jpg"));
        QCOMPARE(look.shownName("README.txt", false, text), QString("README.txt"));
        QCOMPARE(look.shownName("123", false, text), QString("123"));
        look = {};
        look.stripMarks = true;
        QCOMPARE(look.shownName(QString("a") + QChar(0x202E) + "txt.exe", false, text), QString("atxt.exe"));

        // Only shown: the real name is what's renamed, found and copied.
        QTemporaryDir dir;
        write(dir.path() + "/notes.txt", "x");
        look = {};
        look.hideExtensions = ListLook::HideExtensions::All;
        ListLook::setCurrent(look);
        FolderTab tab(dir.path());
        QTRY_COMPARE(tab.itemCount(), 1);
        const QModelIndex index = tab.model()->index(0, 0);
        QCOMPARE(index.data().toString(), QString("notes"));
        QCOMPARE(index.data(Qt::EditRole).toString(), QString("notes.txt"));
        QCOMPARE(tab.columnsText(false, false, 0), QString("notes.txt"));
        tab.selectNames({"notes.txt"});
        QTRY_COMPARE(namesOf(tab.selectedPaths()), toSet({"notes.txt"}));
    }

    void columnsAreCopiedAsTables()
    {
        QTemporaryDir dir;
        write(dir.path() + "/a, \"b\".txt", "12345");
        write(dir.path() + "/c\td", "");
        MainWindow w(dir.path());
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 2);
        for (int c = 1; c < Columns::count(); ++c)
            tab->setColumnVisible(Column(c), Column(c) == Column::Size);
        const QString five = FileModel::sizeText(5), none = FileModel::sizeText(0);
        // Everything when nothing is selected.
        QCOMPARE(tab->columnsText(false, true),
                 "Name\tSize\na, \"b\".txt\t" + five + "\nc d\t" + none);
        QCOMPARE(tab->columnsText(true, false), "\"a, \"\"b\"\".txt\"," + five + "\nc\td," + none);
        tab->selectNames({"c\td"});
        QTRY_COMPARE(tab->selectedCount(), 1);
        QCOMPARE(tab->columnsText(true, false), "c\td," + none);
        QCOMPARE(tab->columnsText(false, false, int(Column::Size)), none);
        w.copyColumns(tab, true);
        QCOMPARE(QGuiApplication::clipboard()->text(), "Name,Size\nc\td," + none);
        w.copyColumns(tab, false, int(Column::Size));
        QCOMPARE(QGuiApplication::clipboard()->text(), none);
    }

    void sortingSkipsLeadingWords()
    {
        QTemporaryDir dir;
        for (auto name : {"The Wall", "Animals", "a saucerful", "Theory", "Zebra", "The"})
            write(dir.path() + "/" + name, "x");
        // A link to a folder is sorted among the folders (SORT-07).
        QDir(dir.path()).mkdir("real");
        QVERIFY(QFile::link(dir.path() + "/real", dir.path() + "/zlink"));
        FileModel model;
        FileSortProxy proxy(&model);
        model.setFolder(dir.path());
        QTRY_COMPARE(model.rowCount(), 8);
        auto order = [&] {
            QStringList names;
            for (int r = 0; r < proxy.rowCount(); ++r)
                names << proxy.index(r, 0).data().toString();
            return names;
        };
        proxy.sort(int(Column::Name), Qt::AscendingOrder);
        QCOMPARE(order(), (QStringList{"real", "zlink", "a saucerful", "Animals", "The", "The Wall", "Theory", "Zebra"}));
        FileModel::SortOptions options;
        options.skipWords = {"The", "A"};
        model.setSortOptions(options);
        proxy.resort();
        QCOMPARE(order(), (QStringList{"real", "zlink", "Animals", "a saucerful", "The", "Theory", "The Wall", "Zebra"}));
    }

    // --- File operations (COPY-01, COPY-02, DEL-01) -----------------------

    void freeNamesKeepTheExtension()
    {
        QTemporaryDir dir;
        write(dir.path() + "/photo.jpg", "x");
        write(dir.path() + "/photo (2).jpg", "x");
        QCOMPARE(FileOperation::freeName(dir.path(), "photo.jpg"), QString("photo (3).jpg"));
        QCOMPARE(FileOperation::freeName(dir.path(), ".bashrc"), QString(".bashrc (2)"));
        QCOMPARE(FileOperation::freeName(dir.path(), "notes"), QString("notes (2)"));
    }

    void copyKeepsTreesLinksAndTimes()
    {
        QTemporaryDir dir;
        const QString src = dir.path() + "/src";
        QDir().mkpath(src + "/sub/deeper");
        write(src + "/a.txt", "alpha");
        write(src + "/sub/deeper/b.txt", "bravo");
        QVERIFY(QFile::link("a.txt", src + "/link"));
        const QDateTime old = QDateTime::currentDateTime().addDays(-3);
        {
            QFile f(src + "/a.txt");
            QVERIFY(f.open(QIODevice::ReadWrite));
            QVERIFY(f.setFileTime(old, QFileDevice::FileModificationTime));
        }

        // The destination doesn't exist yet and is created.
        const QString dest = dir.path() + "/out/new";
        FileOperation op(FileOperation::Kind::Copy, {src}, dest);
        QSignalSpy progress(&op, &FileOperation::progress);
        op.run();
        QVERIFY2(op.errors().isEmpty(), qPrintable(op.errors().join('\n')));
        QCOMPARE(op.created(), QStringList{dest + "/src"});
        QCOMPARE(read(dest + "/src/a.txt"), QByteArray("alpha"));
        QCOMPARE(read(dest + "/src/sub/deeper/b.txt"), QByteArray("bravo"));
        QCOMPARE(QFileInfo(dest + "/src/link").symLinkTarget(), dest + "/src/a.txt");
        QCOMPARE(QFile::symLinkTarget(dest + "/src/link"), QFileInfo(dest + "/src/a.txt").absoluteFilePath());
        QCOMPARE(QFileInfo(dest + "/src/a.txt").lastModified().toSecsSinceEpoch(), old.toSecsSinceEpoch());
        QVERIFY(QFileInfo::exists(src + "/a.txt"));
        QVERIFY(!progress.isEmpty());
        QCOMPARE(progress.last().at(0).toLongLong(), progress.last().at(1).toLongLong());
        QCOMPARE(progress.last().at(1).toLongLong(), qint64(10));
    }

    // COPY-05.
    void copiesKeepNotesAndOwners()
    {
        QTemporaryDir dir;
        const QString src = dir.path() + "/src", sub = src + "/sub", file = sub + "/a.txt", link = src + "/link";
        QDir().mkpath(sub);
        write(file, "alpha");
        QVERIFY(QFile::link("sub/a.txt", link));
        auto path = [](const QString &p) { return QFile::encodeName(p); };
        auto set = [&](const QString &p, const char *name, const QByteArray &value) {
            return ::lsetxattr(path(p).constData(), name, value.constData(), value.size(), 0) == 0;
        };
        auto get = [&](const QString &p, const char *name) {
            QByteArray value(4096, '\0');
            const ssize_t n = ::lgetxattr(path(p).constData(), name, value.data(), value.size());
            return n < 0 ? QByteArray("none") : value.left(n);
        };
        auto statOf = [&](const QString &p) {
            struct stat st {};
            ::lstat(path(p).constData(), &st);
            return st;
        };
        if (!set(file, "user.xdg.tags", "red,blue"))
            QSKIP("No extended attributes here");
        QVERIFY(set(file, "user.empty", ""));
        QVERIFY(set(file, "user.binary", QByteArray("a\0b", 3)));
        QVERIFY(set(sub, "user.xdg.comment", "on a folder"));
        // Someone else may read and write the file; its group may not.
        auto acl = [](std::initializer_list<std::array<quint32, 3>> entries) {
            QByteArray list(4, '\0');
            qToLittleEndian<quint32>(2, list.data());
            for (const auto &[tag, perm, id] : entries) {
                QByteArray e(8, '\0');
                qToLittleEndian<quint16>(tag, e.data());
                qToLittleEndian<quint16>(perm, e.data() + 2);
                qToLittleEndian<quint32>(id, e.data() + 4);
                list += e;
            }
            return list;
        };
        constexpr quint32 kNobody = 0xffffffff;
        const QByteArray list = acl({{0x01, 6, kNobody}, {0x02, 6, 12345}, {0x04, 0, kNobody}, {0x10, 6, kNobody}, {0x20, 0, kNobody}});
        const char *const kList = "system.posix_acl_access";
        const char *const kHanded = "system.posix_acl_default";
        const bool lists = set(file, kList, list) && set(sub, kHanded, list);
        if (lists)
            QCOMPARE(statOf(file).st_mode & 0777, mode_t(0660));
        // Read-only, and a link with a date of its own.
        const QString readOnly = src + "/read-only.txt";
        write(readOnly, "r");
        QVERIFY(set(readOnly, "user.xdg.tags", "kept"));
        ::chmod(path(readOnly).constData(), 0440);
        const struct timespec old[2] = {{1000000000, 0}, {1000000000, 0}};
        ::utimensat(AT_FDCWD, path(link).constData(), old, AT_SYMLINK_NOFOLLOW);
        // A group of the user's other than the usual one, if there is any.
        gid_t other = ::getgid();
        for (const auto &[id, name] : Attributes::userGroups())
            if (id != ::getgid() && ::lchown(path(file).constData(), uid_t(-1), id) == 0) {
                other = id;
                break;
            }
        ::chmod(path(readOnly).constData(), 06750);

        auto copy = [&](const QString &to, FileOperation::Keep keep) {
            FileOperation op(FileOperation::Kind::Copy, {src}, dir.path() + to);
            op.setKeep(keep);
            op.run();
            QVERIFY2(op.errors().isEmpty(), qPrintable(op.errors().join('\n')));
        };
        // As it starts: notes, but the copy is the user's own, and the group
        // isn't let in by what the list allowed others.
        copy("/usual", {});
        QString out = dir.path() + "/usual/src";
        QCOMPARE(get(out + "/sub/a.txt", "user.xdg.tags"), QByteArray("red,blue"));
        QCOMPARE(get(out + "/sub/a.txt", "user.empty"), QByteArray());
        QCOMPARE(get(out + "/sub/a.txt", "user.binary"), QByteArray("a\0b", 3));
        QCOMPARE(get(out + "/sub", "user.xdg.comment"), QByteArray("on a folder"));
        QCOMPARE(get(out + "/read-only.txt", "user.xdg.tags"), QByteArray("kept"));
        QCOMPARE(statOf(out + "/link").st_mtim.tv_sec, time_t(1000000000));
        QCOMPARE(statOf(out + "/sub/a.txt").st_gid, ::getgid());
        // Still the same owner and group, so it runs as them.
        QCOMPARE(statOf(out + "/read-only.txt").st_mode & 07777, mode_t(06750));
        if (lists) {
            QCOMPARE(get(out + "/sub/a.txt", kList), QByteArray("none"));
            QCOMPARE(get(out + "/sub", kHanded), QByteArray("none"));
            QCOMPARE(statOf(out + "/sub/a.txt").st_mode & 0777, mode_t(0600));
        }
        // Not even the notes.
        copy("/bare", {false, false});
        QCOMPARE(get(dir.path() + "/bare/src/sub/a.txt", "user.xdg.tags"), QByteArray("none"));
        // Everything, over what the new folder hands down.
        QDir().mkpath(dir.path() + "/all");
        const QByteArray wide = acl({{0x01, 7, kNobody}, {0x02, 7, 54321}, {0x04, 7, kNobody}, {0x10, 7, kNobody}, {0x20, 7, kNobody}});
        if (lists)
            QVERIFY(set(dir.path() + "/all", kHanded, wide));
        copy("/all", {true, true});
        out = dir.path() + "/all/src";
        QCOMPARE(statOf(out + "/sub/a.txt").st_gid, other);
        if (lists) {
            QCOMPARE(get(out + "/sub/a.txt", kList), list);
            QCOMPARE(get(out + "/sub", kHanded), list);
            QCOMPARE(get(out + "/read-only.txt", kList), QByteArray("none"));
            QCOMPARE(get(out, kHanded), QByteArray("none"));
        }
        // Run as a group the copy doesn't have: not any more.
        if (other != ::getgid()) {
            ::chmod(path(file).constData(), 02660);
            copy("/again", {});
            QCOMPARE(statOf(dir.path() + "/again/src/sub/a.txt").st_mode & 07000, mode_t(0));
            copy("/group", {true, true});
            QCOMPARE(statOf(dir.path() + "/group/src/sub/a.txt").st_mode & 07000, mode_t(02000));
        }

        // Kept the way cp -a keeps them.
        if (!QStandardPaths::findExecutable("cp").isEmpty() && !QStandardPaths::findExecutable("getfattr").isEmpty()) {
            QDir().mkpath(dir.path() + "/cp");
            QCOMPARE(QProcess::execute("cp", {"-a", src, dir.path() + "/cp/"}), 0);
            auto dump = [](const QString &folder) {
                QProcess p;
                p.setWorkingDirectory(folder);
                p.start("sh", {"-c", "getfattr -Rhd -m - src | sort; find src -printf '%p %m %U %G %s %T@ %l\\n' | sort"});
                p.waitForFinished();
                return p.readAllStandardOutput();
            };
            copy("/mine", {true, true});
            const QByteArray theirs = dump(dir.path() + "/cp");
            QVERIFY(theirs.contains("user.xdg.tags"));
            QCOMPARE(dump(dir.path() + "/mine"), theirs);
        }

        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        TabOptions options;
        QVERIFY(options.keepNotes && !options.keepOwner);
        options.keepNotes = false;
        options.keepOwner = true;
        options.save(settings);
        QVERIFY(!TabOptions::load(settings).keepNotes && TabOptions::load(settings).keepOwner);
    }

    // Moved to another drive, a file keeps what it would within one,
    // whatever copies keep.
    void movesBetweenDrivesKeepEverything()
    {
        QTemporaryDir here;
        QTemporaryDir there("/dev/shm/cargohatch-XXXXXX");
        struct stat a {}, b {};
        if (!there.isValid() || ::stat(QFile::encodeName(here.path()).constData(), &a) != 0 ||
            ::stat(QFile::encodeName(there.path()).constData(), &b) != 0 || a.st_dev == b.st_dev)
            QSKIP("No second drive here");
        write(here.path() + "/a.txt", "alpha");
        const QByteArray from = QFile::encodeName(here.path() + "/a.txt");
        const QByteArray to = QFile::encodeName(there.path() + "/a.txt");
        const bool notes = ::setxattr(from.constData(), "user.xdg.tags", "red", 3, 0) == 0 &&
                           ::setxattr(QFile::encodeName(there.path()).constData(), "user.x", "y", 1, 0) == 0;
        if (!notes)
            QSKIP("No extended attributes here");
        FileOperation op(FileOperation::Kind::Move, {here.path() + "/a.txt"}, there.path());
        op.setKeep({false, false});
        op.run();
        QVERIFY2(op.errors().isEmpty(), qPrintable(op.errors().join('\n')));
        QVERIFY(!QFile::exists(here.path() + "/a.txt"));
        char value[8] = {};
        QCOMPARE(::getxattr(to.constData(), "user.xdg.tags", value, sizeof value), ssize_t(3));
        QCOMPARE(QByteArray(value), QByteArray("red"));
    }

    // IDEA-48: new files aren't waited for one by one, but what could be
    // lost is.
    void copiesWaitForTheDriveWhenItMatters()
    {
        using namespace FileOpsDetail;
        const auto back = qScopeGuard([] { setSettle(std::nullopt); });
        QTemporaryDir dir;
        const QString src = dir.path() + "/src";
        QDir().mkpath(src);
        for (int i = 0; i < 20; ++i)
            write(src + QString("/f%1").arg(i), QByteArray(1000 + i, 'x'));
        auto run = [&](FileOperation::Kind kind, const QStringList &from, const QString &to, WhenExists taken = WhenExists::Skip) {
            waits().files = waits().drives = 0;
            FileOperation op(kind, from, dir.path() + to);
            op.setWhenExists(taken);
            op.run();
            QVERIFY2(op.errors().isEmpty(), qPrintable(op.errors().join('\n')));
        };
        using Kind = FileOperation::Kind;
        setSettle(Settle::Never);
        run(Kind::Copy, {src}, "/inside");
        QCOMPARE(waits().files, 0);
        QCOMPARE(waits().drives, 0);
        QCOMPARE(read(dir.path() + "/inside/src/f7"), QByteArray(1007, 'x'));
        // Nothing is left beside them.
        QCOMPARE(QDir(dir.path() + "/inside/src").entryList(QDir::Files | QDir::Hidden).size(), 20);
        // Replacing what's there: the old one goes only once the new one is
        // safe.
        run(Kind::Copy, {src}, "/inside", WhenExists::Replace);
        QCOMPARE(waits().files, 20);
        // One that can be pulled out: at the end, whatever else.
        setSettle(Settle::InBatches);
        run(Kind::Copy, {src}, "/stick");
        QCOMPARE(waits().files, 0);
        QVERIFY(waits().drives >= 1);
        // A share: each.
        setSettle(Settle::EachFile);
        run(Kind::Copy, {src}, "/share");
        QCOMPARE(waits().files, 20);
        QCOMPARE(waits().drives, 0);
        setSettle(Settle::Never);
        // Moved to another drive, where the originals go.
        QTemporaryDir other("/dev/shm/cargohatch-XXXXXX");
        struct stat a {}, b {};
        ::stat(QFile::encodeName(dir.path()).constData(), &a);
        if (other.isValid() && ::stat(QFile::encodeName(other.path()).constData(), &b) == 0 && a.st_dev != b.st_dev) {
            waits().files = 0;
            FileOperation op(Kind::Move, {dir.path() + "/share/src"}, other.path());
            op.run();
            QVERIFY(op.errors().isEmpty());
            QCOMPARE(waits().files, 20);
            QVERIFY(!QFileInfo::exists(dir.path() + "/share/src"));
        }
        // Stopped part way, what's been copied is still seen to.
        setSettle(Settle::InBatches);
        waits().drives = 0;
        FileOperation op(Kind::Copy, {src}, dir.path() + "/stopped");
        connect(&op, &FileOperation::fileStarted, &op, [&op](int number) {
            if (number == 5)
                op.cancel();
        });
        op.run();
        QVERIFY(QFileInfo::exists(dir.path() + "/stopped/src"));
        QVERIFY(waits().drives >= 1);
        setSettle(std::nullopt);
        QCOMPARE(settleFor(QDir::homePath()), FolderSize::isNetwork(QDir::homePath()) ? Settle::EachFile : Settle::Never);

        // A new file is for whoever usually may read one, however it's
        // written; and a name taken in the meantime isn't written over.
        const QString plain = dir.path() + "/plain", fresh = dir.path() + "/fresh";
        write(plain, "p");
        {
            NewFile file(fresh, false);
            QVERIFY(file.open());
            file.device().write("new");
            QVERIFY(!QFileInfo::exists(fresh));
            QVERIFY(file.commit());
        }
        QCOMPARE(read(fresh), QByteArray("new"));
        QCOMPARE(QFileInfo(fresh).permissions(), QFileInfo(plain).permissions());
        {
            NewFile file(dir.path() + "/late", false);
            QVERIFY(file.open());
            file.device().write("mine");
            write(dir.path() + "/late", "theirs");
            QVERIFY(!file.commit());
        }
        QCOMPARE(read(dir.path() + "/late"), QByteArray("theirs"));
        {
            NewFile file(dir.path() + "/never", false);
            QVERIFY(file.open());
            file.device().write("half");
        }
        QCOMPARE(QDir(dir.path()).entryList({"never*", "late.*"}, QDir::Files | QDir::Hidden), QStringList());
    }

    // Where a copy can share its contents with the original, changing one
    // leaves the other alone.
    void sharedCopiesGoTheirOwnWay()
    {
        QTemporaryDir dir;
        QByteArray contents;
        for (int i = 0; i < 400000; ++i)
            contents += QByteArray::number(qint64(i) * 7919 % 100003);
        write(dir.path() + "/a.bin", contents);
        FileOperation op(FileOperation::Kind::Copy, {dir.path() + "/a.bin"}, dir.path() + "/to");
        QSignalSpy progress(&op, &FileOperation::progress);
        op.run();
        QVERIFY(op.errors().isEmpty());
        QVERIFY(read(dir.path() + "/to/a.bin") == contents);
        QCOMPARE(progress.last().at(0).toLongLong(), qint64(contents.size()));
        {
            QFile f(dir.path() + "/to/a.bin");
            QVERIFY(f.open(QIODevice::ReadWrite));
            f.write("CHANGED");
        }
        QVERIFY(read(dir.path() + "/a.bin") == contents);
    }

    // Review before 1.6.0: a folder merged into one already there keeps
    // that folder's access lists and group.
    void mergingKeepsTheFolderThatWasThere()
    {
        QTemporaryDir dir;
        auto path = [](const QString &p) { return QFile::encodeName(p); };
        auto get = [&](const QString &p, const char *name) {
            QByteArray value(4096, '\0');
            const ssize_t n = ::lgetxattr(path(p).constData(), name, value.data(), value.size());
            return n < 0 ? QByteArray("none") : value.left(n);
        };
        QByteArray list(4, '\0');
        qToLittleEndian<quint32>(2, list.data());
        for (const auto &[tag, perm, id] : std::initializer_list<std::array<quint32, 3>>{
                 {0x01, 7, 0xffffffff}, {0x04, 5, 0xffffffff}, {0x08, 7, 12345}, {0x10, 7, 0xffffffff}, {0x20, 0, 0xffffffff}}) {
            QByteArray e(8, '\0');
            qToLittleEndian<quint16>(tag, e.data());
            qToLittleEndian<quint16>(perm, e.data() + 2);
            qToLittleEndian<quint32>(id, e.data() + 4);
            list += e;
        }
        const char *const kList = "system.posix_acl_access";
        const char *const kHanded = "system.posix_acl_default";
        auto shared = [&](const QString &folder) {
            QDir().mkpath(folder);
            return ::lsetxattr(path(folder).constData(), kList, list.constData(), list.size(), 0) == 0 &&
                   ::lsetxattr(path(folder).constData(), kHanded, list.constData(), list.size(), 0) == 0;
        };
        if (!shared(dir.path() + "/probe"))
            QSKIP("No access lists here");
        using Kind = FileOperation::Kind;
        // Moved, copied keeping everything, and Update Copy.
        for (const auto &[kind, update] : {std::pair{Kind::Move, false}, std::pair{Kind::Copy, false},
                                           std::pair{Kind::Copy, true}}) {
            const QString mine = dir.path() + "/mine/Photos", there = dir.path() + "/shared/Photos";
            QDir(dir.path() + "/mine").removeRecursively();
            QDir(dir.path() + "/shared").removeRecursively();
            QDir().mkpath(mine);
            write(mine + "/a.jpg", "a");
            QVERIFY(shared(there));
            const QByteArray before = get(there, kList), handed = get(there, kHanded);
            FileOperation op(kind, {mine}, dir.path() + "/shared");
            op.setKeep({true, true});
            if (update)
                op.setUpdate(UpdateRule());
            op.setWhenExists(WhenExists::Replace);
            op.run();
            QVERIFY2(op.errors().isEmpty(), qPrintable(op.errors().join('\n')));
            QVERIFY(QFileInfo::exists(there + "/a.jpg"));
            QCOMPARE(get(there, kList), before);
            QCOMPARE(get(there, kHanded), handed);
        }
    }

    // Review before 1.6.0: a sparse file that grows while it's copied
    // doesn't keep the copy going for ever.
    void aSparseFileGrowingWhileCopied()
    {
        QTemporaryDir dir;
        const QString source = dir.path() + "/growing.img";
        // Enough in it that the copy is still going when it says how far
        // it's got.
        const qint64 data = qint64(160) << 20, size = qint64(400) << 20;
        {
            QFile f(source);
            QVERIFY(f.open(QIODevice::WriteOnly));
            QVERIFY(f.seek(5000000));
            const QByteArray chunk(1 << 20, 'a');
            for (qint64 n = 0; n < data; n += chunk.size())
                f.write(chunk);
            QVERIFY(f.resize(size));
        }
        struct stat st {};
        ::stat(QFile::encodeName(source).constData(), &st);
        if (qint64(st.st_blocks) * 512 > size / 2)
            QSKIP("No sparse files here");
        FileOperation op(FileOperation::Kind::Copy, {source}, dir.path() + "/out");
        op.setCountFirst(false);
        // Once the copy of the file itself has started, more is written to
        // its end.
        std::atomic<bool> grown = false;
        connect(&op, &FileOperation::progress, &op, [&](qint64, qint64, qint64 fileDone) {
            if (fileDone <= 0 || grown.exchange(true))
                return;
            QFile f(source);
            if (f.open(QIODevice::Append))
                f.write(QByteArray(100000, 'b'));
        }, Qt::DirectConnection);
        QFuture<void> work = QtConcurrent::run([&] { op.run(); });
        QDeadlineTimer deadline(10000);
        while (!work.isFinished() && !deadline.hasExpired())
            QThread::msleep(20);
        const bool finished = work.isFinished();
        if (!finished)
            op.cancel();
        work.waitForFinished();
        QVERIFY(grown);
        QVERIFY2(finished, "still copying after ten seconds");
        QVERIFY2(op.errors().isEmpty(), qPrintable(op.errors().join('\n')));
        QVERIFY(QFileInfo(dir.path() + "/out/growing.img").size() >= size);
    }

    void sparseFilesStaySparse()
    {
        QTemporaryDir dir;
        const qint64 size = qint64(64) << 20;
        // Emptiness at the start, between and at the end, and not on even
        // boundaries; one that's all empty; and one empty only at the start.
        auto make = [&](const QString &name, const QList<qint64> &at, qint64 length) {
            QFile f(dir.path() + '/' + name);
            QVERIFY(f.open(QIODevice::WriteOnly));
            for (qint64 pos : at) {
                QVERIFY(f.seek(pos));
                f.write(QByteArray(3000000, char('a' + pos % 23)));
            }
            QVERIFY(f.resize(length));
        };
        make("disk.img", {5000001, 30000007}, size);
        make("empty.img", {}, size);
        make("end.img", {size - 3000000}, size);
        auto room = [&](const QString &p) {
            struct stat st {};
            ::stat(QFile::encodeName(p).constData(), &st);
            return qint64(st.st_blocks) * 512;
        };
        if (room(dir.path() + "/empty.img") > (1 << 20))
            QSKIP("No sparse files here");
        for (const QString name : {"disk.img", "empty.img", "end.img"}) {
            FileOperation op(FileOperation::Kind::Copy, {dir.path() + '/' + name}, dir.path() + "/out");
            QSignalSpy progress(&op, &FileOperation::progress);
            op.run();
            QVERIFY2(op.errors().isEmpty(), qPrintable(op.errors().join('\n')));
            const QString out = dir.path() + "/out/" + name;
            QCOMPARE(QFileInfo(out).size(), size);
            QVERIFY(read(out) == read(dir.path() + '/' + name));
            QVERIFY2(room(out) <= room(dir.path() + '/' + name) + (256 << 10), qPrintable(name));
            QCOMPARE(progress.last().at(0).toLongLong(), size);
            QCOMPARE(progress.last().at(1).toLongLong(), size);
        }
    }

    void moveRenamesAndRefusesItself()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/box/inner");
        write(dir.path() + "/box/inner/c.txt", "charlie");
        QDir().mkpath(dir.path() + "/there");

        FileOperation op(FileOperation::Kind::Move, {dir.path() + "/box"}, dir.path() + "/there");
        op.run();
        QVERIFY(op.errors().isEmpty());
        QVERIFY(!QFileInfo::exists(dir.path() + "/box"));
        QCOMPARE(read(dir.path() + "/there/box/inner/c.txt"), QByteArray("charlie"));

        // A folder can't go inside itself.
        FileOperation into(FileOperation::Kind::Copy, {dir.path() + "/there"}, dir.path() + "/there/box");
        into.run();
        QCOMPARE(into.errors().size(), 1);
        QVERIFY(!QFileInfo::exists(dir.path() + "/there/box/there"));
    }

    void duplicateCopiesBesideTheOriginal()
    {
        QTemporaryDir dir;
        write(dir.path() + "/report.txt", "r");
        FileOperation op(FileOperation::Kind::Copy, {dir.path() + "/report.txt"}, dir.path());
        op.setDuplicate(true);
        op.run();
        QVERIFY(op.errors().isEmpty());
        QCOMPARE(read(dir.path() + "/report (2).txt"), QByteArray("r"));
    }

    void whenExistsPolicies()
    {
        QTemporaryDir dir;
        const QString in = dir.path() + "/in", out = dir.path() + "/out";
        QDir().mkpath(in);
        auto reset = [&] {
            QDir(out).removeRecursively();
            QDir().mkpath(out);
            write(in + "/f.txt", "new contents");
            write(out + "/f.txt", "old");
        };
        auto copy = [&](WhenExists policy) {
            FileOperation op(FileOperation::Kind::Copy, {in + "/f.txt"}, out);
            op.setWhenExists(policy);
            op.run();
            return op.errors();
        };

        reset();
        QVERIFY(copy(WhenExists::Skip).isEmpty());
        QCOMPARE(read(out + "/f.txt"), QByteArray("old"));

        reset();
        QVERIFY(copy(WhenExists::Replace).isEmpty());
        QCOMPARE(read(out + "/f.txt"), QByteArray("new contents"));

        reset();
        QVERIFY(copy(WhenExists::RenameNew).isEmpty());
        QCOMPARE(read(out + "/f.txt"), QByteArray("old"));
        QCOMPARE(read(out + "/f (2).txt"), QByteArray("new contents"));

        reset();
        QVERIFY(copy(WhenExists::RenameOld).isEmpty());
        QCOMPARE(read(out + "/f.txt"), QByteArray("new contents"));
        QCOMPARE(read(out + "/f (2).txt"), QByteArray("old"));

        // Newer only: the existing file is made newer, then older.
        reset();
        setModified(out + "/f.txt", QDateTime::currentDateTime().addDays(1));
        QVERIFY(copy(WhenExists::KeepNewer).isEmpty());
        QCOMPARE(read(out + "/f.txt"), QByteArray("old"));
        setModified(out + "/f.txt", QDateTime::currentDateTime().addDays(-1));
        QVERIFY(copy(WhenExists::KeepNewer).isEmpty());
        QCOMPARE(read(out + "/f.txt"), QByteArray("new contents"));

        // Resume carries on from the part already there.
        reset();
        write(out + "/f.txt", "new con");
        QVERIFY(copy(WhenExists::Resume).isEmpty());
        QCOMPARE(read(out + "/f.txt"), QByteArray("new contents"));

        // Ask goes to the resolver; "for all" stops it asking again.
        reset();
        write(in + "/g.txt", "gee");
        write(out + "/g.txt", "old gee");
        int asked = 0;
        FileOperation op(FileOperation::Kind::Copy, {in + "/f.txt", in + "/g.txt"}, out);
        op.setResolver([&](const FileOperation::Conflict &c) {
            ++asked;
            [&] { QCOMPARE(c.target, out + "/f.txt"); }();
            FileOperation::Resolution r;
            r.action = WhenExists::Replace;
            r.forAll = true;
            return r;
        });
        op.run();
        QCOMPARE(asked, 1);
        QCOMPARE(read(out + "/g.txt"), QByteArray("gee"));

        // Cancelling stops before the rest.
        reset();
        write(out + "/g.txt", "old gee");
        FileOperation stop(FileOperation::Kind::Copy, {in + "/f.txt", in + "/g.txt"}, out);
        stop.setResolver([](const FileOperation::Conflict &) {
            FileOperation::Resolution r;
            r.cancel = true;
            return r;
        });
        stop.run();
        QVERIFY(stop.isCancelled());
        QCOMPARE(read(out + "/g.txt"), QByteArray("old gee"));
    }

    void foldersMergeIntoFolders()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/in/photos");
        QDir().mkpath(dir.path() + "/out/photos");
        write(dir.path() + "/in/photos/one.jpg", "1");
        write(dir.path() + "/out/photos/two.jpg", "2");
        FileOperation op(FileOperation::Kind::Move, {dir.path() + "/in/photos"}, dir.path() + "/out");
        op.setWhenExists(WhenExists::Skip);
        op.run();
        QVERIFY(op.errors().isEmpty());
        QVERIFY(QFileInfo::exists(dir.path() + "/out/photos/one.jpg"));
        QVERIFY(QFileInfo::exists(dir.path() + "/out/photos/two.jpg"));
        QVERIFY(!QFileInfo::exists(dir.path() + "/in/photos"));
    }

    void deleteRemovesTreesWithoutFollowingLinks()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/keep");
        write(dir.path() + "/keep/precious.txt", "p");
        QDir().mkpath(dir.path() + "/gone/sub");
        write(dir.path() + "/gone/sub/x.txt", "x");
        QVERIFY(QFile::link(dir.path() + "/keep", dir.path() + "/gone/link"));
        FileOperation op(FileOperation::Kind::Delete, {dir.path() + "/gone"});
        op.run();
        QVERIFY(op.errors().isEmpty());
        QVERIFY(!QFileInfo::exists(dir.path() + "/gone"));
        QVERIFY(QFileInfo::exists(dir.path() + "/keep/precious.txt"));
    }

    void trashGoesToTheUsersTrash()
    {
        // A home of our own, so nothing lands in the real trash.
        QTemporaryDir dir;
        const QByteArray oldHome = qgetenv("HOME"), oldData = qgetenv("XDG_DATA_HOME");
        qputenv("HOME", QFile::encodeName(dir.path()));
        qputenv("XDG_DATA_HOME", QFile::encodeName(dir.path() + "/.local/share"));
        QDir().mkpath(dir.path() + "/.local/share");
        write(dir.path() + "/junk.txt", "j");
        FileOperation op(FileOperation::Kind::Trash, {dir.path() + "/junk.txt"});
        op.run();
        qputenv("HOME", oldHome);
        if (oldData.isEmpty())
            qunsetenv("XDG_DATA_HOME");
        else
            qputenv("XDG_DATA_HOME", oldData);
        QVERIFY2(op.errors().isEmpty(), qPrintable(op.errors().join('\n')));
        QVERIFY(!QFileInfo::exists(dir.path() + "/junk.txt"));
        QVERIFY(QFileInfo::exists(dir.path() + "/.local/share/Trash/files/junk.txt"));
        QVERIFY(QFileInfo::exists(dir.path() + "/.local/share/Trash/info/junk.txt.trashinfo"));
    }

    void whenExistsIdsRoundTrip()
    {
        for (int i = 0; i < int(WhenExists::Count); ++i)
            QCOMPARE(WhenExistsNames::fromId(WhenExistsNames::id(WhenExists(i))), WhenExists(i));
        QCOMPARE(WhenExistsNames::fromId("nonsense"), WhenExists::Ask);
    }

    void copyingFollowsALockedSource()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        QDir().mkpath(base + "/left");
        QDir().mkpath(base + "/right");
        write(base + "/left/l.txt", "l");
        write(base + "/right/r.txt", "r");
        MainWindow w(base + "/left");
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        w.setDual(true);
        FolderTab *left = w.display(0)->currentTab();
        FolderTab *right = w.display(1)->currentTab();
        QVERIFY(right->openPath(base + "/right"));
        QTRY_COMPARE(left->itemCount(), 1);
        QTRY_COMPARE(right->itemCount(), 1);
        const auto withKey = [&](const QKeySequence &key) {
            for (QAction *a : w.findChildren<QAction *>())
                if (a->shortcut() == key)
                    return a;
            return static_cast<QAction *>(nullptr);
        };
        QAction *copy = withKey(Qt::Key_F5);
        QAction *move = withKey(Qt::Key_F6);
        QAction *copyTo = withKey(Qt::SHIFT | Qt::Key_F5);
        QAction *trash = withKey(Qt::Key_Delete);
        QVERIFY(copy && move && copyTo && trash);

        // Not locked: whichever side is in use.
        w.activateSide(0);
        left->selectNames({"l.txt"});
        QVERIFY(copy->isEnabled());
        QCOMPARE(copy->text(), QString("Copy to Other Side"));
        w.activateSide(1);
        QVERIFY(!copy->isEnabled());

        // Locked: the source's selection counts, wherever the user is.
        w.activateSide(0);
        w.lockActiveSide(Role::Source);
        w.activateSide(1);
        QVERIFY(copy->isEnabled() && move->isEnabled() && copyTo->isEnabled());
        QVERIFY(!trash->isEnabled()); // the rest stays with the side in use
        QCOMPARE(copy->text(), QString("Copy from Source Side"));
        QCOMPARE(move->text(), QString("Move from Source Side"));
        left->selectNone();
        QVERIFY(!copy->isEnabled());
        right->selectNames({"r.txt"});
        QVERIFY(!copy->isEnabled() && !move->isEnabled() && !copyTo->isEnabled());
        QVERIFY(trash->isEnabled());
        // What's wrong is said where the user is.
        QVERIFY(!w.copySelection(false));
        QVERIFY(right->statusText().contains("Select the items"));
        QVERIFY(!left->errorId());

        left->selectNames({"l.txt"});
        QTest::keyClick(right->fileView(), Qt::Key_F5);
        QTRY_COMPARE(read(base + "/right/l.txt"), QByteArray("l"));
        QVERIFY(!QFileInfo::exists(base + "/left/r.txt"));

        // Locked the other way round, from the destination.
        w.lockActiveSide(Role::Destination);
        QCOMPARE(copy->text(), QString("Copy from Source Side"));
        w.activateSide(0);
        QCOMPARE(copy->text(), QString("Copy to Other Side"));
        w.activateSide(1);
        w.lockActiveSide(Role::None);
        QCOMPARE(copy->text(), QString("Copy to Other Side"));
        QVERIFY(copy->isEnabled());
    }

    void windowCopiesSelectionToOtherSide()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/left");
        QDir().mkpath(dir.path() + "/right");
        write(dir.path() + "/left/a.txt", "a");
        write(dir.path() + "/left/b.txt", "b");
        MainWindow w(dir.path() + "/left");
        w.setDual(true);
        w.display(1)->currentTab()->openPath(dir.path() + "/right");
        FolderTab *left = w.display(0)->currentTab();
        QTRY_VERIFY(left->itemCount() == 2);
        left->selectMatching(pattern("a.txt"));
        QCOMPARE(left->selectedCount(), 1);

        OperationRunner *runner = w.copySelection(false);
        QVERIFY(runner);
        runner->setQuiet(true);
        QSignalSpy finished(runner, &OperationRunner::finished);
        QVERIFY(finished.wait(5000));
        QCOMPARE(read(dir.path() + "/right/a.txt"), QByteArray("a"));
        // The copied item is deselected, and can be selected again.
        QCOMPARE(left->selectedCount(), 0);
        QVERIFY(left->reselectPrevious());
        QCOMPARE(left->selectedPaths(), QStringList{canonical(dir.path() + "/left/a.txt")});

        // Without another side there's nowhere to copy to.
        w.setDual(false);
        QVERIFY(!w.copySelection(false));
        QVERIFY(left->statusText().contains("other side"));
    }

    void windowTrashesWithoutAsking()
    {
        QTemporaryDir dir;
        const QByteArray oldHome = qgetenv("HOME"), oldData = qgetenv("XDG_DATA_HOME");
        qputenv("HOME", QFile::encodeName(dir.path()));
        qputenv("XDG_DATA_HOME", QFile::encodeName(dir.path() + "/.local/share"));
        QDir().mkpath(dir.path() + "/.local/share");
        QDir().mkpath(dir.path() + "/work");
        write(dir.path() + "/work/old.txt", "o");
        MainWindow w(dir.path() + "/work");
        FolderTab *tab = w.activeTab();
        QTRY_VERIFY(tab->itemCount() == 1);
        tab->selectAll();
        OperationRunner *runner = w.deleteSelection(false);
        QVERIFY(runner);
        runner->setQuiet(true);
        QSignalSpy finished(runner, &OperationRunner::finished);
        QVERIFY(finished.wait(5000));
        qputenv("HOME", oldHome);
        if (oldData.isEmpty())
            qunsetenv("XDG_DATA_HOME");
        else
            qputenv("XDG_DATA_HOME", oldData);
        QVERIFY(!QFileInfo::exists(dir.path() + "/work/old.txt"));
        QTRY_COMPARE(tab->itemCount(), 0);
    }

    void readOnlyTabChangesNothing()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/work");
        QDir().mkpath(dir.path() + "/other");
        write(dir.path() + "/work/keep.txt", "k");
        write(dir.path() + "/other/new.txt", "n");
        MainWindow w(dir.path() + "/work");
        w.setDual(true);
        FolderTab *tab = w.activeTab();
        QTRY_VERIFY(tab->itemCount() == 1);
        tab->setReadOnly(true);
        QVERIFY(tab->statusText().contains("Read only"));
        tab->selectAll();

        // Deleting, duplicating, moving out and renaming are refused.
        QVERIFY(!w.deleteSelection(false));
        QVERIFY(!w.deleteSelection(true));
        QVERIFY(!w.duplicateSelection());
        QVERIFY(!w.copySelection(true, dir.path() + "/other"));
        QVERIFY(tab->errorId());
        tab->clearError();
        tab->startRename();
        QVERIFY(tab->errorId());
        QVERIFY(!tab->fileView()->findChild<QLineEdit *>());
        QVERIFY(QFileInfo::exists(dir.path() + "/work/keep.txt"));

        // Nothing goes in from the other side either.
        FolderTab *other = w.display(1)->currentTab();
        other->openPath(dir.path() + "/other");
        QTRY_VERIFY(other->itemCount() == 1);
        w.activateSide(1);
        other->selectAll();
        QVERIFY(!w.copySelection(false));
        QVERIFY(!QFileInfo::exists(dir.path() + "/work/new.txt"));

        // It stays read-only when the window comes back.
        const ListerState::Tab state = FileDisplay::tabState(tab);
        QVERIFY(state.readOnly);
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        w.state().save(settings, "lister");
        QVERIFY(ListerState::load(settings, "lister").sides[0].tabs.first().readOnly);
    }

    // --- Selection (SEL-01, SEL-02) --------------------------------------

    void selectCommands()
    {
        QTemporaryDir dir;
        for (const char *name : {"a.jpg", "B.JPG", "c.png", "notes.txt"})
            write(dir.path() + '/' + name, "x");
        QDir().mkpath(dir.path() + "/pics.jpg"); // a folder with an extension
        QDir().mkpath(dir.path() + "/docs");
        FolderTab tab(dir.path());
        QTRY_COMPARE(tab.itemCount(), 6);
        auto names = [&] {
            QStringList list;
            for (const QString &path : tab.selectedPaths())
                list << QFileInfo(path).fileName();
            list.sort();
            return list;
        };

        tab.selectAll();
        QCOMPARE(tab.selectedCount(), 6);
        QVERIFY(tab.statusText().contains("6 selected"));
        tab.selectFolders();
        QCOMPARE(names(), (QStringList{"docs", "pics.jpg"}));
        tab.invertSelection();
        QCOMPARE(names(), (QStringList{"B.JPG", "a.jpg", "c.png", "notes.txt"}));
        tab.selectFiles();
        QCOMPARE(tab.selectedCount(), 4);
        tab.selectNone();
        QCOMPARE(tab.selectedCount(), 0);
        QVERIFY(tab.reselectPrevious());
        QCOMPARE(tab.selectedCount(), 4);

        // Wildcards ignore case unless asked; ";" separates several.
        tab.selectNone();
        QCOMPARE(tab.selectMatching(pattern("*.jpg")), 3);
        QCOMPARE(names(), (QStringList{"B.JPG", "a.jpg", "pics.jpg"}));
        SelectPattern filesOnly = pattern("*.jpg;*.png", SelectPattern::Action::SelectOnly);
        filesOnly.scope = SelectPattern::Scope::FilesOnly;
        tab.selectMatching(filesOnly);
        QCOMPARE(names(), (QStringList{"B.JPG", "a.jpg", "c.png"}));
        SelectPattern exact = pattern("*.jpg", SelectPattern::Action::Deselect);
        exact.matchCase = true;
        tab.selectMatching(exact);
        QCOMPARE(names(), (QStringList{"B.JPG", "c.png"}));
        tab.selectMatching(pattern("notes.*")); // adds
        QCOMPARE(tab.selectedCount(), 3);

        // A regular expression has to match the whole name.
        SelectPattern re = pattern("[a-c]\\.(jpg|png)", SelectPattern::Action::SelectOnly);
        re.regex = true;
        tab.selectMatching(re);
        QCOMPARE(names(), (QStringList{"B.JPG", "a.jpg", "c.png"}));
        re.text = "[a-c";
        QVERIFY(!re.error().isEmpty());
        QVERIFY(!pattern("  ").error().isEmpty());

        // Escape in the list clears the selection.
        QTest::keyClick(tab.fileView(), Qt::Key_Escape);
        QCOMPARE(tab.selectedCount(), 0);
    }

    void goesThroughTheSelectedItems()
    {
        QTemporaryDir dir;
        for (int i = 0; i < 200; ++i)
            write(dir.path() + QStringLiteral("/f%1.txt").arg(i, 3, 10, QLatin1Char('0')), "x");
        MainWindow w(dir.path());
        w.resize(800, 400);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 200);
        auto at = [&] { return tab->fileView()->currentIndex().siblingAtColumn(0).data().toString(); };
        using Item = FolderTab::SelectedItem;
        QVERIFY(!tab->goToSelected(Item::First)); // nothing selected

        for (ViewFormat::Mode mode : {ViewFormat::Mode::Details, ViewFormat::Mode::List}) {
            ViewFormat format = tab->format();
            format.mode = mode;
            tab->setFormat(format);
            // Picked out of order: they're gone through in the list's order.
            tab->selectMatching(pattern("f150.txt", SelectPattern::Action::SelectOnly));
            tab->selectMatching(pattern("f020.txt;f021.txt"));
            const QStringList before = tab->selectedPaths();
            QCOMPARE(before.size(), 3);
            QVERIFY(tab->goToSelected(Item::First));
            QCOMPARE(at(), QString("f020.txt"));
            QTest::keyClick(tab->fileView(), Qt::Key_F3, Qt::ControlModifier);
            QCOMPARE(at(), QString("f021.txt"));
            QTest::keyClick(tab->fileView(), Qt::Key_F3, Qt::ControlModifier);
            QCOMPARE(at(), QString("f150.txt"));
            // Scrolled to, and the viewer would show it.
            QAbstractItemView *view = tab->fileView();
            QVERIFY(view->viewport()->rect().intersects(view->visualRect(view->currentIndex())));
            QVERIFY(tab->previewPath().endsWith("/f150.txt"));
            QTest::keyClick(tab->fileView(), Qt::Key_F3, Qt::ControlModifier); // round to the first
            QCOMPARE(at(), QString("f020.txt"));
            QTest::keyClick(tab->fileView(), Qt::Key_F3, Qt::ControlModifier | Qt::ShiftModifier);
            QCOMPARE(at(), QString("f150.txt"));
            QTest::keyClick(tab->fileView(), Qt::Key_F3, Qt::ControlModifier | Qt::ShiftModifier);
            QCOMPARE(at(), QString("f021.txt"));
            QVERIFY(tab->goToSelected(Item::Last));
            QCOMPARE(at(), QString("f150.txt"));
            // From an item between them that isn't selected.
            view->selectionModel()->setCurrentIndex(view->model()->index(100, 0), QItemSelectionModel::NoUpdate);
            QVERIFY(tab->goToSelected(Item::Previous));
            QCOMPARE(at(), QString("f021.txt"));
            view->selectionModel()->setCurrentIndex(view->model()->index(100, 0), QItemSelectionModel::NoUpdate);
            QVERIFY(tab->goToSelected(Item::Next));
            QCOMPARE(at(), QString("f150.txt"));
            QCOMPARE(tab->selectedPaths(), before);
        }
    }

    void editKeysLeaveThePathFieldAlone()
    {
        QTemporaryDir dir;
        write(dir.path() + "/keep.txt", "k");
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 1);
        tab->editPath();
        QLineEdit *edit = tab->breadcrumb()->editor();
        QTRY_VERIFY(edit->hasFocus());
        // Ctrl+A and Delete edit the text, not the files.
        QTest::keyClick(edit, Qt::Key_A, Qt::ControlModifier);
        QCOMPARE(tab->selectedCount(), 0);
        QVERIFY(edit->hasSelectedText());
        QTest::keyClick(edit, Qt::Key_Delete);
        QVERIFY(edit->text().isEmpty());
        QVERIFY(QFileInfo::exists(dir.path() + "/keep.txt"));
    }

    // --- COPY-03, COPY-08, DEL-02, REN-01 ---------------------------------

    void foldersCanAskBeforeMerging()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/in/photos");
        QDir().mkpath(dir.path() + "/out/photos");
        write(dir.path() + "/in/photos/one.jpg", "1");
        write(dir.path() + "/out/photos/two.jpg", "2");
        QList<FileOperation::Conflict> asked;
        auto copyAnswering = [&](WhenExists answer) {
            FileOperation op(FileOperation::Kind::Copy, {dir.path() + "/in/photos"}, dir.path() + "/out");
            op.setAskBeforeMerging(true);
            op.setResolver([&](const FileOperation::Conflict &c) {
                asked << c;
                FileOperation::Resolution r;
                r.action = answer;
                return r;
            });
            op.run();
            return op.errors();
        };
        QVERIFY(copyAnswering(WhenExists::RenameNew).isEmpty());
        QCOMPARE(asked.size(), 1);
        QVERIFY(asked.first().sourceIsDir && asked.first().targetIsDir);
        QVERIFY(QFileInfo::exists(dir.path() + "/out/photos (2)/one.jpg"));
        QVERIFY(!QFileInfo::exists(dir.path() + "/out/photos/one.jpg"));
        QVERIFY(copyAnswering(WhenExists::Replace).isEmpty()); // merge
        QVERIFY(QFileInfo::exists(dir.path() + "/out/photos/one.jpg"));
        QVERIFY(QFileInfo::exists(dir.path() + "/out/photos/two.jpg"));
    }

    void readOnlyFilesGetASecondLook()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/in");
        QDir().mkpath(dir.path() + "/out");
        write(dir.path() + "/in/f.txt", "new");
        write(dir.path() + "/out/f.txt", "old");
        QFile::setPermissions(dir.path() + "/out/f.txt", QFile::ReadOwner);
        int asked = 0;
        auto copy = [&](bool askReadOnly, WhenExists answer) {
            FileOperation op(FileOperation::Kind::Copy, {dir.path() + "/in/f.txt"}, dir.path() + "/out");
            op.setWhenExists(WhenExists::Replace);
            op.setAskBeforeReplacingReadOnly(askReadOnly);
            op.setResolver([&](const FileOperation::Conflict &c) {
                ++asked;
                [&] { QVERIFY(c.targetReadOnly); }();
                FileOperation::Resolution r;
                r.action = answer;
                return r;
            });
            op.run();
        };
        copy(true, WhenExists::Skip);
        QCOMPARE(asked, 1);
        QCOMPARE(read(dir.path() + "/out/f.txt"), QByteArray("old"));
        copy(false, WhenExists::Skip);
        QCOMPARE(asked, 1);
        QCOMPARE(read(dir.path() + "/out/f.txt"), QByteArray("new"));
    }

    void conflictsTakeAChosenName()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/in");
        QDir().mkpath(dir.path() + "/out");
        write(dir.path() + "/in/f.txt", "new");
        write(dir.path() + "/out/f.txt", "old");
        FileOperation op(FileOperation::Kind::Copy, {dir.path() + "/in/f.txt"}, dir.path() + "/out");
        op.setResolver([](const FileOperation::Conflict &) {
            FileOperation::Resolution r;
            r.action = WhenExists::RenameNew;
            r.newName = "f from home.txt";
            return r;
        });
        op.run();
        QVERIFY(op.errors().isEmpty());
        QCOMPARE(read(dir.path() + "/out/f from home.txt"), QByteArray("new"));
        QCOMPARE(read(dir.path() + "/out/f.txt"), QByteArray("old"));
    }

    void unattendedSkipsWhatWouldAsk()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/in");
        QDir().mkpath(dir.path() + "/out");
        write(dir.path() + "/in/a.txt", "a");
        write(dir.path() + "/in/b.txt", "b");
        write(dir.path() + "/out/a.txt", "old");
        FileOperation op(FileOperation::Kind::Copy, {dir.path() + "/in/a.txt", dir.path() + "/in/b.txt"},
                         dir.path() + "/out");
        bool asked = false;
        op.setResolver([&](const FileOperation::Conflict &) {
            asked = true;
            return FileOperation::Resolution();
        });
        op.setUnattended(true);
        op.run();
        QVERIFY(!asked);
        QCOMPARE(op.skipped().size(), 1);
        QCOMPARE(read(dir.path() + "/out/a.txt"), QByteArray("old"));
        QCOMPARE(read(dir.path() + "/out/b.txt"), QByteArray("b"));
    }

    void copiesCountFilesAndCanSkipOne()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/in/sub");
        write(dir.path() + "/in/big.bin", QByteArray(4 << 20, 'b'));
        write(dir.path() + "/in/sub/small.txt", "s");
        write(dir.path() + "/in/zz.txt", "z");
        FileOperation op(FileOperation::Kind::Copy, {dir.path() + "/in"}, dir.path() + "/out");
        QSignalSpy files(&op, &FileOperation::fileStarted);
        // Skip the big file once it is under way.
        connect(&op, &FileOperation::progress, &op,
                [&op](qint64, qint64, qint64 fileDone, qint64 fileSize, const QString &) {
                    if (fileSize > 1000 && fileDone > 0)
                        op.skipCurrent();
                });
        op.run();
        QVERIFY(op.errors().isEmpty());
        QCOMPARE(op.skipped().size(), 1);
        QVERIFY(!QFileInfo::exists(dir.path() + "/out/in/big.bin"));
        QCOMPARE(read(dir.path() + "/out/in/sub/small.txt"), QByteArray("s"));
        QCOMPARE(read(dir.path() + "/out/in/zz.txt"), QByteArray("z"));
        QVERIFY(!files.isEmpty());
        QCOMPARE(files.last().at(0).toInt(), 3);
        QCOMPARE(files.last().at(1).toInt(), 3);
    }

    void pausingHoldsTheWork()
    {
        QTemporaryDir dir;
        write(dir.path() + "/a.txt", "a");
        FileOperation op(FileOperation::Kind::Copy, {dir.path() + "/a.txt"}, dir.path() + "/out");
        op.setPaused(true);
        QFuture<void> work = QtConcurrent::run([&op] { op.run(); });
        QTest::qWait(200);
        QVERIFY(!work.isFinished());
        QVERIFY(!QFileInfo::exists(dir.path() + "/out/a.txt"));
        op.setPaused(false);
        work.waitForFinished();
        QCOMPARE(read(dir.path() + "/out/a.txt"), QByteArray("a"));
    }

    void permanentDeletesAskWhenTold()
    {
        QTemporaryDir dir;
        write(dir.path() + "/keep.txt", "k");
        write(dir.path() + "/lose.txt", "l");
        QDir().mkpath(dir.path() + "/folder");
        write(dir.path() + "/folder/locked.txt", "r");
        QFile::setPermissions(dir.path() + "/folder/locked.txt", QFile::ReadOwner);
        QList<FileOperation::DeleteQuestion> asked;
        FileOperation op(FileOperation::Kind::Delete,
                         {dir.path() + "/keep.txt", dir.path() + "/lose.txt", dir.path() + "/folder"});
        FileOperation::DeleteConfirmation confirm;
        confirm.eachFile = true;
        op.setDeleteConfirmation(confirm);
        op.setDeleteResolver([&](const FileOperation::DeleteQuestion &q) {
            asked << q;
            if (q.reason == FileOperation::DeleteQuestion::Reason::ReadOnly)
                return FileOperation::DeleteAnswer::Skip;
            return q.path.endsWith("keep.txt") ? FileOperation::DeleteAnswer::Skip : FileOperation::DeleteAnswer::Delete;
        });
        op.run();
        QVERIFY2(op.errors().isEmpty(), qPrintable(op.errors().join('\n')));
        QCOMPARE(asked.size(), 3); // two files, then the read-only one
        QCOMPARE(asked.last().reason, FileOperation::DeleteQuestion::Reason::ReadOnly);
        QVERIFY(QFileInfo::exists(dir.path() + "/keep.txt"));
        QVERIFY(!QFileInfo::exists(dir.path() + "/lose.txt"));
        // The read-only file stays, and so does the folder holding it.
        QVERIFY(QFileInfo::exists(dir.path() + "/folder/locked.txt"));

        // Asked to delete read-only files without asking, it does.
        FileOperation again(FileOperation::Kind::Delete, {dir.path() + "/folder"});
        confirm.eachFile = false;
        confirm.readOnlyWithoutAsking = true;
        again.setDeleteConfirmation(confirm);
        again.run();
        QVERIFY(!QFileInfo::exists(dir.path() + "/folder"));
    }

    // LOOK-05.
    void jobsMakeASoundWhenAsked()
    {
        QTemporaryDir dir;
        const QString d = dir.path();
        write(d + "/a.txt", "a");
        QDir().mkpath(d + "/to");
        Jobs *jobs = Jobs::instance();
        auto run = [&](const QString &source, bool stop = false) {
            auto *op = new FileOperation(FileOperation::Kind::Copy, {source}, d + "/to");
            op->setWhenExists(WhenExists::Replace);
            if (stop)
                op->cancel();
            OperationRunner *runner = OperationRunner::start(op, nullptr);
            runner->setQuiet(true);
            QSignalSpy finished(runner, &OperationRunner::finished);
            return finished.wait(5000);
        };
        using E = Sounds::Event;
        s_sounds.clear();
        // Off unless asked.
        QCOMPARE(TabOptions().soundWhenDone, false);
        QCOMPARE(TabOptions().soundOnProblem, false);
        QVERIFY(run(d + "/a.txt"));
        QVERIFY(run(d + "/gone.txt"));
        QCOMPARE(s_sounds, QList<E>());
        jobs->setSounds(true, true);
        jobs->setLongJobMs(0);
        QVERIFY(run(d + "/a.txt"));
        QCOMPARE(s_sounds, QList<E>{E::Done});
        QVERIFY(run(d + "/gone.txt"));
        QCOMPARE(s_sounds, QList<E>({E::Done, E::Problem}));
        // Stopped: none.
        QVERIFY(run(d + "/a.txt", true));
        QCOMPARE(s_sounds.size(), 2);
        // Long enough: one held up for a moment.
        jobs->setLongJobMs(40);
        {
            auto *op = new FileOperation(FileOperation::Kind::Copy, {d + "/a.txt"}, d + "/to");
            op->setWhenExists(WhenExists::Replace);
            op->setPaused(true);
            OperationRunner *runner = OperationRunner::start(op, nullptr);
            runner->setQuiet(true);
            QSignalSpy finished(runner, &OperationRunner::finished);
            QTest::qWait(80);
            op->setPaused(false);
            QVERIFY(finished.wait(5000));
            QCOMPARE(s_sounds.size(), 3);
        }
        // Quick ones make none; problems always do.
        jobs->setLongJobMs(Jobs::kLongJobMs);
        QVERIFY(run(d + "/a.txt"));
        QCOMPARE(s_sounds.size(), 3);
        QVERIFY(run(d + "/gone.txt"));
        QCOMPARE(s_sounds.size(), 4);
        // Each on its own.
        jobs->setSounds(false, true);
        jobs->setLongJobMs(0);
        QVERIFY(run(d + "/a.txt"));
        QCOMPARE(s_sounds.size(), 4);
        jobs->setSounds(true, false);
        QVERIFY(run(d + "/gone.txt"));
        QCOMPARE(s_sounds.size(), 4);
        jobs->setSounds(false, false);
        jobs->setLongJobMs(Jobs::kLongJobMs);

        // The sounds themselves: short, mono, loud enough and not clipped.
        for (E event : {E::Done, E::Problem}) {
            QFile file(Sounds::file(event));
            QVERIFY(file.open(QIODevice::ReadOnly));
            const QByteArray wav = file.readAll();
            QCOMPARE(wav.left(4), QByteArray("RIFF"));
            QCOMPARE(wav.mid(8, 4), QByteArray("WAVE"));
            auto u16 = [&](int at) { return qFromLittleEndian<quint16>(wav.constData() + at); };
            auto u32 = [&](int at) { return qFromLittleEndian<quint32>(wav.constData() + at); };
            QCOMPARE(u16(20), 1); // plain PCM
            QCOMPARE(u16(22), 1); // mono
            QCOMPARE(u16(34), 16);
            const double seconds = double(u32(40)) / u32(24) / 2;
            QVERIFY2(seconds > 0.3 && seconds < 1.5, qPrintable(QString::number(seconds)));
            int peak = 0;
            for (int at = 44; at + 1 < wav.size(); at += 2)
                peak = qMax(peak, qAbs(int(qFromLittleEndian<qint16>(wav.constData() + at))));
            QVERIFY(peak > 16000 && peak < 32000);
        }
        // And their choices are saved.
        QTemporaryDir home;
        QSettings settings(home.filePath("c.conf"), QSettings::IniFormat);
        TabOptions o;
        o.soundWhenDone = true;
        o.soundOnProblem = true;
        o.save(settings);
        QCOMPARE(TabOptions::load(settings).soundWhenDone, true);
        QCOMPARE(TabOptions::load(settings).soundOnProblem, true);
    }

    // CFG-08.
    void jobsCanEndInSleepOrShutDown()
    {
        using A = Jobs::Afterwards;
        QTemporaryDir dir;
        const QString d = dir.path();
        write(d + "/a.txt", "a");
        QDir().mkpath(d + "/to");
        Jobs *jobs = Jobs::instance();
        auto start = [&](const QString &source) {
            auto *op = new FileOperation(FileOperation::Kind::Copy, {source}, d + "/to");
            op->setWhenExists(WhenExists::Replace);
            OperationRunner *runner = OperationRunner::start(op, nullptr);
            runner->setQuiet(true);
            return runner;
        };
        auto run = [&](const QString &source) {
            QSignalSpy finished(start(source), &OperationRunner::finished);
            return finished.wait(5000);
        };
        auto label = [] {
            QDialog *countdown = AfterJobs::countdown();
            return countdown ? countdown->findChild<QLabel *>("countdown")->text() : QString();
        };
        s_power.clear();
        s_notified.clear();
        AfterJobs::setCountdown(3, 150);
        // In English, for "1 second".
        write(d + "/language", "en\n");
        Translator english(d + "/language", ":/i18n");
        QCoreApplication::installTranslator(&english);
        JobsBar bar, other;
        QComboBox *combo = bar.afterwards();
        QCOMPARE(combo->count(), 4);
        QCOMPARE(combo->currentData().toInt(), int(A::Nothing));
        // Chosen in one window, shown in every one.
        combo->setCurrentIndex(combo->findData(int(A::Sleep)));
        emit combo->activated(combo->currentIndex());
        QCOMPARE(jobs->afterwards(), A::Sleep);
        QCOMPARE(other.afterwards()->currentData().toInt(), int(A::Sleep));
        QVERIFY(run(d + "/a.txt"));
        QVERIFY(AfterJobs::countdown());
        QVERIFY(label().contains("go to sleep.\nIn 3 seconds."));
        // Once only.
        QCOMPARE(jobs->afterwards(), A::Nothing);
        QCOMPARE(other.afterwards()->currentData().toInt(), int(A::Nothing));
        QTRY_VERIFY(label().contains("In 2 seconds"));
        QTRY_VERIFY_WITH_TIMEOUT(label().endsWith("In 1 second."), 1000);
        QVERIFY(s_power.isEmpty());
        QTRY_COMPARE(s_power, QStringList{"sleep"});
        QTRY_VERIFY(!AfterJobs::countdown());
        // Cancelled, and with Enter or Escape too.
        for (int key : {0, int(Qt::Key_Return), int(Qt::Key_Escape)}) {
            AfterJobs::setCountdown(3, 1000);
            jobs->setAfterwards(A::ShutDown);
            QVERIFY(run(d + "/a.txt"));
            QDialog *countdown = AfterJobs::countdown();
            QVERIFY(countdown);
            QVERIFY(label().contains("shut down."));
            if (key)
                QTest::keyClick(countdown, Qt::Key(key));
            else
                countdown->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Cancel)->click();
            QTRY_VERIFY(!AfterJobs::countdown());
            QTest::qWait(50);
            QCOMPARE(s_power, QStringList{"sleep"});
        }
        // At once.
        jobs->setAfterwards(A::ShutDown);
        QVERIFY(run(d + "/a.txt"));
        AfterJobs::countdown()->findChild<QPushButton *>("now")->click();
        QTRY_COMPARE(s_power, QStringList({"sleep", "shut down"}));
        // A job started during the countdown is waited for too.
        AfterJobs::setCountdown(60, 1000);
        jobs->setAfterwards(A::Quit);
        QVERIFY(run(d + "/a.txt"));
        QVERIFY(AfterJobs::countdown());
        QVERIFY(label().contains("CargoHatch will quit"));
        QSignalSpy finished(start(d + "/a.txt"), &OperationRunner::finished);
        QTRY_VERIFY(!AfterJobs::countdown());
        QCOMPARE(jobs->afterwards(), A::Quit);
        QVERIFY(finished.wait(5000));
        QVERIFY(AfterJobs::countdown());
        AfterJobs::countdown()->findChild<QPushButton *>("now")->click();
        QTRY_COMPARE(s_power.size(), 3);
        QCOMPARE(s_power.last(), QString("quit"));
        // Not after a problem: it says so instead.
        jobs->setAfterwards(A::Sleep);
        QVERIFY(run(d + "/gone.txt"));
        QVERIFY(!AfterJobs::countdown());
        QCOMPARE(jobs->afterwards(), A::Nothing);
        QCOMPARE(s_notified, QStringList{"The computer wasn't put to sleep"});
        // Nor when one was stopped, even if a later one was fine.
        jobs->setAfterwards(A::ShutDown);
        auto *op = new FileOperation(FileOperation::Kind::Copy, {d + "/a.txt"}, d + "/to");
        op->setWhenExists(WhenExists::Replace);
        op->cancel();
        OperationRunner *stopped = OperationRunner::start(op, nullptr);
        stopped->setQuiet(true);
        QSignalSpy both(start(d + "/a.txt"), &OperationRunner::finished);
        QVERIFY(both.wait(5000) || both.size() == 1);
        QTRY_COMPARE(jobs->jobs().size(), 0);
        QVERIFY(!AfterJobs::countdown());
        QCOMPARE(s_notified.size(), 2);
        QCOMPARE(s_power.size(), 3);
        // Work outside the jobs list is waited for, and holds a countdown.
        AfterJobs::setCountdown(60, 1000);
        jobs->setAfterwards(A::Sleep);
        jobs->otherWorkStarted();
        QVERIFY(run(d + "/a.txt"));
        QVERIFY(!AfterJobs::countdown());
        jobs->otherWorkFinished(false);
        QVERIFY(AfterJobs::countdown());
        jobs->otherWorkStarted();
        QVERIFY(!AfterJobs::countdown());
        QCOMPARE(jobs->afterwards(), A::Sleep);
        jobs->otherWorkFinished(true);
        QVERIFY(!AfterJobs::countdown());
        QCOMPARE(s_notified.size(), 3);
        // Finishing more than was started changes nothing.
        jobs->otherWorkFinished(false);
        QCOMPARE(s_power.size(), 3);
        jobs->otherWorkStarted();
        jobs->setAfterwards(A::Sleep);
        QVERIFY(run(d + "/a.txt"));
        QVERIFY(!AfterJobs::countdown());
        jobs->otherWorkFinished(false);
        QVERIFY(AfterJobs::countdown());
        AfterJobs::cancel();
        // What this computer doesn't allow isn't offered.
        s_cannot = {int(A::Sleep)};
        JobsBar limited;
        QCOMPARE(limited.afterwards()->count(), 3);
        QCOMPARE(limited.afterwards()->findData(int(A::Sleep)), -1);
        s_cannot.clear();
        AfterJobs::setCountdown(60, 1000);
    }

    // DEL-03.
    void foldersThatArentEmptyCanStay()
    {
        using Full = FileOperation::FullFolders;
        QTemporaryDir dir;
        const QString d = dir.path();
        auto setUp = [&] {
            QDir(d + "/x").removeRecursively();
            QDir().mkpath(d + "/x/bare");
            QDir().mkpath(d + "/x/hollow/inner/deep");
            QDir().mkpath(d + "/x/full/sub");
            write(d + "/x/full/sub/.hidden", "h");
            write(d + "/x/a.txt", "a");
            QFile::link(d + "/x/full", d + "/x/link");
            return QStringList{d + "/x/a.txt", d + "/x/bare", d + "/x/full", d + "/x/hollow", d + "/x/link"};
        };
        auto there = [&] { return QDir(d + "/x").entryList(QDir::AllEntries | QDir::System | QDir::NoDotAndDotDot); };
        for (bool count : {true, false}) {
            FileOperation leave(FileOperation::Kind::Delete, setUp());
            leave.setCountFirst(count);
            leave.setFullFolders(Full::Leave);
            QSignalSpy progress(&leave, &FileOperation::progress);
            leave.run();
            QCOMPARE(leave.errors(), QStringList());
            QCOMPARE(leave.skipped(), QStringList{"full isn't empty, so it was left."});
            QCOMPARE(there(), QStringList{"full"});
            QCOMPARE(read(d + "/x/full/sub/.hidden"), QByteArray("h"));
            QVERIFY(!leave.leftEverything());
            // What stays isn't in the total: a.txt, bare, hollow and two in it, link.
            if (count) {
                QCOMPARE(progress.last().at(1).toLongLong(), 6);
                QCOMPARE(progress.last().at(0).toLongLong(), 6);
            }
            // The only one chosen.
            FileOperation alone(FileOperation::Kind::Delete, {d + "/x/full"});
            alone.setFullFolders(Full::Leave);
            alone.run();
            QVERIFY(alone.leftEverything());
            QCOMPARE(there(), QStringList{"full"});

            // Nothing goes, not even what came before it.
            const QStringList all = setUp();
            FileOperation stop(FileOperation::Kind::Delete, all);
            stop.setCountFirst(count);
            stop.setFullFolders(Full::Stop);
            stop.run();
            QCOMPARE(stop.errors(), QStringList{"full isn't empty, so nothing was deleted."});
            QCOMPARE(there().size(), all.size());
            QVERIFY(stop.leftEverything());
            QVERIFY(stop.steps().isEmpty());
        }
        // One that can't be looked into may have something in it.
        const QStringList all = setUp();
        QFile::setPermissions(d + "/x/bare", QFile::Permissions());
        FileOperation unsure(FileOperation::Kind::Delete, {d + "/x/bare", d + "/x/a.txt"});
        unsure.setFullFolders(Full::Leave);
        unsure.run();
        QFile::setPermissions(d + "/x/bare", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QCOMPARE(unsure.errors().size(), 1);
        QVERIFY(unsure.errors().first().contains("Couldn't read"));
        QVERIFY(QFileInfo::exists(d + "/x/bare"));
        QVERIFY(!QFileInfo::exists(d + "/x/a.txt"));
        // Unless asked, they go as ever.
        FileOperation usual(FileOperation::Kind::Delete, {d + "/x/full", d + "/x/hollow"});
        usual.run();
        QCOMPARE(there(), QStringList({"bare", "link"}));
    }

    void foldersThatArentEmptyCanStayInAnArchive()
    {
        QTemporaryDir dir;
        const QString zip = dir.path() + "/box.zip";
        QVERIFY(makeArchive(zip, "zip", {{"full/sub/a.txt", "a"}, {"b.txt", "b"}, {"c.txt", "c"}}));
        FileOperation make(FileOperation::Kind::NewFolderInArchive, {zip + "/bare"});
        make.run();
        QCOMPARE(make.errors(), QStringList());
        auto names = [&] {
            QStringList list;
            for (const FileEntry &e : Archives::list(zip, {}).entries)
                list << e.name;
            list.sort();
            return list;
        };
        QCOMPARE(names(), QStringList({"b.txt", "bare", "c.txt", "full"}));
        FileOperation stop(FileOperation::Kind::Delete, {zip + "/b.txt", zip + "/full"});
        stop.setFullFolders(FileOperation::FullFolders::Stop);
        stop.run();
        QCOMPARE(stop.errors(), QStringList{"full isn't empty, so nothing was deleted."});
        QCOMPARE(names().size(), 4);
        FileOperation leave(FileOperation::Kind::Delete, {zip + "/b.txt", zip + "/full", zip + "/bare"});
        leave.setFullFolders(FileOperation::FullFolders::Leave);
        leave.run();
        QCOMPARE(leave.errors(), QStringList());
        QCOMPARE(leave.skipped().size(), 1);
        QCOMPARE(names(), QStringList({"c.txt", "full"}));
    }

    void deletingHeedsTheChoiceAboutFullFolders()
    {
        const FakeHome home;
        QDir().mkpath(home.path() + "/.local/share");
        const QString d = home.path() + "/work";
        QDir().mkpath(d + "/full");
        QDir().mkpath(d + "/other");
        write(d + "/full/a.txt", "a");
        write(d + "/z.txt", "z");
        QSettings settings(home.path() + "/c.conf", QSettings::IniFormat);
        MainWindow w(d, &settings);
        TabOptions o = w.tabOptions();
        QCOMPARE(o.fullFolders, QString("delete"));
        o.fullFolders = "leave";
        w.setTabOptions(o);
        settings.sync();
        QCOMPARE(TabOptions::load(settings).fullFolders, QString("leave"));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 3);
        auto finish = [](OperationRunner *runner) {
            if (!runner)
                return false;
            runner->setQuiet(true);
            QSignalSpy finished(runner, &OperationRunner::finished);
            return finished.wait(5000);
        };
        // Delete: left, and still the one selected.
        tab->selectNames({"full"});
        QVERIFY(finish(w.deleteSelection(false)));
        QVERIFY(QFileInfo::exists(d + "/full/a.txt"));
        QCOMPARE(tab->selectedPaths(), QStringList{d + "/full"});
        // From the folder tree or a list of finds.
        QVERIFY(finish(w.deletePaths({d + "/full", d + "/other"}, false)));
        QVERIFY(QFileInfo::exists(d + "/full/a.txt"));
        QVERIFY(!QFileInfo::exists(d + "/other"));
        // Dropped on the trash.
        FileDrag::Drop drop;
        drop.paths = {d + "/full"};
        drop.action = FileDrag::Action::Trash;
        QVERIFY(finish(w.performDrop(drop)));
        QVERIFY(QFileInfo::exists(d + "/full/a.txt"));
        // What Synchronise worked out goes whatever is chosen.
        QVERIFY(finish(w.deletePaths({d + "/full"}, false, nullptr, true)));
        QVERIFY(!QFileInfo::exists(d + "/full"));
    }

    void renameSelectsThePartAsked()
    {
        QCOMPARE(RenameDelegate::extensionStart("photo.jpg"), 5);
        QCOMPARE(RenameDelegate::extensionStart(".bashrc"), -1);
        QCOMPARE(RenameDelegate::extensionStart("notes"), -1);
        QLineEdit edit("archive.tar.gz");
        RenameDelegate::select(&edit, edit.text(), RenameDelegate::Selection::Stem);
        QCOMPARE(edit.selectedText(), QString("archive.tar"));
        RenameDelegate::select(&edit, edit.text(), RenameDelegate::Selection::Extension);
        QCOMPARE(edit.selectedText(), QString("gz"));
        RenameDelegate::select(&edit, edit.text(), RenameDelegate::Selection::Whole);
        QCOMPARE(edit.selectedText(), edit.text());
        RenameDelegate::select(&edit, edit.text(), RenameDelegate::Selection::End);
        QCOMPARE(edit.cursorPosition(), int(edit.text().size()));
        QVERIFY(!edit.hasSelectedText());
    }

    void renameNeverReplaces()
    {
        QTemporaryDir dir;
        write(dir.path() + "/a.txt", "a");
        write(dir.path() + "/b.txt", "b");
        QVERIFY(FolderTab::renameOnDisk(dir.path(), "a.txt", "b.txt").contains("already exists"));
        QVERIFY(!FolderTab::renameOnDisk(dir.path(), "a.txt", "x/y").isEmpty());
        QVERIFY(!FolderTab::renameOnDisk(dir.path(), "a.txt", "..").isEmpty());
        QVERIFY(!FolderTab::renameOnDisk(dir.path(), "a.txt", "").isEmpty());
        QVERIFY(FolderTab::renameOnDisk(dir.path(), "a.txt", "c.txt").isEmpty());
        QCOMPARE(read(dir.path() + "/c.txt"), QByteArray("a"));
        QCOMPARE(read(dir.path() + "/b.txt"), QByteArray("b"));
    }

    void inlineRenameInTheList()
    {
        QTemporaryDir dir;
        write(dir.path() + "/holiday.jpg", "h");
        write(dir.path() + "/other.txt", "o");
        FolderTab tab(dir.path());
        tab.resize(600, 400);
        tab.show();
        QVERIFY(QTest::qWaitForWindowExposed(&tab));
        QTRY_COMPARE(tab.itemCount(), 2);
        tab.focusName("holiday.jpg");
        tab.startRename();
        QLineEdit *editor = nullptr;
        QTRY_VERIFY((editor = tab.fileView()->viewport()->findChild<QLineEdit *>()));
        QTRY_COMPARE(editor->selectedText(), QString("holiday"));
        QTest::keyClick(editor, Qt::Key_F2); // whole name next
        QCOMPARE(editor->selectedText(), QString("holiday.jpg"));
        QTest::keyClick(editor, Qt::Key_F2);
        QCOMPARE(editor->selectedText(), QString("jpg"));
        QTest::keyClick(editor, Qt::Key_F2);
        QCOMPARE(editor->selectedText(), QString("holiday"));
        QTest::keyClicks(editor, "beach");
        QTest::keyClick(editor, Qt::Key_Return);
        QTRY_VERIFY(QFileInfo::exists(dir.path() + "/beach.jpg"));
        QVERIFY(!QFileInfo::exists(dir.path() + "/holiday.jpg"));
        QCOMPARE(tab.selectedPaths(), QStringList{canonical(dir.path()) + "/beach.jpg"});

        // A taken name is refused and said so.
        QVERIFY(!tab.renameItem("beach.jpg", "other.txt"));
        QVERIFY(tab.statusText().contains("already exists"));
        QVERIFY(QFileInfo::exists(dir.path() + "/beach.jpg"));
    }

    void f2CyclesInTheWindowToo()
    {
        // F2 is also the window's Rename shortcut; inside the editor it must
        // reach the editor instead.
        QTemporaryDir dir;
        write(dir.path() + "/holiday.jpg", "h");
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 1);
        tab->focusName("holiday.jpg");
        tab->fileView()->setFocus();
        QTest::keyClick(tab->fileView(), Qt::Key_F2);
        QLineEdit *editor = nullptr;
        QTRY_VERIFY((editor = tab->fileView()->viewport()->findChild<QLineEdit *>()));
        QTRY_COMPARE(editor->selectedText(), QString("holiday"));
        QTest::keyClick(editor, Qt::Key_F2);
        QCOMPARE(editor->selectedText(), QString("holiday.jpg"));
        QTest::keyClick(editor, Qt::Key_F2);
        QCOMPARE(editor->selectedText(), QString("jpg"));
        // Other window keys don't act on files while typing.
        QTest::keyClick(editor, Qt::Key_D, Qt::ControlModifier);
        QTest::keyClick(editor, Qt::Key_Escape);
        QTest::qWait(100);
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files), QStringList{"holiday.jpg"});
    }

    void deletingLandsOnTheNextItem()
    {
        QTemporaryDir dir;
        for (const char *name : {"a.txt", "b.txt", "c.txt", "d.txt"})
            write(dir.path() + '/' + name, "x");
        FolderTab tab(dir.path());
        QTRY_COMPARE(tab.itemCount(), 4);
        tab.selectNames({"b.txt", "c.txt"});
        QCOMPARE(tab.nameAfterSelection(), QString("d.txt"));
        tab.selectNames({"c.txt", "d.txt"});
        QCOMPARE(tab.nameAfterSelection(), QString("b.txt"));
        tab.focusName("a.txt");
        QCOMPARE(tab.selectedPaths(), QStringList{canonical(dir.path()) + "/a.txt"});
    }

    void replaceDialogShowsBothItems()
    {
        QTemporaryDir dir;
        QImage image(200, 100, QImage::Format_RGB32);
        image.fill(Qt::blue);
        QVERIFY(image.save(dir.path() + "/pic.png"));
        const QPixmap preview = ReplaceDialog::preview(dir.path() + "/pic.png", false, 96);
        QCOMPARE(preview.width(), 96);
        QCOMPARE(preview.height(), 48);
        QVERIFY(!ReplaceDialog::preview(dir.path(), true, 96).isNull());

        FileOperation::Conflict c;
        c.source = dir.path() + "/pic.png";
        c.target = dir.path() + "/pic.png";
        c.sourceSize = 10;
        c.targetSize = 5;
        c.sourceModified = QDateTime::currentDateTime();
        c.targetModified = c.sourceModified.addDays(-1);
        ReplaceDialog dialog(c);
        QStringList texts;
        for (QLabel *label : dialog.findChildren<QLabel *>())
            texts << label->text();
        QVERIFY(texts.join('|').contains("newer"));
        QVERIFY(texts.join('|').contains("larger"));
        // Closing without choosing cancels.
        QVERIFY(dialog.resolution().cancel);
        // Resume is offered because the existing file is smaller.
        bool resume = false;
        for (QPushButton *b : dialog.findChildren<QPushButton *>())
            resume |= b->text().contains("ume");
        QVERIFY(resume);
    }

    void progressWindowSaysWhatIsHappening()
    {
        QCOMPARE(ProgressWindow::timeLeft(3), QString("a few seconds left"));
        QCOMPARE(ProgressWindow::timeLeft(42), QString("about 45 s left"));
        QCOMPARE(ProgressWindow::timeLeft(150), QString("about 3 min left"));
        QCOMPARE(ProgressWindow::timeLeft(3720), QString("about 1 h 2 min left"));

        FileOperation op(FileOperation::Kind::Copy, {"/a/b/song.flac"}, "/c");
        ProgressWindow window(&op);
        window.setFile(2, 5, "/a/b/song.flac");
        window.setProgress(250, 1000, 10, 20, "song.flac");
        QCOMPARE(window.windowTitle(), QString("25% · Copying"));
        QStringList texts;
        for (QLabel *label : window.findChildren<QLabel *>())
            texts << label->text();
        QVERIFY(texts.join('|').contains("item 2 of 5"));
        QVERIFY(texts.join('|').contains("song.flac"));
        // Pause reaches the operation.
        QPushButton *pause = nullptr;
        for (QPushButton *b : window.findChildren<QPushButton *>())
            if (b->text().contains("Pause"))
                pause = b;
        QVERIFY(pause);
        pause->click();
        QVERIFY(op.isPaused());
        window.reject();
        QVERIFY(op.isCancelled());
    }

    // --- FILT-03 ----------------------------------------------------------

    void globalFilterDecides()
    {
        GlobalFilter f;
        auto hides = [&f](const char *name, bool dir = false, bool listed = false) {
            return GlobalFilter::Matcher(f).hides(name, dir, listed);
        };
        QVERIFY(hides(".bashrc"));
        QVERIFY(hides("snap", true, true));
        QVERIFY(!hides("notes.txt"));
        f.showHidden = true;
        QVERIFY(!hides(".bashrc"));
        QVERIFY(!hides("snap", true, true));
        // Patterns hide whether or not hidden files show, files and folders apart.
        f.files = "*.bak; *~";
        f.folders = "node_modules";
        QVERIFY(!hides("a.bak")); // not turned on
        f.hideNames = true;
        QVERIFY(hides("a.BAK"));
        QVERIFY(hides("a.txt~"));
        QVERIFY(!hides("a.bak", true));
        QVERIFY(hides("node_modules", true));
        QVERIFY(!hides("node_modules"));
        f.files = "IMG_\\d+\\.jpg";
        f.filesRegex = true;
        QVERIFY(hides("IMG_12.jpg"));
        QVERIFY(!hides("xIMG_12.jpg"));
        // A broken pattern hides nothing.
        f.files = "(";
        QVERIFY(!hides("("));
        QVERIFY(!GlobalFilter::patternError("(", true).isEmpty());
        QVERIFY(GlobalFilter::patternError("", false).isEmpty());
    }

    void globalFilterAppliesToEveryTab()
    {
        QTemporaryDir dir, config;
        write(dir.path() + "/a.txt", "a");
        write(dir.path() + "/b.bak", "b");
        write(dir.path() + "/.secret", "s");
        write(dir.path() + "/.hidden", "listed.txt\n\n");
        write(dir.path() + "/listed.txt", "l");
        QSettings settings(config.path() + "/c.conf", QSettings::IniFormat);
        MainWindow w(dir.path(), &settings);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 2);
        QCOMPARE(tab->hiddenCount(), 3);
        QVERIFY(tab->statusText().contains("3 hidden"));
        tab->selectAll(); // never the hidden ones
        QCOMPARE(tab->selectedCount(), 2);

        tab->fileView()->setFocus();
        QTest::keyClick(tab->fileView(), Qt::Key_H, Qt::ControlModifier);
        QCOMPARE(tab->itemCount(), 5);
        QCOMPARE(tab->hiddenCount(), 0);
        QVERIFY(!tab->statusText().contains("hidden"));
        FolderTab *second = w.display(0)->addTab(dir.path());
        QTRY_COMPARE(second->itemCount(), 5);

        TabOptions options = w.tabOptions();
        options.filter.showHidden = false;
        options.filter.hideNames = true;
        options.filter.files = "*.bak";
        w.setTabOptions(options);
        QCOMPARE(tab->itemCount(), 1);
        QCOMPARE(second->itemCount(), 1);
        // Remembered.
        QVERIFY(TabOptions::load(settings).filter == options.filter);

        // A hidden file appearing is counted, not shown.
        write(dir.path() + "/.another", "x");
        QTRY_COMPARE(tab->hiddenCount(), 5);
        QCOMPARE(tab->itemCount(), 1);
        // Renaming something to a hidden name says where it went.
        QVERIFY(tab->renameItem("a.txt", ".a.txt"));
        QCOMPARE(tab->itemCount(), 0);
        QVERIFY(tab->statusText().contains("hidden here"));
    }

    void goingUpFromAHiddenFolderIsFine()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/.config/app");
        FolderTab tab(dir.path() + "/.config");
        QTRY_COMPARE(tab.itemCount(), 1);
        tab.goUp();
        QTRY_COMPARE(tab.itemCount(), 0);
        QCOMPARE(tab.hiddenCount(), 1);
        QVERIFY(tab.selectedPaths().isEmpty());
    }

    void globalFilterDialogEdits()
    {
        GlobalFilter f;
        f.hideNames = true;
        f.files = "*.o";
        GlobalFilterDialog dialog(f);
        QVERIFY(dialog.filter() == f);
        QLineEdit *files = dialog.findChildren<QLineEdit *>().first();
        QCOMPARE(files->text(), QString("*.o"));
        QPushButton *ok = dialog.findChildren<QPushButton *>().first();
        for (QCheckBox *box : dialog.findChildren<QCheckBox *>())
            if (box->text().contains("Regular"))
                box->setChecked(true);
        QVERIFY(!ok->isEnabled()); // *.o isn't a regular expression
        files->setText(".*\\.o");
        QVERIFY(ok->isEnabled());
    }

    // --- FCMD-01 ----------------------------------------------------------

    void folderNamesExpand()
    {
        QCOMPARE(CreateFolder::expand("plain"), QStringList{"plain"});
        QCOMPARE(CreateFolder::expand("2026/{Jan,Feb}"), QStringList({"2026/Jan", "2026/Feb"}));
        QCOMPARE(CreateFolder::expand("Disc {08..10}"), QStringList({"Disc 08", "Disc 09", "Disc 10"}));
        QCOMPARE(CreateFolder::expand("{3..1}"), QStringList({"3", "2", "1"}));
        QCOMPARE(CreateFolder::expand("{a,b{1,2}}/x"), QStringList({"a/x", "b1/x", "b2/x"}));
        QCOMPARE(CreateFolder::expand("{a,b}-{c,d}"), QStringList({"a-c", "a-d", "b-c", "b-d"}));
        // Not a list, so just a name.
        QCOMPARE(CreateFolder::expand("{draft}"), QStringList{"{draft}"});
        QCOMPARE(CreateFolder::expand("a{b"), QStringList{"a{b"});
        // Far too many stops instead of eating all the memory.
        QVERIFY(CreateFolder::parse("{1..999999999}", true).size() <= CreateFolder::kMax + 1);
        QVERIFY(CreateFolder::parse("{1..999}/{1..999}/{1..999}", true).size() <= CreateFolder::kMax + 1);
        // One name is taken as it is.
        QCOMPARE(CreateFolder::parse(" {a,b}/ ", false), QStringList{"{a,b}"});
        QCOMPARE(CreateFolder::parse("a\n\n b \na\n", true), QStringList({"a", "b"}));
    }

    void folderNamesAreChecked()
    {
        QVERIFY(CreateFolder::error("a/b").isEmpty());
        QVERIFY(CreateFolder::error("...").isEmpty());
        for (const char *bad : {"", "..", "a/../../b", "/tmp/x", "~/x", "a//b", "."})
            QVERIFY2(!CreateFolder::error(bad).isEmpty(), bad);
        QVERIFY(!CreateFolder::error(QString(300, 'x')).isEmpty());
        QVERIFY(CreateFolder::error(QString(120, 'x') + '/' + QString(200, 'y')).isEmpty());
    }

    void foldersAreCreated()
    {
        QTemporaryDir dir;
        write(dir.path() + "/file", "f");
        QDir().mkpath(dir.path() + "/old");
        const CreateFolder::Result r =
            CreateFolder::create(dir.path(), {"a/b/c", "old", "file", "file/x", "../out", "old/new"});
        QCOMPARE(r.created, QStringList({"a/b/c", "old/new"}));
        QCOMPARE(r.existing, QStringList{"old"});
        QCOMPARE(r.errors.size(), 3);
        QVERIFY(QFileInfo(dir.path() + "/a/b/c").isDir());
        QVERIFY(!QFileInfo::exists(dir.path() + "/../out"));
        QCOMPARE(read(dir.path() + "/file"), QByteArray("f"));
        QCOMPARE(CreateFolder::defaultName(dir.path()), QString("New Folder"));
        QDir().mkpath(dir.path() + "/New Folder");
        QCOMPARE(CreateFolder::defaultName(dir.path()), QString("New Folder (2)"));
    }

    void createFolderDialogWorks()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/taken");
        CreateFolderDialog::Setup setup;
        setup.base = dir.path();
        setup.suggestions = QStringList{"New Folder", "Holiday"};
        CreateFolderDialog dialog(setup);
        QComboBox *name = dialog.findChildren<QComboBox *>().first();
        QCOMPARE(name->count(), 2); // the default isn't offered twice
        QCOMPARE(name->currentText(), QString("New Folder"));
        QPushButton *create = nullptr;
        for (QPushButton *b : dialog.findChildren<QPushButton *>())
            if (b->text().contains("Create"))
                create = b;
        QVERIFY(create && create->isEnabled());
        name->setCurrentText("taken");
        QVERIFY(!create->isEnabled());
        name->setCurrentText("../up");
        QVERIFY(!create->isEnabled());
        dialog.accept(); // Enter does nothing then
        QCOMPARE(dialog.result().created.size(), 0);

        dialog.show();
        QCheckBox *several = dialog.findChild<QCheckBox *>();
        several->setChecked(true);
        auto *names = dialog.findChild<QPlainTextEdit *>();
        QVERIFY(names->isVisible());
        names->setPlainText("taken\nx{1..2}");
        QVERIFY(create->isEnabled());
        names->moveCursor(QTextCursor::End);
        QTest::keyClick(names, Qt::Key_Return); // a new line first
        QVERIFY(dialog.isVisible());
        QTest::keyClick(names, Qt::Key_Return); // then done
        QVERIFY(!dialog.isVisible());
        QCOMPARE(dialog.result().created, QStringList({"x1", "x2"}));
        QCOMPARE(dialog.result().existing, QStringList{"taken"});
    }

    void createFolderFromTheWindow()
    {
        QTemporaryDir dir, config;
        write(dir.path() + "/report.pdf", "r");
        QSettings settings(config.path() + "/c.conf", QSettings::IniFormat);
        MainWindow w(dir.path(), &settings);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 1);
        tab->focusName("report.pdf");
        tab->fileView()->setFocus();
        QStringList offered;
        auto answer = [&](const QString &type, CreateFolder::Then then) {
            QTimer::singleShot(200, &w, [&, type, then] {
                auto *d = qobject_cast<CreateFolderDialog *>(QApplication::activeModalWidget());
                QVERIFY(d);
                const QList<QComboBox *> boxes = d->findChildren<QComboBox *>();
                for (int i = 0; i < boxes.first()->count(); ++i)
                    offered << boxes.first()->itemText(i);
                boxes.first()->setCurrentText(type);
                boxes.last()->setCurrentIndex(int(then));
                d->accept();
            });
            // The first dialog having closed, the window is active again only
            // if asked for on the offscreen platform.
            w.activateWindow();
            QVERIFY(QTest::qWaitForWindowActive(&w));
            QTest::keyClick(&w, Qt::Key_F7);
        };
        answer("one/two", CreateFolder::Then::Select);
        QVERIFY(offered.contains("report")); // named for the selected file
        QVERIFY(QFileInfo(dir.path() + "/one/two").isDir());
        QTRY_COMPARE(tab->selectedPaths(), QStringList{canonical(dir.path()) + "/one"});

        answer(".dot", CreateFolder::Then::Select);
        QTRY_VERIFY(tab->statusText().contains("hidden here"));

        answer("tabbed", CreateFolder::Then::NewTab);
        QCOMPARE(w.display(0)->tabCount(), 2);
        QCOMPARE(w.activeTab()->currentPath(), canonical(dir.path()) + "/tabbed");
        QCOMPARE(w.tabOptions().createThen, QString("tab"));
        QCOMPARE(w.tabOptions().createNames.first(), QString("tabbed"));

        w.display(0)->setCurrentIndex(0);
        answer("across", CreateFolder::Then::OtherSide);
        QVERIFY(w.isDual());
        QCOMPARE(w.partnerTab()->currentPath(), canonical(dir.path()) + "/across");
        answer("deep/er", CreateFolder::Then::Open);
        QCOMPARE(tab->currentPath(), canonical(dir.path()) + "/deep/er");
    }

    // --- CLIP-01 ----------------------------------------------------------

    void clipboardSpeaksOtherFileManagers()
    {
        FileClipboard *clip = FileClipboard::instance();
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        write(base + "/a b#1%.txt", "a");
        QDir().mkpath(base + "/real");
        write(base + "/real/x", "x");
        QVERIFY(QFile::link(base + "/real", base + "/alias"));
        QVERIFY(QFile::link(base + "/real/x", base + "/link"));

        clip->setFiles({base + "/a b#1%.txt"}, true);
        const QMimeData *mime = QGuiApplication::clipboard()->mimeData();
        QCOMPARE(mime->data("x-special/gnome-copied-files"),
                 QByteArray("cut\n") + QUrl::fromLocalFile(base + "/a b#1%.txt").toEncoded());
        QCOMPARE(mime->data("application/x-kde-cutselection"), QByteArray("1"));
        QCOMPARE(mime->text(), base + "/a b#1%.txt");
        QCOMPARE(clip->files().paths, QStringList{base + "/a b#1%.txt"});
        QVERIFY(clip->files().cut);
        QVERIFY(clip->isCut(base + "/a b#1%.txt"));

        // From KDE: URLs, with a separate mark for a cut. Paths through a
        // linked folder come out the same; a link itself stays a link.
        auto *kde = new QMimeData;
        kde->setUrls({QUrl::fromLocalFile(base + "/alias/x"), QUrl::fromLocalFile(base + "/link"),
                      QUrl::fromLocalFile(base + "/real/"), QUrl("sftp://host/y")});
        QGuiApplication::clipboard()->setMimeData(kde);
        FileClipboard::Files files = clip->files();
        QCOMPARE(files.paths, QStringList({base + "/real/x", base + "/link", base + "/real"}));
        QVERIFY(!files.cut);
        QCOMPARE(files.remote, 1);
        QVERIFY(!clip->isCut(base + "/a b#1%.txt"));

        // From a GNOME program that only offers its own format.
        auto *gnome = new QMimeData;
        gnome->setData("x-special/gnome-copied-files", "cut\nfile://" + base.toUtf8() + "/real/x\n");
        QGuiApplication::clipboard()->setMimeData(gnome);
        QCOMPARE(clip->files().paths, QStringList{base + "/real/x"});
        QVERIFY(clip->files().cut);

        clip->setText("just text");
        QVERIFY(clip->files().paths.isEmpty());
        QVERIFY(!clip->isCut(base + "/real/x"));
    }

    void copyAndPasteInTheWindow()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        QDir().mkpath(base + "/from");
        QDir().mkpath(base + "/to");
        write(base + "/from/one.txt", "1");
        write(base + "/from/two.txt", "2");
        MainWindow w(base + "/from");
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 2);
        auto press = [&](int key) {
            tab->fileView()->setFocus();
            QTest::keyClick(tab->fileView(), Qt::Key(key), Qt::ControlModifier);
        };
        tab->selectNames({"one.txt"});
        press(Qt::Key_C);
        QCOMPARE(FileClipboard::instance()->files().paths, QStringList{base + "/from/one.txt"});

        // Into its own folder: a copy under a free name, which is selected.
        press(Qt::Key_V);
        QTRY_COMPARE(tab->selectedPaths(), QStringList{base + "/from/one (2).txt"});
        QCOMPARE(read(base + "/from/one (2).txt"), QByteArray("1"));

        // Cut: dimmed until it is pasted, then gone from the clipboard.
        tab->selectNames({"two.txt", "one.txt"});
        press(Qt::Key_X);
        const int row = tab->model()->rowOf("two.txt");
        QVERIFY(tab->model()->index(row, 0).data(FileModel::CutRole).toBool());
        QVERIFY(tab->openPath(base + "/to"));
        QTRY_COMPARE(tab->itemCount(), 0);
        press(Qt::Key_V);
        QTRY_COMPARE(tab->selectedCount(), 2);
        QCOMPARE(QDir(base + "/from").entryList(QDir::Files), QStringList{"one (2).txt"});
        QCOMPARE(read(base + "/to/two.txt"), QByteArray("2"));
        QVERIFY(FileClipboard::instance()->files().paths.isEmpty());

        // Nothing to paste says so.
        FileClipboard::instance()->setText("words");
        press(Qt::Key_V);
        QVERIFY(w.statusBar()->currentMessage().contains("no files"));
        QVERIFY(!w.pasteLinks(FileOperation::LinkType::Symbolic));
    }

    void cuttingAndPastingInPlaceDoesNothing()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        write(base + "/a.txt", "a");
        MainWindow w(base);
        QTRY_COMPARE(w.activeTab()->itemCount(), 1);
        FileClipboard::instance()->setFiles({base + "/a.txt"}, true);
        OperationRunner *runner = w.pasteFiles();
        QVERIFY(runner);
        QSignalSpy done(runner, &OperationRunner::finished);
        QVERIFY(done.wait());
        QCOMPARE(QDir(base).entryList(QDir::Files), QStringList{"a.txt"});
        // Still cut, ready to be pasted somewhere else.
        QVERIFY(FileClipboard::instance()->isCut(base + "/a.txt"));
        // What couldn't be moved stays; what was moved doesn't.
        const FileClipboard::Files pasted{{base + "/a.txt", base + "/gone.txt"}, true};
        FileClipboard::instance()->setFiles(pasted.paths, true);
        FileClipboard::instance()->movedAway(pasted);
        QCOMPARE(FileClipboard::instance()->files().paths, QStringList{base + "/a.txt"});
        // Something else copied meanwhile is left alone.
        FileClipboard::instance()->setText("other");
        FileClipboard::instance()->movedAway(pasted);
        QCOMPARE(QGuiApplication::clipboard()->text(), QString("other"));
    }

    void clipboardKeysInThePathFieldEditText()
    {
        QTemporaryDir dir;
        write(dir.path() + "/keep.txt", "k");
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 1);
        tab->selectAll();
        FileClipboard::instance()->setText("/pasted");
        tab->editPath();
        QLineEdit *edit = tab->breadcrumb()->editor();
        QTRY_VERIFY(edit->hasFocus());
        edit->selectAll();
        QTest::keyClick(edit, Qt::Key_V, Qt::ControlModifier);
        QCOMPARE(edit->text(), QString("/pasted"));
        edit->selectAll();
        QTest::keyClick(edit, Qt::Key_X, Qt::ControlModifier);
        QCOMPARE(QGuiApplication::clipboard()->text(), QString("/pasted"));
        QVERIFY(edit->text().isEmpty());
    }

    void linksAreMade()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        QDir().mkpath(base + "/a/sub");
        QDir().mkpath(base + "/b");
        write(base + "/a/f.txt", "f");
        auto link = [&](FileOperation::LinkType type, const QStringList &sources, const QString &to) {
            FileOperation op(FileOperation::Kind::Link, sources, to);
            op.setLinkType(type);
            op.run();
            return std::make_pair(op.created(), op.errors());
        };
        using Type = FileOperation::LinkType;
        auto r = link(Type::Symbolic, {base + "/a/f.txt", base + "/a/sub"}, base + "/b");
        QCOMPARE(r.first, QStringList({base + "/b/f.txt", base + "/b/sub"}));
        char target[4096] = {};
        auto readLink = [&](const QString &path) {
            const ssize_t n = ::readlink(path.toLocal8Bit().constData(), target, sizeof target);
            return QString::fromLocal8Bit(target, n < 0 ? 0 : n);
        };
        QCOMPARE(readLink(base + "/b/f.txt"), base + "/a/f.txt");
        // A taken name gets a number; nothing is replaced.
        r = link(Type::Relative, {base + "/a/f.txt"}, base + "/b");
        QCOMPARE(r.first, QStringList{base + "/b/f (2).txt"});
        QCOMPARE(readLink(base + "/b/f (2).txt"), QString("../a/f.txt"));
        QCOMPARE(read(base + "/b/f (2).txt"), QByteArray("f"));
        // Beside the original it is called a link.
        r = link(Type::Hard, {base + "/a/f.txt"}, base + "/a");
        QCOMPARE(r.first, QStringList{base + "/a/Link to f.txt"});
        struct stat one, two;
        QVERIFY(::stat((base + "/a/f.txt").toLocal8Bit().constData(), &one) == 0);
        QVERIFY(::stat((base + "/a/Link to f.txt").toLocal8Bit().constData(), &two) == 0);
        QCOMPARE(one.st_ino, two.st_ino);
        // Folders can't have hard links; missing items are reported.
        r = link(Type::Hard, {base + "/a/sub", base + "/a/none"}, base + "/b");
        QVERIFY(r.first.isEmpty());
        QCOMPARE(r.second.size(), 2);
        QVERIFY(r.second.first().contains("hard link"));
    }

    // --- CLIP-03 ----------------------------------------------------------

    void namesAreFormatted()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        write(base + "/my file.tar.gz", "12345");
        QDir().mkpath(base + "/v1.2");
        const QString file = base + "/my file.tar.gz";
        using Style = NameFormat::Style;
        auto as = [&](Style style, const QString &path) { return NameFormat::apply(NameFormat::format(style), path); };
        QCOMPARE(as(Style::FullPath, file), file);
        QCOMPARE(as(Style::Name, file), QString("my file.tar.gz"));
        QCOMPARE(as(Style::Stem, file), QString("my file.tar"));
        QCOMPARE(as(Style::Stem, base + "/v1.2"), QString("v1.2")); // a folder has no extension
        QCOMPARE(as(Style::Stem, base + "/.bashrc"), QString(".bashrc"));
        QCOMPARE(as(Style::Folder, file), base);
        QCOMPARE(as(Style::Url, file), "file://" + base + "/my%20file.tar.gz");
        QCOMPARE(as(Style::Quoted, file), "'" + file + "'");
        QCOMPARE(NameFormat::quoted("it's"), QString("'it'\\''s'"));
        QCOMPARE(NameFormat::quoted("/usr/bin"), QString("/usr/bin"));
        QCOMPARE(NameFormat::quoted(""), QString("''"));
        QCOMPARE(NameFormat::quoted("a\n"), QString("'a\n'"));
        QCOMPARE(NameFormat::apply("[{NAME}]({ext})\\t{bytes}\\n{nope}{", file),
                 QString("[my file.tar.gz](gz)\t5\n{nope}{"));
        QCOMPARE(NameFormat::apply("<{ext}>", base + "/v1.2"), QString("<>"));
        QCOMPARE(NameFormat::applyAll("{folder}", {file, base + "/v1.2"}, false), base);
        QCOMPARE(NameFormat::applyAll("{name}", {file, base + "/v1.2"}, true), QString("my file.tar.gz v1.2"));
    }

    void namesAreCopiedFromTheWindow()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        write(base + "/a.txt", "a");
        write(base + "/b.txt", "b");
        MainWindow w(base);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 2);
        tab->fileView()->setFocus();
        // Nothing selected: the folder itself.
        tab->selectNone();
        QTest::keyClick(tab->fileView(), Qt::Key_C, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(QGuiApplication::clipboard()->text(), base);
        tab->selectAll();
        QTest::keyClick(tab->fileView(), Qt::Key_C, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(QGuiApplication::clipboard()->text(), base + "/a.txt\n" + base + "/b.txt");
        QTest::keyClick(tab->fileView(), Qt::Key_C, Qt::ControlModifier | Qt::AltModifier);
        QCOMPARE(QGuiApplication::clipboard()->text(), QString("a.txt\nb.txt"));
        QVERIFY(FileClipboard::instance()->files().paths.isEmpty()); // text, not files
        QTimer::singleShot(200, &w, [] {
            auto *d = qobject_cast<NameFormatDialog *>(QApplication::activeModalWidget());
            QVERIFY(d);
            d->findChild<QComboBox *>()->setCurrentText("{stem}!");
            d->accept();
        });
        w.copyNamesAs();
        QCOMPARE(QGuiApplication::clipboard()->text(), QString("a!\nb!"));
        QCOMPARE(w.tabOptions().nameFormats, QStringList{"{stem}!"});
    }

    void clickingSelectsInEveryViewMode()
    {
        QTemporaryDir dir;
        for (const char *name : {"a.txt", "b.txt", "c.txt"})
            write(dir.path() + '/' + name, "x");
        FolderTab tab(dir.path());
        tab.resize(700, 500);
        tab.show();
        QVERIFY(QTest::qWaitForWindowExposed(&tab));
        QTRY_COMPARE(tab.itemCount(), 3);
        for (int m = 0; m < int(ViewFormat::Mode::Count); ++m) {
            tab.selectNone();
            tab.setViewMode(ViewFormat::Mode(m));
            QAbstractItemView *view = tab.fileView();
            auto click = [&](int row, Qt::KeyboardModifiers keys) {
                const QRect r = view->visualRect(tab.proxy()->index(row, 0));
                QTest::mouseClick(view->viewport(), Qt::LeftButton, keys, r.center());
            };
            click(0, Qt::NoModifier);
            QCOMPARE(tab.selectedPaths(), QStringList{canonical(dir.path()) + "/a.txt"});
            click(2, Qt::ControlModifier);
            QCOMPARE(tab.selectedCount(), 2);
        }
        // Changing the mode keeps the selection.
        tab.selectNames({"b.txt", "c.txt"});
        for (int m = 0; m < int(ViewFormat::Mode::Count); ++m) {
            tab.setViewMode(ViewFormat::Mode(m));
            QCOMPARE(tab.selectedCount(), 2);
        }
    }

    void iconModesLayOutAnyOrder()
    {
        QTemporaryDir dir;
        write(dir.path() + "/a", "x");
        const QString longer = "a considerably longer name than fits in any one cell of the grid.txt";
        write(dir.path() + '/' + longer, "x");
        for (int i = 0; i < 40; ++i)
            write(dir.path() + QString("/file %1.txt").arg(i), "x");
        FolderTab tab(dir.path());
        tab.resize(700, 400);
        tab.show();
        QVERIFY(QTest::qWaitForWindowExposed(&tab));
        QTRY_COMPARE(tab.itemCount(), 42);
        QListView *icons = tab.iconView();
        for (auto mode : {ViewFormat::Mode::LargeIcons, ViewFormat::Mode::Thumbnails, ViewFormat::Mode::SmallIcons,
                          ViewFormat::Mode::Tiles}) {
            // List runs down in columns; the others run across all the same.
            tab.setViewMode(ViewFormat::Mode::List);
            tab.setViewMode(mode);
            QCoreApplication::processEvents();
            const QRect first = icons->visualRect(tab.proxy()->index(0, 0));
            const QRect second = icons->visualRect(tab.proxy()->index(1, 0));
            QVERIFY2(second.left() > first.left(), qPrintable(ViewFormat::modeTitle(mode)));
            QVERIFY(icons->visualRect(tab.proxy()->index(20, 0)).top() > first.bottom());
            // Names aren't cut to the first one's width.
            if (mode == ViewFormat::Mode::SmallIcons)
                QVERIFY(second.width() > 2 * first.width());
            // Nor do long ones run into the next item.
            QVERIFY(!second.intersects(icons->visualRect(tab.proxy()->index(2, 0))));
        }
    }

    // --- SEL-11 -----------------------------------------------------------

    void accentsAreStripped()
    {
        const QString name = QString::fromUtf8("Crème Brûlée.txt");
        NameMatch::Stripped s = NameMatch::strip(name, true);
        QCOMPARE(s.text, QString("Creme Brulee.txt"));
        QCOMPARE(s.original(6), 6);
        QCOMPARE(NameMatch::strip(name, false).text, name);
        // Accents spelled separately, as names from a Mac have them.
        const QString apart = name.normalized(QString::NormalizationForm_D);
        s = NameMatch::strip(apart, true);
        QCOMPARE(s.text, QString("Creme Brulee.txt"));
        QCOMPARE(s.original(3), 4);
        QCOMPARE(s.original(int(s.text.size())), int(apart.size()));
        const QString emoji = QString::fromUtf8("é😀é");
        QCOMPARE(NameMatch::strip(emoji, true).text, QString::fromUtf8("e😀e"));
        QCOMPARE(NameMatch::lengthWithoutExtension("a.tar.gz", false), 5);
        QCOMPARE(NameMatch::lengthWithoutExtension("v1.2", true), 4);
    }

    void findMatchesNames()
    {
        FindOptions o;
        auto at = [&o](const char *text, const char *name, bool dir = false) {
            return FindMatcher(QString::fromUtf8(text), o).match(QString::fromUtf8(name), dir);
        };
        using Range = QPair<int, int>;
        QCOMPARE(at("REP", "report.pdf"), Range(0, 3));
        QCOMPARE(at("port", "report.pdf"), Range(2, 4));
        QCOMPARE(at("resume", "My Résumé.pdf"), Range(3, 6));
        QCOMPARE(at("résumé", "My resume.pdf"), Range(3, 6));
        QCOMPARE(at("pdf", "report.pdf"), Range(7, 3));
        QCOMPARE(at("x", "report.pdf"), Range(-1, 0));
        QCOMPARE(at("", "report.pdf"), Range(-1, 0));
        o.ignoreExtensions = true;
        QCOMPARE(at("pdf", "report.pdf"), Range(-1, 0));
        QCOMPARE(at("pdf", "my.pdf", true), Range(3, 3));
        o.anywhere = false;
        QCOMPARE(at("port", "report.pdf"), Range(-1, 0));
        o.ignoreAccents = false;
        QCOMPARE(at("resume", "Résumé.pdf"), Range(-1, 0));
    }

    void typingFindsNames()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        for (const char *name : {"alpha.txt", "beta.txt", "delta.txt", "dingo.txt", "dog.txt", "my dog.txt", "zeta.txt"})
            write(base + '/' + name, "x");
        QDir().mkpath(base + "/sub");
        MainWindow w(base);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 8);
        QWidget *list = tab->fileView();
        list->setFocus();
        QLineEdit *field = tab->findBar()->editor();
        auto found = [&] { return tab->selectedPaths().isEmpty() ? QString() : QFileInfo(tab->selectedPaths().first()).fileName(); };

        QTest::keyClick(list, Qt::Key_D);
        QVERIFY(field->hasFocus());
        QCOMPARE(field->text(), QString("d"));
        QCOMPARE(found(), QString("delta.txt"));
        QTest::keyClick(field, Qt::Key_O);
        QCOMPARE(found(), QString("dog.txt")); // a start is preferred to "my dog"
        QTest::keyClick(field, Qt::Key_Down);
        QCOMPARE(found(), QString("my dog.txt"));
        QTest::keyClick(field, Qt::Key_F3);
        QCOMPARE(found(), QString("dog.txt")); // round again
        QTest::keyClick(field, Qt::Key_Up);
        QCOMPARE(found(), QString("my dog.txt"));
        // Backspace edits; it doesn't go up a folder.
        QTest::keyClick(field, Qt::Key_Backspace);
        QCOMPARE(tab->currentPath(), base);
        QCOMPARE(field->text(), QString("d"));
        QTest::keyClicks(field, " x");
        QCOMPARE(found(), QString("delta.txt")); // no match leaves the cursor
        // Escape closes it and keeps what was found.
        QTest::keyClick(field, Qt::Key_Escape);
        QVERIFY(tab->findBar()->isHidden());
        QVERIFY(list->hasFocus());
        QCOMPARE(found(), QString("delta.txt"));

        // One letter repeated steps through the names starting with it.
        tab->focusName("alpha.txt");
        for (const char *name : {"delta.txt", "dingo.txt", "dog.txt", "delta.txt"}) {
            QTest::keyClick(tab->findBar()->isHidden() ? list : field, Qt::Key_D);
            QCOMPARE(found(), QString(name));
        }
        // Clicking in the list closes it.
        QTest::mouseClick(tab->fileView()->viewport(), Qt::LeftButton, Qt::NoModifier,
                          tab->fileView()->visualRect(tab->proxy()->index(0, 0)).center());
        QVERIFY(tab->findBar()->isHidden());
        // F3 repeats the last search.
        QTest::keyClick(list, Qt::Key_F3);
        QVERIFY(found().startsWith('d'));

        // Enter opens a folder; a new folder starts afresh.
        QTest::keyClick(list, Qt::Key_S);
        QCOMPARE(found(), QString("sub"));
        QTest::keyClick(field, Qt::Key_Return);
        QCOMPARE(tab->currentPath(), base + "/sub");
        QVERIFY(tab->findBar()->isHidden());
        // Space and shortcuts don't start it.
        QTest::keyClick(list, Qt::Key_Space);
        QTest::keyClick(list, Qt::Key_I, Qt::ControlModifier);
        QVERIFY(tab->findBar()->isHidden());
        // Enter on text that matches nothing opens nothing.
        QTest::keyClick(list, Qt::Key_Q);
        QTest::keyClick(field, Qt::Key_Return);
        QCOMPARE(tab->currentPath(), base + "/sub");
    }

    void findCopiesTheFoundFile()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        write(base + "/one.txt", "1");
        write(base + "/two.txt", "2");
        MainWindow w(base);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 2);
        tab->fileView()->setFocus();
        QTest::keyClick(tab->fileView(), Qt::Key_T);
        QLineEdit *field = tab->findBar()->editor();
        QTest::keyClick(field, Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(FileClipboard::instance()->files().paths, QStringList{base + "/two.txt"});
        // With text selected it is the text.
        field->selectAll();
        QTest::keyClick(field, Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(QGuiApplication::clipboard()->text(), QString("t"));
        // Delete edits the text and never the files.
        field->end(false);
        QTest::keyClick(field, Qt::Key_Delete);
        QCOMPARE(QDir(base).entryList(QDir::Files).size(), 2);
    }

    void findOptionsApply()
    {
        QTemporaryDir dir;
        for (const char *name : {"report final.txt", "report.txt", "a report.txt", "zoo.txt"})
            write(dir.path() + '/' + name, "x");
        FolderTab tab(dir.path());
        tab.resize(600, 300);
        tab.show();
        QVERIFY(QTest::qWaitForWindowActive(&tab));
        QTRY_COMPARE(tab.itemCount(), 4);
        auto current = [&] { return tab.fileView()->currentIndex().siblingAtColumn(0).data(Qt::EditRole).toString(); };
        auto marks = [&] { return static_cast<MatchScrollBar *>(tab.fileView()->verticalScrollBar())->marks().size(); };
        tab.findBar()->open("rep");
        QCOMPARE(current(), QString("report final.txt"));
        QCOMPARE(marks(), 3);
        FindOptions o;
        o.preferShorter = true;
        tab.setFindOptions(o);
        QCOMPARE(current(), QString("report.txt"));
        o.anywhere = false;
        o.scrollMarks = false;
        tab.setFindOptions(o);
        QCOMPARE(marks(), 0);
        o.scrollMarks = true;
        o.keepHighlights = true;
        tab.setFindOptions(o);
        QCOMPARE(marks(), 2);
        // Kept until Escape in the list; the selection goes with the next one.
        QTest::keyClick(tab.findBar()->editor(), Qt::Key_Escape);
        QCOMPARE(marks(), 2);
        // A new file that matches is marked as well.
        write(dir.path() + "/repeat.txt", "x");
        QTRY_COMPARE(marks(), 3);
        QTest::keyClick(tab.fileView(), Qt::Key_Escape);
        QCOMPARE(marks(), 0);
        QCOMPARE(tab.selectedCount(), 1);
        // In Power mode only the cursor moves, not the gathered selection.
        tab.setViewMode(ViewFormat::Mode::Power);
        tab.selectNames({"zoo.txt"});
        tab.findBar()->open("report f");
        QCOMPARE(current(), QString("report final.txt"));
        QCOMPARE(tab.selectedPaths(), QStringList{canonical(dir.path()) + "/zoo.txt"});
    }

    // --- FILT-01 ----------------------------------------------------------

    void quickFilterMatches()
    {
        QuickFilter f;
        auto shows = [&f](const char *name, bool dir = false) {
            return QuickFilter::Matcher(f).matches(QString::fromUtf8(name), dir);
        };
        QVERIFY(shows("anything"));
        f.text = "port";
        QVERIFY(shows("Report.pdf"));
        QVERIFY(!shows("notes.txt"));
        f.text = "my file; *.JPG";
        QVERIFY(shows("not my file.txt"));
        QVERIFY(shows("a.jpg"));
        QVERIFY(!shows("a.jpg.bak")); // wildcards say where the rest may go
        QVERIFY(!shows("my.file"));
        f.text = ";";
        QVERIFY(shows("a"));
        f.text = "[2026] a?c";
        QVERIFY(shows("[2026] abc"));
        QVERIFY(!shows("2 abc"));
        f.text = "resume";
        QVERIFY(shows("Mon Résumé.pdf"));
        f.mode.ignoreAccents = false;
        QVERIFY(!shows("Mon Résumé.pdf"));
        f.mode.anyWord = true;
        f.text = "cat  dog";
        QVERIFY(shows("hotdog.txt"));
        QVERIFY(shows("cat"));
        QVERIFY(!shows("cow"));
        f.mode.anyWord = false;
        QVERIFY(!shows("hotdog.txt"));
        f.mode.partial = false;
        f.text = "report.pdf";
        QVERIFY(shows("Report.PDF"));
        QVERIFY(!shows("my report.pdf"));
        f.mode.ignoreExtensions = true;
        f.text = "report";
        QVERIFY(shows("report.pdf"));
        QVERIFY(!shows("report.pdf", true)); // a folder has no extension
        f.mode.ignoreExtensions = false;
        f.mode.partial = true;
        f.mode.regex = true;
        f.text = "^img_\\d+";
        QVERIFY(shows("IMG_12.jpg"));
        QVERIFY(!shows("IMG_x.jpg"));
        QVERIFY(f.error().isEmpty());
        f.text = "(";
        QVERIFY(!f.error().isEmpty());
    }

    void filterBarFilters()
    {
        QTemporaryDir dir, config;
        const QString base = canonical(dir.path());
        for (const char *name : {"a.jpg", "b.jpg", "c.png", "notes.txt", ".dot.jpg"})
            write(base + '/' + name, "x");
        QDir().mkpath(base + "/photos");
        QSettings settings(config.path() + "/c.conf", QSettings::IniFormat);
        MainWindow w(base, &settings);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 5);
        QWidget *list = tab->fileView();
        list->setFocus();
        tab->selectNames({"notes.txt"});
        QTest::keyClick(list, Qt::Key_F, Qt::ControlModifier);
        QLineEdit *field = tab->filterBar()->editor();
        QVERIFY(field->hasFocus());
        QTest::keyClicks(field, "*.jpg");
        QCOMPARE(tab->itemCount(), 2);
        QCOMPARE(tab->filteredOutCount(), 3);
        QCOMPARE(tab->hiddenCount(), 1);
        QVERIFY(tab->statusText().contains("3 filtered out"));
        QVERIFY(tab->statusText().contains("1 hidden"));
        QCOMPARE(tab->selectedPaths(), QStringList{base + "/a.jpg"}); // the first match

        // Enter goes to the list with the filter still on; find works there.
        QTest::keyClick(field, Qt::Key_Return);
        QVERIFY(list->hasFocus());
        QCOMPARE(tab->itemCount(), 2);
        QTest::keyClick(list, Qt::Key_B);
        QCOMPARE(tab->selectedPaths(), QStringList{base + "/b.jpg"});
        QTest::keyClick(tab->findBar()->editor(), Qt::Key_Escape);
        // Files that come and go are filtered too.
        write(base + "/d.jpg", "x");
        write(base + "/e.png", "x");
        QTRY_COMPARE(tab->itemCount(), 3);
        QTRY_COMPARE(tab->filteredOutCount(), 4);
        // A name that stops matching says why it went.
        QVERIFY(tab->renameItem("d.jpg", "d.gif"));
        QVERIFY(tab->statusText().contains("doesn't match the filter"));
        // Select All takes only what shows.
        tab->selectAll();
        QCOMPARE(tab->selectedCount(), 2);
        // Escape in the list: the selection first, then the filter.
        QTest::keyClick(list, Qt::Key_Escape);
        QCOMPARE(tab->itemCount(), 2);
        QTest::keyClick(list, Qt::Key_Escape);
        QCOMPARE(tab->itemCount(), 7);
        QVERIFY(tab->filterBar()->isHidden());
        QVERIFY(list->hasFocus());

        // A half-typed expression keeps the last whole one.
        QTest::keyClick(list, Qt::Key_F, Qt::ControlModifier);
        for (QAction *a : tab->filterBar()->optionsMenu()->actions())
            if (a->text() == "Regular Expression")
                a->trigger();
        QTest::keyClicks(field, "png");
        QCOMPARE(tab->itemCount(), 2);
        QTest::keyClicks(field, "(");
        QCOMPARE(tab->itemCount(), 2);
        // These ways of matching can become the defaults.
        for (QAction *a : tab->filterBar()->optionsMenu()->actions())
            if (a->text() == "Make These the Defaults")
                a->trigger();
        QVERIFY(w.tabOptions().filterMode.regex);
        QVERIFY(TabOptions::load(settings).filterMode.regex);

        // Another folder clears it.
        QVERIFY(tab->openPath(base + "/photos"));
        QVERIFY(tab->filterBar()->isHidden());
        QVERIFY(!tab->proxy()->quickFilter().isActive());
        QVERIFY(tab->fileView()->hasFocus());
        // Unless it's asked to stay.
        TabOptions options = w.tabOptions();
        options.filterClearOnNavigate = false;
        options.filterRealTime = false;
        w.setTabOptions(options);
        QTest::keyClick(list, Qt::Key_F, Qt::ControlModifier);
        QTest::keyClicks(field, "png");
        QVERIFY(!tab->proxy()->quickFilter().isActive()); // waits for Enter
        QTest::keyClick(field, Qt::Key_Return);
        QVERIFY(tab->openPath(base));
        QTRY_COMPARE(tab->itemCount(), 2);
        QVERIFY(!tab->filterBar()->isHidden());
        // Closing it by its button shows everything.
        tab->filterBar()->close();
        QCOMPARE(tab->itemCount(), 7);
    }

    void filteringOneSideLeavesTheKeyboardAlone()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/sub");
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        w.setDual(true);
        FolderTab *left = w.display(0)->currentTab();
        FolderTab *right = w.display(1)->currentTab();
        QTRY_COMPARE(left->itemCount(), 1);
        left->openFilterBar();
        right->fileView()->setFocus();
        QVERIFY(left->openPath(dir.path() + "/sub"));
        QVERIFY(left->filterBar()->isHidden());
        QVERIFY(right->fileView()->hasFocus());
    }

    // --- CUST-15 ----------------------------------------------------------

    void rightClickMenuFitsWhatWasClicked()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        for (const char *name : {"a.txt", "b.txt", "c.txt"})
            write(base + '/' + name, "x");
        QDir().mkpath(base + "/folder");
        MainWindow w(base);
        w.resize(900, 600);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 4);
        QStringList shown;
        // Right-clicks, notes the menu's entries, and closes it.
        auto rightClick = [&](const QPoint &at) {
            QWidget *viewport = tab->fileView()->viewport();
            QTest::mousePress(viewport, Qt::RightButton, Qt::NoModifier, at);
            QContextMenuEvent event(QContextMenuEvent::Mouse, at, viewport->mapToGlobal(at));
            QApplication::sendEvent(viewport, &event);
            QTest::mouseRelease(viewport, Qt::RightButton, Qt::NoModifier, at);
            shown.clear();
            auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            QVERIFY(menu);
            for (QAction *a : menu->actions())
                if (!a->isSeparator())
                    shown << a->text();
            menu->close();
        };
        auto itemAt = [&](const char *name) {
            const int row = tab->proxy()->mapFromSource(tab->model()->index(tab->model()->rowOf(name), 0)).row();
            return tab->fileView()->visualRect(tab->proxy()->index(row, 0)).center();
        };
        for (int m = 0; m < int(ViewFormat::Mode::Count); ++m) {
            tab->setViewMode(ViewFormat::Mode(m));
            tab->selectNames({"a.txt"});
            // An unselected item: that one alone.
            rightClick(itemAt("b.txt"));
            QCOMPARE(tab->selectedPaths(), QStringList{base + "/b.txt"});
            QVERIFY(shown.contains("Open"));
            QVERIFY(shown.contains("Rename"));
            QVERIFY(shown.contains("Move to Trash"));
            QVERIFY(!shown.contains("Paste Into Folder"));
            QVERIFY(!shown.contains("Copy to Other Side")); // there's no other side
            // One of several selected: all of them.
            tab->selectNames({"a.txt", "c.txt"});
            rightClick(itemAt("c.txt"));
            QCOMPARE(tab->selectedCount(), 2);
            QVERIFY(shown.contains("Open")); // all of them (IDEA-11)
            QVERIFY(!shown.contains("Rename"));
            QVERIFY(shown.contains("Duplicate"));
            rightClick(itemAt("folder"));
            QVERIFY(shown.contains("Open in New Tab"));
            QVERIFY(shown.contains("Paste Into Folder"));
            // Empty space: the folder's own menu.
            rightClick(QPoint(tab->fileView()->viewport()->width() - 4, tab->fileView()->viewport()->height() - 4));
            QVERIFY(shown.contains("Create Folder…"));
            QVERIFY(shown.contains("Paste"));
            QVERIFY(shown.contains("View Mode"));
            QVERIFY(!shown.contains("Move to Trash"));
        }
        w.setDual(true);
        tab->selectNames({"a.txt"});
        rightClick(itemAt("a.txt"));
        QVERIFY(shown.contains("Copy to Other Side"));

        // The menu key is about the selection, with the cursor on it.
        tab->setViewMode(ViewFormat::Mode::Details);
        tab->focusName("a.txt");
        tab->selectNames({"b.txt"});
        tab->fileView()->selectionModel()->setCurrentIndex(tab->proxy()->index(0, 0), QItemSelectionModel::NoUpdate);
        QSignalSpy asked(tab, &FolderTab::contextMenuRequested);
        QContextMenuEvent key(QContextMenuEvent::Keyboard, QPoint(), QPoint());
        QApplication::sendEvent(tab->fileView(), &key);
        QCOMPARE(asked.size(), 1);
        QVERIFY(asked.at(0).at(1).toBool());
        QCOMPARE(tab->fileView()->currentIndex().siblingAtColumn(0).data(Qt::EditRole).toString(), QString("b.txt"));
        if (QWidget *menu = QApplication::activePopupWidget())
            menu->close();
    }

    void rightClickMenuActsOnTheClickedSide()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        QDir().mkpath(base + "/left/inner");
        QDir().mkpath(base + "/right");
        write(base + "/left/l.txt", "l");
        write(base + "/right/r.txt", "r");
        MainWindow w(base + "/left");
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        w.setDual(true);
        FolderTab *left = w.display(0)->currentTab();
        FolderTab *right = w.display(1)->currentTab();
        QVERIFY(right->openPath(base + "/right"));
        QTRY_COMPARE(left->itemCount(), 2);
        QTRY_COMPARE(right->itemCount(), 1);
        // Locked: the left is the source even while the right is in use.
        w.activateSide(0);
        w.lockActiveSide(Role::Source);
        w.activateSide(1);
        QCOMPARE(w.sourceTab(), left);
        left->selectNames({"l.txt"});
        right->selectNames({"r.txt"});
        auto trigger = [&](const QString &text) {
            QMenu *menu = w.contextMenu(true);
            for (QAction *a : menu->actions())
                if (a->text() == text) {
                    a->trigger();
                    return true;
                }
            return false;
        };
        QVERIFY(trigger("Copy to Other Side"));
        QTRY_COMPARE(read(base + "/left/r.txt"), QByteArray("r"));
        QVERIFY(!QFileInfo::exists(base + "/right/l.txt"));

        // Paste into a folder without opening it.
        w.activateSide(0);
        left->selectNames({"inner"});
        FileClipboard::instance()->setFiles({base + "/left/l.txt"}, true);
        QVERIFY(trigger("Paste Into Folder"));
        QTRY_COMPARE(read(base + "/left/inner/l.txt"), QByteArray("l"));
        QVERIFY(!QFileInfo::exists(base + "/left/l.txt"));
        QCOMPARE(left->currentPath(), base + "/left");
        left->selectNames({"inner"});
        QVERIFY(trigger("Open"));
        QCOMPARE(left->currentPath(), base + "/left/inner");
    }

    // --- NAV-07 -----------------------------------------------------------

    void aliasesExpand()
    {
        const FakeHome home;
        write(home.path() + "/.config/user-dirs.dirs",
              "# comment\nXDG_DOWNLOAD_DIR=\"$HOME/Incoming\"\nXDG_TEMPLATES_DIR=\"$HOME/\"\n"
              "XDG_PROJECTS_DIR=\"$HOME/My Code\"\nXDG_PICTURES_DIR=\"/srv/pics\"\n");
        using namespace FolderAliases;
        setUser({{"work", "~projects/cargo"}, {"Pictures", "/mine"}, {"a", "~b"}, {"b", "~a"}, {"slash", "/"}});
        QCOMPARE(expand("~"), home.path());
        QCOMPARE(expand(" ~/x "), home.path() + "/x");
        QCOMPARE(expand("~downloads"), home.path() + "/Incoming");
        QCOMPARE(expand("~Downloads/new"), home.path() + "/Incoming/new");
        QCOMPARE(expand("~projects"), home.path() + "/My Code"); // not a standard one
        QCOMPARE(expand("~work/src"), home.path() + "/My Code/cargo/src"); // by way of another
        QCOMPARE(expand("~pictures"), QString("/mine")); // the user's comes first
        QCOMPARE(expand("~slash/etc"), QString("/etc"));
        QCOMPARE(expand("~root"), QString("/root")); // a user's home, as in a shell
        QCOMPARE(expand("~nosuchthing/x"), QString("~nosuchthing/x"));
        QCOMPARE(expand("~a/x"), QString("~a/x")); // round in circles
        // A folder here might start with ~.
        QCOMPARE(expand("~nosuchthing", "/base"), QString("/base/~nosuchthing"));
        // /name works unless there is such a folder.
        QCOMPARE(expand("/downloads/x"), home.path() + "/Incoming/x");
        QCOMPARE(expand("/home"), QString("/home"));
        QCOMPARE(expand("/nosuchthing"), QString("/nosuchthing"));
        // As pasted from elsewhere.
        QCOMPARE(expand("\"/usr/my lib\""), QString("/usr/my lib"));
        QCOMPARE(expand("file:///usr/my%20lib"), QString("/usr/my lib"));
        QCOMPARE(expand("sub/x", "/base"), QString("/base/sub/x"));
        QCOMPARE(expand("sub", "/"), QString("/sub"));
        QCOMPARE(expand("", "/base"), QString());

        QCOMPARE(shorten(home.path() + "/My Code/cargo/src"), QString("~work/src"));
        QCOMPARE(shorten(home.path() + "/My Code"), QString("~projects"));
        QCOMPARE(shorten(home.path() + "/My Codex"), QString("~/My Codex"));
        QCOMPARE(shorten("/nowhere"), QString("/nowhere"));
        QCOMPARE(NameFormat::apply("{alias}", home.path() + "/Incoming/f"), QString("~downloads/f"));

        QStringList names;
        for (const Alias &a : builtIn())
            names << a.name;
        QVERIFY(names.contains("config"));
        QVERIFY(!names.contains("templates")); // turned off
        names.clear();
        for (const Alias &a : all())
            names << a.name.toLower();
        QCOMPARE(names.count("pictures"), 1);

        QVERIFY(nameError("my-work_2.0").isEmpty());
        for (const char *bad : {"", "a b", "a/b", "~x", ".x"})
            QVERIFY2(!nameError(bad).isEmpty(), bad);
        QCOMPARE(suggestName("/x/My Code (old)"), QString("my-code-old"));
        QCOMPARE(suggestName("/"), QString());
        setUser({});
    }

    void onlyTypedPathsUseSlashAliases()
    {
        const FakeHome home;
        QDir().mkpath(home.path() + "/Downloads");
        QDir().mkpath(home.path() + "/sub ");
        QDir().mkpath(home.path() + "/rel/deep");
        FolderTab tab(home.path());
        // Going to a folder that has gone must not land somewhere else.
        QVERIFY(!tab.openPath("/downloads"));
        QCOMPARE(tab.currentPath(), canonical(home.path()));
        QVERIFY(tab.openPath(home.path() + "/sub ")); // a name can end in a space
        QVERIFY(tab.openPath("~downloads"));
        QCOMPARE(tab.currentPath(), canonical(home.path()) + "/Downloads");
        // Typed, /name works, and a relative path starts in this folder.
        auto type = [&](const QString &text) {
            tab.editPath();
            tab.breadcrumb()->editor()->setText(text);
            QTest::keyClick(tab.breadcrumb()->editor(), Qt::Key_Return);
        };
        type("..");
        QCOMPARE(tab.currentPath(), canonical(home.path()));
        type("rel/deep");
        QCOMPARE(tab.currentPath(), canonical(home.path()) + "/rel/deep");
        type("/downloads");
        QCOMPARE(tab.currentPath(), canonical(home.path()) + "/Downloads");
    }

    void aliasesAreEditedAndKept()
    {
        const FakeHome home;
        QDir().mkpath(home.path() + "/Code");
        QTemporaryDir config;
        QSettings settings(config.path() + "/c.conf", QSettings::IniFormat);
        MainWindow w(home.path() + "/Code", &settings);
        QTimer::singleShot(100, &w, [] {
            auto *d = qobject_cast<AliasEditDialog *>(QApplication::activeModalWidget());
            QVERIFY(d);
            QCOMPARE(d->alias().name, QString("code")); // named for the folder
            QLineEdit *name = d->findChildren<QLineEdit *>().first();
            QPushButton *ok = nullptr;
            for (QPushButton *b : d->findChildren<QPushButton *>())
                if (b->text().contains("OK"))
                    ok = b;
            QVERIFY(ok && ok->isEnabled());
            name->setText("my code");
            QVERIFY(!ok->isEnabled());
            name->setText("~mine"); // the ~ is let off
            QVERIFY(ok->isEnabled());
            d->accept();
        });
        w.addAlias();
        QCOMPARE(w.tabOptions().aliases.size(), 1);
        QCOMPARE(w.tabOptions().aliases.first().name, QString("mine"));
        QCOMPARE(TabOptions::load(settings).aliases, w.tabOptions().aliases);
        QCOMPARE(FolderAliases::expand("~mine"), canonical(home.path()) + "/Code");
        // A colour rule can use one.
        QVERIFY((TabOptions::ColorRule{"~mine/*", "red"}).matches(canonical(home.path()) + "/Code/x"));

        // The list: search, built-in ones, broken ones.
        AliasDialog dialog({{"gone", "/no/such/place"}, {"mine", "~/Code"}}, nullptr);
        auto *list = dialog.findChild<QTreeWidget *>();
        const int all = list->topLevelItemCount();
        dialog.findChild<QCheckBox *>()->setChecked(false);
        QCOMPARE(list->topLevelItemCount(), 2);
        QVERIFY(all > 2);
        dialog.findChild<QLineEdit *>()->setText("code");
        QCOMPARE(list->topLevelItemCount(), 1);
        QCOMPARE(AliasDialog::broken(dialog.aliases()).size(), 1);
        list->setCurrentItem(list->topLevelItem(0));
        for (QPushButton *b : dialog.findChildren<QPushButton *>())
            if (b->text() == "&Delete")
                b->click();
        QCOMPARE(dialog.aliases().size(), 1);
        QCOMPARE(dialog.aliases().first().name, QString("gone"));

        // Names already used are refused; taking a built-in one's place isn't.
        AliasEditDialog taken("t", {"GONE", "/usr"}, {"gone"}, nullptr);
        for (QPushButton *b : taken.findChildren<QPushButton *>())
            if (b->text().contains("OK"))
                QVERIFY(!b->isEnabled());
        FolderAliases::setUser({});
    }

    // --- NAV-03 -----------------------------------------------------------

    void pathsComplete()
    {
        const FakeHome home;
        for (const char *name : {"Documents", "Downloads", "dotfiles", "Desk", ".cache", "Élan", "node_modules"})
            QDir().mkpath(home.path() + '/' + name);
        QDir().mkpath(home.path() + "/Downloads/inside");
        write(home.path() + "/Dfile", "x");
        QLineEdit edit;
        edit.resize(400, 30);
        auto *completer = new PathCompleter(&edit);
        GlobalFilter filter;
        filter.hideNames = true;
        filter.folders = "node_modules";
        completer->setGlobalFilter(filter);
        completer->setBase(home.path());
        edit.show();
        edit.setFocus();
        QVERIFY(QTest::qWaitForWindowActive(&edit));
        QAbstractItemView *popup = completer->completer()->popup();
        auto type = [&](const QString &text) {
            edit.clear();
            QTest::keyClicks(&edit, text);
        };

        const QString h = home.path();
        type(h + "/D");
        // Folders only; the case typed first.
        QTRY_COMPARE(completer->completions(),
                     QStringList({h + "/Desk", h + "/Documents", h + "/Downloads", h + "/dotfiles"}));
        QVERIFY(popup->isVisible());
        type("do"); // in the base folder
        QTRY_COMPARE(completer->completions(), QStringList({"dotfiles", "Documents", "Downloads"}));
        type("el");
        QTRY_COMPARE(completer->completions(), QStringList{QString::fromUtf8("Élan")});
        type("no"); // hidden by a filter
        QTRY_VERIFY(!popup->isVisible());
        type("."); // a dot asks for hidden ones
        QTRY_COMPARE(completer->completions(), QStringList({".cache", ".config"}));
        type("~/Dow");
        QTRY_COMPARE(completer->completions(), QStringList{"~/Downloads"});
        type("~doc");
        QTRY_COMPARE(completer->completions(), QStringList{"~documents"});
        QDir().mkpath(home.path() + "/Documents/letters");
        type("~documents/l");
        QTRY_COMPARE(completer->completions(), QStringList{"~documents/letters"});
        type(h + "/Downloads"); // whole already
        QTRY_VERIFY(!popup->isVisible());
        type("/no/such/place/x");
        QTest::qWait(50);
        QVERIFY(!popup->isVisible());

        // Arrows show each choice; Escape brings back what was typed.
        type("~/D");
        QTRY_COMPARE(completer->completions().size(), 4);
        QTest::keyClick(popup, Qt::Key_Down);
        QCOMPARE(edit.text(), QString("~/Desk"));
        QTest::keyClick(popup, Qt::Key_Down);
        QCOMPARE(edit.text(), QString("~/Documents"));
        QTest::keyClick(popup, Qt::Key_Up);
        QTest::keyClick(popup, Qt::Key_Up);
        QCOMPARE(edit.text(), QString("~/D"));
        QTest::keyClick(popup, Qt::Key_Up);
        QCOMPARE(edit.text(), QString("~/dotfiles"));
        QTest::keyClick(popup, Qt::Key_Escape);
        QCOMPARE(edit.text(), QString("~/D"));
        QVERIFY(!popup->isVisible());

        // Tab: as much as they share, then one by one, then inside it.
        type("~/Dow");
        QTRY_VERIFY(popup->isVisible());
        QTest::keyClick(popup, Qt::Key_Tab);
        QTRY_COMPARE(edit.text(), QString("~/Downloads/"));
        QTRY_COMPARE(completer->completions(), QStringList{"~/Downloads/inside"});
        type("~/do");
        QTRY_VERIFY(popup->isVisible());
        QTest::keyClick(popup, Qt::Key_Tab);
        QTRY_COMPARE(edit.text(), QString("~/dotfiles"));
        QTest::keyClick(popup, Qt::Key_Tab);
        QCOMPARE(edit.text(), QString("~/dotfiles/"));
        // Enter hands over to the field.
        QSignalSpy entered(&edit, &QLineEdit::returnPressed);
        type("~/D");
        QTRY_COMPARE(completer->completions().size(), 4);
        QTest::keyClick(popup, Qt::Key_Down);
        QTest::keyClick(popup, Qt::Key_Return);
        QCOMPARE(entered.size(), 1);
        QCOMPARE(edit.text(), QString("~/Desk"));
        QVERIFY(!popup->isVisible());

        // Only on arrows.
        PathCompleter::Options o;
        o.onArrows = true;
        completer->setOptions(o);
        type("~/Do");
        QTest::qWait(50);
        QVERIFY(!popup->isVisible());
        QTest::keyClick(&edit, Qt::Key_Down);
        QTRY_VERIFY(popup->isVisible());
        QCOMPARE(edit.text(), QString("~/Documents"));
        QTest::keyClick(popup, Qt::Key_Escape);
        // No list: the arrows and Tab step in the field.
        o.onArrows = false;
        o.popup = false;
        completer->setOptions(o);
        type("~/Do");
        QTest::keyClick(&edit, Qt::Key_Down);
        QTRY_COMPARE(edit.text(), QString("~/Documents"));
        QTest::keyClick(&edit, Qt::Key_Down);
        QCOMPARE(edit.text(), QString("~/Downloads"));
        QVERIFY(!popup->isVisible());
        type("~/Dow");
        QTest::keyClick(&edit, Qt::Key_Tab);
        QTRY_COMPARE(edit.text(), QString("~/Downloads/"));
        // Off.
        o.enabled = false;
        completer->setOptions(o);
        type("~/Do");
        QTest::keyClick(&edit, Qt::Key_Down);
        QTest::qWait(50);
        QCOMPARE(edit.text(), QString("~/Do"));
    }

    void thePathFieldCompletes()
    {
        const FakeHome home;
        QDir().mkpath(home.path() + "/alpha/one");
        QDir().mkpath(home.path() + "/beta");
        MainWindow w(home.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 2);
        Breadcrumb *bar = tab->breadcrumb();
        QAbstractItemView *popup = bar->completer()->completer()->popup();
        tab->editPath();
        QTRY_VERIFY(bar->editor()->hasFocus());
        QTest::keyClick(bar->editor(), Qt::Key_End);
        QTest::keyClicks(bar->editor(), "/al");
        QTRY_VERIFY(popup->isVisible());
        // Escape: the list, then the field.
        QTest::keyClick(popup, Qt::Key_Escape);
        QVERIFY(!popup->isVisible());
        QVERIFY(bar->isEditing());
        QTest::keyClick(bar->editor(), Qt::Key_Escape);
        QVERIFY(!bar->isEditing());
        // Enter on a choice goes there, and the list goes away.
        tab->editPath();
        QTest::keyClick(bar->editor(), Qt::Key_End);
        QTest::keyClicks(bar->editor(), "/al");
        QTRY_COMPARE(bar->completer()->completions().size(), 1);
        QTRY_VERIFY(popup->isVisible());
        QTest::keyClick(popup, Qt::Key_Down);
        QTest::keyClick(popup, Qt::Key_Return);
        QCOMPARE(tab->currentPath(), canonical(home.path()) + "/alpha");
        QVERIFY(!bar->isEditing());
        QVERIFY(!popup->isVisible());
        QVERIFY(tab->fileView()->hasFocus());
        // A click does as well.
        tab->editPath();
        bar->editor()->clear();
        QTest::keyClicks(bar->editor(), "~/b");
        QTRY_COMPARE(bar->completer()->completions(), QStringList{"~/beta"});
        QVERIFY(popup->isVisible());
        const QModelIndex first = popup->model()->index(0, 0);
        // The completer looks for the real pointer, which a test has none of.
        emit popup->clicked(first);
        QTRY_COMPARE(tab->currentPath(), canonical(home.path()) + "/beta");
        // Leaving by a click elsewhere leaves nothing behind.
        tab->editPath();
        bar->editor()->clear();
        QTest::keyClicks(bar->editor(), "~/");
        tab->fileView()->setFocus();
        QTest::qWait(100);
        QVERIFY(!popup->isVisible());
        QVERIFY(!bar->isEditing());
    }

    void chooseFolderTakesAliases()
    {
        const FakeHome home;
        QDir().mkpath(home.path() + "/Downloads");
        ChooseFolderDialog dialog("Copy To", "~downloads/new", "/base", nullptr);
        QCOMPARE(dialog.folder(), home.path() + "/Downloads/new");
        dialog.findChild<QLineEdit *>()->setText("../x");
        QCOMPARE(dialog.folder(), QString("/x"));
    }

    void chooseFolderSaysWhatItsFor()
    {
        // No title bars on Omarchy: the window itself says what it's for.
        QTemporaryDir dir;
        const QString folder = canonical(dir.path());
        write(folder + "/a.txt", "a");
        write(folder + "/b.txt", "b");
        write(folder + "/c.zip", "not really a zip");
        MainWindow w(folder);
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 3);
        auto said = [&](const std::function<void()> &open) {
            QString text;
            QTimer::singleShot(200, &w, [&] {
                if (auto *d = qobject_cast<ChooseFolderDialog *>(QApplication::activeModalWidget())) {
                    QStringList labels;
                    for (QLabel *l : d->findChildren<QLabel *>())
                        if (!l->text().isEmpty())
                            labels << l->text();
                    for (QPushButton *b : d->findChildren<QPushButton *>())
                        labels << '[' + b->text() + ']';
                    text = labels.join(' ');
                    d->reject();
                }
            });
            open();
            return text;
        };
        tab->selectNames({"a.txt"});
        QString text = said([&] { w.copySelectionTo(false); });
        QVERIFY2(text.contains(QStringLiteral("Copy “a.txt” to:")) && text.contains("[Copy]"), qPrintable(text));
        tab->selectNames({"a.txt", "b.txt"});
        text = said([&] { w.copySelectionTo(true); });
        QVERIFY2(text.contains("Move 2 items to:") && text.contains("[Move]"), qPrintable(text));
        text = said([&] { w.linkSelectionTo(); });
        QVERIFY2(text.contains("Make links to 2 items in:") && text.contains("[Make Links]"), qPrintable(text));
        tab->selectNames({"c.zip"});
        text = said([&] { w.extractSelection(MainWindow::ExtractTo::Chosen); });
        QVERIFY2(text.contains(QStringLiteral("Extract “c.zip” to:")) && text.contains("[Extract]"), qPrintable(text));
    }

    // --- LST-08, TREE-01, TREE-03, TREE-04 --------------------------------

    void treeListsDrives()
    {
        const QByteArray mounts = "/dev/nvme0n1p2 / btrfs rw 0 0\n"
                                  "/dev/nvme0n1p2 /home btrfs rw 0 0\n"
                                  "/dev/nvme0n1p1 /boot vfat rw 0 0\n"
                                  "proc /proc proc rw 0 0\n"
                                  "tmpfs /run/user/1000 tmpfs rw 0 0\n"
                                  "/dev/sda1 /run/media/u/My\\040Stick exfat rw 0 0\n"
                                  "/dev/sdb1 /data ext4 rw 0 0\n"
                                  "nas:/vol /srv/nas nfs4 rw 0 0\n"
                                  "/dev/loop3 /snap/x squashfs ro 0 0\n"
                                  "/dev/sda1 /run/media/u/My\\040Stick exfat rw 0 0\n";
        QCOMPARE(FolderTreeModel::drivesFrom(mounts, "/home/u"),
                 QStringList({"/data", "/run/media/u/My Stick", "/srv/nas"}));
    }

    void treeReadsFolders()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/full/inner");
        QDir().mkpath(dir.path() + "/hiddenOnly/.x");
        QDir().mkpath(dir.path() + "/empty");
        QDir().mkpath(dir.path() + "/listed");
        write(dir.path() + "/file", "f");
        write(dir.path() + "/.hidden", "listed\n");
        QVERIFY(QFile::link(dir.path() + "/full", dir.path() + "/link"));
        QHash<QString, FolderTreeModel::Folder> found;
        for (const auto &f : FolderTreeModel::readFolders(dir.path()))
            found.insert(f.name, f);
        QCOMPARE(found.size(), 5);
        QVERIFY(found["full"].anyVisibleInside);
        QVERIFY(found["link"].anyVisibleInside);
        QVERIFY(found["hiddenOnly"].anyInside && !found["hiddenOnly"].anyVisibleInside);
        QVERIFY(!found["empty"].anyInside);
        QVERIFY(found["listed"].listed);
        QVERIFY(FolderTreeModel::readFolders(dir.path() + "/nothing").isEmpty());
    }

    void devicesComeFromGio()
    {
        // As `gio mount -li` lays it out: drives hold volumes hold mounts.
        const QByteArray output =
            "Drive(0): Samsung SSD\n"
            "  Type: GProxyDrive (GProxyVolumeMonitorUDisks2)\n"
            "  Volume(0): Data\n"
            "    Type: GProxyVolume (GProxyVolumeMonitorUDisks2)\n"
            "    activation_root=file:///run/media/me/Data\n"
            "    Mount(0): Data -> file:///run/media/me/Data\n"
            "      Type: GProxyMount (GProxyVolumeMonitorUDisks2)\n"
            "Volume(0): Pixel 7\n"
            "  Type: GProxyVolume (GProxyVolumeMonitorMTP)\n"
            "  ids:\n"
            "   unix-device: '/dev/bus/usb/003/012'\n"
            "  activation_root=mtp://Google_Pixel_7_28011FDH/\n"
            "  themed icons:  [phone]  [multimedia-player]\n"
            "  can_mount=1\n"
            "Volume(1): Canon EOS\n"
            "  Type: GProxyVolume (GProxyVolumeMonitorGPhoto2)\n"
            "  activation_root=gphoto2://%5Busb%3A001%2C005%5D/\n"
            "  Mount(0): Canon EOS -> gphoto2://%5Busb%3A001%2C005%5D/\n"
            "    Type: GProxyMount (GProxyVolumeMonitorGPhoto2)\n"
            "    default_location=gphoto2://%5Busb%3A001%2C005%5D/\n"
            "Volume(2): iPhone\n"
            "  activation_root=afc://00008110-001A2B3C/\n";
        const QList<Devices::Device> devices = Devices::parse(output);
        QCOMPARE(devices.size(), 3);
        QCOMPARE(devices[2].path, Devices::gvfsFolder() + "/afc:host=00008110-001A2B3C");
        QCOMPARE(devices[0].name, QString("Pixel 7"));
        QCOMPARE(devices[0].uri, QString("mtp://Google_Pixel_7_28011FDH/"));
        QCOMPARE(devices[0].path, Devices::gvfsFolder() + "/mtp:host=Google_Pixel_7_28011FDH");
        QVERIFY(!devices[0].mounted);
        QCOMPARE(devices[0].icon, QString("phone"));
        QCOMPARE(devices[1].name, QString("Canon EOS"));
        QCOMPARE(devices[1].path, Devices::gvfsFolder() + "/gphoto2:host=%5Busb%3A001%2C005%5D");
        QVERIFY(devices[1].mounted);
        QCOMPARE(devices[1].icon, QString("camera-photo"));
        QVERIFY(Devices::parse("").isEmpty());

        // In the tree, with the drives, and opened like one.
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/phone/DCIM");
        Devices::Device phone;
        phone.name = "Test Phone";
        phone.uri = "mtp://Test_Phone/";
        phone.path = dir.path() + "/phone";
        phone.icon = "phone";
        phone.mounted = true;
        Devices::Watcher::instance()->setDevices({phone});
        QCOMPARE(Devices::Watcher::instance()->deviceFor(dir.path() + "/phone/DCIM").name, QString("Test Phone"));
        QVERIFY(Devices::Watcher::instance()->deviceFor(dir.path()).uri.isEmpty());
        bool mountedAlready = false;
        Devices::Watcher::instance()->ensureMounted(dir.path() + "/phone", this,
                                                    [&](const QString &error) { mountedAlready = error.isEmpty(); });
        QVERIFY(mountedAlready);
        FolderTreeModel model;
        FolderTreeModel::Options options;
        model.setOptions(options);
        QTRY_VERIFY(model.rootFor(dir.path() + "/phone/DCIM").isValid());
        const QModelIndex root = model.rootFor(dir.path() + "/phone/DCIM");
        QCOMPARE(model.path(root), dir.path() + "/phone");
        QCOMPARE(model.data(root).toString(), QString("Test Phone"));
        Devices::Watcher::instance()->setDevices({});
        QTRY_VERIFY(model.path(model.rootFor(dir.path() + "/phone")) != dir.path() + "/phone");
    }

    void addressesTypedInTheLocationBarConnect()
    {
        // Through the location bar, as a person types it: it once took
        // "sftp://…" for a folder inside the one shown.
        QCOMPARE(FolderAliases::expand("sftp://me@host/home", "/tmp"), QString("sftp://me@host/home"));
        QCOMPARE(FolderAliases::expand("smb://nas/photos", "/tmp"), QString("smb://nas/photos"));
        QTemporaryDir dir;
        // Never the real gio: it would try to connect.
        write(dir.path() + "/gio", "#!/bin/sh\nexit 2\n");
        QFile::setPermissions(dir.path() + "/gio", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        Devices::setGioCommand(dir.path() + "/gio");
        MainWindow w(canonical(dir.path()));
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        QSignalSpy asked(w.display(0), &FileDisplay::remoteRequested);
        QTest::keyClick(w.activeTab()->detailsView(), Qt::Key_L, Qt::ControlModifier);
        QWidget *field = QApplication::focusWidget();
        QVERIFY(qobject_cast<QLineEdit *>(field));
        QTest::keyClicks(field, "sftp://me@host/home");
        QTest::keyClick(field, Qt::Key_Return);
        QTRY_COMPARE(asked.size(), 1);
        QCOMPARE(asked.first().at(1).toString(), QString("sftp://me@host/home"));
        QTest::qWait(200);
        Devices::setGioCommand({});
    }

    void tabsOnAGoneShareClose()
    {
        // A share (or phone) is a folder in gvfs's mount, so its going is
        // heard from gio, not the mount table.
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        QDir().mkpath(base + "/share/docs");
        Devices::Device share;
        share.name = "share on nas";
        share.uri = "smb://nas/share/";
        share.path = base + "/share";
        share.mounted = true;
        Devices::Watcher::instance()->setDevices({share});
        MainWindow w(base);
        w.display(0)->addTab(base + "/share/docs");
        QCOMPARE(w.display(0)->tabCount(), 2);
        Devices::Watcher::instance()->setDevices({});
        QTRY_COMPARE(w.display(0)->tabCount(), 1);
        QCOMPARE(w.display(0)->tab(0)->currentPath(), base);
        // It went without being ejected from here, so the window says why
        // the tab closed.
        QCOMPARE(w.statusBar()->currentMessage(),
                 QString("share on nas was removed, so the tabs showing it were closed."));
    }

    void treeShowsArchives()
    {
        Archives::clearCache();
        const FakeHome home;
        const QString h = home.path();
        QDir().mkpath(h + "/stuff");
        QVERIFY(makeArchive(h + "/stuff/box.zip", "zip",
                            {{"docs/", {}}, {"docs/deep/a.txt", "a"}, {"top.txt", "t"}, {".dot/x.txt", "x"}}));
        write(h + "/stuff/notes.txt", "n");
        // Read as folders: inside an archive, and archives among folders.
        QHash<QString, FolderTreeModel::Folder> found;
        for (const auto &f : FolderTreeModel::readFolders(h + "/stuff/box.zip"))
            found.insert(f.name, f);
        QCOMPARE(toSet(found.keys()), QSet<QString>({"docs", ".dot"}));
        QVERIFY(found["docs"].anyVisibleInside);
        QVERIFY(!found[".dot"].anyInside);
        QCOMPARE(FolderTreeModel::readFolders(h + "/stuff/box.zip/docs").size(), 1);
        QVERIFY(FolderTreeModel::readFolders(h + "/stuff").isEmpty());
        const auto withArchives = FolderTreeModel::readFolders(h + "/stuff", true);
        QCOMPARE(withArchives.size(), 1);
        QVERIFY(withArchives.first().archive);

        MainWindow w(h);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTree *tree = w.windowTree();
        QTest::keyClick(w.activeTab()->fileView(), Qt::Key_F9);
        QVERIFY(tree->isVisible());
        FolderTreeView *view = tree->view();
        auto selected = [&] { return tree->model()->path(view->currentIndex()); };
        QTRY_COMPARE(selected(), h);
        // Inside an archive, the tree shows the way there, even with
        // archives not shown.
        QVERIFY(w.activeTab()->openPath(h + "/stuff/box.zip/docs/deep"));
        QTRY_COMPARE(selected(), h + "/stuff/box.zip/docs/deep");
        auto showsBox = [&] {
            const QModelIndex stuff = tree->model()->childTowards(tree->model()->rootFor(h), h + "/stuff");
            return stuff.isValid() && tree->model()->childTowards(stuff, h + "/stuff/box.zip").isValid();
        };
        QVERIFY(showsBox());
        QVERIFY(w.activeTab()->openPath(h));
        QTRY_COMPARE(selected(), h);
        QTRY_VERIFY(!showsBox());
        // With archives shown, it's there all the time.
        TabOptions options = w.tabOptions();
        options.tree.archives = true;
        w.setTabOptions(options);
        QVERIFY(w.activeTab()->openPath(h + "/stuff"));
        QTRY_COMPARE(selected(), h + "/stuff");
        QTRY_VERIFY(showsBox());
        QVERIFY(w.activeTab()->openPath(h));
        QTRY_COMPARE(selected(), h);
        QTest::qWait(200);
        QVERIFY(showsBox());
        // But not while archives don't open as folders.
        options.browseArchives = false;
        w.setTabOptions(options);
        QTRY_VERIFY(!showsBox());
    }

    void treeFollowsTheFileList()
    {
        const FakeHome home;
        const QString h = home.path();
        for (const char *name : {"/a/b/c", "/a/b2", "/z/y", "/.secret/in"})
            QDir().mkpath(h + name);
        MainWindow w(h);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTree *tree = w.windowTree();
        QVERIFY(tree->isHidden());
        QTest::keyClick(w.activeTab()->fileView(), Qt::Key_F9);
        QVERIFY(tree->isVisible());
        FolderTreeView *view = tree->view();
        auto selected = [&] { return tree->model()->path(view->currentIndex()); };
        auto isExpanded = [&](const QString &path) {
            for (const QString &key : tree->expanded())
                if (key.section('\t', 1) == path)
                    return true;
            return false;
        };
        QTRY_COMPARE(selected(), h);
        QCOMPARE(tree->model()->data(view->currentIndex()).toString(), QString("Home"));

        // Deep down: every branch on the way opens, but not its own.
        QVERIFY(w.activeTab()->openPath(h + "/a/b/c"));
        QTRY_COMPARE(selected(), h + "/a/b/c");
        QVERIFY(isExpanded(h) && isExpanded(h + "/a") && isExpanded(h + "/a/b"));
        w.activeTab()->goUp();
        QTRY_COMPARE(selected(), h + "/a/b");

        // A hidden folder shows while it is open, and goes away after.
        auto showsSecret = [&] {
            const QModelIndex root = tree->model()->rootFor(h);
            return tree->model()->childTowards(root, h + "/.secret").isValid();
        };
        QVERIFY(!showsSecret());
        QVERIFY(w.activeTab()->openPath(h + "/.secret/in"));
        QTRY_COMPARE(selected(), h + "/.secret/in");
        QVERIFY(showsSecret());
        QVERIFY(w.activeTab()->openPath(h + "/z"));
        QTRY_COMPARE(selected(), h + "/z");
        QVERIFY(!showsSecret());
        // With hidden files showing, it is there all the time.
        TabOptions options = w.tabOptions();
        options.filter.showHidden = true;
        w.setTabOptions(options);
        QVERIFY(showsSecret());
        options.tree.hidden = false;
        w.setTabOptions(options);
        QVERIFY(!showsSecret());
        options.tree.hidden = true;
        options.filter.showHidden = false;
        options.filter.hideNames = true;
        options.filter.folders = "y";
        w.setTabOptions(options);
        QTRY_VERIFY(!tree->model()->childTowards(view->currentIndex(), h + "/z/y").isValid());

        // Outside home, it is in the file system.
        QVERIFY(w.activeTab()->openPath("/usr"));
        QTRY_COMPARE(selected(), QString("/usr"));
        QCOMPARE(tree->model()->path(tree->model()->rootOf(view->currentIndex())), QString("/"));

        // A new folder turns up in a branch that is open.
        QVERIFY(w.activeTab()->openPath(h + "/a/b"));
        QTRY_COMPARE(selected(), h + "/a/b");
        QDir().mkpath(h + "/a/fresh");
        QTRY_VERIFY(tree->model()->childTowards(view->currentIndex().parent(), h + "/a/fresh").isValid());
        QVERIFY(QDir(h + "/a/fresh").removeRecursively());
        QTRY_VERIFY(!tree->model()->childTowards(view->currentIndex().parent(), h + "/a/fresh").isValid());
        QCOMPARE(selected(), h + "/a/b");
        QTest::keyClick(w.activeTab()->fileView(), Qt::Key_F9);
        QVERIFY(tree->isHidden());
    }

    void treeOpensFolders()
    {
        const FakeHome home;
        const QString h = home.path();
        QDir().mkpath(h + "/a/b");
        QDir().mkpath(h + "/c");
        write(h + "/a/keep.txt", "k");
        MainWindow w(h + "/a");
        w.resize(900, 600);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        w.focusTree();
        FolderTree *tree = w.windowTree();
        FolderTreeView *view = tree->view();
        QVERIFY(view->hasFocus());
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tree->currentPath(), h + "/a");
        QTRY_COMPARE(tab->itemCount(), 2);
        auto place = [&](const QString &path) {
            const QModelIndex root = tree->model()->rootFor(h);
            QModelIndex at = root;
            while (at.isValid() && tree->model()->path(at) != path)
                at = tree->model()->childTowards(at, path);
            return at;
        };
        auto click = [&](const QString &path, Qt::MouseButton button = Qt::LeftButton) {
            QCoreApplication::processEvents();
            const QModelIndex at = place(path);
            QVERIFY(at.isValid());
            QTest::mouseClick(view->viewport(), button, Qt::NoModifier, view->visualRect(at).center());
        };
        click(h + "/c");
        QCOMPARE(tab->currentPath(), h + "/c");
        QCOMPARE(tree->currentPath(), h + "/c");
        click(h + "/a", Qt::MiddleButton);
        QCOMPARE(w.display(0)->tabCount(), 2);
        QTRY_COMPARE(tree->currentPath(), h + "/a");
        w.display(0)->setCurrentIndex(0);
        QTRY_COMPARE(tree->currentPath(), h + "/c");
        // The right button goes nowhere.
        click(h + "/a", Qt::RightButton);
        QCOMPARE(tab->currentPath(), h + "/c");
        QCOMPARE(tree->model()->path(view->currentIndex()), h + "/c");

        // Keys: the folder opens once the cursor rests, or on Enter.
        view->setFocus();
        QTest::keyClick(view, Qt::Key_Up);
        QCOMPARE(tab->currentPath(), h + "/c");
        QTRY_COMPARE(tab->currentPath(), h + "/a");
        QTest::keyClick(view, Qt::Key_Down);
        QTest::keyClick(view, Qt::Key_Return);
        QCOMPARE(tab->currentPath(), h + "/c");
        QTest::keyClick(view, Qt::Key_Up);
        QTRY_COMPARE(tab->currentPath(), h + "/a");

        // File keys never act on the list's selection from here: F2 is for
        // the tree's folder (TREE-10), Ctrl+D does nothing.
        QTRY_COMPARE(tab->itemCount(), 2);
        tab->selectAll();
        view->setFocus();
        QTimer::singleShot(0, this, [] {
            QWidget *modal = QApplication::activeModalWidget();
            QVERIFY(modal);
            QCOMPARE(modal->findChild<QLineEdit *>()->text(), QString("a"));
            QMetaObject::invokeMethod(modal, "reject");
        });
        QTest::keyClick(view, Qt::Key_F2);
        QTest::keyClick(view, Qt::Key_D, Qt::ControlModifier);
        QTest::qWait(100);
        QCOMPARE(QDir(h + "/a").entryList(QDir::AllEntries | QDir::NoDotAndDotDot), QStringList({"b", "keep.txt"}));
        QVERIFY(!QApplication::activeModalWidget());
        // The clipboard is for the tree's folder.
        QTest::keyClick(view, Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(FileClipboard::instance()->files().paths, QStringList{h + "/a"});
        QVERIFY(QFile::copy(h + "/a/keep.txt", h + "/c/other.txt"));
        FileClipboard::instance()->setFiles({h + "/c/other.txt"}, false);
        QTest::keyClick(view, Qt::Key_V, Qt::ControlModifier);
        QTRY_VERIFY(QFileInfo::exists(h + "/a/other.txt"));
        // The rename window has been and gone; the window comes back first.
        w.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        view->setFocus();
        QTest::keyClick(view, Qt::Key_Tab);
        QTRY_VERIFY(tab->fileView()->hasFocus());

        // A locked tab stays where it is, and so does the tree.
        tab->setLock(FolderTab::Lock::Locked);
        const int tabs = w.display(0)->tabCount();
        click(h + "/c");
        QCOMPARE(tab->currentPath(), h + "/a");
        QCOMPARE(w.display(0)->tabCount(), tabs + 1);
        QTRY_COMPARE(tree->currentPath(), w.activeTab()->currentPath());
    }

    void treeStaysInItsBranch()
    {
        const FakeHome home;
        const QString h = home.path();
        QDir().mkpath(h + "/a/b");
        FolderTree tree;
        tree.setOptions({}, {});
        auto root = [&] { return tree.model()->path(tree.model()->rootOf(tree.view()->currentIndex())); };
        // Walking down from / into home stays in the file system…
        tree.follow("/");
        QTRY_COMPARE(tree.currentPath(), QString("/"));
        QString at;
        for (const QString &part : (h + "/a").split('/', Qt::SkipEmptyParts)) {
            at += '/' + part;
            tree.follow(at);
            QTRY_COMPARE(tree.currentPath(), at);
        }
        QCOMPARE(root(), QString("/"));
        // …and a jump goes to the nearest top-level item.
        tree.follow("/usr/share");
        QTRY_COMPARE(tree.currentPath(), QString("/usr/share"));
        tree.follow(h + "/a/b");
        QTRY_COMPARE(tree.currentPath(), h + "/a/b");
        QCOMPARE(root(), h);
        // Up past the top of Home changes over.
        tree.follow(QFileInfo(h).path());
        QTRY_COMPARE(tree.currentPath(), QFileInfo(h).path());
        QCOMPARE(root(), QString("/"));
        // A folder that has gone gets as near as it can.
        tree.follow(h + "/a/gone/deeper");
        QTRY_COMPARE(tree.model()->path(tree.view()->currentIndex()), h + "/a");
    }

    void treeCollapsesOthers()
    {
        const FakeHome home;
        const QString h = home.path();
        for (const char *name : {"/a/b/c", "/m/n/o", "/x/y/z"})
            QDir().mkpath(h + name);
        FolderTree tree;
        TreeOptions o;
        o.collapseOthers = true;
        tree.setOptions(o, {});
        QStringList open;
        tree.setOpenTabs([&] {
            QList<FolderTree::OpenTab> tabs;
            for (const QString &path : open)
                tabs.append({path, QColor()});
            return tabs;
        });
        auto branches = [&] {
            QStringList list;
            for (const QString &key : tree.expanded())
                list << key.section('\t', 1).mid(h.size());
            list.sort();
            return list;
        };
        tree.follow(h + "/a/b/c");
        QTRY_COMPARE(tree.currentPath(), h + "/a/b/c");
        QCOMPARE(branches(), QStringList({"", "/a", "/a/b"}));
        open << h + "/m/n/o" << h + "/x/y/z";
        tree.follow(h + "/m/n/o");
        QTRY_COMPARE(tree.currentPath(), h + "/m/n/o");
        QCOMPARE(branches(), QStringList({"", "/m", "/m/n"}));
        tree.follow(h + "/x/y/z");
        QTRY_COMPARE(tree.currentPath(), h + "/x/y/z");
        QCOMPARE(branches(), QStringList({"", "/m", "/m/n", "/x", "/x/y"})); // m is open in a tab
        o.collapseUnlessOpen = false;
        o.expandSelected = true;
        tree.setOptions(o, {});
        tree.follow(h + "/a/b");
        QTRY_COMPARE(tree.currentPath(), h + "/a/b");
        QCOMPARE(branches(), QStringList({"", "/a", "/a/b"}));
        // Not expanding: as far as is open already.
        o = {};
        o.autoExpand = false;
        tree.setOptions(o, {});
        tree.collapseAll();
        tree.follow(h + "/x/y");
        QTRY_COMPARE(tree.model()->path(tree.view()->currentIndex()), h);
        QCOMPARE(branches(), QStringList());
    }

    void treeIsRemembered()
    {
        const FakeHome home;
        const QString h = home.path();
        for (const char *name : {"/a/b/c", "/m/n/o"})
            QDir().mkpath(h + name);
        ListerState state;
        {
            MainWindow w(h + "/a/b");
            w.resize(900, 500);
            w.show();
            w.setTreeShown(true);
            QTRY_COMPARE(w.windowTree()->currentPath(), h + "/a/b");
            QVERIFY(w.activeTab()->openPath(h + "/m/n"));
            QTRY_COMPARE(w.windowTree()->currentPath(), h + "/m/n");
            state = w.state();
            QVERIFY(state.treeShown);
            QVERIFY(state.trees[2].width > 100);
            QCOMPARE(state.trees[2].expanded.size(), 3); // home, a, m
        }
        QTemporaryDir config;
        QSettings settings(config.path() + "/c.conf", QSettings::IniFormat);
        state.trees[2].width = 310;
        state.save(settings, "lister");
        MainWindow w(ListerState::load(settings, "lister"));
        w.resize(1000, 500);
        w.show();
        QVERIFY(w.isTreeShown());
        QTRY_COMPARE(w.windowTree()->currentPath(), h + "/m/n");
        QTRY_COMPARE(w.windowTree()->expanded().size(), 3);
        QTRY_COMPARE(w.windowTree()->width(), 310);

        // IDEA-36: squeezed by a narrow window, it grows back when there is
        // room again, and the width kept is the one it was given.
        w.resize(360, 500);
        QTRY_VERIFY(w.windowTree()->width() < 310);
        QCOMPARE(w.state().trees[2].width, 310);
        w.resize(1000, 500);
        QTRY_COMPARE(w.windowTree()->width(), 310);
        // Dragged narrower, that's the width it keeps.
        auto *splitter = qobject_cast<QSplitter *>(w.windowTree()->parentWidget());
        QVERIFY(splitter);
        QSplitterHandle *handle = splitter->handle(splitter->indexOf(w.windowTree()) + 1);
        const QPoint start = handle->rect().center();
        auto mouse = [&](QEvent::Type type, QPoint at, Qt::MouseButtons buttons) {
            QMouseEvent e(type, at, handle->mapToGlobal(at), Qt::LeftButton, buttons, Qt::NoModifier);
            QApplication::sendEvent(handle, &e);
        };
        mouse(QEvent::MouseButtonPress, start, Qt::LeftButton);
        mouse(QEvent::MouseMove, start - QPoint(60, 0), Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease, start - QPoint(60, 0), Qt::NoButton);
        QTRY_COMPARE(w.windowTree()->width(), 250);
        w.resize(360, 500);
        QTRY_VERIFY(w.windowTree()->width() < 250);
        w.resize(1000, 500);
        QTRY_COMPARE(w.windowTree()->width(), 250);
        QCOMPARE(w.state().trees[2].width, 250);
        {
            // Opened in a narrow (tiled) window, then given the screen.
            MainWindow narrow(ListerState::load(settings, "lister"));
            narrow.resize(300, 500);
            narrow.show();
            QVERIFY(QTest::qWaitForWindowExposed(&narrow));
            QTRY_VERIFY(narrow.windowTree()->width() < 200);
            narrow.setTreeShown(false);
            narrow.setTreeShown(true);
            narrow.resize(1200, 500);
            QTRY_COMPARE(narrow.windowTree()->width(), 310);
        }

        // Each tab its own branches.
        TabOptions options = w.tabOptions();
        options.tree.rememberTabs = true;
        w.setTabOptions(options);
        w.display(0)->addTab(h + "/m");
        QTRY_COMPARE(w.windowTree()->currentPath(), h + "/m");
        w.windowTree()->collapseAll();
        w.display(0)->setCurrentIndex(0);
        QTRY_COMPARE(w.windowTree()->expanded().size(), 3);
        w.display(0)->setCurrentIndex(1);
        QTRY_COMPARE(w.windowTree()->currentPath(), h + "/m");
        QTRY_VERIFY(w.windowTree()->expanded().size() < 3);
        QCOMPARE(w.state().sides[0].tabs.at(0).tree.size(), 3);
        QVERIFY(TreeOptions() == TreeOptions::load(settings));
        options.tree.style = TreeOptions::Style::Lines;
        options.tree.indent = 30;
        options.tree.save(settings);
        QVERIFY(TreeOptions::load(settings) == options.tree);
        TreeOptionsDialog dialog(options.tree);
        QVERIFY(dialog.options() == options.tree);
    }

    void treeMarksTheWayToOpenFolders()
    {
        const FakeHome home;
        const QString h = home.path();
        for (const char *name : {"/a/b/c", "/m/n", "/x"})
            QDir().mkpath(h + name);
        MainWindow w(h + "/a/b");
        w.resize(900, 600);
        w.show();
        w.setTreeShown(true);
        FolderTree *tree = w.windowTree();
        QTRY_COMPARE(tree->currentPath(), h + "/a/b");
        auto marks = [&](const QString &path) {
            QModelIndex at = tree->model()->rootFor(h);
            while (at.isValid() && tree->model()->path(at) != path)
                at = tree->model()->childTowards(at, path);
            // As text: "way" for the current folder's, then each tab's
            // colour, filled "*" or a ring "o".
            QStringList text;
            if (!at.isValid())
                return QString("missing");
            const FolderTreeView::Marks m = tree->view()->marks(at);
            if (m.onTheWay)
                text << "way";
            for (const FolderTreeView::Spot &s : m.spots)
                text << (s.here ? "*" : "o") + (s.color.isValid() ? s.color.name() : QString());
            return text.join(' ');
        };
        // The way to the current folder is marked unless turned off; tabs
        // aren't until asked for.
        TabOptions options = w.tabOptions();
        QVERIFY(options.tree.markCurrent);
        QVERIFY(!options.tree.markTabs);
        options.tree.markCurrent = false;
        w.setTabOptions(options);
        QCOMPARE(marks(h), QString());
        QCOMPARE(marks(h + "/a"), QString());
        const QImage plain = tree->view()->viewport()->grab().toImage();

        options.tree.markCurrent = true;
        w.setTabOptions(options);
        QCOMPARE(marks(h), QString("way"));
        QCOMPARE(marks(h + "/a"), QString("way"));
        QCOMPARE(marks(h + "/a/b"), QString()); // highlighted already
        QCOMPARE(marks(h + "/m"), QString());
        const QImage bold = tree->view()->viewport()->grab().toImage();
        QVERIFY(bold != plain);

        options.tree.markTabs = true;
        w.setTabOptions(options);
        FileDisplay *display = w.display(0);
        display->addTab(h + "/m/n");
        display->tab(1)->setColorName("red");
        display->setCurrentIndex(0);
        QTRY_COMPARE(tree->currentPath(), h + "/a/b");
        const QString red = display->tabBar()->tabColor(1).name();
        QCOMPARE(marks(h), "way o o" + red);
        QCOMPARE(marks(h + "/a"), QString("way o"));
        QCOMPARE(marks(h + "/a/b"), QString("*"));
        QCOMPARE(marks(h + "/m"), "o" + red);
        QCOMPARE(marks(h + "/x"), QString());
        QVERIFY(tree->view()->viewport()->grab().toImage() != bold);
        // Tabs of one colour share a spot, filled if either is there.
        display->addTab(h + "/m");
        display->tab(2)->setColorName("red");
        display->setCurrentIndex(0);
        QCOMPARE(marks(h + "/m"), "*" + red);
        // The file system's own way to the same folders isn't marked.
        const QModelIndex slash = tree->model()->rootFor("/");
        QVERIFY(slash.isValid());
        QVERIFY(tree->view()->marks(slash).spots.isEmpty());
        // Closed tabs lose theirs.
        display->closeTab(2);
        display->closeTab(1);
        QCOMPARE(marks(h + "/m"), QString());

        // Without full rows, and right to left, it draws as well.
        options.tree.fullRow = false;
        w.setTabOptions(options);
        QVERIFY(!tree->view()->viewport()->grab().isNull());
        tree->view()->setLayoutDirection(Qt::RightToLeft);
        QVERIFY(!tree->view()->viewport()->grab().isNull());
        QTemporaryDir config;
        QSettings settings(config.path() + "/c.conf", QSettings::IniFormat);
        options.tree.save(settings);
        QVERIFY(TreeOptions::load(settings) == options.tree);
        QVERIFY(TreeOptionsDialog(options.tree).options() == options.tree);
    }

    void pinnedBranchesStayOpen()
    {
        const FakeHome home;
        const QString h = home.path();
        for (const char *name : {"/a/b/c/d", "/m/n/o", "/x/y"})
            QDir().mkpath(h + name);
        FolderTree tree;
        tree.resize(300, 600);
        tree.show();
        TreeOptions o;
        o.collapseOthers = true;
        o.pinned = {tree.pinFor(h + "/a/b")}; // before it knows its places
        tree.setOptions(o, {});
        o.pinned = {tree.pinFor(h + "/a/b")};
        QCOMPARE(o.pinned, QStringList{h + '\t' + h + "/a/b"});
        QVERIFY(o.isPinned(h + "/a/b") && !o.isPinned(h + "/a"));
        tree.setOptions(o, {});
        auto branches = [&] {
            QStringList list;
            for (const QString &key : tree.expanded())
                list << key.section('\t', 1).mid(h.size());
            list.sort();
            return list;
        };
        // Open from the start, with the way to it.
        const QStringList pinned{"", "/a", "/a/b"};
        auto index = [&](const QString &path) {
            QModelIndex at = tree.model()->rootFor(path);
            while (at.isValid() && tree.model()->path(at) != path)
                at = tree.model()->childTowards(at, path);
            return at;
        };
        QTRY_VERIFY(tree.view()->isExpanded(index(h + "/a/b")));
        QCOMPARE(branches(), pinned);

        // Going elsewhere collapses other branches, but not that one.
        tree.follow(h + "/m/n/o");
        QTRY_COMPARE(tree.currentPath(), h + "/m/n/o");
        QCOMPARE(branches(), (QStringList{"", "/a", "/a/b", "/m", "/m/n"}));
        tree.collapseAll();
        QCOMPARE(branches(), pinned);
        // Nor does closing it by hand; its parent can be closed, and it's
        // still open when the parent is opened again.
        tree.view()->collapse(index(h + "/a/b"));
        QVERIFY(tree.view()->isExpanded(index(h + "/a/b")));
        QVERIFY(index(h + "/a/b/c").isValid());
        tree.view()->collapse(index(h + "/a"));
        QVERIFY(!tree.view()->isExpanded(index(h + "/a")));
        tree.view()->expand(index(h + "/a"));
        QVERIFY(tree.view()->isExpanded(index(h + "/a/b")));
        // Left goes up from it, rather than getting stuck.
        tree.view()->setCurrentIndex(index(h + "/a/b"));
        QTest::keyClick(tree.view(), Qt::Key_Left);
        QCOMPARE(tree.model()->path(tree.view()->currentIndex()), h + "/a");
        // Other remembered branches don't replace it.
        o.collapseOthers = false;
        tree.setOptions(o, {});
        tree.setExpanded({h + '\t' + h, h + '\t' + h + "/x"});
        QTRY_COMPARE(branches(), (QStringList{"", "/a", "/a/b", "/m", "/m/n", "/x"}));

        // Unpinned, it closes like any other.
        o.unpin(h + "/a/b");
        QVERIFY(o.pinned.isEmpty());
        tree.setOptions(o, {});
        tree.collapseAll();
        QCOMPARE(branches(), QStringList());

        // Kept in the settings, and through the options window.
        QTemporaryDir config;
        QSettings settings(config.path() + "/c.conf", QSettings::IniFormat);
        o.pinned = {h + '\t' + h + "/a, b", h + '\t' + h + "/m"};
        o.save(settings);
        settings.sync();
        QSettings again(config.path() + "/c.conf", QSettings::IniFormat);
        QCOMPARE(TreeOptions::load(again).pinned, o.pinned);
        QCOMPARE(TreeOptionsDialog(o).options().pinned, o.pinned);
        o.pinned.clear();
        o.save(settings);
        QVERIFY(TreeOptions::load(settings).pinned.isEmpty());
    }

    void pinningFromTheTreeMenu()
    {
        const FakeHome home;
        const QString h = home.path();
        for (const char *name : {"/a/b/c", "/m/n"})
            QDir().mkpath(h + name);
        MainWindow w(h + "/m");
        w.show();
        w.setTreeShown(true);
        FolderTree *tree = w.windowTree();
        QTRY_COMPARE(tree->currentPath(), h + "/m");
        // Chooses Keep Expanded on the folder's menu, returning whether it
        // was ticked.
        auto pin = [&](const QString &path, bool choose) {
            const auto before = w.findChildren<QMenu *>();
            emit tree->menuRequested(path, w.mapToGlobal(QPoint(50, 50)));
            bool found = false, ticked = false;
            for (QMenu *menu : w.findChildren<QMenu *>()) {
                if (before.contains(menu))
                    continue;
                for (QAction *a : menu->actions())
                    if (a->text() == "Keep Expanded") {
                        found = true;
                        ticked = a->isChecked();
                        if (choose)
                            a->trigger();
                    }
                menu->close();
            }
            return found && ticked;
        };
        QVERIFY(!pin(h + "/a", true));
        QCOMPARE(w.tabOptions().tree.pinned, QStringList{h + '\t' + h + "/a"});
        QVERIFY(pin(h + "/a", false));
        auto isOpen = [&](const QString &path) {
            return tree->view()->isExpanded(tree->model()->childTowards(tree->model()->rootFor(h), path));
        };
        QTRY_VERIFY(isOpen(h + "/a"));
        // Renamed, it's still pinned.
        QVERIFY(QDir().rename(h + "/a", h + "/z"));
        w.followRename(h + "/a", h + "/z");
        QCOMPARE(w.tabOptions().tree.pinned, QStringList{h + '\t' + h + "/z"});
        QTRY_VERIFY(tree->model()->childTowards(tree->model()->rootFor(h), h + "/z").isValid());
        QTRY_VERIFY(isOpen(h + "/z"));
        QVERIFY(pin(h + "/z", true));
        QVERIFY(w.tabOptions().tree.pinned.isEmpty());
    }

    void lockedTreeStaysPut()
    {
        const FakeHome home;
        const QString h = home.path();
        for (const char *name : {"/a/b/c", "/m/n/o"})
            QDir().mkpath(h + name);
        MainWindow w(h + "/a/b");
        w.show();
        w.setTreeShown(true);
        FolderTree *tree = w.windowTree();
        auto at = [&] { return tree->model()->path(tree->view()->currentIndex()); };
        QTRY_COMPARE(tree->currentPath(), h + "/a/b");
        TabOptions options = w.tabOptions();
        options.tree.rememberTabs = true;
        options.tree.collapseOthers = true;
        w.setTabOptions(options);

        w.setTreeLocked(true);
        const QStringList branches = tree->expanded();
        QVERIFY(w.activeTab()->openPath(h + "/m/n"));
        w.display(0)->addTab(h + "/m"); // nor for another tab
        QTest::qWait(50);
        QCOMPARE(at(), h + "/a/b");
        QCOMPARE(tree->expanded(), branches);
        // Closing the tab it was showing doesn't set it off either.
        w.display(0)->closeTab(0);
        QTest::qWait(50);
        QCOMPARE(at(), h + "/a/b");
        // A click in it opens the folder, and closes no branches.
        const QModelIndex m = tree->model()->childTowards(tree->model()->rootFor(h), h + "/m");
        QVERIFY(m.isValid());
        QTest::mouseClick(tree->view()->viewport(), Qt::LeftButton, {}, tree->view()->visualRect(m).center());
        QTRY_COMPARE(w.activeTab()->currentPath(), h + "/m");
        QCOMPARE(at(), h + "/m");
        for (const QString &branch : branches)
            QVERIFY(tree->expanded().contains(branch));

        // It's kept with the window; a tree that has been nowhere goes to
        // the tab's folder first.
        QVERIFY(w.activeTab()->openPath(h + "/a"));
        QTemporaryDir config;
        QSettings settings(config.path() + "/c.conf", QSettings::IniFormat);
        w.state().save(settings, "lister");
        {
            MainWindow again(ListerState::load(settings, "lister"));
            again.show();
            QVERIFY(again.isTreeLocked());
            QTRY_COMPARE(again.windowTree()->currentPath(), h + "/a");
            QVERIFY(again.activeTab()->openPath(h + "/m/n"));
            QTest::qWait(50);
            QCOMPARE(again.windowTree()->currentPath(), h + "/a");
        }
        // Unlocked, it catches up.
        QCOMPARE(at(), h + "/m");
        w.setTreeLocked(false);
        QTRY_COMPARE(at(), h + "/a");
    }

    void treeForEachSide()
    {
        const FakeHome home;
        const QString h = home.path();
        QDir().mkpath(h + "/left");
        QDir().mkpath(h + "/right");
        MainWindow w(h + "/left");
        w.resize(1200, 500);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        w.setTreeShown(true);
        w.setDual(true);
        QVERIFY(w.display(1)->currentTab()->openPath(h + "/right"));
        // One for both: it follows the side in use.
        QVERIFY(w.windowTree()->isVisible() && w.sideTree(0)->isHidden() && w.sideTree(1)->isHidden());
        QTRY_COMPARE(w.windowTree()->currentPath(), h + "/left");
        w.activateSide(1);
        QTRY_COMPARE(w.windowTree()->currentPath(), h + "/right");
        TabOptions options = w.tabOptions();
        options.tree.shared = false;
        w.setTabOptions(options);
        QVERIFY(w.windowTree()->isHidden() && w.sideTree(0)->isVisible() && w.sideTree(1)->isVisible());
        QTRY_COMPARE(w.sideTree(0)->currentPath(), h + "/left");
        QTRY_COMPARE(w.sideTree(1)->currentPath(), h + "/right");
        auto x = [&](QWidget *widget) { return widget->mapTo(&w, QPoint(0, 0)).x(); };
        QCoreApplication::processEvents();
        QVERIFY(x(w.sideTree(0)) < x(w.display(0)));
        QVERIFY(x(w.sideTree(1)) > x(w.display(1))); // the second at the far right
        // Using a side's tree makes that side the active one.
        w.sideTree(0)->setFocus();
        QCOMPARE(w.activeSide(), 0);
        w.setLayout(MainWindow::Layout::Stacked);
        QCoreApplication::processEvents();
        QVERIFY(x(w.sideTree(1)) < x(w.display(1)));
        w.setDual(false);
        QVERIFY(w.windowTree()->isVisible());
        QVERIFY(!w.sideTree(0)->isVisible());
        options.tree.right = true;
        w.setTabOptions(options);
        QCoreApplication::processEvents();
        QVERIFY(x(w.windowTree()) > x(w.display(0)));
        // Hidden with the keyboard in it, the list gets it.
        w.focusTree();
        QVERIFY(w.windowTree()->view()->hasFocus());
        w.setTreeShown(false);
        QVERIFY(w.activeTab()->fileView()->hasFocus());
    }

    // --- FAV-01 -----------------------------------------------------------

    void favoritesAreStoredAndSorted()
    {
        FavoriteList list;
        Favorite file;
        file.type = Favorite::Type::File;
        file.path = "/x/notes.txt";
        list.bar = {Favorite::folder("~/Work", "Work & \"play\""), Favorite::separator(), file};
        list.items = {Favorite::folder("/b 10"), Favorite::folder("/b 9"),
                      Favorite::branch("Branch", {Favorite::branch("Deep", {Favorite::folder("/d")})}),
                      Favorite::separator(), Favorite::folder("/z"), Favorite::folder("/y", "a name")};
        QVERIFY(FavoriteList::fromJson(list.toJson()) == list);
        QTemporaryDir dir;
        {
            QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
            TabOptions o;
            o.favorites = list;
            o.favoritesBar = true;
            o.save(settings);
        }
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        QVERIFY(TabOptions::load(settings).favorites == list);
        QVERIFY(TabOptions::load(settings).favoritesBar);
        // Rubbish in the file is left out.
        QVERIFY(FavoriteList::fromJson("not json").isEmpty());
        QVERIFY(FavoriteList::fromJson(R"({"bar":[{"type":"folder"},{"type":"odd","path":"/"},3]})").isEmpty());

        QCOMPARE(Favorite::folder("/usr/share").title(), QString("share"));
        QCOMPARE(Favorite::folder("/").title(), QString("/"));
        FavoriteList::sort(&list.items);
        QStringList titles;
        for (const Favorite &f : list.items)
            titles << f.title();
        QCOMPARE(titles, QStringList({"Branch", "b 9", "b 10", "", "a name", "z"}));
        FavoriteList::sort(&list.bar);
        QCOMPARE(list.bar.at(1).type, Favorite::Type::Separator);
        QList<Favorite> none;
        FavoriteList::sort(&none);
    }

    void favoriteIsAdded()
    {
        FavoriteList list;
        list.items = {Favorite::branch("Projects", {Favorite::folder("/usr/lib")}), Favorite::folder("/usr/share")};
        FavoriteDialog dialog(list, Favorite::folder("/usr/lib", "lib"), false, nullptr);
        auto *branches = dialog.findChild<QTreeWidget *>();
        // At the top level unless another is chosen.
        QCOMPARE(dialog.list().items.size(), 3);
        QVERIFY(!dialog.isOnBar());
        branches->setCurrentItem(branches->topLevelItem(0)->child(0));
        QCOMPARE(dialog.list().items.size(), 2);
        QCOMPARE(dialog.list().items.first().children.size(), 2);
        QString note;
        for (QLabel *l : dialog.findChildren<QLabel *>())
            note += l->text();
        QVERIFY(note.contains("already"));
        branches->setCurrentItem(branches->topLevelItem(1));
        QCOMPARE(dialog.list().bar.size(), 1);
        QVERIFY(dialog.isOnBar());
        // A new branch, and the favourite inside it.
        QTimer::singleShot(100, &dialog, [] {
            auto *d = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
            QVERIFY(d);
            d->setTextValue("Fresh");
            d->accept();
        });
        for (QPushButton *b : dialog.findChildren<QPushButton *>())
            if (b->text().contains("Branch"))
                b->click();
        const FavoriteList made = dialog.list();
        QCOMPARE(made.bar.size(), 1);
        QCOMPARE(made.bar.first().name, QString("Fresh"));
        QCOMPARE(made.bar.first().children.first().path, QString("/usr/lib"));
        // Sorted as it is added.
        FavoriteDialog sorted(list, Favorite::folder("/a", "aaa"), true, nullptr);
        QCOMPARE(sorted.list().items.at(1).name, QString("aaa"));
        // A path has to lead somewhere.
        QLineEdit *path = sorted.findChildren<QLineEdit *>().first();
        path->setText("relative");
        for (QPushButton *b : sorted.findChildren<QPushButton *>())
            if (b->text().contains("OK"))
                QVERIFY(!b->isEnabled());
    }

    void favoritesAreEdited()
    {
        FavoriteList list;
        list.bar = {Favorite::folder("/bar")};
        list.items = {Favorite::folder("/c"), Favorite::branch("B", {Favorite::folder("/in")}), Favorite::folder("/a")};
        FavoritesDialog dialog(list, true, nullptr);
        QVERIFY(dialog.list() == list);
        QVERIFY(dialog.autoSort());
        QTreeWidget *tree = dialog.tree();
        auto titles = [&] {
            QStringList t;
            for (const Favorite &f : dialog.list().items)
                t << f.title();
            return t;
        };
        // The bar's branch stays where it is.
        tree->setCurrentItem(tree->topLevelItem(0));
        dialog.deleteItem();
        dialog.moveItem(1);
        QVERIFY(dialog.list() == list);
        tree->setCurrentItem(tree->topLevelItem(1)); // c
        dialog.moveItem(-1);
        QCOMPARE(titles(), QStringList({"c", "B", "a"}));
        dialog.moveItem(1);
        QCOMPARE(titles(), QStringList({"B", "c", "a"}));
        QCOMPARE(tree->currentItem()->text(0), QString("c"));
        dialog.addSeparator();
        QCOMPARE(dialog.list().items.at(2).type, Favorite::Type::Separator);
        dialog.deleteItem();
        tree->setCurrentItem(tree->topLevelItem(2));
        dialog.sortItems();
        QCOMPARE(titles(), QStringList({"B", "a", "c"}));
        // A separator in a branch goes inside it.
        tree->setCurrentItem(tree->topLevelItem(1));
        dialog.addSeparator();
        QCOMPARE(dialog.list().items.first().children.size(), 2);
        // Deleting a branch with something in it asks.
        tree->setCurrentItem(tree->topLevelItem(1));
        QTimer::singleShot(100, &dialog, [] {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            QVERIFY(box);
            box->reject();
        });
        dialog.deleteItem();
        QCOMPARE(titles().size(), 3);
        tree->setCurrentItem(tree->topLevelItem(2));
        dialog.deleteItem();
        QCOMPARE(titles(), QStringList({"B", "c"}));
        QCOMPARE(dialog.list().bar, list.bar);
    }

    void favoritesOpenFromMenuAndBar()
    {
        const FakeHome home;
        const QString h = home.path();
        for (const char *name : {"/one", "/two", "/three"})
            QDir().mkpath(h + name);
        QTemporaryDir config;
        QSettings settings(config.path() + "/c.conf", QSettings::IniFormat);
        MainWindow w(h, &settings);
        w.resize(900, 500);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        QVERIFY(w.favoritesBar()->isHidden());
        TabOptions options = w.tabOptions();
        options.favorites.items = {Favorite::folder("~/one"), Favorite::separator(),
                                   Favorite::branch("More", {Favorite::folder("~/two"), Favorite::folder("~/three")}),
                                   Favorite::folder("~/gone", "Gone")};
        options.favorites.bar = {Favorite::folder("~/two", "A & B"), Favorite::branch("Empty one")};
        options.favoritesBar = true;
        w.setTabOptions(options);
        QVERIFY(w.favoritesBar()->isVisible());

        auto entry = [](QMenu *menu, const QString &text) -> QAction * {
            for (QAction *a : menu->actions())
                if (a->text() == text)
                    return a;
            return nullptr;
        };
        // Filling it over and over leaves one of each.
        for (int i = 0; i < 3; ++i)
            emit w.favoritesMenu()->aboutToShow();
        int count = 0;
        for (QAction *a : w.favoritesMenu()->actions())
            count += a->text() == "one";
        QCOMPARE(count, 1);
        entry(w.favoritesMenu(), "one")->trigger();
        QCOMPARE(w.activeTab()->currentPath(), h + "/one");
        // A folder that has gone is said to be.
        entry(w.favoritesMenu(), "Gone")->trigger();
        QCOMPARE(w.activeTab()->currentPath(), h + "/one");
        QVERIFY(w.activeTab()->statusText().contains("does not exist"));
        QMenu *more = entry(w.favoritesMenu(), "More")->menu();
        entry(more, "Open All in Tabs")->trigger();
        QCOMPARE(w.display(0)->tabCount(), 3);
        QCOMPARE(w.activeTab()->currentPath(), h + "/three");

        QList<QToolButton *> buttons;
        for (QToolButton *b : w.favoritesBar()->findChildren<QToolButton *>())
            if (b->text().startsWith("A &&") || b->text().startsWith("Empty one"))
                buttons << b;
        QCOMPARE(buttons.size(), 2);
        QTest::mouseClick(buttons.first(), Qt::LeftButton);
        QCOMPARE(w.activeTab()->currentPath(), h + "/two");
        QCOMPARE(w.display(0)->tabCount(), 3);
        QTest::mouseClick(buttons.first(), Qt::MiddleButton);
        QCOMPARE(w.display(0)->tabCount(), 4);

        // Adding this folder to the bar, then taking it off by its menu.
        w.addFavorite({}, true);
        QCOMPARE(w.tabOptions().favorites.bar.size(), 3);
        QCOMPARE(w.tabOptions().favorites.bar.last().realPath(), h + "/two");
        QSignalSpy asked(w.favoritesBar(), &FavoritesBar::menuRequested);
        QToolButton *last = nullptr;
        for (QToolButton *b : w.favoritesBar()->findChildren<QToolButton *>())
            if (b->text() == "two")
                last = b;
        QVERIFY(last);
        QContextMenuEvent event(QContextMenuEvent::Mouse, QPoint(3, 3), last->mapToGlobal(QPoint(3, 3)));
        QApplication::sendEvent(last, &event);
        QCOMPARE(asked.size(), 1);
        QCOMPARE(asked.first().first().toInt(), 2);
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QVERIFY(menu);
        entry(menu, "Remove")->trigger();
        menu->close();
        QCOMPARE(w.tabOptions().favorites.bar.size(), 2);
        QVERIFY(TabOptions::load(settings).favorites == w.tabOptions().favorites);

        // Ctrl+B asks, offering this folder.
        w.activeTab()->fileView()->setFocus();
        QTimer::singleShot(200, &w, [&] {
            auto *d = qobject_cast<FavoriteDialog *>(QApplication::activeModalWidget());
            QVERIFY(d);
            QCOMPARE(d->favorite().path, w.activeTab()->currentPath());
            d->accept();
        });
        w.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        QTest::keyClick(&w, Qt::Key_B, Qt::ControlModifier);
        QCOMPARE(w.tabOptions().favorites.items.size(), 5);
        w.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        QTest::keyClick(&w, Qt::Key_B, Qt::ControlModifier | Qt::ShiftModifier);
        QVERIFY(w.favoritesBar()->isHidden());
        // The right-click menus offer it too.
        QVERIFY(entry(w.contextMenu(false), "Add to Favourites…"));
    }

    void errorsClearThemselves()
    {
        QTemporaryDir dir;
        write(dir.path() + "/a.txt", "a");
        write(dir.path() + "/b.txt", "b");
        MainWindow w(dir.path());
        w.resize(900, 600);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTab *tab = w.activeTab();
        QTRY_VERIFY(tab->itemCount() == 2);
        auto shown = [&] {
            QStringList texts;
            for (QLabel *label : w.statusBar()->findChildren<QLabel *>())
                if (label->isVisible())
                    texts << label->text();
            return texts.join('|');
        };
        auto fail = [&] {
            tab->showError("Oops.");
            QCOMPARE(shown(), QString("Oops."));
        };
        QWidget *list = tab->fileView();

        // A key clears it, but not a modifier on its own.
        fail();
        QTest::keyClick(list, Qt::Key_Control, Qt::ControlModifier);
        QTest::keyClick(list, Qt::Key_Shift, Qt::ShiftModifier);
        QVERIFY(tab->errorId());
        QTest::keyClick(list, Qt::Key_Down);
        QVERIFY(!tab->errorId());
        QVERIFY(shown().contains("items"));

        // So does a click, anywhere in the window.
        fail();
        QTest::mouseClick(w.windowHandle(), Qt::LeftButton, {}, w.statusBar()->geometry().center());
        QVERIFY(!tab->errorId());

        // Selecting the items it asked for does, through the list itself.
        fail();
        QTest::mouseClick(w.windowHandle(), Qt::LeftButton, {}, list->mapTo(&w, QPoint(40, 40)));
        QVERIFY(!tab->errorId());

        // Files changing by themselves don't.
        fail();
        write(dir.path() + "/c.txt", "c");
        QTRY_COMPARE(tab->fileView()->model()->rowCount(), 3);
        QCOMPARE(shown(), QString("Oops."));

        // An error from a key stays, though the key is offered to the list's
        // parents after it; the same command again shows it again.
        tab->selectAll();
        tab->clearError();
        for (int i = 0; i < 2; ++i) {
            QTest::keyClick(list, Qt::Key_F5);
            QVERIFY(shown().contains("no other side"));
        }
        QTest::keyClick(list, Qt::Key_L, Qt::ControlModifier);
        auto *path = qobject_cast<QLineEdit *>(QApplication::focusWidget());
        QVERIFY(path);
        path->setText("/definitely/not/here");
        QTest::keyClick(path, Qt::Key_Return);
        QVERIFY(shown().contains("/definitely/not/here"));
        // Keys elsewhere don't count.
        QWidget other;
        other.show();
        QTest::keyClick(&other, Qt::Key_A);
        QVERIFY(tab->errorId());
        other.hide();

        // An error isn't covered by a message from before it.
        w.statusBar()->showMessage("Copied.", 4000);
        fail();
        QVERIFY(w.statusBar()->currentMessage().isEmpty());

        // It goes by itself, and a new one gets its full time.
        w.setErrorTimeout(400);
        fail();
        QTest::qWait(250);
        fail();
        QTest::qWait(250);
        QCOMPARE(shown(), QString("Oops."));
        QTRY_VERIFY(!tab->errorId());
        QVERIFY(shown().contains("items"));
    }

    void errorsThatMatterStay()
    {
        QTemporaryDir dir;
        // Being sent home instead of to the folder asked for is worth reading.
        MainWindow w("/definitely/not/here");
        w.setErrorTimeout(50);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTab *tab = w.activeTab();
        QTest::qWait(200);
        QVERIFY(tab->errorLasts());
        QVERIFY(tab->statusText().contains("/definitely/not/here"));
        QTest::keyClick(tab->fileView(), Qt::Key_Down);
        QVERIFY(!tab->errorId());
        // Later errors don't wait.
        tab->showError("Oops.");
        QVERIFY(!tab->errorLasts());
        QTRY_VERIFY(!tab->errorId());

        // One in a tab that isn't showing waits until it is.
        QVERIFY(tab->openPath(dir.path()));
        FolderTab *behind = tab;
        w.display(0)->addTab(dir.path());
        QVERIFY(w.activeTab() != behind);
        behind->showError("Oops.");
        QTest::qWait(200);
        QTest::keyClick(w.activeTab()->fileView(), Qt::Key_Down);
        QVERIFY(behind->errorId());
        w.display(0)->setCurrentIndex(0);
        QCOMPARE(w.activeTab(), behind);
        QVERIFY(behind->errorId());
        QTRY_VERIFY(!behind->errorId());
    }

    void aboutShowsVersionAndLicense()
    {
        const QString before = QCoreApplication::applicationVersion();
        QCoreApplication::setApplicationVersion("9.8.7");
        const auto restore = qScopeGuard([&] { QCoreApplication::setApplicationVersion(before); });
        // The logo is built in.
        QVERIFY(!QImage(":/logo.png").isNull());
        // The copyright line comes from the licence, which is built in too.
        QFile file(QFINDTESTDATA("../LICENSE"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(AboutDialog::license(), QString::fromUtf8(file.readAll()).trimmed());
        QVERIFY(AboutDialog::copyright().startsWith(QStringLiteral("Copyright © 20")));
        QVERIFY(AboutDialog::credits().startsWith(QStringLiteral("Made by ")));
        QVERIFY(AboutDialog::credits().endsWith(QStringLiteral(" and Claude, by Anthropic.")));

        // From the menu: Escape closes it again.
        QTemporaryDir dir;
        MainWindow w(dir.path());
        w.show();
        QAction *about = nullptr;
        for (QAction *a : w.findChildren<QAction *>())
            if (a->text() == "About CargoHatch")
                about = a;
        QVERIFY(about);
        bool seen = false;
        QTimer::singleShot(0, &w, [&] {
            auto *dialog = qobject_cast<AboutDialog *>(QApplication::activeModalWidget());
            seen = dialog;
            if (dialog)
                QTest::keyClick(dialog, Qt::Key_Escape);
        });
        about->trigger();
        QVERIFY(seen);

        AboutDialog dialog;
        dialog.show();
        bool version = false;
        for (QLabel *label : dialog.findChildren<QLabel *>())
            version |= label->text().contains("9.8.7");
        QVERIFY(version);
        auto *text = dialog.findChild<QPlainTextEdit *>();
        QVERIFY(!text->isVisible());
        dialog.setLicenseShown(true);
        QVERIFY(text->isVisible());
        QVERIFY(text->isReadOnly());
        dialog.setLicenseShown(false);
        QVERIFY(!text->isVisible());
    }

    // --- The menu bar (CUST-16, CUST-17) ---------------------------------

    // The entry reached by following `path` through the menu bar, filling
    // each menu on the way as opening it would.
    // --- LST-09, VWR-01 ---------------------------------------------------

    void previewShowsEachKind()
    {
        QTemporaryDir dir;
        const QString d = dir.path();
        QImage picture(40, 20, QImage::Format_ARGB32);
        picture.fill(Qt::red);
        QVERIFY(picture.save(d + "/red.png"));
        QImage wide(5000, 10, QImage::Format_RGB32);
        wide.fill(Qt::blue);
        QVERIFY(wide.save(d + "/wide.png"));
        write(d + "/notes.txt", QString::fromUtf8("Crème brûlée\nline two\n").toUtf8());
        write(d + "/settings", "key=value\n");
        write(d + "/blob.bin", QByteArray("AB\0\1\2", 5));
        write(d + "/empty.txt", "");
        write(d + "/song.mp3", "not really a song");
        QDir(d).mkpath("folder");
        write(d + "/folder/a", "x");
        write(d + "/folder/b", "x");
        write(d + "/folder/.c", "x");

        using Kind = Preview::Kind;
        Preview p = Preview::load(d + "/red.png");
        QCOMPARE(p.kind, Kind::Image);
        QCOMPARE(p.image.size(), QSize(40, 20));
        QCOMPARE(p.mimeName, QString("image/png"));
        // Big images are scaled down as they're read, but say their own size.
        p = Preview::load(d + "/wide.png");
        QCOMPARE(p.kind, Kind::Image);
        QCOMPARE(p.image.width(), 4096);
        QCOMPARE(p.imageSize, QSize(5000, 10));
        p = Preview::load(d + "/notes.txt");
        QCOMPARE(p.kind, Kind::Text);
        QVERIFY(p.text.startsWith(QString::fromUtf8("Crème brûlée")));
        QVERIFY(!p.truncated);
        // No type of its own, but text inside.
        QCOMPARE(Preview::load(d + "/settings").kind, Kind::Text);
        p = Preview::load(d + "/blob.bin");
        QCOMPARE(p.kind, Kind::Hex);
        QCOMPARE(p.data, QByteArray("AB\0\1\2", 5));
        p = Preview::load(d + "/empty.txt");
        QCOMPARE(p.kind, Kind::Info);
        QVERIFY(!p.note.isEmpty());
        p = Preview::load(d + "/song.mp3");
        QCOMPARE(p.kind, Kind::Media);
        QVERIFY(!p.video);
        p = Preview::load(d + "/folder");
        QCOMPARE(p.kind, Kind::Folder);
        QCOMPARE(p.items, 3);
        QCOMPARE(p.hiddenItems, 1);
        Preview::Limits few;
        few.folderItems = 2;
        p = Preview::load(d + "/folder", few);
        QCOMPARE(p.items, 2);
        QVERIFY(p.moreItems);
        p = Preview::load(d + "/gone.txt");
        QCOMPARE(p.kind, Kind::Error);
        QVERIFY(p.error.contains("gone.txt"));
        QCOMPARE(Preview::load(QString()).kind, Kind::None);

        // Long text is cut, and says so.
        Preview::Limits small;
        small.textBytes = 8;
        p = Preview::load(d + "/notes.txt", small);
        QCOMPARE(p.kind, Kind::Text);
        QVERIFY(p.truncated);
    }

    void previewDrawsTheFirstPageOfPdfs()
    {
        QTemporaryDir dir;
        const QString file = dir.path() + "/page.pdf";
        {
            QPdfWriter writer(file);
            QPainter painter(&writer);
            painter.drawText(QPointF(100, 100), "Hello");
        }
        const QString renderer = Preview::pdfRenderer();
        Preview::setPdfRenderer(QString());
        Preview p = Preview::load(file);
        QCOMPARE(p.kind, Preview::Kind::Info);
        QVERIFY(p.note.contains("poppler"));
        Preview::setPdfRenderer(renderer);
        if (renderer.isEmpty())
            QSKIP("pdftoppm isn't installed");
        p = Preview::load(file);
        QCOMPARE(p.kind, Preview::Kind::Pdf);
        QVERIFY(!p.image.isNull());
    }

    void previewDumpsAndDecodesBytes()
    {
        const QString dump = Preview::hexDump(QByteArray("AB\0", 3));
        QCOMPARE(dump, QString("00000000  41 42 00                                          |AB.|\n"));
        QCOMPARE(Preview::hexDump(QByteArray(17, 'x')).count('\n'), 2);
        // Narrow panes get eight to a row, and rows are as wide as they say.
        const QString narrow = Preview::hexDump(QByteArray(16, 'x'), -1, 8);
        QCOMPARE(narrow.count('\n'), 2);
        QCOMPARE(narrow.section('\n', 0, 0).size(), Preview::hexRowWidth(-1, 8));
        QCOMPARE(Preview::hexDump(QByteArray(16, 'x')).section('\n', 0, 0).size(), Preview::hexRowWidth(-1, 16));
        bool isText = false;
        QCOMPARE(Preview::decodeText(QString::fromUtf8("é").toUtf8(), &isText), QString::fromUtf8("é"));
        QVERIFY(isText);
        // A character cut in two at the end is left out, not taken as Latin-1.
        QCOMPARE(Preview::decodeText(QByteArray("ab\xc3", 3), &isText), QString("ab"));
        // Not UTF-8: Latin-1.
        QCOMPARE(Preview::decodeText(QByteArray("caf\xe9 au lait"), &isText), QString::fromLatin1("caf\xe9 au lait"));
        Preview::decodeText(QByteArray("a\0b", 3), &isText);
        QVERIFY(!isText);
    }

    void viewerPaneFollowsTheSelection()
    {
        QTemporaryDir dir;
        write(dir.path() + "/a.txt", "first file");
        write(dir.path() + "/b.txt", "second file");
        write(dir.path() + "/c.bin", QByteArray("\0\0", 2));
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 3);
        ViewerPane *pane = w.viewerPane();
        QVERIFY(!pane->isVisible());
        QVERIFY(!w.isViewerShown());

        w.setViewerShown(true);
        QVERIFY(pane->isVisible());
        QTRY_COMPARE(pane->kind(), Preview::Kind::None);
        tab->selectNames({"a.txt"});
        const QString a = canonical(dir.path()) + "/a.txt";
        QTRY_COMPARE(pane->preview().path, a);
        QCOMPARE(pane->kind(), Preview::Kind::Text);
        QCOMPARE(pane->contentText(), QString("first file"));
        QVERIFY(pane->detailsText().contains(FileModel::sizeText(10)));

        // The next button moves the selection, and the pane goes with it.
        emit pane->nextRequested();
        QCOMPARE(tab->selectedPaths(), QStringList({canonical(dir.path()) + "/b.txt"}));
        QTRY_COMPARE(pane->contentText(), QString("second file"));

        // Locked, it keeps its file.
        pane->setLocked(true);
        tab->selectNames({"c.bin"});
        QTest::qWait(150);
        QCOMPARE(pane->contentText(), QString("second file"));
        pane->setLocked(false);
        QTRY_COMPARE(pane->kind(), Preview::Kind::Hex);
        QVERIFY(pane->contentText().startsWith("00000000  00 00"));

        // Nothing selected, nothing shown, unless the last is kept.
        tab->selectNone();
        QTRY_COMPARE(pane->kind(), Preview::Kind::None);
        TabOptions options = w.tabOptions();
        options.viewerKeepLast = true;
        w.setTabOptions(options);
        tab->selectNames({"a.txt"});
        QTRY_COMPARE(pane->preview().path, a);
        tab->selectNone();
        QTest::qWait(150);
        QCOMPARE(pane->preview().path, a);

        // Hiding it stops it loading.
        w.setViewerShown(false);
        QVERIFY(!pane->isVisible());
        tab->selectNames({"b.txt"});
        QTest::qWait(150);
        QCOMPARE(pane->preview().path, a);
    }

    void quickShowOpensOnSpace()
    {
        QTemporaryDir dir;
        write(dir.path() + "/a.txt", "first file");
        write(dir.path() + "/b.txt", "second file");
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 2);
        tab->selectNames({"a.txt"});
        QAbstractItemView *view = tab->fileView();
        QuickShow *quick = w.quickShowPopup();
        const QString root = canonical(dir.path());

        // A tap keeps it open, without touching the selection.
        QTest::keyPress(view, Qt::Key_Space);
        QVERIFY(quick->isVisible());
        QTRY_COMPARE(quick->pane()->contentText(), QString("first file"));
        QTest::keyRelease(quick, Qt::Key_Space);
        QVERIFY(quick->isVisible());
        QCOMPARE(tab->selectedPaths(), QStringList({root + "/a.txt"}));
        // It's the size of most of the screen, not of the viewer pane.
        QVERIFY(quick->width() > w.viewerPane()->width());

        // The arrows go through the folder.
        QTest::keyClick(quick, Qt::Key_Right);
        QTRY_COMPARE(quick->pane()->contentText(), QString("second file"));
        QCOMPARE(tab->selectedPaths(), QStringList({root + "/b.txt"}));
        QTest::keyClick(quick, Qt::Key_Up);
        QTRY_COMPARE(quick->pane()->contentText(), QString("first file"));
        QTest::keyClick(quick, Qt::Key_Space);
        QVERIFY(!quick->isVisible());

        // Held, it goes when Space is let go.
        QTest::keyPress(view, Qt::Key_Space);
        QVERIFY(quick->isVisible());
        QTest::qWait(QuickShow::kHoldMs + 100);
        QTest::keyRelease(quick, Qt::Key_Space);
        QVERIFY(!quick->isVisible());

        // From the menu; Escape closes it too.
        QVERIFY(w.quickShow());
        QTest::keyRelease(quick, Qt::Key_Space);
        QVERIFY(quick->isVisible());
        QTest::keyClick(quick, Qt::Key_Escape);
        QVERIFY(!quick->isVisible());

        // Turned off, Space is left to the list.
        TabOptions options = w.tabOptions();
        options.quickShowOnSpace = false;
        w.setTabOptions(options);
        QTest::keyClick(view, Qt::Key_Space);
        QVERIFY(!quick->isVisible());

        // Nothing under the cursor, nothing to show.
        tab->selectNone();
        view->setCurrentIndex({});
        QVERIFY(!w.quickShow());
    }

    void imageViewerStepsThroughPictures()
    {
        QTemporaryDir dir;
        QImage red(40, 20, QImage::Format_RGB32);
        red.fill(Qt::red);
        QVERIFY(red.save(dir.path() + "/a.png"));
        QImage clear(30, 30, QImage::Format_ARGB32);
        clear.fill(Qt::transparent);
        QVERIFY(clear.save(dir.path() + "/b.png"));
        write(dir.path() + "/c.png", "not a picture at all");
        QVERIFY(red.save(dir.path() + "/d.png"));
        const QStringList paths{dir.path() + "/a.png", dir.path() + "/b.png", dir.path() + "/c.png",
                                dir.path() + "/d.png"};

        ImageViewer viewer;
        viewer.resize(400, 300);
        viewer.show();
        QVERIFY(QTest::qWaitForWindowExposed(&viewer));
        viewer.open(paths, 0);
        QTRY_COMPARE(viewer.preview().kind, Preview::Kind::Image);
        QVERIFY2(viewer.detailsText().contains("1 of 4"), qPrintable(viewer.detailsText()));
        QVERIFY2(viewer.detailsText().contains("40 × 20"), qPrintable(viewer.detailsText()));
        QVERIFY(viewer.windowTitle().startsWith("a.png (1 of 4)"));
        // The next picture is read before it's asked for.
        QTRY_VERIFY(viewer.hasRead(paths[1]));

        // Small pictures aren't enlarged, unless asked.
        QCOMPARE(viewer.view()->scale(), 1.0);
        viewer.setEnlarge(true);
        QVERIFY(viewer.view()->scale() > 5);
        viewer.setEnlarge(false);
        QTest::keyClick(&viewer, Qt::Key_Plus);
        QCOMPARE(viewer.view()->scale(), 1.25);
        QVERIFY2(viewer.detailsText().contains("125%"), qPrintable(viewer.detailsText()));
        QTest::keyClick(&viewer, Qt::Key_0);
        QVERIFY(viewer.view()->isFit());
        QTest::keyClick(&viewer, Qt::Key_R);
        QCOMPARE(viewer.view()->shownSize(), QSize(20, 40));

        // The keys step through, stopping at the ends; a new picture starts
        // upright.
        QTest::keyClick(&viewer, Qt::Key_Right);
        QCOMPARE(viewer.index(), 1);
        QTRY_COMPARE(viewer.preview().path, paths[1]);
        QCOMPARE(viewer.view()->quarterTurns(), 0);
        QVERIFY(viewer.preview().image.hasAlphaChannel());
        QTest::keyClick(&viewer, Qt::Key_Space);
        QTRY_COMPARE(viewer.preview().path, paths[2]);
        QVERIFY2(!viewer.messageText().isEmpty(), "an unreadable file says so");
        QTest::keyClick(&viewer, Qt::Key_End);
        QTRY_COMPARE(viewer.preview().path, paths[3]);
        QVERIFY(!viewer.step(1));
        QTest::keyClick(&viewer, Qt::Key_Home);
        QCOMPARE(viewer.index(), 0);
        QVERIFY(!viewer.step(-1));
        QTest::keyClick(&viewer, Qt::Key_Backspace);
        QCOMPARE(viewer.index(), 0);

        // Full screen hides the details; Escape leaves it, then closes.
        QTest::keyClick(&viewer, Qt::Key_F);
        QVERIFY(viewer.isFullScreenShown());
        QTest::keyClick(&viewer, Qt::Key_Escape);
        QVERIFY(!viewer.isFullScreenShown());
        QVERIFY(viewer.isVisible());
        QTest::keyClick(&viewer, Qt::Key_Escape);
        QVERIFY(!viewer.isVisible());
    }

    void theImageViewerFollowsChangesOnDisk()
    {
        // VWR-20: a picture saved again is read again, keeping its turn;
        // one deleted is stepped past, and the last one says it's gone.
        QTemporaryDir dir;
        QImage red(40, 20, QImage::Format_RGB32);
        red.fill(Qt::red);
        const QStringList paths{dir.path() + "/a.png", dir.path() + "/b.png", dir.path() + "/c.png"};
        for (const QString &p : paths)
            QVERIFY(red.save(p));
        ImageViewer viewer;
        viewer.resize(400, 300);
        viewer.show();
        QVERIFY(QTest::qWaitForWindowExposed(&viewer));
        viewer.open(paths, 1);
        QTRY_COMPARE(viewer.preview().imageSize, QSize(40, 20));
        QTRY_VERIFY(viewer.hasRead(paths[2]));
        QTest::keyClick(&viewer, Qt::Key_R);
        QCOMPARE(viewer.view()->quarterTurns(), 1);

        QImage blue(60, 30, QImage::Format_RGB32);
        blue.fill(Qt::blue);
        QVERIFY(blue.save(paths[1]));
        QTRY_COMPARE_WITH_TIMEOUT(viewer.preview().imageSize, QSize(60, 30), 5000);
        QCOMPARE(viewer.view()->quarterTurns(), 1);
        QCOMPARE(viewer.index(), 1);

        // A neighbour read ahead and changed since is read again too.
        QVERIFY(blue.save(paths[2]));
        QTRY_VERIFY_WITH_TIMEOUT(!viewer.hasRead(paths[2]) ||
                                     viewer.preview().path != paths[2], 5000);

        QVERIFY(QFile::remove(paths[1]));
        QTRY_COMPARE_WITH_TIMEOUT(viewer.path(), paths[2], 5000);
        QCOMPARE(viewer.paths(), QStringList({paths[0], paths[2]}));
        QTRY_COMPARE(viewer.preview().path, paths[2]);
        QCOMPARE(viewer.preview().imageSize, QSize(60, 30));
        QVERIFY(viewer.windowTitle().startsWith("c.png (2 of 2)"));

        // At the end, the one before takes its place.
        QVERIFY(QFile::remove(paths[2]));
        QTRY_COMPARE_WITH_TIMEOUT(viewer.path(), paths[0], 5000);
        QVERIFY(QFile::remove(paths[0]));
        QTRY_VERIFY_WITH_TIMEOUT(viewer.messageText().contains("a.png has been deleted or moved"), 5000);
        QVERIFY(viewer.paths().isEmpty());
    }

    void picturesOpenInTheImageViewer()
    {
        QTemporaryDir dir;
        QImage red(40, 20, QImage::Format_RGB32);
        red.fill(Qt::red);
        for (const char *name : {"a.png", "b.png", "c.png"})
            QVERIFY(red.save(dir.path() + "/" + name));
        write(dir.path() + "/notes.txt", "words");
        QStringList opened;
        FolderTab::setOpener([&](const QString &path) {
            opened << path;
            return true;
        });
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 4);
        const QString root = canonical(dir.path());

        // View Picture: all the folder's pictures, in the list's order.
        tab->selectNames({"b.png"});
        QVERIFY(w.viewPictures());
        ImageViewer *viewer = w.imageViewer();
        QVERIFY(viewer && viewer->isVisible());
        QCOMPARE(viewer->paths(), QStringList({root + "/a.png", root + "/b.png", root + "/c.png"}));
        QCOMPARE(viewer->index(), 1);
        viewer->close();

        // With several selected, just those.
        tab->selectNames({"a.png", "c.png"});
        QVERIFY(w.viewPictures());
        QCOMPARE(viewer->paths(), QStringList({root + "/a.png", root + "/c.png"}));
        viewer->close();

        // Not a picture: it says so.
        tab->selectNames({"notes.txt"});
        QVERIFY(!w.viewPictures());
        QVERIFY(!viewer->isVisible());

        // Opening a picture goes to its application, unless asked otherwise.
        tab->selectNames({"c.png"});
        tab->openName("c.png");
        QCOMPARE(opened, QStringList({root + "/c.png"}));
        TabOptions options = w.tabOptions();
        options.picturesInViewer = true;
        w.setTabOptions(options);
        tab->openName("c.png");
        QCOMPARE(opened.size(), 1);
        QVERIFY(viewer->isVisible());
        QCOMPARE(viewer->path(), root + "/c.png");
        // Other files still go to their application.
        tab->openName("notes.txt");
        QCOMPARE(opened.size(), 2);

        // The viewer's choice to enlarge is kept.
        viewer->setEnlarge(true);
        QVERIFY(w.tabOptions().imageViewerEnlarge);
        viewer->close();
        FolderTab::setOpener({});
    }

    void archivesListLikeFolders()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        const QList<QPair<QString, QByteArray>> files{{"readme.txt", "Read me first.\n"},
                                                       {"docs/guide.txt", "The guide."},
                                                       {"docs/deep/x.txt", "x"},
                                                       {".hidden", "secret"},
                                                       {"empty/", {}}};
        const QString zip = dir.path() + "/things.zip";
        QVERIFY(makeArchive(zip, "zip", files));
        QVERIFY(makeArchive(dir.path() + "/things.7z", "7zip", files));
        QVERIFY(makeArchive(dir.path() + "/things.tar.gz", "pax", files, "gzip"));
        write(dir.path() + "/broken.zip", "not really a zip at all");

        // Where a path is.
        QString archive, inner;
        QVERIFY(Archives::split(zip + "/docs/deep", &archive, &inner));
        QCOMPARE(archive, zip);
        QCOMPARE(inner, QString("docs/deep"));
        QVERIFY(Archives::split(zip, &archive, &inner));
        QVERIFY(inner.isEmpty());
        QVERIFY(!Archives::split(dir.path()));
        QVERIFY(!Archives::split(dir.path() + "/nothing/here"));
        // Documents that are zips inside open in their applications.
        QVERIFY(Archives::isArchiveType("application/zip"));
        QVERIFY(!Archives::isArchiveType("application/vnd.oasis.opendocument.text"));
        QVERIFY(!Archives::isArchiveType("application/epub+zip"));

        auto names = [](const Archives::Listing &listing) {
            QStringList list;
            for (const FileEntry &e : listing.entries)
                list << e.name + (e.isDir ? "/" : "");
            list.sort();
            return list;
        };
        for (const QString &name : {QString("things.zip"), QString("things.7z"), QString("things.tar.gz")}) {
            const QString path = dir.path() + "/" + name;
            const Archives::Listing top = Archives::list(path, {});
            QVERIFY2(top.error.isEmpty(), qPrintable(top.error));
            QCOMPARE(names(top), QStringList({".hidden", "docs/", "empty/", "readme.txt"}));
            // A folder only its files name is there all the same.
            QCOMPARE(names(Archives::list(path, "docs")), QStringList({"deep/", "guide.txt"}));
            QCOMPARE(names(Archives::list(path, "docs/deep")), QStringList({"x.txt"}));
            QVERIFY(Archives::list(path, "empty").entries.isEmpty());
            QString error;
            bool whole = false;
            QCOMPARE(Archives::read(path, "docs/guide.txt", 1024, &error, &whole), QByteArray("The guide."));
            QVERIFY(whole);
            QCOMPARE(Archives::read(path, "readme.txt", 4, &error, &whole), QByteArray("Read"));
            QVERIFY(!whole);
        }
        bool found = false;
        const FileEntry readme = Archives::entry(zip, "readme.txt", &found);
        QVERIFY(found);
        QCOMPARE(readme.size, qint64(15));
        QCOMPARE(readme.modified.toSecsSinceEpoch(), qint64(1700000000));
        QCOMPARE(readme.mimeName, QString("text/plain"));
        QVERIFY(Archives::entry(zip, ".hidden", &found).isHidden);

        // What can't be listed says why.
        QVERIFY(Archives::list(zip, "nope").error.contains("isn't in things.zip"));
        QVERIFY(Archives::list(zip, "readme.txt").error.contains("is a file"));
        const Archives::Listing broken = Archives::list(dir.path() + "/broken.zip", {});
        QVERIFY2(broken.error.contains("can't be read as an archive"), qPrintable(broken.error));
        QString error;
        QVERIFY(Archives::read(zip, "nope.txt", 100, &error).isEmpty());
        QVERIFY(!error.isEmpty());
    }

    void previewsReachInsideArchives()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        QImage picture(30, 20, QImage::Format_RGB32);
        picture.fill(Qt::blue);
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        QVERIFY(picture.save(&buffer, "PNG"));
        const QString zip = dir.path() + "/box.zip";
        QVERIFY(makeArchive(zip, "zip", {{"notes.txt", "hello from inside"}, {"pics/blue.png", png},
                                          {"pics/more.txt", "more"}, {"data.bin", QByteArray("\x00\x01\x02", 3)}}));
        Preview text = Preview::load(zip + "/notes.txt");
        QCOMPARE(text.kind, Preview::Kind::Text);
        QCOMPARE(text.text, QString("hello from inside"));
        QCOMPARE(text.size, qint64(17));
        Preview image = Preview::load(zip + "/pics/blue.png");
        QCOMPARE(image.kind, Preview::Kind::Image);
        QCOMPARE(image.imageSize, QSize(30, 20));
        QCOMPARE(QColor(image.image.pixel(5, 5)), QColor(Qt::blue));
        Preview folder = Preview::load(zip + "/pics");
        QCOMPARE(folder.kind, Preview::Kind::Folder);
        QCOMPARE(folder.items, 2);
        QCOMPARE(Preview::load(zip + "/data.bin").kind, Preview::Kind::Hex);
        QCOMPARE(Preview::load(zip + "/gone.txt").kind, Preview::Kind::Error);
        // The archive itself, from outside, is still just a file.
        QVERIFY(Preview::load(zip).kind != Preview::Kind::Folder);
    }

    void tabsBrowseIntoArchives()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        QVERIFY(makeArchive(dir.path() + "/photos.zip", "zip",
                            {{"readme.txt", "inside"}, {"2024/a.txt", "a"}, {"2024/b.txt", "b"}}));
        write(dir.path() + "/broken.zip", "nonsense");
        write(dir.path() + "/plain.txt", "outside");
        QStringList opened;
        FolderTab::setOpener([&](const QString &path) {
            opened << path;
            return true;
        });
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 3);
        const QString root = canonical(dir.path());

        // Opening it goes in, as a folder.
        tab->openName("photos.zip");
        QCOMPARE(tab->currentPath(), root + "/photos.zip");
        QVERIFY(tab->isInArchive());
        QTRY_COMPARE(tab->itemCount(), 2);
        QVERIFY2(tab->statusText().contains("In an archive"), qPrintable(tab->statusText()));
        // A zip can be changed, so it isn't called read only; a kind that
        // can't be (tar with bzip2) is.
        QVERIFY2(!tab->statusText().contains("read only"), qPrintable(tab->statusText()));
        QVERIFY(makeArchive(dir.path() + "/old.tar.bz2", "ustar", {{"x.txt", "x"}}, "bzip2"));
        tab->openPath(root + "/old.tar.bz2");
        QTRY_COMPARE(tab->itemCount(), 1);
        QVERIFY2(tab->statusText().contains("In an archive, read only"), qPrintable(tab->statusText()));
        tab->openPath(root + "/photos.zip");
        QTRY_COMPARE(tab->itemCount(), 2);
        tab->openName("2024");
        QCOMPARE(tab->currentPath(), root + "/photos.zip/2024");
        QTRY_COMPARE(tab->itemCount(), 2);
        // Going up comes back out, with the cursor on the archive.
        tab->goUp();
        QCOMPARE(tab->currentPath(), root + "/photos.zip");
        QTRY_COMPARE(tab->fileView()->currentIndex().data().toString(), QString("2024"));
        tab->goUp();
        QCOMPARE(tab->currentPath(), root);
        QVERIFY(!tab->isInArchive());
        QTRY_COMPARE(tab->fileView()->currentIndex().data().toString(), QString("photos.zip"));
        // A path typed in reaches inside too.
        QVERIFY(tab->openPath(root + "/photos.zip/2024"));
        QTRY_COMPARE(tab->itemCount(), 2);

        // Nothing goes straight from one archive into another.
        tab->selectNames({"a.txt"});
        QTRY_COMPARE(tab->selectedPaths().size(), 1);
        QVERIFY(!w.copySelection(true, root + "/photos.zip"));
        QVERIFY2(tab->statusText().contains("straight from one archive into another"), qPrintable(tab->statusText()));
        // It shows in the viewer pane.
        w.setViewerShown(true);
        QTRY_COMPARE(w.viewerPane()->contentText(), QString("a"));

        // A damaged archive says so, in the list (NAV-10).
        QVERIFY(tab->openPath(root + "/broken.zip"));
        QTRY_VERIFY2(tab->readError().contains("can't be read as an archive"), qPrintable(tab->readError()));

        // Turned off, an archive opens in its application.
        TabOptions options = w.tabOptions();
        options.browseArchives = false;
        w.setTabOptions(options);
        QVERIFY(tab->openPath(root));
        QTRY_COMPARE(tab->itemCount(), 4);
        tab->openName("photos.zip");
        QCOMPARE(opened, QStringList({root + "/photos.zip"}));
        QCOMPARE(tab->currentPath(), root);
        options.browseArchives = true;
        w.setTabOptions(options);
        FolderTab::setOpener({});
    }

    void filesDropIntoAnOpenArchive()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        const QString d = dir.path();
        QVERIFY(makeArchive(d + "/box.zip", "zip", {{"old.txt", "old"}, {"sub/in.txt", "in"}}));
        QVERIFY(makeArchive(d + "/fixed.tar.bz2", "ustar", {{"x.txt", "x"}}, "bzip2"));
        QDir().mkpath(d + "/out");
        write(d + "/out/new.txt", "new");
        write(d + "/out/two.txt", "two");
        MainWindow w(d);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_VERIFY(tab->model()->rowOf("box.zip") >= 0);
        const QString root = canonical(d);
        QVERIFY(tab->openPath(root + "/box.zip"));
        QTRY_COMPARE(tab->itemCount(), 2);
        // Dropped from another program, they're added, and stay outside too.
        QWidget *area = tab->fileView()->viewport();
        const QPoint empty(area->width() / 2, area->height() - 5);
        QVERIFY(drop(area, empty, {d + "/out/new.txt", d + "/out/two.txt"}));
        QTRY_COMPARE(namesIn(d + "/box.zip"),
                     QStringList({"new.txt", "old.txt", "sub/in.txt", "two.txt"}));
        QVERIFY(QFileInfo::exists(d + "/out/new.txt"));
        QTRY_COMPARE(tab->itemCount(), 4);
        // Into a folder inside it.
        QVERIFY(tab->openPath(root + "/box.zip/sub"));
        QTRY_COMPARE(tab->itemCount(), 1);
        QVERIFY(drop(area, empty, {d + "/out/new.txt"}));
        QTRY_VERIFY(namesIn(d + "/box.zip").contains("sub/new.txt"));
        // An archive that can't be changed takes nothing.
        QVERIFY(tab->openPath(root + "/fixed.tar.bz2"));
        QTRY_VERIFY(tab->model()->rowOf("x.txt") >= 0);
        QVERIFY(!drop(area, empty, {d + "/out/two.txt"}));
        QTest::qWait(300);
        QCOMPARE(namesIn(d + "/fixed.tar.bz2"), QStringList({"x.txt"}));
    }

    void archivesExtractInOnePass()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        const QString zip = dir.path() + "/photos.zip";
        QVERIFY(makeArchive(zip, "zip",
                            {{"readme.txt", "inside"}, {"2024/a.txt", "aaa"}, {"2024/deep/b.txt", "bb"},
                             {"run.sh", "#!/bin/sh"}, {"empty/", {}}, {"../escape.txt", "no"}}));
        const QString out = dir.path() + "/out";

        // The whole archive, folders only implied by names included.
        FileOperation all(FileOperation::Kind::Extract, {zip}, out);
        QSignalSpy progress(&all, &FileOperation::progress);
        all.run();
        QVERIFY2(all.errors().isEmpty(), qPrintable(all.errors().join('\n')));
        QCOMPARE(read(out + "/readme.txt"), QByteArray("inside"));
        QCOMPARE(read(out + "/2024/a.txt"), QByteArray("aaa"));
        QCOMPARE(read(out + "/2024/deep/b.txt"), QByteArray("bb"));
        QVERIFY(QFileInfo(out + "/empty").isDir());
        QVERIFY(!QFileInfo::exists(dir.path() + "/escape.txt"));
        QVERIFY(!QFileInfo::exists(out + "/escape.txt"));
        // Dates and permissions come with them.
        QCOMPARE(QFileInfo(out + "/readme.txt").lastModified().toSecsSinceEpoch(), 1700000000);
        QVERIFY(QFileInfo(out + "/run.sh").isExecutable());
        QVERIFY(!QFileInfo(out + "/readme.txt").isExecutable());
        QCOMPARE(toSet(all.created()),
                 QSet<QString>({out + "/readme.txt", out + "/2024", out + "/run.sh", out + "/empty"}));
        QVERIFY(!progress.isEmpty());
        QCOMPARE(progress.last().at(0).toLongLong(), qint64(6 + 3 + 2 + 9));
        QCOMPARE(progress.last().at(1).toLongLong(), qint64(6 + 3 + 2 + 9));

        // Again: the names are taken, and the policy decides.
        write(out + "/2024/a.txt", "mine");
        FileOperation skip(FileOperation::Kind::Extract, {zip + "/2024"}, out);
        skip.setWhenExists(WhenExists::Skip);
        skip.run();
        QVERIFY(skip.errors().isEmpty());
        QCOMPARE(read(out + "/2024/a.txt"), QByteArray("mine"));
        FileOperation rename(FileOperation::Kind::Extract, {zip + "/2024/a.txt", zip + "/readme.txt"}, out + "/2024");
        rename.setWhenExists(WhenExists::RenameNew);
        rename.run();
        QCOMPARE(read(out + "/2024/a (2).txt"), QByteArray("aaa"));
        QCOMPARE(read(out + "/2024/readme.txt"), QByteArray("inside"));
        // Asked, with the item in the archive as the incoming one.
        FileOperation ask(FileOperation::Kind::Extract, {zip + "/readme.txt"}, out);
        QList<FileOperation::Conflict> asked;
        ask.setResolver([&](const FileOperation::Conflict &c) {
            asked << c;
            FileOperation::Resolution r;
            r.action = WhenExists::Replace;
            return r;
        });
        write(out + "/readme.txt", "old and longer");
        ask.run();
        QCOMPARE(asked.size(), 1);
        QCOMPARE(asked.first().source, zip + "/readme.txt");
        QCOMPARE(asked.first().sourceSize, 6);
        QCOMPARE(read(out + "/readme.txt"), QByteArray("inside"));

        // What isn't in it, or isn't an archive, says so.
        write(dir.path() + "/plain.txt", "x");
        FileOperation missing(FileOperation::Kind::Extract, {zip + "/nothere.txt", dir.path() + "/plain.txt"}, out);
        missing.run();
        QCOMPARE(missing.errors().size(), 2);
    }

    void archivesExtractToFoldersOfTheirOwn()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        QVERIFY(makeArchive(dir.path() + "/loose.tar.gz", "pax", {{"a.txt", "a"}, {"b.txt", "b"}}, "gzip"));
        QVERIFY(makeArchive(dir.path() + "/tidy.zip", "zip", {{"tidy/", {}}, {"tidy/c.txt", "c"}}));
        QCOMPARE(FileOperation::folderNameFor("/x/loose.tar.gz"), QString("loose"));
        QCOMPARE(FileOperation::folderNameFor("/x/tidy.zip"), QString("tidy"));
        QCOMPARE(FileOperation::folderNameFor("/x/odd.name.7z"), QString("odd.name"));

        FileOperation op(FileOperation::Kind::Extract, {dir.path() + "/loose.tar.gz", dir.path() + "/tidy.zip"},
                         dir.path());
        op.setExtractToOwnFolders(true);
        op.run();
        QVERIFY2(op.errors().isEmpty(), qPrintable(op.errors().join('\n')));
        QCOMPARE(read(dir.path() + "/loose/a.txt"), QByteArray("a"));
        QCOMPARE(read(dir.path() + "/loose/b.txt"), QByteArray("b"));
        // A single folder isn't put in another.
        QCOMPARE(read(dir.path() + "/tidy/c.txt"), QByteArray("c"));
        QVERIFY(!QFileInfo::exists(dir.path() + "/tidy/tidy"));
        QCOMPARE(toSet(op.created()),
                 QSet<QString>({dir.path() + "/loose", dir.path() + "/tidy"}));

        // A taken folder name is merged into, like copying, or gets a new
        // name when the user is asked and says so.
        FileOperation again(FileOperation::Kind::Extract, {dir.path() + "/loose.tar.gz"}, dir.path());
        again.setExtractToOwnFolders(true);
        again.setAskBeforeMerging(true);
        again.setResolver([](const FileOperation::Conflict &c) {
            FileOperation::Resolution r;
            r.action = c.sourceIsDir ? WhenExists::RenameNew : WhenExists::Skip;
            return r;
        });
        again.run();
        QCOMPARE(read(dir.path() + "/loose (2)/a.txt"), QByteArray("a"));
    }

    void archivesExtractLinksSafely()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        QTemporaryDir elsewhere;
        // A link pointing out, then a file written "through" it: the file
        // must land beside the link, never where it points.
        QVERIFY(makeArchive(dir.path() + "/links.tar", "pax",
                            {{"data.txt", "shared"}, {"same.txt", "hardlink:data.txt"},
                             {"out", "symlink:" + elsewhere.path().toUtf8()}, {"rel", "symlink:data.txt"}}));
        const QString out = dir.path() + "/out";
        FileOperation op(FileOperation::Kind::Extract, {dir.path() + "/links.tar"}, out);
        op.run();
        QVERIFY2(op.errors().isEmpty(), qPrintable(op.errors().join('\n')));
        QCOMPARE(read(out + "/same.txt"), QByteArray("shared"));
        QCOMPARE(QFileInfo(out + "/rel").symLinkTarget(), out + "/data.txt");
        QVERIFY(QFileInfo(out + "/out").isSymLink());

        QVERIFY(makeArchive(dir.path() + "/sneaky.tar", "pax",
                            {{"door", "symlink:" + elsewhere.path().toUtf8()}, {"door/planted.txt", "gotcha"}}));
        FileOperation sneaky(FileOperation::Kind::Extract, {dir.path() + "/sneaky.tar"}, dir.path() + "/s");
        sneaky.setWhenExists(WhenExists::Replace);
        sneaky.run();
        QVERIFY(!QFileInfo::exists(elsewhere.path() + "/planted.txt"));
    }

    void archivesHandFilesOver()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        QTemporaryDir cache;
        const QByteArray before = qgetenv("XDG_CACHE_HOME");
        qputenv("XDG_CACHE_HOME", cache.path().toUtf8());
        const QString zip = dir.path() + "/photos.zip";
        QVERIFY(makeArchive(zip, "zip", {{"2024/a.txt", "aaa"}, {"big.bin", QByteArray(4096, 'x')}}));

        QString error;
        const QStringList got = FileOperation::extractForHandOff({zip + "/2024"}, 1 << 20, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(got.size(), 1);
        QVERIFY(got.first().startsWith(cache.path() + "/cargohatch/from-archives/"));
        QCOMPARE(read(got.first() + "/a.txt"), QByteArray("aaa"));
        QCOMPARE(QFile::permissions(QFileInfo(got.first()).path()) & (QFile::ReadOther | QFile::ReadGroup),
                 QFile::Permissions());
        // Too much at once is refused.
        QVERIFY(FileOperation::extractForHandOff({zip + "/big.bin"}, 1000, &error).isEmpty());
        QVERIFY(error.contains("more than"));

        // Old ones are tidied away; today's stay.
        const QString old = Archives::privateFolder();
        QVERIFY(!old.isEmpty());
        QCOMPARE(QProcess::execute("touch", {"-d", "3 days ago", old}), 0);
        Archives::tidyPrivateFolders();
        QVERIFY(!QFileInfo::exists(old));
        QVERIFY(QFileInfo::exists(got.first()));

        if (before.isNull())
            qunsetenv("XDG_CACHE_HOME");
        else
            qputenv("XDG_CACHE_HOME", before);
    }

    void windowsTakeFilesOutOfArchives()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        QTemporaryDir cache;
        const QByteArray before = qgetenv("XDG_CACHE_HOME");
        qputenv("XDG_CACHE_HOME", cache.path().toUtf8());
        QVERIFY(makeArchive(dir.path() + "/photos.zip", "zip",
                            {{"readme.txt", "inside"}, {"2024/a.txt", "a"}, {"2024/b.txt", "b"}}));
        QVERIFY(makeArchive(dir.path() + "/more.tar.xz", "pax", {{"c.txt", "c"}, {"d.txt", "d"}}, "xz"));
        QDir().mkpath(dir.path() + "/right");
        const QString root = canonical(dir.path());
        QStringList opened;
        FolderTab::setOpener([&](const QString &path) {
            opened << path;
            return true;
        });
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 3);

        // Extract Here and To a New Folder, on several archives at once.
        tab->selectNames({"photos.zip", "more.tar.xz", "right"});
        QTRY_COMPARE(tab->selectedPaths().size(), 3);
        OperationRunner *runner = w.extractSelection(MainWindow::ExtractTo::NewFolder);
        QVERIFY(runner);
        runner->setQuiet(true);
        QSignalSpy done(runner, &OperationRunner::finished);
        QVERIFY(done.wait(5000));
        QCOMPARE(read(root + "/photos/2024/a.txt"), QByteArray("a"));
        QCOMPARE(read(root + "/more/c.txt"), QByteArray("c"));
        QTRY_COMPARE(toSet(tab->selectedPaths()),
                     QSet<QString>({root + "/photos", root + "/more"}));
        tab->selectNames({"more.tar.xz"});
        QTRY_COMPARE(tab->selectedPaths().size(), 1);
        runner = w.extractSelection(MainWindow::ExtractTo::Here);
        QVERIFY(runner);
        runner->setQuiet(true);
        QSignalSpy here(runner, &OperationRunner::finished);
        QVERIFY(here.wait(5000));
        QCOMPARE(read(root + "/d.txt"), QByteArray("d"));
        tab->selectNames({"readme.txt"});
        QVERIFY(!w.extractSelection(MainWindow::ExtractTo::Here));
        QVERIFY(tab->statusText().contains("Select the archives"));

        // Copying out of a browsed archive extracts.
        QVERIFY(tab->openPath(root + "/photos.zip/2024"));
        QTRY_COMPARE(tab->itemCount(), 2);
        tab->selectNames({"b.txt"});
        QTRY_COMPARE(tab->selectedPaths().size(), 1);
        runner = w.copySelection(false, root + "/right");
        QVERIFY(runner);
        runner->setQuiet(true);
        QSignalSpy copied(runner, &OperationRunner::finished);
        QVERIFY(copied.wait(5000));
        QCOMPARE(read(root + "/right/b.txt"), QByteArray("b"));

        // Copied to the clipboard, they're taken out to a private folder.
        tab->selectNames({"a.txt"});
        QTRY_COMPARE(tab->selectedPaths().size(), 1);
        w.copyToClipboard(false);
        const FileClipboard::Files files = FileClipboard::instance()->files();
        QCOMPARE(files.paths.size(), 1);
        QVERIFY(files.paths.first().startsWith(cache.path()));
        QCOMPARE(read(files.paths.first()), QByteArray("a"));
        QVERIFY(!files.cut);

        // Opening one takes it out and opens that; from a zip it can be
        // saved, and goes back in (ARC-15).
        tab->openName("a.txt");
        QTRY_COMPARE(opened.size(), 1);
        QVERIFY(opened.first().startsWith(cache.path() + "/cargohatch/from-archives/"));
        QCOMPARE(QFileInfo(opened.first()).fileName(), QString("a.txt"));
        QCOMPARE(read(opened.first()), QByteArray("a"));
        QVERIFY(QFileInfo(opened.first()).isWritable());
        // Several at once too.
        opened.clear();
        tab->selectNames({"a.txt", "b.txt"});
        QTRY_COMPARE(tab->selectedPaths().size(), 2);
        w.openSelection(tab);
        QTRY_COMPARE(opened.size(), 2);

        // Extract Here inside an archive puts the chosen items beside it.
        runner = w.extractSelection(MainWindow::ExtractTo::Here);
        QVERIFY(runner);
        runner->setQuiet(true);
        QSignalSpy beside(runner, &OperationRunner::finished);
        QVERIFY(beside.wait(5000));
        QCOMPARE(read(root + "/a.txt"), QByteArray("a"));

        FolderTab::setOpener({});
        FileClipboard::instance()->setFiles({}, false);
        if (before.isNull())
            qunsetenv("XDG_CACHE_HOME");
        else
            qputenv("XDG_CACHE_HOME", before);
    }

    // The names in an archive, folders ending in /, sorted.
    static QStringList namesIn(const QString &archive)
    {
        QStringList names;
        Archives::Reader reader(archive);
        while (reader.next())
            names << reader.inner() + (reader.isDir() ? "/" : "");
        names.sort();
        return names;
    }

    static QStringList makeArchives(const QStringList &items, const QString &folder, const ArchiveOptions &options,
                                    QStringList *errors = nullptr)
    {
        FileOperation op(FileOperation::Kind::Archive, items, folder);
        op.setArchiveOptions(options);
        op.setWhenExists(WhenExists::RenameNew);
        op.run();
        if (errors)
            *errors = op.errors();
        return op.created();
    }

    void archivesCreateEveryFormat()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        const QString project = dir.path() + "/project";
        QDir().mkpath(project + "/docs/empty");
        write(project + "/readme.txt", "hello");
        write(project + "/docs/notes.md", QByteArray(1500000, 'n'));
        write(project + "/run.sh", "#!/bin/sh");
        QFile::setPermissions(project + "/run.sh", QFile::permissions(project + "/run.sh") | QFile::ExeOwner);
        QVERIFY(QFile::link("readme.txt", project + "/link.txt"));
        setModified(project + "/readme.txt", QDateTime::fromSecsSinceEpoch(1700000000));

        for (int i = 0; i < int(Archives::Format::Count); ++i) {
            const auto format = Archives::Format(i);
            const QString archive = dir.path() + "/made" + Archives::extensionOf(format);
            ArchiveOptions options;
            options.format = format;
            options.name = "made";
            options.level = i % 2 ? 9 : 1;
            FileOperation op(FileOperation::Kind::Archive, {project}, dir.path());
            op.setArchiveOptions(options);
            QSignalSpy progress(&op, &FileOperation::progress);
            op.run();
            QVERIFY2(op.errors().isEmpty(), qPrintable(op.errors().join('\n')));
            QCOMPARE(op.created(), QStringList{archive});
            QVERIFY2(Archives::isArchive(archive), qPrintable(archive));
            QCOMPARE(progress.last().at(0).toLongLong(), qint64(5 + 1500000 + 9));
            QCOMPARE(progress.last().at(1).toLongLong(), qint64(5 + 1500000 + 9));
            // Compressed, where the type compresses.
            if (Archives::compresses(format))
                QVERIFY(QFileInfo(archive).size() < 100000);

            // And back out again, as it went in.
            const QString out = dir.path() + "/out" + QString::number(i);
            FileOperation extract(FileOperation::Kind::Extract, {archive}, out);
            extract.run();
            QVERIFY2(extract.errors().isEmpty(), qPrintable(extract.errors().join('\n')));
            QCOMPARE(read(out + "/project/readme.txt"), QByteArray("hello"));
            QCOMPARE(read(out + "/project/docs/notes.md"), QByteArray(1500000, 'n'));
            QVERIFY(QFileInfo(out + "/project/docs/empty").isDir());
            QVERIFY(QFileInfo(out + "/project/run.sh").isExecutable());
            QVERIFY(!QFileInfo(out + "/project/readme.txt").isExecutable());
            QCOMPARE(QFileInfo(out + "/project/readme.txt").lastModified().toSecsSinceEpoch(), 1700000000);
            QVERIFY2(QFileInfo(out + "/project/link.txt").isSymLink(), qPrintable(archive));
            QCOMPARE(read(out + "/project/link.txt"), QByteArray("hello"));
        }
        // Nothing is left behind from writing them.
        QDir all(dir.path());
        QCOMPARE(all.entryList({"made*"}, QDir::Files | QDir::Hidden).size(), int(Archives::Format::Count));
        QCOMPARE(all.entryList(QDir::Files | QDir::Hidden).size(), int(Archives::Format::Count));
    }

    void archivesCreateWithChoices()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        const QString a = dir.path() + "/album";
        QDir().mkpath(a + "/inner");
        write(a + "/inner/f.txt", "f");
        write(a + "/g.txt", "g");
        write(dir.path() + "/notes.txt", "n");
        write(dir.path() + "/.hidden", "h");
        setModified(a + "/inner/f.txt", QDateTime::fromSecsSinceEpoch(1600000000));
        setModified(a + "/g.txt", QDateTime::fromSecsSinceEpoch(1650000000));
        const QString out = dir.path() + "/out";
        QDir().mkpath(out);
        QStringList errors;

        // The names it suggests.
        QCOMPARE(FileOperation::archiveNameFor({dir.path() + "/notes.txt"}), QString("notes"));
        QCOMPARE(FileOperation::archiveNameFor({dir.path() + "/.hidden"}), QString(".hidden"));
        QCOMPARE(FileOperation::archiveNameFor({a}), QString("album"));
        QCOMPARE(FileOperation::archiveNameFor({a, dir.path() + "/notes.txt"}), QFileInfo(dir.path()).fileName());

        // One for each item, named after it.
        ArchiveOptions each;
        each.eachItem = true;
        QCOMPARE(toSet(makeArchives({a, dir.path() + "/notes.txt", dir.path() + "/.hidden"}, out, each, &errors)),
                 QSet<QString>({out + "/album.zip", out + "/notes.zip", out + "/.hidden.zip"}));
        QVERIFY(errors.isEmpty());
        QCOMPARE(namesIn(out + "/album.zip"), QStringList({"album/", "album/g.txt", "album/inner/", "album/inner/f.txt"}));
        QCOMPARE(namesIn(out + "/notes.zip"), QStringList({"notes.txt"}));

        // A single folder left out.
        ArchiveOptions flat;
        flat.name = "flat";
        flat.format = Archives::Format::TarGz;
        flat.withoutSingleFolder = true;
        QCOMPARE(makeArchives({a}, out, flat), QStringList{out + "/flat.tar.gz"});
        QCOMPARE(namesIn(out + "/flat.tar.gz"), QStringList({"g.txt", "inner/", "inner/f.txt"}));
        // Not when there's more than one item.
        flat.name = "two";
        makeArchives({a, dir.path() + "/notes.txt"}, out, flat);
        QVERIFY(namesIn(out + "/two.tar.gz").contains("album/g.txt"));

        // Full paths, from /.
        ArchiveOptions full;
        full.name = "full";
        full.format = Archives::Format::SevenZip;
        full.fullPaths = true;
        makeArchives({a + "/g.txt"}, out, full);
        QCOMPARE(namesIn(out + "/full.7z"), QStringList{QDir::cleanPath(a).mid(1) + "/g.txt"});

        // Dated as the newest file in it.
        ArchiveOptions dated;
        dated.name = "dated";
        dated.dateAsNewest = true;
        makeArchives({a}, out, dated);
        QCOMPARE(QFileInfo(out + "/dated.zip").lastModified().toSecsSinceEpoch(), 1650000000);

        // A name that's taken: the policy decides, or the user is asked.
        makeArchives({a}, out, dated);
        QVERIFY(QFileInfo::exists(out + "/dated (2).zip"));
        FileOperation ask(FileOperation::Kind::Archive, {dir.path() + "/notes.txt"}, out);
        dated.dateAsNewest = false;
        ask.setArchiveOptions(dated);
        QList<FileOperation::Conflict> asked;
        ask.setResolver([&](const FileOperation::Conflict &c) {
            asked << c;
            FileOperation::Resolution r;
            r.action = WhenExists::Replace;
            return r;
        });
        ask.run();
        QVERIFY(ask.errors().isEmpty());
        QCOMPARE(asked.size(), 1);
        QCOMPARE(asked.first().target, out + "/dated.zip");
        QCOMPARE(namesIn(out + "/dated.zip"), QStringList{"notes.txt"});
        // Resuming makes no sense for an archive: a free name instead.
        FileOperation resume(FileOperation::Kind::Archive, {dir.path() + "/notes.txt"}, out);
        resume.setArchiveOptions(dated);
        resume.setWhenExists(WhenExists::Resume);
        resume.run();
        QVERIFY(resume.errors().isEmpty());
        QCOMPARE(resume.created(), QStringList{out + "/dated (3).zip"});

        // An archive of an archive with its name doesn't write over it.
        ArchiveOptions again;
        again.eachItem = true;
        QCOMPARE(makeArchives({out + "/notes.zip"}, out, again), QStringList{out + "/notes (2).zip"});

        // Never inside a folder that goes into it.
        QVERIFY(makeArchives({dir.path()}, out, dated, &errors).isEmpty());
        QCOMPARE(errors.size(), 1);

        // Cancelled, nothing is left.
        FileOperation stop(FileOperation::Kind::Archive, {a}, out);
        ArchiveOptions stopped;
        stopped.name = "stopped";
        stop.setArchiveOptions(stopped);
        connect(&stop, &FileOperation::fileStarted, &stop, [&] { stop.cancel(); }, Qt::DirectConnection);
        stop.run();
        QVERIFY(stop.created().isEmpty());
        QCOMPARE(QDir(out).entryList({"stopped*"}, QDir::Files | QDir::Hidden), QStringList());
    }

    void archivesCreateWithPassword()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        write(dir.path() + "/secret.txt", "the plans");
        ArchiveOptions options;
        options.name = "locked";
        options.password = "s3cret";
        QStringList errors;
        QCOMPARE(makeArchives({dir.path() + "/secret.txt"}, dir.path(), options, &errors),
                 QStringList{dir.path() + "/locked.zip"});
        QVERIFY2(errors.isEmpty(), qPrintable(errors.join('\n')));
        const QString zip = dir.path() + "/locked.zip";
        QVERIFY(!read(zip).contains("the plans"));
        QVERIFY(Archives::needsPassword(zip));
        QString error;
        QVERIFY(!Archives::checkPassword(zip, "wrong", &error));
        QVERIFY(Archives::checkPassword(zip, "s3cret", &error));
        Archives::setPassword(zip, "s3cret");
        Archives::hold(zip);
        QCOMPARE(Archives::read(zip, "secret.txt", 100, &error), QByteArray("the plans"));
        Archives::release(zip);
        // 7-Zip reads it too, where it's installed.
        if (!Archives::sevenZip().isEmpty()) {
            QProcess sevenZip;
            sevenZip.start(Archives::sevenZip(), {"t", "-ps3cret", zip});
            QVERIFY(sevenZip.waitForFinished(10000));
            QCOMPARE(sevenZip.exitCode(), 0);
        }
    }

    // Runs 7-Zip with `password` on its input; its exit code.
    static int sevenZipRun(const QStringList &arguments, const QString &password = {})
    {
        QProcess p;
        p.start(Archives::sevenZip(), arguments);
        if (!p.waitForStarted())
            return -1;
        p.write(password.toUtf8() + "\n");
        p.closeWriteChannel();
        p.waitForFinished(30000);
        return p.exitCode();
    }

    void archivesCreateInParts()
    {
        if (Archives::sevenZip().isEmpty())
            QSKIP("7-Zip isn't installed");
        Archives::clearCache();
        QTemporaryDir dir;
        const QString src = dir.path() + "/stuff";
        QDir().mkpath(src + "/sub");
        QByteArray noise(300000, 0);
        for (int i = 0; i < noise.size(); ++i)
            noise[i] = char((i * 7919 + i / 13) % 251);
        write(src + "/sub/noise.bin", noise);
        write(src + "/a.txt", "hello");
        write(src + "/.hidden", "h");
        QVERIFY(QFile::link("a.txt", src + "/link.txt"));
        setModified(src + "/a.txt", QDateTime::fromSecsSinceEpoch(1600000000));
        setModified(src + "/sub/noise.bin", QDateTime::fromSecsSinceEpoch(1650000000));
        setModified(src + "/.hidden", QDateTime::fromSecsSinceEpoch(1500000000));
        // The link's own date, not its file's: links count too.
        QCOMPARE(QProcess::execute("touch", {"-h", "-d", "@1500000000", src + "/link.txt"}), 0);
        const QString out = dir.path() + "/out";
        QDir().mkpath(out);
        QStringList errors;
        auto partsIn = [&](const QString &name) {
            return QDir(out).entryList({name + ".0*"}, QDir::Files, QDir::Name);
        };

        // A 7z in parts, with a password that hides the names too.
        ArchiveOptions locked;
        locked.name = "locked";
        locked.format = Archives::Format::SevenZip;
        locked.level = 0;
        locked.password = "s3cret";
        locked.hideNames = true;
        locked.splitBytes = 100 * 1024;
        locked.dateAsNewest = true;
        const QStringList made = makeArchives({src}, out, locked, &errors);
        QVERIFY2(errors.isEmpty(), qPrintable(errors.join('\n')));
        QCOMPARE(made.size(), 3);
        QCOMPARE(partsIn("locked.7z"), QStringList({"locked.7z.001", "locked.7z.002", "locked.7z.003"}));
        QCOMPARE(QFileInfo(out + "/locked.7z.001").lastModified().toSecsSinceEpoch(), 1650000000);
        QVERIFY(QFileInfo(out + "/locked.7z.001").size() <= 100 * 1024);
        QCOMPARE(sevenZipRun({"t", out + "/locked.7z.001"}, "s3cret"), 0);
        QVERIFY(sevenZipRun({"l", out + "/locked.7z.001"}, "wrong") != 0);
        const QString back = dir.path() + "/back";
        QCOMPARE(sevenZipRun({"x", "-snl", "-o" + back, out + "/locked.7z.001"}, "s3cret"), 0);
        QCOMPARE(read(back + "/stuff/sub/noise.bin"), noise);
        QCOMPARE(read(back + "/stuff/.hidden"), QByteArray("h"));
        QVERIFY(QFileInfo(back + "/stuff/link.txt").isSymLink());
        // Nothing left over from the making.
        QCOMPARE(QDir(out).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).size(), 3);

        // Made again with bigger parts, the old set is replaced whole.
        locked.splitBytes = 200 * 1024;
        FileOperation again(FileOperation::Kind::Archive, {src}, out);
        again.setArchiveOptions(locked);
        again.setWhenExists(WhenExists::Replace);
        again.run();
        QVERIFY2(again.errors().isEmpty(), qPrintable(again.errors().join('\n')));
        QCOMPARE(partsIn("locked.7z"), QStringList({"locked.7z.001", "locked.7z.002"}));
        // Or kept, with the new set under a free name.
        makeArchives({src}, out, locked);
        QCOMPARE(partsIn("locked (2).7z").size(), 2);

        // A zip in parts, a single folder's contents at the top.
        ArchiveOptions zip;
        zip.name = "plain";
        zip.level = 0;
        zip.splitBytes = 128 * 1024;
        zip.withoutSingleFolder = true;
        QCOMPARE(makeArchives({src}, out, zip, &errors).size(), 3);
        QVERIFY(errors.isEmpty());
        const QString zipBack = dir.path() + "/zipback";
        QCOMPARE(sevenZipRun({"x", "-o" + zipBack, out + "/plain.zip.001"}), 0);
        QCOMPARE(read(zipBack + "/sub/noise.bin"), noise);
        QCOMPARE(read(zipBack + "/a.txt"), QByteArray("hello"));

        // A 7z with a password, names shown: browsing lists it and asks.
        ArchiveOptions shown;
        shown.name = "shown";
        shown.format = Archives::Format::SevenZip;
        shown.password = "pw";
        QCOMPARE(makeArchives({src + "/a.txt"}, out, shown, &errors), QStringList{out + "/shown.7z"});
        QVERIFY(errors.isEmpty());
        QCOMPARE(Archives::list(out + "/shown.7z", {}).entries.size(), 1);
        QVERIFY(Archives::needsPassword(out + "/shown.7z"));
        QString error;
        QVERIFY(Archives::checkPassword(out + "/shown.7z", "pw", &error));

        // Cancelled: no parts, nothing hidden left behind.
        FileOperation stop(FileOperation::Kind::Archive, {src}, out);
        ArchiveOptions stopped = zip;
        stopped.name = "stopped";
        stop.setArchiveOptions(stopped);
        stop.cancel();
        stop.run();
        QVERIFY(stop.created().isEmpty());
        QCOMPARE(QDir(out).entryList({"stopped*", ".cargohatch-*"}, QDir::AllEntries | QDir::Hidden), QStringList());
    }

    void archiveDialogOffersParts()
    {
        QCOMPARE(ArchiveDialog::parseSize("100 MB"), qint64(100) << 20);
        QCOMPARE(ArchiveDialog::parseSize("650 MB (CD)"), qint64(650) << 20);
        QCOMPARE(ArchiveDialog::parseSize("1.5g"), qint64(3) << 29);
        QCOMPARE(ArchiveDialog::parseSize("700"), qint64(700) << 20);
        QCOMPARE(ArchiveDialog::parseSize("512 KB"), qint64(512) << 10);
        QCOMPARE(ArchiveDialog::parseSize("1 KB"), qint64(0));
        QCOMPARE(ArchiveDialog::parseSize("lots"), qint64(0));
        QCOMPARE(ArchiveDialog::sizeText(qint64(4095) << 20), QString("4095 MB"));
        QCOMPARE(ArchiveDialog::sizeText(qint64(1) << 30), QString("1 GB"));

        QTemporaryDir dir;
        write(dir.path() + "/notes.txt", "n");
        write(dir.path() + "/notes.7z.001", "taken");
        ArchiveOptions last;
        last.format = Archives::Format::SevenZip;
        ArchiveDialog dialog({dir.path() + "/notes.txt"}, dir.path(), last);
        // Without 7-Zip: no password for a 7z, and no parts.
        dialog.setSevenZipAvailable(false);
        QVERIFY(!dialog.passwordField()->isEnabled());
        QVERIFY(dialog.passwordNote()->text().contains("7zip package"));
        QVERIFY(!dialog.splitBox()->isEnabled());
        QVERIFY(dialog.splitBox()->toolTip().contains("7-Zip"));
        // With it.
        dialog.setSevenZipAvailable(true);
        QVERIFY(dialog.passwordField()->isEnabled());
        QVERIFY(!dialog.hideNamesBox()->isEnabled());
        dialog.passwordField()->setText("pw");
        dialog.verifyField()->setText("pw");
        QVERIFY(dialog.hideNamesBox()->isEnabled());
        dialog.hideNamesBox()->setChecked(true);
        QVERIFY(dialog.splitBox()->isEnabled());
        QVERIFY(!dialog.splitSizeBox()->isEnabled());
        dialog.splitBox()->setChecked(true);
        QVERIFY(dialog.splitSizeBox()->isEnabled());
        // The first part's name is taken, so another is offered.
        QCOMPARE(dialog.nameField()->text(), QString("notes (2)"));
        dialog.splitSizeBox()->setCurrentText("tiny");
        QVERIFY(!dialog.createButton()->isEnabled());
        dialog.splitSizeBox()->setCurrentText("650 MB (CD)");
        QVERIFY(dialog.createButton()->isEnabled());
        ArchiveOptions chosen = dialog.options();
        QCOMPARE(chosen.splitBytes, qint64(650) << 20);
        QVERIFY(chosen.hideNames);
        QCOMPARE(chosen.password, QString("pw"));
        // Tar can't be split or protected.
        dialog.formatBox()->setCurrentIndex(int(Archives::Format::TarGz));
        QVERIFY(!dialog.splitBox()->isEnabled());
        QVERIFY(!dialog.passwordField()->isEnabled());
        QCOMPARE(dialog.options().splitBytes, qint64(0));
        QVERIFY(dialog.options().password.isEmpty());

        QSettings settings(dir.path() + "/settings.ini", QSettings::IniFormat);
        ArchiveDialog::save(settings, chosen);
        QCOMPARE(ArchiveDialog::load(settings).splitBytes, qint64(650) << 20);
        QVERIFY(ArchiveDialog::load(settings).hideNames);
    }

    void archiveDialogChecksItsChoices()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/album");
        write(dir.path() + "/notes.txt", "n");
        write(dir.path() + "/album.zip", "taken");
        ArchiveOptions last;
        last.format = Archives::Format::TarXz;
        last.level = 9;
        last.dateAsNewest = true;
        ArchiveDialog dialog({dir.path() + "/album"}, dir.path(), last);
        // The last choices come back; the name is free.
        QCOMPARE(dialog.formatBox()->currentIndex(), int(Archives::Format::TarXz));
        QCOMPARE(dialog.nameField()->text(), QString("album"));
        QVERIFY(dialog.dateBox()->isChecked());
        QVERIFY(!dialog.passwordField()->isEnabled());
        QVERIFY(!dialog.eachItemBox()->isEnabled());
        QVERIFY(dialog.withoutFolderBox()->isEnabled());
        QVERIFY(dialog.createButton()->isEnabled());
        // A zip by that name is there already, so another name is offered.
        dialog.formatBox()->setCurrentIndex(int(Archives::Format::Zip));
        QCOMPARE(dialog.nameField()->text(), QString("album (2)"));
        QVERIFY(dialog.passwordField()->isEnabled());
        dialog.passwordField()->setText("one");
        dialog.verifyField()->setText("two");
        QVERIFY(!dialog.createButton()->isEnabled());
        QVERIFY(dialog.problemLabel()->text().contains("don't match"));
        dialog.verifyField()->setText("one");
        QVERIFY(dialog.createButton()->isEnabled());
        // A taken name typed in is allowed, with a warning.
        dialog.nameField()->setText("album");
        emit dialog.nameField()->textEdited("album");
        QVERIFY(dialog.createButton()->isEnabled());
        QVERIFY(dialog.problemLabel()->text().contains("already exists"));
        dialog.nameField()->setText("a/b");
        emit dialog.nameField()->textEdited("a/b");
        QVERIFY(!dialog.createButton()->isEnabled());
        dialog.nameField()->setText("mine");
        emit dialog.nameField()->textEdited("mine");
        dialog.fullPathsBox()->setChecked(true);
        QVERIFY(!dialog.withoutFolderBox()->isEnabled());
        const ArchiveOptions chosen = dialog.options();
        QCOMPARE(chosen.name, QString("mine"));
        QCOMPARE(chosen.format, Archives::Format::Zip);
        QCOMPARE(chosen.level, 9);
        QCOMPARE(chosen.password, QString("one"));
        QVERIFY(chosen.fullPaths);
        QVERIFY(!chosen.withoutSingleFolder);
        // No name for each item on its own.
        ArchiveDialog several({dir.path() + "/album", dir.path() + "/notes.txt"}, dir.path(), {});
        QCOMPARE(several.nameField()->text(), QFileInfo(dir.path()).fileName());
        several.eachItemBox()->setChecked(true);
        QVERIFY(!several.nameField()->isEnabled());
        QVERIFY(several.options().eachItem);
        QVERIFY(several.options().name.isEmpty());

        // What's kept for next time.
        QSettings settings(dir.path() + "/settings.ini", QSettings::IniFormat);
        ArchiveDialog::save(settings, chosen);
        const ArchiveOptions loaded = ArchiveDialog::load(settings);
        QCOMPARE(loaded.format, Archives::Format::Zip);
        QCOMPARE(loaded.level, 9);
        QVERIFY(loaded.fullPaths);
        QVERIFY(loaded.password.isEmpty());
        QVERIFY(loaded.name.isEmpty());
    }

    void windowsCreateArchives()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/album");
        write(dir.path() + "/album/a.txt", "a");
        write(dir.path() + "/notes.txt", "n");
        const QString root = canonical(dir.path());
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 2);
        tab->selectNames({"album", "notes.txt"});
        QTRY_COMPARE(tab->selectedPaths().size(), 2);
        ArchiveOptions options;
        options.name = "both";
        options.format = Archives::Format::TarZst;
        OperationRunner *runner = w.createArchive(&options);
        QVERIFY(runner);
        runner->setQuiet(true);
        QSignalSpy done(runner, &OperationRunner::finished);
        QVERIFY(done.wait(5000));
        QCOMPARE(namesIn(root + "/both.tar.zst"), QStringList({"album/", "album/a.txt", "notes.txt"}));
        // The new archive is picked out.
        QTRY_COMPARE(tab->selectedPaths(), QStringList{root + "/both.tar.zst"});

        // Not from inside an archive, or with nothing chosen.
        QVERIFY(tab->openPath(root + "/both.tar.zst"));
        QTRY_COMPARE(tab->itemCount(), 2);
        tab->selectNames({"notes.txt"});
        QTRY_COMPARE(tab->selectedPaths().size(), 1);
        QVERIFY(!w.createArchive(&options));
        QVERIFY(tab->statusText().contains("inside an archive"));
        QVERIFY(tab->openPath(root));
        QTRY_COMPARE(tab->itemCount(), 3);
        tab->selectNames({});
        QVERIFY(!w.createArchive(&options));
    }

    static QAction *menuEntry(QMenu *menu, const QString &text)
    {
        for (QAction *a : menu->actions()) {
            if (a->text() == text)
                return a;
            if (a->menu())
                if (QAction *inside = menuEntry(a->menu(), text))
                    return inside;
        }
        return nullptr;
    }

    void windowsArchiveMenu()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        QTemporaryDir cache;
        const QByteArray before = qgetenv("XDG_CACHE_HOME");
        qputenv("XDG_CACHE_HOME", cache.path().toUtf8());
        QVERIFY(makeArchive(dir.path() + "/photos.zip", "zip", {{"a.txt", "a"}, {"2024/b.txt", "b"}}));
        write(dir.path() + "/notes.txt", "n");
        write(dir.path() + "/notes.zip", "taken");
        const QString root = canonical(dir.path());
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 3);

        // Add to a free name, with no window to fill in.
        tab->selectNames({"notes.txt"});
        QTRY_COMPARE(tab->selectedPaths().size(), 1);
        QMenu *menu = w.contextMenu(true);
        QVERIFY(menuEntry(menu, "Create Archive…"));
        QVERIFY(menuEntry(menu, "Archive and Email"));
        QVERIFY(!menuEntry(menu, "Extract Here"));
        QAction *add = menuEntry(menu, "Add to \"notes (2).zip\"");
        QVERIFY(add);
        add->trigger();
        delete menu;
        QTRY_VERIFY(QFileInfo::exists(root + "/notes (2).zip"));
        QTRY_COMPARE(namesIn(root + "/notes (2).zip"), QStringList{"notes.txt"});

        // An archive also gets the ways out.
        tab->selectNames({"photos.zip"});
        QTRY_COMPARE(tab->selectedPaths(), QStringList{root + "/photos.zip"});
        menu = w.contextMenu(true);
        QVERIFY(menuEntry(menu, "Extract Here"));
        QVERIFY(menuEntry(menu, "Extract To…"));
        QVERIFY(!menuEntry(menu, "Extract to Other Side"));
        QAction *own = menuEntry(menu, "Extract to \"photos/\"");
        QVERIFY(own);
        own->trigger();
        delete menu;
        QTRY_COMPARE(read(root + "/photos/2024/b.txt"), QByteArray("b"));

        // Extract To… a folder that isn't there yet.
        tab->selectNames({"photos.zip"});
        QTRY_COMPARE(tab->selectedPaths().size(), 1);
        OperationRunner *runner = w.extractSelection(MainWindow::ExtractTo::Chosen, root + "/chosen/deep");
        QVERIFY(runner);
        runner->setQuiet(true);
        QSignalSpy extracted(runner, &OperationRunner::finished);
        QVERIFY(extracted.wait(5000));
        QCOMPARE(read(root + "/chosen/deep/a.txt"), QByteArray("a"));
        QVERIFY(!w.extractSelection(MainWindow::ExtractTo::Chosen, root + "/photos.zip/inside"));

        // Archive and Email: a zip in a private folder, handed to the mailer.
        QStringList mailed;
        MainWindow::setMailer([&](const QStringList &files, QString *) {
            mailed = files;
            return true;
        });
        // photos.zip, notes.txt, notes.zip, notes (2).zip, photos, chosen.
        QTRY_COMPARE(tab->itemCount(), 6);
        tab->selectNames({"notes.txt", "photos"});
        QTRY_COMPARE(tab->selectedPaths().size(), 2);
        runner = w.archiveAndEmail();
        QVERIFY(runner);
        runner->setQuiet(true);
        QSignalSpy emailed(runner, &OperationRunner::finished);
        QVERIFY(emailed.wait(5000));
        QTRY_COMPARE(mailed.size(), 1);
        QVERIFY(mailed.first().startsWith(Archives::privateFolderBase()));
        QCOMPARE(QFileInfo(mailed.first()).fileName(), QFileInfo(root).fileName() + ".zip");
        QVERIFY(namesIn(mailed.first()).contains("photos/2024/b.txt"));
        // A mailer that fails says why.
        MainWindow::setMailer([](const QStringList &, QString *error) {
            *error = "No email program.";
            return false;
        });
        tab->selectNames({"notes.txt"});
        QTRY_COMPARE(tab->selectedPaths().size(), 1);
        runner = w.archiveAndEmail();
        runner->setQuiet(true);
        QSignalSpy failed(runner, &OperationRunner::finished);
        QVERIFY(failed.wait(5000));
        QTRY_VERIFY(tab->statusText().contains("No email program."));
        MainWindow::setMailer({});

        // Inside an archive: only the ways out, for the chosen items.
        QVERIFY(tab->openPath(root + "/photos.zip"));
        QTRY_COMPARE(tab->itemCount(), 2);
        tab->selectNames({"a.txt"});
        QTRY_COMPARE(tab->selectedPaths().size(), 1);
        menu = w.contextMenu(true);
        QVERIFY(menuEntry(menu, "Extract Here"));
        QVERIFY(menuEntry(menu, "Extract To…"));
        QVERIFY(!menuEntry(menu, "Archive and Email"));
        QVERIFY(!menuEntry(menu, "Create Archive…"));
        delete menu;
        QVERIFY(!w.archiveAndEmail());
        qputenv("XDG_CACHE_HOME", before);
    }

    // Contents of a file in an archive, read through extraction.
    static QByteArray inside(const QString &archive, const QString &inner)
    {
        QString error;
        return Archives::read(archive, inner, 1 << 20, &error);
    }

    static QStringList runInto(FileOperation::Kind kind, const QStringList &sources, const QString &destination,
                               WhenExists policy = WhenExists::Skip)
    {
        FileOperation op(kind, sources, destination);
        op.setWhenExists(policy);
        op.run();
        return op.errors();
    }

    void archivesChangeInPlace()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        const QString zip = dir.path() + "/box.zip";
        QVERIFY(makeArchive(zip, "zip",
                            {{"readme.txt", "old readme"}, {"docs/", {}}, {"docs/a.txt", "aaa"}, {"docs/b.txt", "bbb"},
                             {"run.sh", "#!/bin/sh"}, {"deep/x/y.txt", "implied folders"}}));
        write(dir.path() + "/new.txt", "new");
        QDir().mkpath(dir.path() + "/extra/sub");
        write(dir.path() + "/extra/sub/x.txt", "x");
        write(dir.path() + "/readme.txt", "new readme");
        QStringList errors;

        // Copied into a folder inside it.
        errors = runInto(FileOperation::Kind::Copy, {dir.path() + "/new.txt", dir.path() + "/extra"}, zip + "/docs");
        QVERIFY2(errors.isEmpty(), qPrintable(errors.join('\n')));
        QCOMPARE(namesIn(zip), QStringList({"deep/x/y.txt", "docs/", "docs/a.txt", "docs/b.txt", "docs/extra/",
                                            "docs/extra/sub/", "docs/extra/sub/x.txt", "docs/new.txt", "readme.txt",
                                            "run.sh"}));
        QCOMPARE(inside(zip, "docs/new.txt"), QByteArray("new"));
        QCOMPARE(inside(zip, "docs/a.txt"), QByteArray("aaa"));
        QVERIFY(QFileInfo::exists(dir.path() + "/new.txt"));
        // What was there keeps its date and permissions.
        const QString out = dir.path() + "/out";
        FileOperation extract(FileOperation::Kind::Extract, {zip}, out);
        extract.run();
        QVERIFY(QFileInfo(out + "/run.sh").isExecutable());
        QCOMPARE(QFileInfo(out + "/docs/a.txt").lastModified().toSecsSinceEpoch(), 1700000000);

        // Names already taken: skipped, replaced, given a free name, or asked.
        runInto(FileOperation::Kind::Copy, {dir.path() + "/readme.txt"}, zip);
        QCOMPARE(inside(zip, "readme.txt"), QByteArray("old readme"));
        runInto(FileOperation::Kind::Copy, {dir.path() + "/readme.txt"}, zip, WhenExists::RenameNew);
        QCOMPARE(inside(zip, "readme (2).txt"), QByteArray("new readme"));
        FileOperation ask(FileOperation::Kind::Copy, {dir.path() + "/readme.txt"}, zip);
        QList<FileOperation::Conflict> asked;
        ask.setResolver([&](const FileOperation::Conflict &c) {
            asked << c;
            FileOperation::Resolution r;
            r.action = WhenExists::Replace;
            return r;
        });
        ask.run();
        QVERIFY(ask.errors().isEmpty());
        QCOMPARE(asked.size(), 1);
        QCOMPARE(asked.first().target, zip + "/readme.txt");
        QCOMPARE(asked.first().targetSize, 10);
        QCOMPARE(inside(zip, "readme.txt"), QByteArray("new readme"));
        // RenameOld moves the one inside out of the way.
        write(dir.path() + "/run.sh", "new script");
        runInto(FileOperation::Kind::Copy, {dir.path() + "/run.sh"}, zip, WhenExists::RenameOld);
        QCOMPARE(inside(zip, "run.sh"), QByteArray("new script"));
        QCOMPARE(inside(zip, "run (2).sh"), QByteArray("#!/bin/sh"));
        // Folders merge.
        QDir().mkpath(dir.path() + "/docs");
        write(dir.path() + "/docs/c.txt", "ccc");
        runInto(FileOperation::Kind::Copy, {dir.path() + "/docs"}, zip);
        QCOMPARE(inside(zip, "docs/c.txt"), QByteArray("ccc"));
        QCOMPARE(inside(zip, "docs/a.txt"), QByteArray("aaa"));

        // Moved in: gone from the disk.
        write(dir.path() + "/moving.txt", "moving");
        errors = runInto(FileOperation::Kind::Move, {dir.path() + "/moving.txt"}, zip);
        QVERIFY(errors.isEmpty());
        QCOMPARE(inside(zip, "moving.txt"), QByteArray("moving"));
        QVERIFY(!QFileInfo::exists(dir.path() + "/moving.txt"));

        // A zip's comment stays when it's changed (it was dropped).
        QString commentError;
        QVERIFY(ZipDirectory::setComment(zip, "keep me", &commentError));
        // Renamed, folders implied by names too, and two names traded.
        FileOperation rename(FileOperation::Kind::RenameInArchive, {}, {});
        rename.setArchiveRenames(zip, {{"docs", "papers"}, {"deep", "deeper"}});
        rename.run();
        QVERIFY2(rename.errors().isEmpty(), qPrintable(rename.errors().join('\n')));
        QCOMPARE(inside(zip, "papers/extra/sub/x.txt"), QByteArray("x"));
        QCOMPARE(inside(zip, "deeper/x/y.txt"), QByteArray("implied folders"));
        QVERIFY(!namesIn(zip).contains("docs/a.txt"));
        QCOMPARE(ZipDirectory::read(zip).comment, QString("keep me"));
        FileOperation swap(FileOperation::Kind::RenameInArchive, {}, {});
        swap.setArchiveRenames(zip, {{"papers/a.txt", "papers/b.txt"}, {"papers/b.txt", "papers/a.txt"}});
        swap.run();
        QVERIFY(swap.errors().isEmpty());
        QCOMPARE(inside(zip, "papers/a.txt"), QByteArray("bbb"));
        QCOMPARE(inside(zip, "papers/b.txt"), QByteArray("aaa"));
        FileOperation clash(FileOperation::Kind::RenameInArchive, {}, {});
        clash.setArchiveRenames(zip, {{"papers/a.txt", "papers/c.txt"}});
        clash.run();
        QCOMPARE(clash.errors().size(), 1);
        QVERIFY(clash.errors().first().contains("already exists"));

        // Deleted, a folder with all in it.
        FileOperation remove(FileOperation::Kind::Delete, {zip + "/papers", zip + "/readme (2).txt"});
        remove.run();
        QVERIFY(remove.errors().isEmpty());
        QCOMPARE(namesIn(zip), QStringList({"deeper/x/y.txt", "moving.txt", "readme.txt", "run (2).sh", "run.sh"}));
        // Trash means the same inside an archive.
        FileOperation trash(FileOperation::Kind::Trash, {zip + "/moving.txt"});
        trash.run();
        QVERIFY(!namesIn(zip).contains("moving.txt"));

        // Stopped part way: the archive is as it was, with nothing beside it.
        const QByteArray before = read(zip);
        FileOperation stop(FileOperation::Kind::Copy, {dir.path() + "/new.txt"}, zip);
        connect(&stop, &FileOperation::fileStarted, &stop, [&] { stop.cancel(); }, Qt::DirectConnection);
        stop.run();
        QCOMPARE(read(zip), before);
        QCOMPARE(QDir(dir.path()).entryList({"box.zip*", ".box.zip*"}, QDir::Files | QDir::Hidden),
                 QStringList{"box.zip"});

        // Not from one archive into another.
        QVERIFY(makeArchive(dir.path() + "/other.zip", "zip", {{"o.txt", "o"}}));
        errors = runInto(FileOperation::Kind::Copy, {dir.path() + "/other.zip/o.txt"}, zip);
        QCOMPARE(errors.size(), 1);
    }

    void archivesChangeEveryKind()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        write(dir.path() + "/added.txt", "added");
        const QList<QPair<QString, const char *>> kinds = {
            {"t.tar", nullptr}, {"t.tar.gz", "gzip"}, {"t.tar.xz", "xz"}, {"t.tar.zst", "zstd"}, {"t.7z", nullptr}};
        for (const auto &kind : kinds) {
            const QString path = dir.path() + '/' + kind.first;
            QVERIFY(makeArchive(path, kind.first.endsWith(".7z") ? "7zip" : "pax",
                                {{"a.txt", "aaa"}, {"link.txt", "symlink:a.txt"}}, kind.second));
            QVERIFY(Archives::canChange(path));
            const QStringList errors = runInto(FileOperation::Kind::Copy, {dir.path() + "/added.txt"}, path);
            QVERIFY2(errors.isEmpty(), qPrintable(kind.first + ": " + errors.join('\n')));
            QCOMPARE(namesIn(path), QStringList({"a.txt", "added.txt", "link.txt"}));
            QCOMPARE(inside(path, "added.txt"), QByteArray("added"));
            // Still compressed the same way, so its name stays true.
            QVERIFY2(Archives::isArchive(path), qPrintable(kind.first));
            const QString out = dir.path() + "/out-" + kind.first;
            FileOperation extract(FileOperation::Kind::Extract, {path}, out);
            extract.run();
            QVERIFY(QFileInfo(out + "/link.txt").isSymLink());
        }
        // Hard links in a tar are kept, following a rename.
        const QString tar = dir.path() + "/hard.tar";
        QVERIFY(makeArchive(tar, "pax", {{"first.txt", "shared"}, {"second.txt", "hardlink:first.txt"}}));
        FileOperation rename(FileOperation::Kind::RenameInArchive, {}, {});
        rename.setArchiveRenames(tar, {{"first.txt", "one.txt"}});
        rename.run();
        QVERIFY2(rename.errors().isEmpty(), qPrintable(rename.errors().join('\n')));
        const QString out = dir.path() + "/hard-out";
        FileOperation extract(FileOperation::Kind::Extract, {tar}, out);
        extract.run();
        QCOMPARE(read(out + "/second.txt"), QByteArray("shared"));
        QCOMPARE(read(out + "/one.txt"), QByteArray("shared"));

        // What libarchive can't write is only read.
        QVERIFY(makeArchive(dir.path() + "/old.cpio", "cpio", {{"c.txt", "c"}}));
        QString why;
        QVERIFY(!Archives::canChange(dir.path() + "/old.cpio", &why));
        QVERIFY(why.contains("can only be read"));
        QCOMPARE(runInto(FileOperation::Kind::Copy, {dir.path() + "/added.txt"}, dir.path() + "/old.cpio").size(), 1);
    }

    void archivesChangeProtectedZips()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        const QString zip = dir.path() + "/locked.zip";
        QVERIFY(makeArchive(zip, "zip", {{"secret.txt", "plans"}}, nullptr, "s3cret"));
        write(dir.path() + "/more.txt", "more plans");
        // Without the password, nothing changes.
        QStringList errors = runInto(FileOperation::Kind::Copy, {dir.path() + "/more.txt"}, zip);
        QCOMPARE(errors.size(), 1);
        QVERIFY(errors.first().contains("password"));
        // With it, the new file is protected too.
        FileOperation op(FileOperation::Kind::Copy, {dir.path() + "/more.txt"}, zip);
        op.setPasswordResolver([](const QString &archive) {
            Archives::setPassword(archive, "s3cret");
            return true;
        });
        op.run();
        QVERIFY2(op.errors().isEmpty(), qPrintable(op.errors().join('\n')));
        Archives::clearCache();
        QVERIFY(Archives::needsPassword(zip));
        QVERIFY(!read(zip).contains("more plans"));
        Archives::setPassword(zip, "s3cret");
        Archives::hold(zip);
        QCOMPARE(inside(zip, "more.txt"), QByteArray("more plans"));
        QCOMPARE(inside(zip, "secret.txt"), QByteArray("plans"));
        Archives::release(zip);
    }

    void windowsChangeArchives()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        const QString zip = dir.path() + "/box.zip";
        QVERIFY(makeArchive(zip, "zip", {{"a.txt", "aaa"}, {"b.txt", "bbb"}, {"c.txt", "ccc"}}));
        QVERIFY(makeArchive(dir.path() + "/old.cpio", "cpio", {{"d.txt", "d"}}));
        write(dir.path() + "/new.txt", "new");
        const QString root = canonical(dir.path());
        MainWindow w(dir.path());
        TabOptions options = w.tabOptions();
        options.confirmDelete = false;
        w.setTabOptions(options);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 3);

        // Copied in from the disk, with Copy To… pointing inside it.
        tab->selectNames({"new.txt"});
        QTRY_COMPARE(tab->selectedPaths().size(), 1);
        OperationRunner *runner = w.copySelection(false, root + "/box.zip");
        QVERIFY(runner);
        runner->setQuiet(true);
        QSignalSpy copied(runner, &OperationRunner::finished);
        QVERIFY(copied.wait(5000));
        QCOMPARE(namesIn(root + "/box.zip"), QStringList({"a.txt", "b.txt", "c.txt", "new.txt"}));

        QVERIFY(tab->openPath(root + "/box.zip"));
        QTRY_COMPARE(tab->itemCount(), 4);
        // Renamed in place: the list follows, with the new name picked out.
        QVERIFY(tab->renameItem("new.txt", "fresh.txt"));
        QTRY_COMPARE(namesIn(root + "/box.zip"), QStringList({"a.txt", "b.txt", "c.txt", "fresh.txt"}));
        QTRY_VERIFY(tab->selectedPaths().contains(root + "/box.zip/fresh.txt"));
        // A taken name says so at once.
        QVERIFY(!tab->renameItem("a.txt", "b.txt"));
        QVERIFY(tab->statusText().contains("already exists"));
        // Rename Several trades names all at once.
        BatchRename::Item first;
        first.oldName = "a.txt";
        first.newName = "b.txt";
        BatchRename::Item second;
        second.oldName = "b.txt";
        second.newName = "a.txt";
        QVERIFY(tab->renameItems({first, second}));
        QTRY_COMPARE(inside(root + "/box.zip", "a.txt"), QByteArray("bbb"));
        // Deleted, for good: there's no trash in an archive.
        tab->selectNames({"c.txt"});
        QTRY_COMPARE(tab->selectedPaths().size(), 1);
        runner = w.deleteSelection(false);
        QVERIFY(runner);
        runner->setQuiet(true);
        QSignalSpy deleted(runner, &OperationRunner::finished);
        QVERIFY(deleted.wait(5000));
        QTRY_COMPARE(tab->itemCount(), 3);
        QVERIFY(!namesIn(root + "/box.zip").contains("c.txt"));

        // Duplicated beside itself.
        tab->selectNames({"a.txt"});
        QTRY_COMPARE(tab->selectedPaths().size(), 1);
        runner = w.duplicateSelection();
        QVERIFY(runner);
        runner->setQuiet(true);
        QSignalSpy duplicated(runner, &OperationRunner::finished);
        QVERIFY(duplicated.wait(5000));
        QCOMPARE(inside(root + "/box.zip", "a (2).txt"), QByteArray("bbb"));
        QTRY_COMPARE(tab->selectedPaths(), QStringList{root + "/box.zip/a (2).txt"});
        // COPY-19: named as Preferences say there too.
        TabOptions named = w.tabOptions();
        named.duplicateNames = "Copy of {name}";
        w.setTabOptions(named);
        tab->selectNames({"a.txt"});
        runner = w.duplicateSelection();
        QVERIFY(runner);
        runner->setQuiet(true);
        QSignalSpy again(runner, &OperationRunner::finished);
        QVERIFY(again.wait(5000));
        QCOMPARE(inside(root + "/box.zip", "Copy of a.txt"), QByteArray("bbb"));
        QVERIFY(!w.moveIntoFolder("x"));
        QVERIFY(tab->statusText().contains("from a folder on the disk"));

        // A kind that can only be read says so.
        QVERIFY(tab->openPath(root + "/old.cpio"));
        QTRY_COMPARE(tab->itemCount(), 1);
        tab->selectNames({"d.txt"});
        QTRY_COMPARE(tab->selectedPaths().size(), 1);
        QVERIFY(!w.deleteSelection(false));
        QVERIFY2(tab->statusText().contains("can only be read"), qPrintable(tab->statusText()));
        QVERIFY(tab->refusesChanges());
    }

    void archivesOpenSetsOfParts()
    {
        if (Archives::sevenZip().isEmpty())
            QSKIP("7-Zip isn't installed");
        Archives::clearCache();
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/stuff/sub");
        QByteArray noise(300000, 0);
        for (int i = 0; i < noise.size(); ++i)
            noise[i] = char((i * 7919 + i / 13) % 251);
        write(dir.path() + "/stuff/sub/noise.bin", noise);
        write(dir.path() + "/stuff/a.txt", "hello");
        const QString out = dir.path() + "/out";
        QDir().mkpath(out);
        for (const auto format : {Archives::Format::SevenZip, Archives::Format::Zip}) {
            ArchiveOptions options;
            options.name = "set";
            options.format = format;
            options.level = 0;
            options.splitBytes = 100 * 1024;
            QStringList errors;
            const QStringList made = makeArchives({dir.path() + "/stuff"}, out, options, &errors);
            QVERIFY2(errors.isEmpty(), qPrintable(errors.join('\n')));
            const QString first = made.first();
            QVERIFY(first.endsWith(".001"));
            QVERIFY(Archives::isFirstPart(first));
            QVERIFY(Archives::isArchive(first));
            // The whole set lists and reads as one.
            QCOMPARE(Archives::list(first, "stuff").entries.size(), 2);
            QString error;
            QCOMPARE(Archives::read(first, "stuff/sub/noise.bin", 1 << 20, &error), noise);
            QCOMPARE(FileOperation::folderNameFor(first), QString("set"));
            // Extracted whole.
            const QString back = dir.path() + "/back" + Archives::extensionOf(format);
            FileOperation extract(FileOperation::Kind::Extract, {first}, back);
            extract.run();
            QVERIFY2(extract.errors().isEmpty(), qPrintable(extract.errors().join('\n')));
            QCOMPARE(read(back + "/stuff/sub/noise.bin"), noise);
            // Only read.
            QVERIFY(!Archives::canChange(first, &error));
            QVERIFY(error.contains("set of parts"));
            for (const QString &part : made)
                QFile::remove(part);
        }
        // Names hidden by a password: asked for, then listed.
        ArchiveOptions locked;
        locked.name = "locked";
        locked.format = Archives::Format::SevenZip;
        locked.password = "pw";
        locked.hideNames = true;
        locked.splitBytes = 100 * 1024;
        const QString first = makeArchives({dir.path() + "/stuff"}, out, locked).first();
        QVERIFY(Archives::needsPassword(first));
        QString error;
        QVERIFY(!Archives::checkPassword(first, "wrong", &error));
        QVERIFY(Archives::checkPassword(first, "pw", &error));
        Archives::setPassword(first, "pw");
        Archives::hold(first);
        QCOMPARE(Archives::list(first, "stuff/sub").entries.size(), 1);
        Archives::release(first);
    }

    void propertiesAddUpFolders()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/top/sub/deeper");
        write(dir.path() + "/top/a.txt", "12345");
        write(dir.path() + "/top/sub/b.txt", "1234567890");
        write(dir.path() + "/top/sub/deeper/c.txt", "123");
        // A hard link counts once, and a link to a folder isn't followed.
        QVERIFY(::link(QFile::encodeName(dir.path() + "/top/a.txt").constData(),
                       QFile::encodeName(dir.path() + "/top/sub/a-again.txt").constData()) == 0);
        QVERIFY(QFile::link(dir.path() + "/top/sub", dir.path() + "/top/to-sub"));
        FolderSize::Count count;
        FolderSize::add({dir.path() + "/top"}, count);
        QVERIFY(count.done);
        QCOMPARE(count.folders.load(), 3);
        // a, b, c and the link itself.
        QCOMPARE(count.files.load(), 4);
        QCOMPARE(count.bytes.load(), 18 + qint64(QFileInfo(dir.path() + "/top/sub").absoluteFilePath().size()));
        QVERIFY(count.onDisk.load() > 0);
        QCOMPARE(count.unreadable.load(), 0);

        PropertiesDialog folder({dir.path() + "/top"});
        QTRY_VERIFY(!folder.isCounting());
        QCOMPARE(folder.value("type"), QString("Folder"));
        QCOMPARE(folder.value("location"), dir.path());
        QCOMPARE(folder.value("contains"), QString("4 files, 2 folders"));
        QVERIFY(folder.value("size").contains("bytes"));
        // The user's own folder: the access can be changed, so it's boxes.
        QVERIFY(folder.canChange());
        QVERIFY(folder.value("permissions").isEmpty());
        for (int what = 0; what < 3; ++what)
            QCOMPARE(folder.accessBox(0, what)->checkState(), Qt::Checked);

        PropertiesDialog file({dir.path() + "/top/sub/b.txt"});
        QTRY_VERIFY(!file.isCounting());
        QCOMPARE(file.value("size"), QString("10 bytes"));
        QCOMPARE(file.value("type"), QMimeDatabase().mimeTypeForName("text/plain").comment());
        QVERIFY(file.value("contains").isEmpty());
        QVERIFY(!file.value("modified").isEmpty());
        QCOMPARE(file.accessBox(0, 1)->checkState(), Qt::Checked);
        QCOMPARE(file.accessBox(0, 2)->checkState(), Qt::Unchecked);
        QVERIFY(!file.insideChoice());
        // Someone else's: words, and nothing to change.
        PropertiesDialog system({"/usr"});
        QVERIFY(!system.canChange());
        QVERIFY(system.value("permissions").startsWith("Owner (root): List, open and change"));

        PropertiesDialog link({dir.path() + "/top/to-sub"});
        QVERIFY(link.value("type").startsWith("Link to"));
        QCOMPARE(link.value("linkTarget"), dir.path() + "/top/sub");

        PropertiesDialog several({dir.path() + "/top/a.txt", dir.path() + "/top/sub"});
        QTRY_VERIFY(!several.isCounting());
        // a.txt and its hard link in sub count once.
        QCOMPARE(several.value("contains"), QString("3 files, 2 folders"));
        QCOMPARE(several.value("location"), dir.path() + "/top");

        QCOMPARE(PropertiesDialog::accessText(true, false, false, false), QString("Read only"));
        QCOMPARE(PropertiesDialog::accessText(true, false, true, true), QString("List and open"));
        QCOMPARE(PropertiesDialog::accessText(false, false, false, true), QString("No access"));
    }

    void attributesChange()
    {
        QTemporaryDir dir;
        const QString top = dir.path() + "/top";
        QDir().mkpath(top + "/sub");
        write(top + "/doc.txt", "d");
        write(top + "/sub/tool.sh", "t");
        write(dir.path() + "/loose.txt", "l");
        auto modeOf = [](const QString &path) {
            struct stat st;
            lstat(QFile::encodeName(path).constData(), &st);
            return st.st_mode & 07777;
        };
        QVERIFY(::chmod(QFile::encodeName(top + "/doc.txt").constData(), 0644) == 0);
        QVERIFY(::chmod(QFile::encodeName(top + "/sub/tool.sh").constData(), 0755) == 0);
        QVERIFY(::chmod(QFile::encodeName(top + "/sub").constData(), 0755) == 0);
        QVERIFY(::chmod(QFile::encodeName(top).constData(), 0755) == 0);
        QVERIFY(Attributes::canChange({top, dir.path() + "/loose.txt"}));
        QVERIFY(!Attributes::canChange({"/usr"}));
        // Everyone else loses read and open, through the whole folder; the
        // files keep whether they can be run.
        Attributes::Change hide;
        hide.clear = S_IROTH;
        hide.clearRun = S_IXOTH;
        hide.inside = true;
        QVERIFY(Attributes::apply({top}, hide).isEmpty());
        QCOMPARE(modeOf(top), mode_t(0750));
        QCOMPARE(modeOf(top + "/sub"), mode_t(0750));
        QCOMPARE(modeOf(top + "/doc.txt"), mode_t(0640));
        QCOMPARE(modeOf(top + "/sub/tool.sh"), mode_t(0751));
        // Without "inside", only the folder.
        Attributes::Change group;
        group.set = S_IWGRP;
        QVERIFY(Attributes::apply({top}, group).isEmpty());
        QCOMPARE(modeOf(top), mode_t(0770));
        QCOMPARE(modeOf(top + "/sub"), mode_t(0750));
        // A chosen file's run bits do change.
        Attributes::Change run;
        run.setRun = S_IXUSR;
        QVERIFY(Attributes::apply({dir.path() + "/loose.txt"}, run).isEmpty());
        QVERIFY(modeOf(dir.path() + "/loose.txt") & S_IXUSR);
        // The owner shutting themselves out goes inside first.
        Attributes::Change shut;
        shut.clear = S_IRUSR;
        shut.clearRun = S_IXUSR;
        shut.inside = true;
        QVERIFY(Attributes::apply({top}, shut).isEmpty());
        QCOMPARE(modeOf(top) & 0700, mode_t(0200));
        Attributes::Change reopen;
        reopen.set = S_IRUSR | S_IWUSR;
        reopen.setRun = S_IXUSR;
        reopen.inside = true;
        QVERIFY(Attributes::apply({top}, reopen).isEmpty());
        QCOMPARE(modeOf(top + "/sub") & 0700, mode_t(0700));
        QCOMPARE(modeOf(top + "/doc.txt") & 0700, mode_t(0600));
        // The modified date, on the chosen items only.
        Attributes::Change date;
        date.modified = QDateTime(QDate(2001, 2, 3), QTime(4, 5, 6));
        date.inside = true;
        QVERIFY(Attributes::apply({top}, date).isEmpty());
        QCOMPARE(QFileInfo(top).lastModified(), date.modified);
        QVERIFY(QFileInfo(top + "/doc.txt").lastModified() != date.modified);
        // A group the user is in.
        const auto groups = Attributes::userGroups();
        QVERIFY(!groups.isEmpty());
        Attributes::Change own;
        own.group = groups.first().first;
        QVERIFY(Attributes::apply({dir.path() + "/loose.txt"}, own).isEmpty());
        QCOMPARE(QFileInfo(dir.path() + "/loose.txt").groupId(), uint(groups.first().first));
    }

    void propertiesChangeAccess()
    {
        QTemporaryDir dir;
        write(dir.path() + "/a.txt", "a");
        write(dir.path() + "/b.txt", "b");
        QVERIFY(::chmod(QFile::encodeName(dir.path() + "/a.txt").constData(), 0644) == 0);
        QVERIFY(::chmod(QFile::encodeName(dir.path() + "/b.txt").constData(), 0600) == 0);
        PropertiesDialog dialog({dir.path() + "/a.txt", dir.path() + "/b.txt"});
        QVERIFY(dialog.canChange());
        // The group can read one but not the other.
        QCOMPARE(dialog.accessBox(1, 0)->checkState(), Qt::PartiallyChecked);
        QCOMPARE(dialog.accessBox(0, 1)->checkState(), Qt::Checked);
        QCOMPARE(dialog.accessBox(2, 1)->checkState(), Qt::Unchecked);
        QCOMPARE(dialog.groupChoice()->currentText(), QFileInfo(dir.path() + "/a.txt").group());
        // In between is left as it is; the rest is set.
        dialog.accessBox(2, 0)->setCheckState(Qt::Checked);
        dialog.dateChoice()->setChecked(true);
        dialog.dateEdit()->setDateTime(QDateTime(QDate(2020, 5, 6), QTime(7, 8, 9)));
        QSignalSpy applied(&dialog, &PropertiesDialog::applied);
        dialog.apply();
        QVERIFY(applied.wait());
        QVERIFY(applied.first().first().toStringList().isEmpty());
        QCOMPARE(QFileInfo(dir.path() + "/a.txt").permissions() & 0x0fff,
                 QFile::ReadUser | QFile::WriteUser | QFile::ReadGroup | QFile::ReadOther);
        QVERIFY(!(QFileInfo(dir.path() + "/b.txt").permissions() & QFile::ReadGroup));
        QVERIFY(QFileInfo(dir.path() + "/b.txt").permissions() & QFile::ReadOther);
        QCOMPARE(QFileInfo(dir.path() + "/b.txt").lastModified(), QDateTime(QDate(2020, 5, 6), QTime(7, 8, 9)));
        // The boxes read the result back.
        QCOMPARE(dialog.accessBox(2, 0)->checkState(), Qt::Checked);
        QVERIFY(!dialog.dateChoice()->isChecked());
    }

    void propertiesShowItemsInArchives()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        const QString zip = dir.path() + "/box.zip";
        QVERIFY(makeArchive(zip, "zip", {{"a.txt", "aaaaaaaaaaaaaaaaaaaa"}, {"docs/b.txt", "bbb"}, {"docs/more/c.txt", "cc"}}));
        PropertiesDialog docs({zip + "/docs"});
        QTRY_VERIFY(!docs.isCounting());
        QCOMPARE(docs.value("contains"), QString("2 files, 1 folders"));
        QCOMPARE(docs.value("size"), QString("5 bytes"));
        QCOMPARE(docs.value("location"), QString("box.zip"));
        QVERIFY(docs.value("permissions").isEmpty());
        QVERIFY(docs.value("onDisk").isEmpty());
        PropertiesDialog a({zip + "/a.txt"});
        QTRY_VERIFY(!a.isCounting());
        QCOMPARE(a.value("size"), QString("20 bytes"));
        QVERIFY(!a.value("checksum").isEmpty());
        QVERIFY(!a.value("method").isEmpty());
        PropertiesDialog c({zip + "/docs/more/c.txt"});
        QCOMPARE(c.value("location"), QString("docs/more, in box.zip"));
    }

    void windowsShowProperties()
    {
        QTemporaryDir dir;
        write(dir.path() + "/a.txt", "abc");
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 1);
        // Nothing selected: the folder itself.
        QPointer<PropertiesDialog> folder = w.showProperties();
        QVERIFY(folder);
        QCOMPARE(folder->value("type"), QString("Folder"));
        QTRY_COMPARE(folder->value("contains"), QString("1 files, 0 folders"));
        folder->close();
        QTRY_VERIFY(!folder);
        tab->selectNames({"a.txt"});
        QTRY_COMPARE(tab->selectedCount(), 1);
        QMenu *menu = w.contextMenu(true);
        QAction *properties = menuEntry(menu, "Properties");
        QVERIFY(properties);
        properties->trigger();
        delete menu;
        auto *shown = w.findChild<PropertiesDialog *>();
        QVERIFY(shown);
        QTRY_COMPARE(shown->value("size"), QString("3 bytes"));
        QVERIFY(shown->isVisible());
        shown->close();
        menu = w.contextMenu(false);
        QVERIFY(menuEntry(menu, "Folder Properties"));
        delete menu;
    }

    void listAddsUpFolders()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/big/inner");
        QDir().mkpath(dir.path() + "/small");
        write(dir.path() + "/big/inner/a.txt", QByteArray(3000, 'a'));
        write(dir.path() + "/small/b.txt", "bb");
        write(dir.path() + "/c.txt", "c");
        FileModel model;
        model.setFolder(dir.path());
        QTRY_VERIFY(!model.isLoading());
        const int big = model.rowOf("big"), small = model.rowOf("small");
        QVERIFY(model.text(big, Column::Size).isEmpty());
        QSignalSpy done(&model, &FileModel::foldersAddedUp);
        model.addUpFolders({"small"});
        QCOMPARE(model.text(small, Column::Size), QString("…"));
        QVERIFY(done.wait());
        QCOMPARE(model.text(small, Column::Size), QString("2 bytes"));
        QCOMPARE(model.folderSize("small"), 2);
        QVERIFY(model.text(big, Column::Size).isEmpty());
        // Every folder, and they sort by size.
        model.addUpFolders();
        QTRY_VERIFY(!model.isAddingUp());
        QCOMPARE(model.folderSize("big"), 3000);
        QCOMPARE(model.entry(model.rowOf("big")).size, 3000);
        FileSortProxy proxy(&model);
        proxy.setFolderOrder(ViewFormat::FolderOrder::Mixed);
        proxy.sort(int(Column::Size), Qt::DescendingOrder);
        QCOMPARE(proxy.index(0, 0).data().toString(), QString("big"));
        // A file added straight inside changes the folder's date, so reading
        // the list again adds it up again.
        write(dir.path() + "/small/more.txt", "12345");
        model.refresh();
        QTRY_COMPARE(model.folderSize("small"), 7);
        // Deeper down it doesn't, so finished operations say so.
        write(dir.path() + "/big/inner/more.txt", "12345");
        QTest::qWait(500);
        QCOMPARE(model.folderSize("big"), 3000);
        FileModel::noteChanged({dir.path() + "/big/inner/more.txt"});
        QTRY_COMPARE(model.folderSize("big"), 3005);
        // Another folder forgets them.
        model.setFolder(dir.path() + "/big");
        QTRY_VERIFY(!model.isLoading());
        QCOMPARE(model.folderSize("inner"), -1);
    }

    void savesDontWaitForTheDisk()
    {
        // A busy disk makes a safe save take seconds; the window's thread
        // only hands the bytes over.
        QTemporaryDir dir;
        const QString path = dir.path() + "/deep/state.json";
        BackgroundSave::setDelayForTests(1500);
        QElapsedTimer clock;
        clock.start();
        BackgroundSave::write(path, "one");
        BackgroundSave::write(path, "two"); // replaces "one" if not written yet
        QVERIFY2(clock.elapsed() < 200, qPrintable(QString::number(clock.elapsed())));
        QVERIFY(!QFileInfo::exists(path));
        // What it will hold is read back meanwhile, to change and save again.
        QCOMPARE(BackgroundSave::read(path).value_or("none"), QByteArray("two"));
        BackgroundSave::flush();
        QCOMPARE(read(path), QByteArray("two"));
        BackgroundSave::setDelayForTests(0);
        BackgroundSave::remove(path);
        QVERIFY(!BackgroundSave::read(path));
        BackgroundSave::flush();
        QVERIFY(!QFileInfo::exists(path));
    }

    void settingsAreSavedFromACopy()
    {
        QTemporaryDir dir;
        const QString runtime = dir.path() + "/run";
        QDir().mkpath(runtime);
        QFile::setPermissions(runtime, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        const QByteArray oldRuntime = qgetenv("XDG_RUNTIME_DIR");
        qputenv("XDG_RUNTIME_DIR", QFile::encodeName(runtime));
        const QString real = dir.path() + "/shared.ini";
        {
            QSettings before(real, QSettings::IniFormat);
            before.setValue("tabs/position", "left");
        }
        std::unique_ptr<QSettings> settings = SettingsFile::open(real);
        QCOMPARE(SettingsFile::path(*settings), real);
        QVERIFY(settings->fileName() != real);
        QVERIFY(settings->fileName().startsWith(runtime + "/cargohatch/settings-"));
        QCOMPARE(settings->value("tabs/position").toString(), QString("left"));
        // On a busy disk, saving doesn't wait for it.
        BackgroundSave::setDelayForTests(2000);
        settings->setValue("list/parentItem", true);
        QElapsedTimer clock;
        clock.start();
        settings->sync();
        QVERIFY2(clock.elapsed() < 200, qPrintable(QString::number(clock.elapsed())));
        BackgroundSave::setDelayForTests(0);
        QTRY_VERIFY(read(real).contains("parentItem=true"));
        // Its own save arriving isn't taken for someone else's.
        BackgroundSave::flush();
        QVERIFY(!SettingsFile::takeIn(*settings));
        // Another CargoHatch sharing the file (CFG-07) changes it.
        {
            QSettings other(real, QSettings::IniFormat);
            other.setValue("tabs/position", "right");
        }
        QVERIFY(SettingsFile::takeIn(*settings));
        settings->sync();
        QCOMPARE(settings->value("tabs/position").toString(), QString("right"));
        QVERIFY(settings->value("list/parentItem").toBool());
        // The last change reaches the file at the end, and the copy goes.
        settings->setValue("list/parentItem", false);
        const QString copyFolder = QFileInfo(settings->fileName()).absolutePath();
        SettingsFile::close(std::move(settings));
        QVERIFY(read(real).contains("parentItem=false"));
        QVERIFY(read(real).contains("position=right"));
        QVERIFY(!QFileInfo::exists(copyFolder));
        qputenv("XDG_RUNTIME_DIR", oldRuntime);
    }

    void listReadsAgainAfterOwnOperations()
    {
        // A network share sends no change events: what CargoHatch itself
        // copied, moved or renamed there still shows straight away.
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/sub");
        write(dir.path() + "/a.txt", "a");
        FileModel::setDeafForTests(true);
        FileModel::setNetworkCheckInterval(0);
        FileModel model;
        model.setFolder(dir.path());
        QTRY_VERIFY(!model.isLoading());
        QCOMPARE(model.rowOf("b.txt"), -1);
        write(dir.path() + "/b.txt", "b");
        QTest::qWait(400);
        QCOMPARE(model.rowOf("b.txt"), -1); // deaf, as on a share
        FileModel::noteChanged({dir.path() + "/b.txt"});
        QTRY_VERIFY(model.rowOf("b.txt") >= 0);
        // Deeper down changes nothing in this list, and isn't read again.
        write(dir.path() + "/c.txt", "c");
        FileModel::noteChanged({dir.path() + "/sub/c.txt"});
        QTest::qWait(400);
        QCOMPARE(model.rowOf("c.txt"), -1);
        // A tab out of sight catches up when shown.
        model.setPaused(true);
        FileModel::noteChanged({dir.path() + "/c.txt"});
        QTest::qWait(400);
        QCOMPARE(model.rowOf("c.txt"), -1);
        QVERIFY(model.isStale());
        model.setPaused(false);
        QTRY_VERIFY(model.rowOf("c.txt") >= 0);
        FileModel::setDeafForTests(false);
        FileModel::setNetworkCheckInterval(3000);
    }

    void networkFolderIsCheckedForChanges()
    {
        // Another program's copy onto a share: the folder's names change,
        // and the list notices within a check.
        QTemporaryDir dir;
        write(dir.path() + "/a.txt", "a");
        FileModel::setDeafForTests(true);
        FileModel::setNetworkCheckInterval(100);
        FileModel model;
        model.setFolder(dir.path());
        model.pretendNetwork(true);
        model.refresh(); // takes the folder's names as a network read does
        QTRY_VERIFY(!model.isLoading());
        QSignalSpy settled(&model, &FileModel::settled);
        QTest::qWait(400);
        QCOMPARE(settled.count(), 0); // nothing changed, nothing read
        write(dir.path() + "/b.txt", "b");
        QTRY_VERIFY(model.rowOf("b.txt") >= 0);
        // Deleted and renamed too, even within the same second (shares give
        // folder dates in whole seconds).
        QFile::remove(dir.path() + "/b.txt");
        QFile::rename(dir.path() + "/a.txt", dir.path() + "/a2.txt");
        QTRY_VERIFY(model.rowOf("b.txt") < 0);
        QTRY_VERIFY(model.rowOf("a2.txt") >= 0);
        QCOMPARE(model.rowOf("a.txt"), -1);
        // Out of sight it waits, then catches up when shown.
        model.setPaused(true);
        QTest::qWait(150);
        write(dir.path() + "/c.txt", "c");
        QTest::qWait(400);
        QCOMPARE(model.rowOf("c.txt"), -1);
        model.setPaused(false);
        QTRY_VERIFY(model.rowOf("c.txt") >= 0);
        // A local folder isn't checked.
        model.pretendNetwork(false);
        write(dir.path() + "/d.txt", "d");
        QTest::qWait(400);
        QCOMPARE(model.rowOf("d.txt"), -1);
        FileModel::setDeafForTests(false);
        FileModel::setNetworkCheckInterval(3000);
    }

    void realShareKeepsUp()
    {
        // NET-16 on a real share, when one is given: CARGOHATCH_TEST_SHARE is
        // the share as mounted (gvfs path) and CARGOHATCH_TEST_SHARE_BACK is
        // the folder behind it on the server, where "another computer" writes.
        const QString share = qEnvironmentVariable("CARGOHATCH_TEST_SHARE");
        const QString back = qEnvironmentVariable("CARGOHATCH_TEST_SHARE_BACK");
        if (share.isEmpty() || back.isEmpty())
            QSKIP("No share given");
        for (const QString &name : QDir(back).entryList(QDir::Files))
            QFile::remove(back + '/' + name);
        FileModel model;
        model.setFolder(share);
        QTRY_VERIFY(!model.isLoading());
        QVERIFY(FolderSize::isNetwork(share));
        // Written on the server: no change events come through the share.
        write(back + "/server.txt", "s");
        QTRY_VERIFY_WITH_TIMEOUT(model.rowOf("server.txt") >= 0, 10000);
        // Written through the share, as a copy here does.
        write(share + "/copied.txt", "c");
        FileModel::noteChanged({share + "/copied.txt"});
        QTRY_VERIFY_WITH_TIMEOUT(model.rowOf("copied.txt") >= 0, 3000);
        QFile::remove(back + "/server.txt");
        QTRY_VERIFY_WITH_TIMEOUT(model.rowOf("server.txt") < 0, 10000);
    }

    void listAddsUpFoldersAutomatically()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/one");
        write(dir.path() + "/one/a.txt", "abcd");
        FileModel model;
        FileModel::setAutoFolderSizes(true);
        model.setFolder(dir.path());
        QTRY_COMPARE(model.folderSize("one"), 4);
        QDir().mkpath(dir.path() + "/two");
        write(dir.path() + "/two/b.txt", "ab");
        QTRY_COMPARE(model.folderSize("two"), 2);
        FileModel::setAutoFolderSizes(false);
        QDir().mkpath(dir.path() + "/three");
        QTRY_VERIFY(model.rowOf("three") >= 0);
        QTest::qWait(300);
        QCOMPARE(model.folderSize("three"), -1);
    }

    void windowsAddUpFolders()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/x");
        QDir().mkpath(dir.path() + "/y");
        write(dir.path() + "/x/a.txt", "aaa");
        write(dir.path() + "/y/b.txt", "b");
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 2);
        tab->selectNames({"x"});
        QTRY_COMPARE(tab->selectedCount(), 1);
        w.addUpFolders();
        QTRY_COMPARE(tab->model()->folderSize("x"), 3);
        QCOMPARE(tab->model()->folderSize("y"), -1);
        tab->selectNone();
        w.addUpFolders();
        QTRY_COMPARE(tab->model()->folderSize("y"), 1);
        // Copying into a folder that has been added up adds it up again.
        write(dir.path() + "/new.txt", "12345");
        QTRY_COMPARE(tab->itemCount(), 3);
        tab->selectNames({"new.txt"});
        QTRY_COMPARE(tab->selectedCount(), 1);
        FileOperation *op = new FileOperation(FileOperation::Kind::Move, {dir.path() + "/new.txt"}, dir.path() + "/x");
        OperationRunner *runner = OperationRunner::start(op, &w);
        runner->setQuiet(true);
        QTRY_COMPARE(tab->model()->folderSize("x"), 8);
    }

    void checksumsOfFiles()
    {
        using Checksums::Algorithm;
        QCOMPARE(Checksums::ofData("abc", Algorithm::Crc32), QString("352441c2"));
        QCOMPARE(Checksums::ofData("abc", Algorithm::Md5), QString("900150983cd24fb0d6963f7d28e17f72"));
        QCOMPARE(Checksums::ofData("abc", Algorithm::Sha1), QString("a9993e364706816aba3e25717850c26c9cd0d89d"));
        QCOMPARE(Checksums::ofData("abc", Algorithm::Sha256),
                 QString("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
        QCOMPARE(Checksums::ofData("", Algorithm::Crc32), QString("00000000"));
        QTemporaryDir dir;
        // Bigger than one read, to cross the buffer's edge.
        QByteArray big(3 * 1024 * 1024 + 7, 'x');
        write(dir.path() + "/big.bin", big);
        QString error;
        QList<qint64> steps;
        QCOMPARE(Checksums::ofFile(dir.path() + "/big.bin", Algorithm::Crc32, &error, nullptr,
                                   [&](qint64 done) { steps << done; }),
                 Checksums::ofData(big, Algorithm::Crc32));
        QCOMPARE(steps.last(), qint64(big.size()));
        QVERIFY(Checksums::ofFile(dir.path() + "/missing", Algorithm::Md5, &error).isEmpty());
        QVERIFY(!error.isEmpty());
        // What can be pasted.
        QCOMPARE(Checksums::pasted("BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD  abc.txt"),
                 QString("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
        QCOMPARE(Checksums::pasted("MD5: 900150983cd24fb0d6963f7d28e17f72"), QString("900150983cd24fb0d6963f7d28e17f72"));
        QVERIFY(Checksums::pasted("not one").isEmpty());
        QCOMPARE(Checksums::guess(QString(40, 'a')), Algorithm::Sha1);
        QCOMPARE(Checksums::fromId(Checksums::id(Algorithm::Blake2b512)), Algorithm::Blake2b512);
    }

    void checksumsWindowCompares()
    {
        QTemporaryDir dir;
        write(dir.path() + "/a.txt", "abc");
        write(dir.path() + "/b.txt", "xyz");
        ChecksumDialog dialog({dir.path() + "/a.txt", dir.path() + "/b.txt"});
        dialog.setAlgorithm(Checksums::Algorithm::Sha256);
        QTRY_VERIFY(!dialog.isWorking());
        const QString abc = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
        QCOMPARE(dialog.checksum(dir.path() + "/a.txt"), abc);
        QCOMPARE(dialog.copyText(), abc + "  a.txt\n" + Checksums::ofData("xyz", Checksums::Algorithm::Sha256) + "  b.txt\n");
        dialog.compareWith(abc.toUpper() + " *a.txt");
        QCOMPARE(dialog.comparison(), QString("✔ Matches a.txt."));
        dialog.compareWith(QString(64, 'f'));
        QCOMPARE(dialog.comparison(), QString("✘ Doesn't match any of these files."));
        dialog.compareWith("rubbish");
        QCOMPARE(dialog.comparison(), QString("That doesn't look like a checksum."));
        // An MD5 pasted: worked out again as MD5.
        dialog.compareWith("d16fb36f0911f878998c136191af705e");
        QCOMPARE(dialog.algorithm(), Checksums::Algorithm::Md5);
        QTRY_COMPARE(dialog.comparison(), QString("✔ Matches b.txt."));
        QCOMPARE(ChecksumDialog::lastAlgorithm(), Checksums::Algorithm::Md5);
        dialog.setAlgorithm(Checksums::Algorithm::Sha256);
    }

    void windowsShowChecksums()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/folder");
        write(dir.path() + "/a.txt", "abc");
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 2);
        tab->selectNames({"folder"});
        QTRY_COMPARE(tab->selectedCount(), 1);
        QVERIFY(!w.showChecksums());
        QMenu *menu = w.contextMenu(true);
        QVERIFY(!menuEntry(menu, "Checksums…"));
        delete menu;
        tab->selectNames({"folder", "a.txt"});
        QTRY_COMPARE(tab->selectedCount(), 2);
        menu = w.contextMenu(true);
        QVERIFY(menuEntry(menu, "Checksums…"));
        delete menu;
        QPointer<ChecksumDialog> dialog = w.showChecksums();
        QVERIFY(dialog);
        QTRY_VERIFY(!dialog->isWorking());
        // Only the file; the folder is left out.
        QCOMPARE(dialog->copyText().size(), Checksums::ofData("abc", dialog->algorithm()).size());
        dialog->close();
        QTRY_VERIFY(!dialog);
    }

    void windowsMakeNewFiles()
    {
        const FakeHome home;
        write(home.path() + "/.config/user-dirs.dirs", "XDG_TEMPLATES_DIR=\"$HOME/Patterns\"\n");
        QDir().mkpath(home.path() + "/Patterns/Office");
        write(home.path() + "/Patterns/Letter.md", "# Dear");
        write(home.path() + "/Patterns/Office/Sheet.csv", "a,b");
        write(home.path() + "/Patterns/thing.desktop", "[Desktop Entry]");
        QCOMPARE(MainWindow::templatesFolder(), home.path() + "/Patterns");
        QTemporaryDir dir;
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 0);
        QStringList opened;
        FolderTab::setOpener([&](const QString &path) {
            opened << path;
            return true;
        });
        auto editor = [tab]() -> QLineEdit * {
            QLineEdit *e = tab->fileView()->findChild<QLineEdit *>();
            return e && e->isVisible() ? e : nullptr;
        };
        // An empty text file, picked out and being renamed.
        QVERIFY(w.newFile());
        QTRY_VERIFY(editor());
        QCOMPARE(QFileInfo(dir.path() + "/New Text File.txt").size(), 0);
        QCOMPARE(tab->selectedPaths().size(), 1);
        // Escape leaves it unopened.
        QTest::keyClick(editor(), Qt::Key_Escape);
        QTRY_VERIFY(!editor());
        QTest::qWait(50);
        QVERIFY(opened.isEmpty());
        // Named and confirmed, it opens (FCMD-02).
        QVERIFY(w.newFile());
        QTRY_VERIFY(QFileInfo::exists(dir.path() + "/New Text File (2).txt"));
        QTRY_VERIFY(editor());
        editor()->setText("notes.txt");
        QTest::keyClick(editor(), Qt::Key_Return);
        QTRY_COMPARE(opened, QStringList({dir.path() + "/notes.txt"}));
        QVERIFY(QFileInfo::exists(dir.path() + "/notes.txt"));
        // Renaming it again later doesn't.
        tab->selectNames({"notes.txt"});
        tab->startRename();
        QTRY_VERIFY(editor());
        editor()->setText("notes2.txt");
        QTest::keyClick(editor(), Qt::Key_Return);
        QTRY_VERIFY(QFileInfo::exists(dir.path() + "/notes2.txt"));
        QTest::qWait(50);
        QCOMPARE(opened.size(), 1);
        // The templates are in the menu, folders as submenus, without
        // .desktop files.
        QMenu *menu = w.contextMenu(false);
        QMenu *newFile = nullptr;
        for (QAction *a : menu->actions())
            if (a->menu() && a->text() == "New File")
                newFile = a->menu();
        QVERIFY(newFile);
        emit newFile->aboutToShow();
        QAction *letter = menuEntry(newFile, "Letter");
        QVERIFY(letter);
        QVERIFY(!menuEntry(newFile, "thing"));
        QMenu *office = nullptr;
        for (QAction *a : newFile->actions())
            if (a->menu() && a->text() == "Office")
                office = a->menu();
        QVERIFY(office);
        QVERIFY(menuEntry(office, "Sheet"));
        QVERIFY(menuEntry(newFile, "Open the Templates Folder"));
        letter->trigger();
        delete menu;
        QTRY_COMPARE(read(dir.path() + "/Letter.md"), QByteArray("# Dear"));
        // A copy of a template opens too, once Enter keeps its name.
        QTRY_VERIFY(editor());
        QTest::keyClick(editor(), Qt::Key_Return);
        QTRY_COMPARE(opened.size(), 2);
        QCOMPARE(opened.last(), dir.path() + "/Letter.md");
        FolderTab::setOpener({});
        // A read-only folder says so.
        QVERIFY(::chmod(QFile::encodeName(dir.path()).constData(), 0555) == 0);
        QVERIFY(!w.newFile(home.path() + "/Patterns/Letter.md"));
        QVERIFY(::chmod(QFile::encodeName(dir.path()).constData(), 0755) == 0);
        // No templates folder: a hint.
        QDir(home.path() + "/Patterns").removeRecursively();
        menu = w.contextMenu(false);
        for (QAction *a : menu->actions())
            if (a->menu() && a->text() == "New File")
                newFile = a->menu();
        emit newFile->aboutToShow();
        QVERIFY(menuEntry(newFile, "Files in Patterns show here"));
        QVERIFY(!menuEntry(newFile, "Open the Templates Folder"));
        delete menu;
    }

    void windowsMakeNewFilesInArchives()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        QTemporaryDir cache;
        const QByteArray before = qgetenv("XDG_CACHE_HOME");
        qputenv("XDG_CACHE_HOME", cache.path().toUtf8());
        const QString zip = dir.path() + "/box.zip";
        QVERIFY(makeArchive(zip, "zip", {{"docs/a.txt", "a"}}));
        MainWindow w(zip + "/docs");
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 1);
        QStringList opened;
        FolderTab::setOpener([&](const QString &path) {
            opened << path;
            return true;
        });
        QVERIFY(w.newFile());
        QTRY_COMPARE(tab->itemCount(), 2);
        QCOMPARE(namesIn(zip), QStringList({"docs/New Text File.txt", "docs/a.txt"}));
        QTRY_VERIFY(tab->fileView()->findChild<QLineEdit *>());
        // Named, it's renamed inside the zip, then opened from it.
        QLineEdit *edit = tab->fileView()->findChild<QLineEdit *>();
        edit->setText("todo.txt");
        QTest::keyClick(edit, Qt::Key_Return);
        QTRY_COMPARE(namesIn(zip), QStringList({"docs/a.txt", "docs/todo.txt"}));
        QTRY_COMPARE(opened.size(), 1);
        QCOMPARE(QFileInfo(opened.first()).fileName(), QString("todo.txt"));
        FolderTab::setOpener({});
        qputenv("XDG_CACHE_HOME", before);
    }

    void emptyFilesOpenByTheirName()
    {
        // The desktop's tools call an empty file "empty" and offer nothing
        // (or a browser) for it; it opens with what its name says it is.
        FakeApps apps;
        QTemporaryDir dir;
        write(dir.path() + "/New Text File.txt", "");
        QVERIFY(FolderTab::openFile(dir.path() + "/New Text File.txt"));
        QCOMPARE(apps.started.size(), 1);
        QVERIFY(apps.started.first().first.contains(dir.path() + "/New Text File.txt"));
        // A text program (the editor, in a terminal), not the web browser.
        QVERIFY(!apps.started.first().first.contains("web"));
    }

    void applicationsWithTheSameNameAreToldApart()
    {
        auto app = [](const char *id, const char *name, const char *exec) {
            Applications::App a;
            a.id = id;
            a.name = name;
            a.exec = exec;
            return a;
        };
        // Two "Document Viewer"s, by the last word of their ids; the rest
        // keep their names.
        QCOMPARE(Applications::labels({app("org.gnome.Evince.desktop", "Document Viewer", "evince %U"),
                                       app("org.gnome.Papers.desktop", "Document Viewer", "papers %U"),
                                       app("gimp.desktop", "GNU Image Manipulation Program", "gimp-3.0 %U")}),
                 QStringList({"Document Viewer (Evince)", "Document Viewer (Papers)", "GNU Image Manipulation Program"}));
        // Ids that end alike: the programs instead.
        QCOMPARE(Applications::labels({app("viewer.desktop", "Viewer", "/usr/bin/qview %f"),
                                       app("org.example.Viewer.desktop", "viewer", "\"image viewer\" %f")}),
                 QStringList({"Viewer (qview)", "viewer (image viewer)"}));
    }

    void applicationsOpenFiles()
    {
        FakeApps apps;
        QCOMPARE(idsOf(Applications::all()), QStringList({"editor.desktop", "single.desktop", "kde-tool.desktop", "viewer.desktop", "web.desktop"}));
        QCOMPARE(Applications::byId("viewer.desktop").name, QString("Viewer"));
        QVERIFY(!Applications::byId("gone.desktop").isValid());
        // The default first, then by name; hidden-from-menus ones still open files.
        QCOMPARE(idsOf(Applications::forType("image/png")),
                 QStringList({"single.desktop", "quiet.desktop", "viewer.desktop", "web.desktop"}));
        QCOMPARE(Applications::defaultFor("image/png").id, QString("single.desktop"));
        // Added associations count; a CSV is plain text too.
        QVERIFY(idsOf(Applications::forType("text/csv")).contains("viewer.desktop"));
        QVERIFY(idsOf(Applications::forType("text/csv")).contains("editor.desktop"));

        QTemporaryDir dir;
        const QString a = dir.path() + "/a b.png", b = dir.path() + "/c.png", t = dir.path() + "/n.txt";
        write(a, "x");
        write(b, "y");
        write(t, "z");
        QCOMPARE(idsOf(Applications::forFiles({a, t})), QStringList({"single.desktop", "viewer.desktop"}));
        // One file at a time, quoted program name kept whole.
        const Applications::App single = Applications::byId("single.desktop");
        QCOMPARE(Applications::commands(single, {a, b}),
                 QList<QStringList>({{"single tool", "--open", a}, {"single tool", "--open", b}}));
        QCOMPARE(Applications::commands(Applications::byId("viewer.desktop"), {a, b}),
                 QList<QStringList>({{"viewer", "--new", a, b}}));
        QCOMPARE(Applications::commands(Applications::byId("web.desktop"), {a}),
                 QList<QStringList>({{"web", QUrl::fromLocalFile(a).toString(QUrl::FullyEncoded)}}));
        QVERIFY(Applications::commands(Applications::byId("web.desktop"), {a}).first().last().contains("a%20b.png"));
        // Terminal ones go through the terminal.
        QVERIFY(Applications::launch(Applications::byId("editor.desktop"), {t}));
        QCOMPARE(apps.started.last().first, QStringList({"xdg-terminal-exec", "vim", t}));
        QCOMPARE(apps.started.last().second, dir.path());

        // Grouped by default application.
        const auto groups = Applications::byDefaultApp({a, t, b});
        QCOMPARE(groups.size(), 2);
        QCOMPARE(groups.at(0).first.id, QString("single.desktop"));
        QCOMPARE(groups.at(0).second, QStringList({a, b}));

        // Setting a default keeps the rest of the file.
        QVERIFY(Applications::setDefault("viewer.desktop", "image/png"));
        QVERIFY(Applications::setDefault("editor.desktop", "text/html"));
        QCOMPARE(Applications::defaultFor("image/png").id, QString("viewer.desktop"));
        const QString list = QString::fromUtf8(read(apps.config.path() + "/mimeapps.list"));
        QVERIFY(list.contains("[Added Associations]\ntext/plain=viewer.desktop;"));
        QVERIFY(list.contains("image/png=viewer.desktop;\ntext/html=editor.desktop;"));
        QCOMPARE(list.count("[Default Applications]"), 1);
    }

    void windowsOpenWith()
    {
        FakeApps apps;
        QVERIFY(Applications::setDefault("viewer.desktop", "image/png"));
        QTemporaryDir dir;
        write(dir.path() + "/a.png", "x");
        write(dir.path() + "/b.png", "y");
        write(dir.path() + "/c.txt", "z");
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 3);
        tab->selectNames({"a.png", "b.png"});
        QTRY_COMPARE(tab->selectedCount(), 2);
        // FCMD-22: both pictures in one window of their application.
        w.openSelection(tab);
        QCOMPARE(apps.started.size(), 1);
        QCOMPARE(apps.started.first().first.mid(0, 2), QStringList({"viewer", "--new"}));
        QCOMPARE(apps.started.first().first.size(), 4);
        apps.started.clear();
        // Open With lists the applications, the default first.
        QMenu *menu = w.contextMenu(true);
        QMenu *with = nullptr;
        for (QAction *a : menu->actions())
            if (a->menu() && a->text() == "Open With")
                with = a->menu();
        QVERIFY(with);
        QVERIFY(menuEntry(with, "Viewer (default)"));
        QAction *web = menuEntry(with, "Web");
        QVERIFY(web);
        QVERIFY(menuEntry(with, "Open With…"));
        web->trigger();
        delete menu;
        QCOMPARE(apps.started.size(), 1);
        QCOMPARE(apps.started.first().first.first(), QString("web"));
        apps.started.clear();
        // Any application, made the default.
        tab->selectNames({"c.txt"});
        QTRY_COMPARE(tab->selectedCount(), 1);
        QVERIFY(w.chooseApplication([](OpenWithDialog *dialog) {
            QTest::keyClicks(dialog->filter(), "sing");
            QVERIFY(dialog->defaultChoice());
            dialog->defaultChoice()->setChecked(true);
            dialog->accept();
        }));
        QCOMPARE(apps.started.first().first.first(), QString("single tool"));
        QCOMPARE(Applications::defaultFor("text/plain").id, QString("single.desktop"));
        QVERIFY(!w.chooseApplication([](OpenWithDialog *dialog) { dialog->reject(); }));
    }

    void windowsOpenWithInsideArchives()
    {
        // Open With on a file inside a zip takes it out first, as Enter
        // does, and opens that copy in the program picked (it was missing).
        Archives::clearCache();
        FakeApps apps;
        QTemporaryDir dir;
        QTemporaryDir cache;
        const QByteArray before = qgetenv("XDG_CACHE_HOME");
        qputenv("XDG_CACHE_HOME", cache.path().toUtf8());
        const auto restore = qScopeGuard([before] { qputenv("XDG_CACHE_HOME", before); });
        QVERIFY(makeArchive(dir.path() + "/box.zip", "zip", {{"c.txt", "inside"}, {"d/", {}}}));
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        tab->openPath(canonical(dir.path()) + "/box.zip");
        QTRY_COMPARE(tab->itemCount(), 2);
        QVERIFY(tab->isInArchive());
        tab->selectNames({"c.txt"});
        QTRY_COMPARE(tab->selectedCount(), 1);
        QMenu *menu = w.contextMenu(true);
        QMenu *with = nullptr;
        for (QAction *a : menu->actions())
            if (a->menu() && a->text() == "Open With")
                with = a->menu();
        QVERIFY(with);
        QAction *first = with->actions().value(0);
        QVERIFY(first && !first->menu() && first->text() != "Open With…");
        first->trigger();
        delete menu;
        QTRY_COMPARE_WITH_TIMEOUT(apps.started.size(), 1, 5000);
        const QString copy = apps.started.first().first.last();
        QVERIFY2(copy.startsWith(cache.path()), qPrintable(copy));
        QCOMPARE(read(copy), QByteArray("inside"));
        apps.started.clear();
        // The Open With… window too.
        QVERIFY(w.chooseApplication([](OpenWithDialog *dialog) {
            QTest::keyClicks(dialog->filter(), "sing");
            dialog->accept();
        }));
        QTRY_COMPARE_WITH_TIMEOUT(apps.started.size(), 1, 5000);
        QCOMPARE(apps.started.first().first.first(), QString("single tool"));
        QCOMPARE(read(apps.started.first().first.last()), QByteArray("inside"));
        // A folder isn't offered it.
        tab->selectNames({"d"});
        QTRY_COMPARE(tab->selectedCount(), 1);
        menu = w.contextMenu(true);
        for (QAction *a : menu->actions())
            QVERIFY(!(a->menu() && a->text() == "Open With"));
        delete menu;
    }

    void windowsMakeLinks()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/from");
        QDir().mkpath(dir.path() + "/to");
        write(dir.path() + "/from/a.txt", "a");
        write(dir.path() + "/from/b.txt", "b");
        const QString base = canonical(dir.path());
        MainWindow w(dir.path() + "/from");
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 2);
        tab->selectNames({"a.txt"});
        QTRY_COMPARE(tab->selectedCount(), 1);
        // No other side yet.
        QVERIFY(!w.linkSelection(FileOperation::LinkType::Symbolic));
        QVERIFY(tab->statusText().contains("no other side"));
        w.setDual(true);
        FolderTab *other = w.display(1)->currentTab();
        other->openPath(dir.path() + "/to");
        QTRY_COMPARE(other->currentPath(), base + "/to");
        w.activateSide(0);
        OperationRunner *runner = w.linkSelection(FileOperation::LinkType::Relative);
        QVERIFY(runner);
        runner->setQuiet(true);
        QTRY_VERIFY(QFileInfo(base + "/to/a.txt").isSymLink());
        QCOMPARE(QFile::symLinkTarget(base + "/to/a.txt"), base + "/from/a.txt");
        QCOMPARE(QString::fromLocal8Bit(QFileInfo(base + "/to/a.txt").readSymLink().toLocal8Bit()), QString("../from/a.txt"));
        tab->selectNames({"b.txt"});
        QTRY_COMPARE(tab->selectedCount(), 1);
        runner = w.linkSelection(FileOperation::LinkType::Hard);
        QVERIFY(runner);
        runner->setQuiet(true);
        QTRY_VERIFY(QFileInfo::exists(base + "/to/b.txt"));
        QVERIFY(!QFileInfo(base + "/to/b.txt").isSymLink());
        struct stat st;
        QVERIFY(::stat(QFile::encodeName(base + "/from/b.txt").constData(), &st) == 0);
        QCOMPARE(int(st.st_nlink), 2);
        // Somewhere chosen.
        QDir().mkpath(dir.path() + "/elsewhere");
        runner = w.linkSelection(FileOperation::LinkType::Symbolic, dir.path() + "/elsewhere");
        QVERIFY(runner);
        runner->setQuiet(true);
        QTRY_VERIFY(QFileInfo(dir.path() + "/elsewhere/b.txt").isSymLink());
        QCOMPARE(QFileInfo(dir.path() + "/elsewhere/b.txt").readSymLink(), base + "/from/b.txt");
    }

    void trashPutsBackAndEmpties()
    {
        const FakeHome home;
        const QString trash = home.path() + "/.local/share/Trash";
        QDir().mkpath(trash + "/files");
        QDir().mkpath(trash + "/info");
        // A second trash, as on a USB stick, with paths relative to its top.
        const QString stick = home.path() + "/stick";
        const QString stickTrash = stick + "/.Trash-" + QString::number(getuid());
        QDir().mkpath(stickTrash + "/files");
        QDir().mkpath(stickTrash + "/info");
        write(stickTrash + "/files/photo.jpg", "jpg");
        write(stickTrash + "/info/photo.jpg.trashinfo", "[Trash Info]\nPath=DCIM/photo.jpg\nDeletionDate=2026-01-02T03:04:05\n");
        Trash::setFolders({trash, stickTrash});

        const QString work = home.path() + "/work";
        QDir().mkpath(work + "/docs/inner");
        write(work + "/a b.txt", "a");
        write(work + "/b.txt", "bb");
        write(work + "/docs/inner/c.txt", "c");
        for (const QString &name : {"a b.txt", "b.txt", "docs"}) {
            QVERIFY(QFile::moveToTrash(work + "/" + name));
            QTest::qWait(1100); // a second apart, to sort by
        }
        QVERIFY(QFileInfo::exists(trash + "/files/docs"));
        QList<Trash::Item> items = Trash::items();
        QCOMPARE(items.size(), 4);
        QCOMPARE(Trash::count(), 4);
        QCOMPARE(items.at(0).originalPath, work + "/docs");
        QVERIFY(items.at(0).isDir);
        QCOMPARE(items.at(1).originalPath, work + "/b.txt");
        QCOMPARE(items.at(1).size, 2);
        QCOMPARE(items.at(2).originalPath, work + "/a b.txt");
        QCOMPARE(items.at(3).originalPath, stick + "/DCIM/photo.jpg");
        QCOMPARE(items.at(3).deleted, QDateTime(QDate(2026, 1, 2), QTime(3, 4, 5)));

        // Back where it was; a name taken since gets (2); a folder that's
        // gone is made again.
        write(work + "/a b.txt", "new");
        QString to;
        QVERIFY(Trash::restore(items.at(2), &to));
        QCOMPARE(to, work + "/a b (2).txt");
        QCOMPARE(read(to), QByteArray("a"));
        QVERIFY(!QFileInfo::exists(items.at(2).info));
        QVERIFY(Trash::restore(items.at(3), &to));
        QCOMPARE(to, stick + "/DCIM/photo.jpg");
        // A folder's line in directorysizes goes with it.
        write(trash + "/directorysizes", "12 1700000000 docs\n5 1700000000 other\n");
        QVERIFY(::chmod(QFile::encodeName(trash + "/files/docs/inner").constData(), 0500) == 0);
        QVERIFY(Trash::remove(items.at(0)));
        QVERIFY(!QFileInfo::exists(trash + "/files/docs"));
        QCOMPARE(read(trash + "/directorysizes"), QByteArray("5 1700000000 other\n"));
        QCOMPARE(Trash::items().size(), 1);
        // Emptying takes everything, leftovers too.
        write(trash + "/files/orphan", "o");
        QVERIFY(Trash::empty().isEmpty());
        QCOMPARE(Trash::count(), 0);
        QVERIFY(QDir(trash + "/files").isEmpty());
        QVERIFY(!QFileInfo::exists(trash + "/directorysizes"));
        Trash::setFolders({});
    }

    void windowsShowTheTrash()
    {
        const FakeHome home;
        const QString trash = home.path() + "/.local/share/Trash";
        QDir().mkpath(trash + "/files");
        QDir().mkpath(trash + "/info");
        Trash::setFolders({trash});
        const QString work = home.path() + "/work";
        QDir().mkpath(work);
        write(work + "/a.txt", "a");
        write(work + "/b.txt", "b");
        write(work + "/c.txt", "c");
        for (const QString &name : {"a.txt", "b.txt", "c.txt"})
            QVERIFY(QFile::moveToTrash(work + "/" + name));
        MainWindow w(work);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 0);
        QPointer<TrashDialog> dialog = w.showTrash();
        QCOMPARE(dialog->shown().size(), 3);
        QCOMPARE(dialog->status(), QString("3 items, 3 bytes in files"));
        dialog->select({work + "/a.txt"});
        QCOMPARE(dialog->restoreSelected(), QStringList({work + "/a.txt"}));
        QCOMPARE(dialog->status(), QString("Put back in ~/work."));
        // Picked out in the list.
        QTRY_COMPARE(tab->selectedPaths(), QStringList({canonical(work) + "/a.txt"}));
        QStringList asked;
        TrashDialog::setConfirm([&](const QString &question) {
            asked << question;
            return false;
        });
        dialog->select({work + "/b.txt"});
        QVERIFY(!dialog->deleteSelected());
        QCOMPARE(dialog->shown().size(), 2);
        TrashDialog::setConfirm([&](const QString &question) {
            asked << question;
            return true;
        });
        QVERIFY(dialog->deleteSelected());
        QCOMPARE(dialog->shown().size(), 1);
        QCOMPARE(asked.size(), 2);
        // File → Empty Trash… asks, then empties.
        QSignalSpy emptied(dialog.data(), &TrashDialog::emptied);
        // Sleeping once the jobs are done waits for it too (CFG-08).
        Jobs::instance()->setAfterwards(Jobs::Afterwards::Sleep);
        QCOMPARE(w.showTrash(true), dialog.data());
        QVERIFY(!AfterJobs::countdown());
        QVERIFY(emptied.wait());
        QVERIFY(AfterJobs::countdown());
        AfterJobs::cancel();
        QCOMPARE(asked.last(), QString("Delete all 1 items in the trash for good?"));
        QCOMPARE(dialog->status(), QString("The trash is empty."));
        TrashDialog::setConfirm({});
        Trash::setFolders({});
        dialog->close();
    }

    void windowsGoToLinkTargets()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        QDir().mkpath(base + "/real/inner");
        QDir().mkpath(base + "/links");
        write(base + "/real/file.txt", "x");
        QVERIFY(QFile::link(base + "/real/file.txt", base + "/links/to-file"));
        QVERIFY(QFile::link("../real/inner", base + "/links/to-folder"));
        QVERIFY(QFile::link(base + "/nowhere", base + "/links/broken"));
        write(base + "/links/plain.txt", "p");
        MainWindow w(base + "/links");
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 4);
        tab->selectNames({"plain.txt"});
        QTRY_COMPARE(tab->selectedCount(), 1);
        QVERIFY(!w.goToLinkTarget());
        QVERIFY(tab->statusText().contains("Select a link"));
        tab->selectNames({"broken"});
        QTRY_COMPARE(tab->selectedCount(), 1);
        QVERIFY(!w.goToLinkTarget());
        QVERIFY(tab->statusText().contains("isn't there"));
        tab->selectNames({"to-file"});
        QTRY_COMPARE(tab->selectedCount(), 1);
        QVERIFY(w.goToLinkTarget());
        QTRY_COMPARE(tab->currentPath(), base + "/real");
        QTRY_COMPARE(tab->selectedPaths(), QStringList({base + "/real/file.txt"}));
        // A folder: its parent, with it picked out rather than gone into.
        tab->goBack();
        QTRY_COMPARE(tab->currentPath(), base + "/links");
        QTRY_COMPARE(tab->itemCount(), 4);
        tab->selectNames({"to-folder"});
        QTRY_COMPARE(tab->selectedCount(), 1);
        QVERIFY(w.goToLinkTarget());
        QTRY_COMPARE(tab->currentPath(), base + "/real");
        QTRY_COMPARE(tab->selectedPaths(), QStringList({base + "/real/inner"}));
    }

    void windowsMouseGoesBackAndForward()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        QDir().mkpath(base + "/one");
        QDir().mkpath(base + "/two");
        MainWindow w(base + "/one");
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->currentPath(), base + "/one");
        tab->openPath(base + "/two");
        QTRY_COMPARE(tab->currentPath(), base + "/two");
        // The side button over the location bar, not just the list.
        QWidget *bar = tab->breadcrumb();
        const QPointF at(5, 5);
        QMouseEvent back(QEvent::MouseButtonPress, at, bar->mapToGlobal(at), Qt::BackButton, Qt::BackButton, Qt::NoModifier);
        QApplication::sendEvent(bar, &back);
        QTRY_COMPARE(tab->currentPath(), base + "/one");
        QMouseEvent forward(QEvent::MouseButtonPress, at, bar->mapToGlobal(at), Qt::ForwardButton, Qt::ForwardButton, Qt::NoModifier);
        QApplication::sendEvent(bar, &forward);
        QTRY_COMPARE(tab->currentPath(), base + "/two");
        // Shift+wheel only once it's turned on.
        QWidget *list = tab->fileView()->viewport();
        auto wheel = [&](int delta) {
            QWheelEvent event(at, list->mapToGlobal(at), {}, QPoint(0, delta), Qt::NoButton, Qt::ShiftModifier,
                              Qt::NoScrollPhase, false);
            QApplication::sendEvent(list, &event);
        };
        wheel(120);
        QTest::qWait(100);
        QCOMPARE(tab->currentPath(), base + "/two");
        TabOptions options = w.tabOptions();
        options.shiftWheelHistory = true;
        w.setTabOptions(options);
        // Touchpad steps add up to a notch.
        wheel(60);
        QTest::qWait(50);
        QCOMPARE(tab->currentPath(), base + "/two");
        wheel(60);
        QTRY_COMPARE(tab->currentPath(), base + "/one");
        wheel(-120);
        QTRY_COMPARE(tab->currentPath(), base + "/two");
    }

    void instanceOpensWhatOthersAsk()
    {
        QCOMPARE(Instance::pathOf("file:///tmp/a%20b/c.txt", "/home"), QString("/tmp/a b/c.txt"));
        QCOMPARE(Instance::pathOf("docs/../x", "/home/me"), QString("/home/me/x"));
        QCOMPARE(Instance::pathOf("/abs/", "/home/me"), QString("/abs"));
        QTemporaryDir config;
        QSettings settings(config.path() + "/c.conf", QSettings::IniFormat);
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        QDir().mkpath(base + "/one");
        QDir().mkpath(base + "/two");
        write(base + "/two/a.txt", "a");
        write(base + "/two/b.txt", "b");
        ListerManager manager(&settings);
        Instance instance(&manager);
        // A folder: a window on it.
        MainWindow *w = instance.open({base + "/one"});
        QVERIFY(w);
        QTRY_COMPARE(w->activeTab()->currentPath(), base + "/one");
        // A file: its folder, with it picked out.
        w = instance.open({"file://" + base + "/two/a.txt"});
        QTRY_COMPARE(w->activeTab()->currentPath(), base + "/two");
        QTRY_COMPARE(w->activeTab()->selectedPaths(), QStringList({base + "/two/a.txt"}));
        // Show these items: their folder, with all of them picked out.
        w = instance.showItems({"file://" + base + "/two/a.txt", "file://" + base + "/two/b.txt"});
        QTRY_COMPARE(w->activeTab()->currentPath(), base + "/two");
        QTRY_COMPARE(w->activeTab()->selectedPaths().size(), 2);
        // And their properties.
        w = instance.showItemProperties({"file://" + base + "/two/b.txt"});
        auto *properties = w->findChild<PropertiesDialog *>();
        QVERIFY(properties);
        QTRY_COMPARE(properties->value("size"), QString("1 bytes"));
        QCOMPARE(manager.windows().size(), 4);
        for (MainWindow *window : manager.windows())
            window->close();
    }

    void theServiceFileStartsCargoHatchForShowInFolder()
    {
        // NAV-22: the file D-Bus reads; tests/activation.sh runs it.
        QTemporaryDir dir;
        Instance::setServiceFolder(dir.path() + "/services");
        auto restore = qScopeGuard([] { Instance::setServiceFolder({}); });
        const QString file = Instance::serviceFile();
        QCOMPARE(file, dir.path() + "/services/org.freedesktop.FileManager1.service");
        const QString text = Instance::serviceText("/opt/My Apps/CargoHatch.AppImage", {"--config", "/a/b.ini"});
        QVERIFY2(text.contains("\n[D-BUS Service]\nName=org.freedesktop.FileManager1\n"), qPrintable(text));
        QVERIFY2(text.contains("\nExec=\"/opt/My Apps/CargoHatch.AppImage\" --config /a/b.ini --service\n"),
                 qPrintable(text));
        QVERIFY(text.startsWith("# Written by CargoHatch"));
        QCOMPARE(Instance::argumentsFor({}), QStringList());
        QCOMPARE(Instance::argumentsFor(Instance::defaultConfigFile()), QStringList());
        QCOMPARE(Instance::argumentsFor(dir.path() + "/x.ini"), QStringList({"--config", dir.path() + "/x.ini"}));

        QVERIFY(Instance::installService("/usr/bin/cargohatch"));
        QCOMPARE(read(file), Instance::serviceText("/usr/bin/cargohatch").toUtf8());
        // At start: rewritten when the program has moved, gone when not wanted.
        Instance::syncService(true, "/home/me/CargoHatch.AppImage");
        QCOMPARE(read(file), Instance::serviceText("/home/me/CargoHatch.AppImage").toUtf8());
        Instance::syncService(false, "/home/me/CargoHatch.AppImage");
        QVERIFY(!QFileInfo::exists(file));

        // Another program's file is never replaced or removed.
        const QByteArray theirs = "[D-BUS Service]\nName=org.freedesktop.FileManager1\nExec=/usr/bin/other\n";
        write(file, theirs);
        QVERIFY(Instance::installService("/usr/bin/cargohatch"));
        Instance::syncService(true, "/usr/bin/cargohatch");
        QCOMPARE(read(file), theirs);
        Instance::syncService(false, "/usr/bin/cargohatch");
        Instance::removeService();
        QCOMPARE(read(file), theirs);
    }

    void listShowsAParentItem()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        QDir().mkpath(base + "/top/sub");
        write(base + "/top/a.txt", "a");
        write(base + "/top/.hidden", "h");
        MainWindow w(base + "/top");
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 2);
        TabOptions options = w.tabOptions();
        options.parentItem = true;
        w.setTabOptions(options);
        FileModel *model = tab->model();
        QTRY_VERIFY(model->hasParentItem());
        // It isn't one of the folder's items, and can't be selected.
        QTRY_COMPARE(tab->itemCount(), 2);
        const int up = model->rowOf("..");
        QCOMPARE(model->text(up, Column::Name), QString(".."));
        QVERIFY(!(model->flags(model->index(up, 0)) & Qt::ItemIsSelectable));
        tab->selectAll();
        QCOMPARE(toSet(tab->selectedPaths()), QSet<QString>({base + "/top/a.txt", base + "/top/sub"}));
        // First, whichever way the list is sorted.
        auto *proxy = qobject_cast<QSortFilterProxyModel *>(tab->fileView()->model());
        QVERIFY(proxy);
        for (Qt::SortOrder order : {Qt::AscendingOrder, Qt::DescendingOrder}) {
            proxy->sort(int(Column::Name), order);
            QCOMPARE(proxy->index(0, 0).data().toString(), QString(".."));
        }
        // Hidden files and filters leave it alone, and the counts stay right.
        tab->openFilterBar();
        QTest::keyClicks(tab->filterBar()->editor(), "zzz");
        QTRY_COMPARE(tab->itemCount(), 0);
        QCOMPARE(proxy->rowCount(), 1);
        QTest::keyClick(tab->filterBar()->editor(), Qt::Key_A, Qt::ControlModifier);
        QTest::keyClick(tab->filterBar()->editor(), Qt::Key_Backspace);
        QTRY_COMPARE(tab->itemCount(), 2);
        QCOMPARE(tab->hiddenCount(), 1);
        // Opening it goes up, with the folder we came from picked out.
        tab->fileView()->setCurrentIndex(proxy->index(0, 0));
        QTest::keyClick(tab->fileView(), Qt::Key_Return);
        QTRY_COMPARE(tab->currentPath(), base);
        // Not at /.
        tab->openPath("/");
        QTRY_COMPARE(tab->currentPath(), QString("/"));
        QTRY_VERIFY(!tab->model()->isLoading());
        QVERIFY(!tab->model()->hasParentItem());
        tab->openPath(base + "/top");
        QTRY_VERIFY(tab->model()->hasParentItem());
        options.parentItem = false;
        w.setTabOptions(options);
        QTRY_VERIFY(!tab->model()->hasParentItem());
        QTRY_COMPARE(tab->itemCount(), 2);
    }

    void listSaysWhyAFolderCantBeRead()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        QDir().mkpath(base + "/shut/inner");
        QDir().mkpath(base + "/going");
        write(base + "/shut/a.txt", "a");
        QVERIFY(::chmod(QFile::encodeName(base + "/shut").constData(), 0) == 0);
        MainWindow w(base);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 2);
        // Gone into, with the reason in the list.
        QVERIFY(tab->openPath(base + "/shut"));
        QTRY_COMPARE(tab->readError(), QString("You don't have permission to see what's in this folder."));
        QCOMPARE(tab->currentPath(), base + "/shut");
        // One inside it can't even be looked at: gone into too, not called
        // missing (as a share that's dropped isn't).
        QVERIFY(tab->openPath(base + "/shut/inner"));
        QTRY_COMPARE(tab->currentPath(), base + "/shut/inner");
        QTRY_COMPARE(tab->readError(), QString("You don't have permission to see what's in this folder."));
        QVERIFY(tab->openPath(base + "/shut"));
        QTRY_COMPARE(tab->currentPath(), base + "/shut");
        // Sorted out, Try Again shows it.
        QVERIFY(::chmod(QFile::encodeName(base + "/shut").constData(), 0755) == 0);
        tab->retryRead();
        QTRY_COMPARE(tab->itemCount(), 2);
        QVERIFY(tab->readError().isEmpty());
        // A folder taken away while it's shown says so.
        QVERIFY(tab->openPath(base + "/going"));
        QTRY_COMPARE(tab->currentPath(), base + "/going");
        QTRY_VERIFY(!tab->model()->isLoading());
        QVERIFY(QDir(base + "/going").removeRecursively());
        QTRY_COMPARE(tab->readError(), QString("This folder isn't there any more."));
        // Go Up leaves it, and the panel with it.
        tab->goUp();
        QTRY_COMPARE(tab->currentPath(), base);
        QVERIFY(tab->readError().isEmpty());
    }

    void textSizeReachesEveryListAndIsKept()
    {
        QCOMPARE(TextSize::bigger(100), 110);
        QCOMPARE(TextSize::smaller(100), 90);
        QCOMPARE(TextSize::bigger(200), 200);
        QCOMPARE(TextSize::smaller(80), 80);
        QTemporaryDir dir;
        write(dir.path() + "/a.txt", "a");
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        const qreal normal = QApplication::font().pointSizeF();
        {
            ListerManager manager(&settings);
            MainWindow *w = manager.openDefault(dir.path());
            FolderTab *tab = w->activeTab();
            QHeaderView *header = tab->detailsView()->header();
            const int nameWidth = header->sectionSize(int(Column::Name));
            TabOptions options = w->tabOptions();
            options.textSize = 150;
            w->setTabOptions(options);
            QCOMPARE(tab->detailsView()->font().pointSizeF(), normal * 1.5);
            QCOMPARE(tab->detailsView()->iconSize(), QSize(24, 24));
            QVERIFY(header->sectionSize(int(Column::Name)) > nameWidth);
            QCOMPARE(w->windowTree()->view()->font().pointSizeF(), normal * 1.5);
            // A tab opened later starts at the size.
            FolderTab *later = w->display(0)->addTab(dir.path());
            QCOMPARE(later->detailsView()->font().pointSizeF(), normal * 1.5);
        }
        // Kept for next time, and Normal Text Size puts it back.
        {
            ListerManager manager(&settings);
            QCOMPARE(manager.tabOptions().textSize, 150);
            MainWindow *w = manager.openDefault(dir.path());
            QCOMPARE(w->activeTab()->detailsView()->font().pointSizeF(), normal * 1.5);
            TabOptions options = w->tabOptions();
            options.textSize = 100;
            w->setTabOptions(options);
            QCOMPARE(w->activeTab()->detailsView()->font().pointSizeF(), normal);
            // Ctrl+wheel, a notch up over the list.
            w->show();
            QVERIFY(QTest::qWaitForWindowExposed(w));
            QWidget *viewport = w->activeTab()->detailsView()->viewport();
            const QPointF at = viewport->rect().center();
            QWheelEvent wheel(at, viewport->mapToGlobal(at), {}, {0, 120}, Qt::NoButton, Qt::ControlModifier,
                              Qt::NoScrollPhase, false);
            QApplication::sendEvent(viewport, &wheel);
            QCOMPARE(w->tabOptions().textSize, 110);
        }
    }

    void writeFailuresSayWhy()
    {
        // Qt's own reason is "Unknown error" when a drive fills up part way
        // through a file; the system's (errno) is the useful one.
        QFile file;
        errno = ENOSPC;
        QCOMPARE(FileOpsDetail::writeError(file), QString("the drive is full"));
        errno = EACCES;
        QCOMPARE(FileOpsDetail::writeError(file), QString::fromLocal8Bit(std::strerror(EACCES)));
        // Qt's reason, when it has a real one, wins.
        QFile missing("/nonexistent/folder/file");
        QVERIFY(!missing.open(QIODevice::WriteOnly));
        errno = 0;
        QCOMPARE(FileOpsDetail::writeError(missing), missing.errorString());
        // A stick pulled out (or a share dropped) part way: the folder the
        // file was going into has gone, and that's the reason given.
        errno = ENOENT;
        QCOMPARE(FileOpsDetail::writeError(missing, "/nonexistent/folder/file"),
                 QString("the drive or folder it was going to isn't there any more"));
        QTemporaryDir dir;
        errno = ENOENT;
        QCOMPARE(FileOpsDetail::writeError(missing, dir.path() + "/file"), missing.errorString());
    }

    void everyKeyDoesOneThing()
    {
        QTemporaryDir dir;
        MainWindow w(canonical(dir.path()));
        QHash<QKeySequence, QStringList> owners;
        for (QAction *action : w.findChildren<QAction *>()) {
            if (action->shortcutContext() == Qt::WidgetShortcut)
                continue;
            for (const QKeySequence &key : action->shortcuts())
                owners[key] << (action->text().isEmpty() ? action->objectName() : action->text());
        }
        // Redo's standard key is Ctrl+Shift+Z on many desktops, where it was
        // listed twice and so did nothing.
        QVERIFY(owners.contains(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z)));
        for (auto it = owners.cbegin(); it != owners.cend(); ++it)
            QVERIFY2(it.value().size() == 1, qPrintable(it.key().toString() + ": " + it.value().join(", ")));
    }

    void testControlSeesAndDrivesTheWindow()
    {
        auto run = [](const QString &line) { return QJsonDocument::fromJson(TestControl::run(line)).object(); };
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        write(base + "/one.txt", "1");
        write(base + "/two words.txt", "2");
        QSettings settings(base + "/c.conf", QSettings::IniFormat);
        ListerManager manager(&settings);
        MainWindow *w = manager.openDefault(base);
        w->show();
        QVERIFY(QTest::qWaitForWindowActive(w));
        QTRY_COMPARE(w->activeTab()->detailsView()->model()->rowCount(w->activeTab()->detailsView()->rootIndex()), 2);

        // What's shown: the windows, the rows of the list and the menus.
        const QJsonObject windows = run("windows");
        QVERIFY(windows["ok"].toBool());
        QCOMPARE(windows["windows"].toArray().first().toObject()["class"].toString(), QString("MainWindow"));
        const QJsonObject items = run("items #fileDetails");
        QCOMPARE(items["columns"].toArray().first().toObject()["title"].toString(), QString("Name"));
        QStringList names;
        for (const QJsonValue item : items["items"].toArray())
            names << item.toObject()["text"].toArray().first().toString();
        QCOMPARE(names, QStringList({"one.txt", "two words.txt"}));
        // And what resting the pointer on a row would show.
        FileModel::setDetailTips(true);
        const QString tip = run("items #fileDetails")["items"].toArray().first().toObject()["tip"].toString();
        FileModel::setDetailTips(false);
        QVERIFY2(tip.startsWith("one.txt\n") && tip.contains("Size: "), qPrintable(tip));
        QStringList paths;
        for (const QJsonValue action : run("actions")["actions"].toArray())
            paths << action.toObject()["path"].toString();
        QVERIFY(paths.contains("View/Bigger Text"));
        QVERIFY(run("widgets main")["widgets"].toArray().size() > 10);

        // Commands and keys are queued, then happen.
        QVERIFY(run("trigger \"View/Bigger Text\"")["queued"].toBool());
        QTRY_COMPARE(w->tabOptions().textSize, 110);
        QVERIFY(run("key Ctrl+0 #fileDetails")["ok"].toBool());
        QTRY_COMPARE(w->tabOptions().textSize, 100);
        QVERIFY(run("clickitem #fileDetails \"two words.txt\"")["ok"].toBool());
        QTRY_COMPARE(w->activeTab()->selectedPaths(), QStringList({base + "/two words.txt"}));
        // A double click opens a folder.
        QDir().mkpath(base + "/inner");
        QTRY_VERIFY(run("clickitem #fileDetails inner double")["ok"].toBool());
        QTRY_COMPARE(w->activeTab()->currentPath(), base + "/inner");

        // Grabs come from the program itself.
        QVERIFY(run("grab " + base + "/shot.png main")["ok"].toBool());
        QVERIFY(!QImage(base + "/shot.png").isNull());

        // A wide checkbox is clicked on its box, not past its label.
        {
            QCheckBox wide("Short", w);
            wide.setGeometry(0, 0, 600, 24);
            wide.show();
            QVERIFY(run("click w" + QString::number(quintptr(&wide), 16))["ok"].toBool());
            QTRY_VERIFY(wide.isChecked());
        }

        // A window waiting for an answer keeps input from the one behind it.
        {
            QMessageBox question(QMessageBox::Question, "Waiting", "Well?", QMessageBox::Ok, w);
            question.setWindowModality(Qt::WindowModal);
            question.open();
            QTRY_VERIFY(QApplication::activeModalWidget() == &question);
            QVERIFY(!run("clickitem #fileDetails one.txt")["ok"].toBool());
            QVERIFY(run("click modal")["ok"].toBool());
            question.close();
        }

        // Mistakes are answered, not ignored.
        QVERIFY(!run("trigger \"View/No Such Thing\"")["ok"].toBool());
        QVERIFY(!run("key F2 #nothing")["ok"].toBool());
        QVERIFY(!run("frobnicate")["ok"].toBool());
    }

    void brokenPicturesSaySoPlainly()
    {
        QTemporaryDir dir;
        QImage picture(400, 300, QImage::Format_RGB32);
        picture.fill(Qt::darkCyan);
        QVERIFY(picture.save(dir.filePath("good.jpg"), "jpg"));
        QFile good(dir.filePath("good.jpg"));
        QVERIFY(good.open(QIODevice::ReadOnly));
        const QByteArray bytes = good.readAll();
        // Cut inside its header: Qt knows it's a JPEG but can't read it.
        QFile cut(dir.filePath("cut.jpg"));
        QVERIFY(cut.open(QIODevice::WriteOnly));
        cut.write(bytes.left(300));
        cut.close();
        const QString damaged =
            QStringLiteral("This picture couldn't be read. The file may be damaged, or not finished downloading.");
        const Preview header = Preview::load(cut.fileName());
        QCOMPARE(header.kind, Preview::Kind::Error);
        QCOMPARE(header.error, damaged);
        // Nothing a JPEG reader recognises at all.
        write(dir.filePath("noise.jpg"), QByteArray(500, 'x'));
        const Preview noise = Preview::load(dir.filePath("noise.jpg"));
        QCOMPARE(noise.note, damaged);
    }

    void emptyListSaysWhy()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        QDir().mkpath(base + "/empty");
        QDir().mkpath(base + "/secret");
        write(base + "/secret/.hidden", "h");
        write(base + "/full.txt", "f");
        MainWindow w(base);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 3);
        QVERIFY(tab->emptyNote().isEmpty());
        QVERIFY(tab->openPath(base + "/empty"));
        QTRY_COMPARE(tab->emptyNote(),
                     QString("This folder is empty\nDrag files here or paste them, or press F7 to make a folder."));
        // A file arriving takes it away, and going leaves it gone.
        write(base + "/empty/new.txt", "n");
        QTRY_VERIFY(tab->emptyNote().isEmpty());
        QVERIFY(tab->openPath(base + "/secret"));
        QTRY_COMPARE(tab->emptyNote(), QString("Only hidden items are here\nView → Show Hidden Files shows them."));
        QVERIFY(tab->openPath(base));
        QTRY_COMPARE(tab->itemCount(), 3);
        QVERIFY(tab->emptyNote().isEmpty());
    }

    void listRenamesOnASlowSecondClick()
    {
        QTemporaryDir dir;
        write(dir.path() + "/a.txt", "a");
        write(dir.path() + "/b.txt", "b");
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 2);
        QAbstractItemView *view = tab->fileView();
        view->setFocus();
        auto nameOf = [&](const QString &name) {
            auto *proxy = view->model();
            for (int row = 0; row < proxy->rowCount(); ++row)
                if (proxy->index(row, 0).data().toString() == name)
                    return view->visualRect(proxy->index(row, 0)).center();
            return QPoint();
        };
        auto editing = [&] { return view->findChild<QLineEdit *>() && view->findChild<QLineEdit *>()->isVisible(); };
        const int wait = QApplication::doubleClickInterval() + 300;
        // Off at first: clicking a selected name does nothing more.
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, nameOf("a.txt"));
        QTest::qWait(wait);
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, nameOf("a.txt"));
        QTest::qWait(wait);
        QVERIFY(!editing());
        TabOptions options = w.tabOptions();
        options.clickToRename = true;
        w.setTabOptions(options);
        // On: the second, slow click renames.
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, nameOf("b.txt"));
        QTest::qWait(wait);
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, nameOf("b.txt"));
        QTRY_VERIFY(editing());
        QTest::keyClick(view->findChild<QLineEdit *>(), Qt::Key_Escape);
        QTRY_VERIFY(!editing());
        // A double-click opens rather than renames.
        QStringList opened;
        FolderTab::setOpener([&](const QString &path) {
            opened << path;
            return true;
        });
        QTest::qWait(wait);
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, nameOf("b.txt"));
        QTest::mouseDClick(view->viewport(), Qt::LeftButton, {}, nameOf("b.txt"));
        QTest::qWait(wait);
        QVERIFY(!editing());
        QCOMPARE(opened.size(), 1);
        FolderTab::setOpener({});
        // Clicking another item only selects it.
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, nameOf("a.txt"));
        QTest::qWait(wait);
        QVERIFY(!editing());
        QCOMPARE(tab->selectedCount(), 1);
        options.clickToRename = false;
        w.setTabOptions(options);
    }

    void listOpensOnASingleClick()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkdir("inside");
        write(dir.path() + "/inside/deeper.txt", "x");
        write(dir.path() + "/a.txt", "a");
        write(dir.path() + "/b.txt", "b");
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 3);
        QAbstractItemView *view = tab->fileView();
        view->setFocus();
        auto nameOf = [&](const QString &name) {
            auto *proxy = view->model();
            for (int row = 0; row < proxy->rowCount(); ++row)
                if (proxy->index(row, 0).data().toString() == name)
                    return view->visualRect(proxy->index(row, 0)).center();
            return QPoint();
        };
        QStringList opened;
        FolderTab::setOpener([&](const QString &path) {
            opened << path;
            return true;
        });
        const int wait = QApplication::doubleClickInterval() + 100;
        // Off at first: a click selects.
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, nameOf("a.txt"));
        QTest::qWait(wait);
        QVERIFY(opened.isEmpty());
        QCOMPARE(tab->selectedPaths(), QStringList{dir.path() + "/a.txt"});

        TabOptions options = w.tabOptions();
        options.singleClickOpens = true;
        w.setTabOptions(options);
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, nameOf("b.txt"));
        QTRY_COMPARE(opened, QStringList{dir.path() + "/b.txt"});
        // Ctrl still only selects.
        QTest::qWait(wait);
        QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::ControlModifier, nameOf("a.txt"));
        QTest::qWait(wait);
        QCOMPARE(opened.size(), 1);
        QCOMPARE(tab->selectedCount(), 2);
        // A double-click out of habit opens the folder once, not what's
        // under the pointer inside it as well. (A real double-click starts
        // as a click.)
        const QPoint inside = nameOf("inside");
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, inside);
        QTest::mouseDClick(view->viewport(), Qt::LeftButton, {}, inside);
        QTRY_COMPARE(tab->currentPath(), canonical(dir.path() + "/inside"));
        QTest::qWait(wait);
        QCOMPARE(tab->currentPath(), canonical(dir.path() + "/inside"));
        QCOMPARE(opened.size(), 1);
        FolderTab::setOpener({});
        options.singleClickOpens = false;
        w.setTabOptions(options);
    }

    void listShowsDetailsInToolTips()
    {
        QTemporaryDir dir;
        write(dir.path() + "/notes.txt", "hello");
        QDir(dir.path()).mkdir("folder");
        FileModel model;
        model.setFolder(dir.path());
        QTRY_COMPARE(model.rowCount(), 2);
        auto tip = [&](const QString &name) {
            for (int row = 0; row < model.rowCount(); ++row)
                if (model.index(row, 0).data().toString() == name)
                    return model.index(row, 0).data(Qt::ToolTipRole).toString();
            return QString("missing");
        };
        // Off at first.
        QVERIFY(tip("notes.txt").isEmpty());
        FileModel::setDetailTips(true);
        const QString text = tip("notes.txt");
        FileModel::setDetailTips(false);
        QVERIFY(text.startsWith("notes.txt\n"));
        QVERIFY(text.contains(QMimeDatabase().mimeTypeForName("text/plain").comment()));
        QVERIFY(text.contains(FileModel::sizeText(5)));
        QVERIFY(text.contains("Modified: "));
        QVERIFY(tip("folder").isEmpty());
    }

    void renameGoesOnToTheNextItem()
    {
        QTemporaryDir dir;
        for (const char *name : {"a1.txt", "a2.txt", "a3.txt"})
            write(dir.path() + "/" + name, "x");
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 3);
        QAbstractItemView *view = tab->fileView();
        auto editor = [&]() -> QLineEdit * {
            QLineEdit *e = view->findChild<QLineEdit *>();
            return e && e->isVisible() ? e : nullptr;
        };
        tab->selectNames({"a1.txt"});
        QTRY_COMPARE(tab->selectedCount(), 1);
        tab->startRename();
        QTRY_VERIFY(editor());
        QTRY_COMPARE(editor()->selectedText(), QString("a1"));
        QTest::keyClicks(editor(), "x1");
        // Down renames and goes on to what came next, though x1 sorts last now.
        QTest::keyClick(editor(), Qt::Key_Down);
        QVERIFY(QFileInfo::exists(dir.path() + "/x1.txt"));
        QTRY_VERIFY(editor() && editor()->text() == "a2.txt");
        // The cursor is where it was, after the second character.
        QTRY_COMPARE(editor()->cursorPosition(), 2);
        QVERIFY(!editor()->hasSelectedText());
        QCOMPARE(tab->selectedPaths().size(), 1);
        QVERIFY(tab->selectedPaths().first().endsWith("/a2.txt"));
        QTest::keyClick(editor(), Qt::Key_Backspace);
        QTest::keyClick(editor(), Qt::Key_Backspace);
        QTest::keyClicks(editor(), "x2");
        QTest::keyClick(editor(), Qt::Key_Tab);
        QTRY_VERIFY(editor() && editor()->text() == "a3.txt");
        // Up goes back the other way, renaming nothing if nothing changed.
        QTest::keyClick(editor(), Qt::Key_Up);
        QTRY_VERIFY(!editor());
        QVERIFY(QFileInfo::exists(dir.path() + "/a3.txt"));
        // A name that's taken stays in the editor, with the reason shown.
        tab->selectNames({"x2.txt"});
        QTRY_COMPARE(tab->selectedCount(), 1);
        tab->startRename();
        QTRY_VERIFY(editor());
        editor()->selectAll();
        QTest::keyClicks(editor(), "x1.txt");
        QTest::keyClick(editor(), Qt::Key_Tab);
        QVERIFY(editor());
        QVERIFY(tab->statusText().contains("x1.txt"));
        QTest::keyClick(editor(), Qt::Key_Escape);
        QTRY_VERIFY(!editor());
        QVERIFY(QFileInfo::exists(dir.path() + "/x2.txt"));
    }

    void treeRenamesDeletesAndCreatesFolders()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        QDir().mkpath(base + "/old/inner");
        QDir().mkpath(base + "/doomed");
        MainWindow w(base + "/old/inner");
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->currentPath(), base + "/old/inner");
        // Renamed: the tab inside follows it.
        const QString name = "new";
        QVERIFY(w.renameFolder(base + "/old", &name));
        QVERIFY(QFileInfo(base + "/new/inner").isDir());
        QTRY_COMPARE(tab->currentPath(), base + "/new/inner");
        const QString taken = "doomed";
        QVERIFY(!w.renameFolder(base + "/new", &taken));
        QVERIFY(!w.renameFolder(QDir::homePath(), &taken));
        // F2 in the tree asks for the name.
        w.setTreeShown(true);
        QTRY_COMPARE(w.windowTree()->currentPath(), base + "/new/inner");
        FolderTreeView *view = w.windowTree()->view();
        QTRY_VERIFY(view->currentIndex().isValid());
        QTimer::singleShot(0, this, [] {
            QWidget *modal = QApplication::activeModalWidget();
            QVERIFY(modal);
            auto *edit = modal->findChild<QLineEdit *>();
            QCOMPARE(edit->selectedText(), QString("inner"));
            edit->setText("renamed");
            QMetaObject::invokeMethod(modal, "accept");
        });
        view->setFocus();
        QTest::keyClick(view, Qt::Key_F2);
        QTRY_VERIFY(QFileInfo(base + "/new/renamed").isDir());
        QTRY_COMPARE(tab->currentPath(), base + "/new/renamed");
        // F7 makes a folder inside the tree's folder, not the tab's.
        tab->openPath(base);
        QTRY_COMPARE(tab->currentPath(), base);
        QTimer::singleShot(0, this, [] {
            QWidget *modal = QApplication::activeModalWidget();
            QVERIFY(modal);
            modal->findChild<QLineEdit *>()->setText("made");
            QMetaObject::invokeMethod(modal, "accept");
        });
        w.createFolder(base + "/new");
        QVERIFY(QFileInfo(base + "/new/made").isDir());
        // Deleting, without asking here.
        TabOptions options = w.tabOptions();
        options.confirmDelete = false;
        w.setTabOptions(options);
        OperationRunner *runner = w.deletePaths({base + "/doomed"}, true);
        QVERIFY(runner);
        runner->setQuiet(true);
        QTRY_VERIFY(!QFileInfo::exists(base + "/doomed"));
        QVERIFY(!w.deletePaths({QDir::homePath()}, true));
        QVERIFY(!w.deletePaths({"/"}, true));
    }

    // --- Find (FIND-01, FIND-03, FIND-06, LST-11) -------------------------

    void findFilesMatchesNames()
    {
        QTemporaryDir dir;
        const QString d = dir.path();
        QDir(d).mkpath("Holiday Photos/beach");
        QDir(d).mkpath("node_modules/photos");
        QDir(d).mkpath(".cache/photos");
        write(d + "/Holiday Photos/beach/photo 1.JPG", "x");
        write(d + "/Résumé.txt", "x");
        write(d + "/report 2024.pdf", "x");
        write(d + "/2024 tax report.ods", "x");
        write(d + "/node_modules/photos/a.js", "x");
        FindQuery q;
        // Every word, in any order, any case.
        q.name = "report 2024";
        QCOMPARE(foundNames(q, d), QStringList({"2024 tax report.ods", "report 2024.pdf"}));
        q.nameMode = FindQuery::NameMode::AnyWord;
        q.name = "tax résumé";
        // Accents are ignored by default, in the name and in what's typed.
        QCOMPARE(foundNames(q, d), QStringList({"2024 tax report.ods", "Résumé.txt"}));
        q.ignoreAccents = false;
        q.name = "resume";
        QCOMPARE(foundNames(q, d), QStringList());
        q = {};
        q.nameMode = FindQuery::NameMode::Wildcards;
        q.name = "*.jpg; *.pdf";
        QCOMPARE(foundNames(q, d), QStringList({"Holiday Photos/beach/photo 1.JPG", "report 2024.pdf"}));
        q.nameCase = true;
        QCOMPARE(foundNames(q, d), QStringList({"report 2024.pdf"}));
        q = {};
        q.nameMode = FindQuery::NameMode::Regex;
        q.name = "^\\d{4} ";
        QCOMPARE(foundNames(q, d), QStringList({"2024 tax report.ods"}));
        q.name = "([";
        q.folders = {d};
        QVERIFY(!q.error().isEmpty());
        // Folders and files apart; names left out aren't gone into; hidden
        // folders are left alone unless asked for.
        q = {};
        q.name = "photo";
        QCOMPARE(foundNames(q, d), QStringList({"Holiday Photos", "Holiday Photos/beach/photo 1.JPG",
                                                "node_modules/photos"}));
        q.kind = FindQuery::Kind::Folders;
        q.exclude = "node_modules; *.tmp";
        QCOMPARE(foundNames(q, d), QStringList({"Holiday Photos"}));
        q.hidden = true;
        QCOMPARE(foundNames(q, d), QStringList({".cache/photos", "Holiday Photos"}));
        q.kind = FindQuery::Kind::Files;
        q.hidden = false;
        QCOMPARE(foundNames(q, d), QStringList({"Holiday Photos/beach/photo 1.JPG"}));
        q.subfolders = false;
        QCOMPARE(foundNames(q, d), QStringList());
        // An empty name finds everything there.
        q = {};
        q.subfolders = false;
        QCOMPARE(foundNames(q, d).size(), 5);
        q.folders = {};
        QVERIFY(!q.error().isEmpty());
    }

    // --- What a tab shows for now (FILT-04, 05, 08, SEL-07) ---------------

    void tabsHideAndShowForNow()
    {
        QTemporaryDir dir;
        const QString d = dir.path();
        QDir(d).mkpath("folder/below");
        for (const char *name : {"a.jpg", "b.PNG", "c.txt", "README", ".dot", "Thumbs.db", "spare.o"})
            write(d + '/' + name, "x");
        write(d + "/folder/z.txt", "x");
        FolderTab tab(d);
        GlobalFilter global;
        global.hideNames = true;
        global.files = "*.o";
        global.never = "desktop.ini; thumbs.DB";
        tab.setGlobalFilter(global);
        const auto shown = [&] {
            QStringList names;
            for (int row = 0; row < tab.proxy()->rowCount(); ++row)
                names << tab.proxy()->index(row, 0).data().toString();
            names.sort();
            return names;
        };
        const auto waitFor = [&](const QStringList &names) { return QTest::qWaitFor([&] { return shown() == names; }); };
        QVERIFY(waitFor({"README", "a.jpg", "b.PNG", "c.txt", "folder"}));
        // FILT-04: what's never shown isn't counted as hidden either.
        QCOMPARE(tab.hiddenCount(), 2);
        QVERIFY(tab.bannerText().isEmpty());

        // FILT-05: everything but the names never shown.
        tab.setShowEverything(true);
        QCOMPARE(shown(), QStringList({".dot", "README", "a.jpg", "b.PNG", "c.txt", "folder", "spare.o"}));
        QCOMPARE(tab.hiddenCount(), 0);
        QVERIFY(!tab.bannerText().isEmpty());
        // It stays from folder to folder, and the button turns it off.
        QVERIFY(tab.openPath(d + "/folder"));
        QVERIFY(waitFor({"below", "z.txt"}));
        QVERIFY(tab.showsEverything());
        QVERIFY(tab.goBack());
        QVERIFY(waitFor({".dot", "README", "a.jpg", "b.PNG", "c.txt", "folder", "spare.o"}));
        tab.findChild<QFrame *>("listBanner")->findChild<QPushButton *>()->click();
        QCOMPARE(shown(), QStringList({"README", "a.jpg", "b.PNG", "c.txt", "folder"}));
        QVERIFY(tab.bannerText().isEmpty());
        global.showHidden = true;
        tab.setGlobalFilter(global);
        QVERIFY(shown().contains(".dot"));
        QVERIFY(!shown().contains("Thumbs.db"));
        global.showHidden = false;
        tab.setGlobalFilter(global);

        // FILT-08: by kind or extension, whatever the case; folders stay.
        tab.setTypeFilter({"type:picture"});
        QCOMPARE(shown(), QStringList({"a.jpg", "b.PNG", "folder"}));
        QCOMPARE(tab.filteredOutCount(), 2);
        QVERIFY(tab.bannerText().contains("Pictures"));
        tab.setTypeFilter({"ext:png", "ext:"});
        QCOMPARE(shown(), QStringList({"README", "b.PNG", "folder"}));
        // The filter bar narrows that down further.
        tab.openFilterBar();
        QTest::keyClicks(tab.filterBar()->editor(), "e");
        QTRY_COMPARE(shown(), QStringList({"README", "folder"}));
        tab.filterBar()->close();
        QCOMPARE(shown(), QStringList({"README", "b.PNG", "folder"}));
        tab.unhide();
        QCOMPARE(shown().size(), 5);

        // SEL-07: by hand, both ways round, one after the other.
        tab.selectNames({"a.jpg", "c.txt"});
        tab.hideSelected(true);
        QCOMPARE(shown(), QStringList({"README", "b.PNG", "folder"}));
        QCOMPARE(tab.selectedCount(), 0);
        QVERIFY(tab.bannerText().contains("2"));
        tab.selectNames({"README"});
        tab.hideSelected(false);
        QCOMPARE(shown(), QStringList({"README"}));
        // A new file isn't one of them.
        write(d + "/new.txt", "x");
        QVERIFY(waitFor({"README", "new.txt"}));
        tab.unhide();
        QCOMPARE(shown().size(), 6);
        // With nothing selected, hiding the rest would hide everything.
        tab.selectNone();
        tab.hideSelected(false);
        QCOMPARE(shown().size(), 6);
        // Another folder starts afresh.
        tab.selectNames({"folder"});
        tab.hideSelected(false);
        tab.setTypeFilter({"type:text"});
        QVERIFY(tab.openPath(d + "/folder"));
        QVERIFY(waitFor({"below", "z.txt"}));
        QVERIFY(tab.bannerText().isEmpty());

        // FILT-04 in the window and the settings.
        GlobalFilterDialog dialog(global);
        QVERIFY(dialog.filter() == global);
        dialog.findChild<QLineEdit *>("neverShown")->setText("*.cache");
        QCOMPARE(dialog.filter().never, QString("*.cache"));
        QSettings settings(d + "/c.conf", QSettings::IniFormat);
        TabOptions options;
        options.filter = global;
        options.save(settings);
        QVERIFY(TabOptions::load(settings).filter == global);
    }

    void selectsByFilterAndLikeness()
    {
        using W = FileFilter::What;
        using O = FileFilter::Op;
        using Act = SelectFilterDialog::Action;
        QTemporaryDir dir;
        const QString d = dir.path() + "/files";
        QDir(d).mkpath("sub.jpg");
        const QDateTime now = QDateTime::currentDateTime();
        const std::tuple<const char *, int, int> files[] = {
            {"a.jpg", 10, 5}, {"b.JPG", 300, 1}, {"b.raw", 300, 1}, {"c.txt", 20, 40}, {"d.txt", 2, 41}};
        for (const auto &[name, size, days] : files) {
            write(d + '/' + name, QByteArray(size, 'x'));
            QFile f(d + '/' + name);
            QVERIFY(f.open(QIODevice::ReadWrite));
            QVERIFY(f.setFileTime(now.addDays(-days), QFileDevice::FileModificationTime));
        }
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        MainWindow w(d, &settings);
        w.show();
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 6);
        const auto names = [&] {
            QStringList list;
            for (const auto &item : tab->selectedItems())
                list << item.first;
            list.sort();
            return list;
        };

        // SEL-04.
        QCOMPARE(tab->selectExtreme(FolderTab::Extreme::Newest), 2);
        QCOMPARE(names(), QStringList({"b.JPG", "b.raw"}));
        QCOMPARE(tab->selectExtreme(FolderTab::Extreme::Oldest), 1);
        QCOMPARE(names(), QStringList({"d.txt"}));
        QCOMPARE(tab->selectExtreme(FolderTab::Extreme::Largest), 2);
        QCOMPARE(tab->selectExtreme(FolderTab::Extreme::Smallest), 1);
        QCOMPARE(names(), QStringList({"d.txt"}));

        // SEL-06.
        tab->selectNames({"a.jpg"});
        QCOMPARE(tab->selectSimilar(FolderTab::Similar::Extension), 2);
        QCOMPARE(names(), QStringList({"a.jpg", "b.JPG"}));
        tab->selectNames({"c.txt", "a.jpg"});
        QCOMPARE(tab->selectSimilar(FolderTab::Similar::Type), 4);
        tab->selectNames({"b.raw"});
        tab->sortBy(Column::Name, false);
        tab->selectSimilar(FolderTab::Similar::Sorted);
        QCOMPARE(names(), QStringList({"b.JPG", "b.raw"}));
        tab->selectNames({"b.raw"});
        tab->sortBy(Column::Size, true);
        tab->selectSimilar(FolderTab::Similar::Sorted);
        QCOMPARE(names(), QStringList({"b.JPG", "b.raw"}));
        tab->selectNames({"sub.jpg"});
        tab->selectSimilar(FolderTab::Similar::Extension);
        QCOMPARE(names(), QStringList({"sub.jpg"}));

        // SEL-08, here and in another folder that has some of them.
        tab->selectNames({"a.jpg", "c.txt"});
        QVERIFY(w.saveSelection("Mine / now"));
        tab->selectNone();
        QVERIFY(!w.saveSelection("Nothing"));
        QCOMPARE(w.savedSelections(), QStringList({"Mine / now"}));
        QVERIFY(w.restoreSelection("Mine / now"));
        QCOMPARE(names(), QStringList({"a.jpg", "c.txt"}));
        QVERIFY(QFile::remove(d + "/c.txt"));
        QTRY_COMPARE(tab->itemCount(), 5);
        tab->selectNone();
        QVERIFY(w.restoreSelection("Mine / now"));
        QCOMPARE(names(), QStringList({"a.jpg"}));
        w.removeSelection("Mine / now");
        QVERIFY(!w.restoreSelection("Mine / now"));

        // SEL-03, through the window, each way.
        const auto choose = [&](const FileFilter &filter, Act action) {
            QTimer::singleShot(0, &w, [&w, filter, action] {
                auto *dialog = w.findChild<SelectFilterDialog *>();
                QVERIFY(dialog);
                dialog->editor()->setFilter(filter);
                dialog->setAction(action);
                dialog->accept();
                // Anything it doesn't match leaves the window open.
                QTimer::singleShot(3000, dialog, [dialog] { dialog->QDialog::reject(); });
            });
            w.selectByFilter();
        };
        const FileFilter big = group(O::All, {rule(W::Size, O::AtLeast, {}, 100)});
        const FileFilter text = group(O::All, {rule(W::Content, O::Contains, "xxxxx")});
        choose(big, Act::SelectOnly);
        QCOMPARE(names(), QStringList({"b.JPG", "b.raw"}));
        choose(text, Act::Select);
        QCOMPARE(names(), QStringList({"a.jpg", "b.JPG", "b.raw"}));
        choose(big, Act::Deselect);
        QCOMPARE(names(), QStringList({"a.jpg"}));
        choose(big, Act::Hide);
        QCOMPARE(tab->itemCount(), 3);
        tab->unhide();
        choose(big, Act::ShowOnly);
        QCOMPARE(tab->itemCount(), 2);
        tab->unhide();
        QCOMPARE(tab->itemCount(), 5);
        // It opens with what was used last.
        SelectFilterDialog again({}, &settings);
        QCOMPARE(again.filter(), big);
        QCOMPARE(again.action(), Act::ShowOnly);
        // Nothing to find says so, and stays.
        again.accept();
        QTRY_VERIFY(again.findChild<QLabel *>("filterError")->text().contains("Nothing"));
        QCOMPARE(again.result(), 0);
    }

    // --- The mouse in the list (SEL-13, SEL-14) ---

    void powerModeButtonsSelect()
    {
        using Action = ListMouseOptions::Action;
        QTemporaryDir dir;
        for (const char *name : {"a", "b", "c", "d", "e", "f"})
            write(dir.path() + '/' + name, "x");
        QDir(dir.path()).mkdir("folder");
        QSettings settings(dir.path() + "/.c.conf", QSettings::IniFormat);
        MainWindow w(dir.path(), &settings);
        w.resize(900, 600);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 7);
        tab->setViewMode(ViewFormat::Mode::Power);
        QAbstractItemView *view = tab->fileView();
        QWidget *port = view->viewport();
        const auto at = [&](const QString &name) {
            for (int row = 0; row < tab->proxy()->rowCount(); ++row)
                if (tab->proxy()->index(row, 0).data(Qt::EditRole).toString() == name)
                    return view->visualRect(tab->proxy()->index(row, 0)).center();
            return QPoint(-1, -1);
        };
        const auto selected = [&] {
            QString names;
            for (const QString &path : tab->selectedPaths())
                names += QFileInfo(path).fileName();
            std::sort(names.begin(), names.end());
            return names;
        };
        const auto drag = [&](Qt::MouseButton button, const QString &from, const QString &to) {
            QTest::mousePress(port, button, {}, at(from));
            QMouseEvent move(QEvent::MouseMove, QPointF(at(to)), QPointF(port->mapToGlobal(at(to))), Qt::NoButton, button, {});
            QApplication::sendEvent(port, &move);
            QTest::mouseRelease(port, button, {}, at(to));
        };
        int menus = 0, tabs = 0;
        disconnect(tab, &FolderTab::newTabRequested, nullptr, nullptr);
        connect(tab, &FolderTab::newTabRequested, tab, [&] { ++tabs; });
        // Not the window's own menu, which would wait for an answer.
        disconnect(tab, &FolderTab::contextMenuRequested, nullptr, nullptr);
        connect(tab, &FolderTab::contextMenuRequested, tab, [&] { ++menus; });
        const auto rightClick = [&](const QString &name, Qt::KeyboardModifiers keys) {
            QTest::mousePress(port, Qt::RightButton, keys, at(name));
            QContextMenuEvent menu(QContextMenuEvent::Mouse, at(name), port->mapToGlobal(at(name)), keys);
            QApplication::sendEvent(port, &menu);
            QTest::mouseRelease(port, Qt::RightButton, keys, at(name));
        };

        // As it was: a click adds or removes. Shift takes the run.
        QTest::mouseClick(port, Qt::LeftButton, {}, at("b"));
        QTest::mouseClick(port, Qt::LeftButton, {}, at("a"));
        QCOMPARE(selected(), QString("ab"));
        QTest::mouseClick(port, Qt::LeftButton, {}, at("b"));
        QCOMPARE(selected(), QString("a"));
        QTest::mouseClick(port, Qt::LeftButton, Qt::ShiftModifier, at("d"));
        QCOMPARE(selected(), QString("abcd"));
        QTest::mouseClick(port, Qt::LeftButton, Qt::ShiftModifier, at("e"));
        QCOMPARE(selected(), QString("abcde"));
        rightClick("a", {});
        QCOMPARE(menus, 1);
        QTest::mouseClick(port, Qt::MiddleButton, {}, at("folder"));
        QCOMPARE(tabs, 1);

        TabOptions options = w.tabOptions();
        options.mouse.left = Action::Add;
        options.mouse.middle = Action::Toggle;
        options.mouse.right = Action::Remove;
        w.setTabOptions(options);
        QVERIFY(TabOptions::load(settings).mouse == options.mouse);
        tab->selectNone();
        QTest::mouseClick(port, Qt::LeftButton, {}, at("b"));
        QTest::mouseClick(port, Qt::LeftButton, {}, at("b"));
        QCOMPARE(selected(), QString("b"));
        // Held and dragged, every item passed over.
        drag(Qt::LeftButton, "c", "f");
        QCOMPARE(selected(), QString("bcdef"));
        drag(Qt::RightButton, "d", "e");
        QCOMPARE(selected(), QString("bcf"));
        // Toggling goes the way it went for the first.
        drag(Qt::MiddleButton, "a", "d");
        QCOMPARE(selected(), QString("abcdf"));
        drag(Qt::MiddleButton, "a", "d");
        QCOMPARE(selected(), QString("f"));
        rightClick("f", {});
        QCOMPARE(selected(), QString());
        QCOMPARE(menus, 1);
        rightClick("f", Qt::ControlModifier);
        QCOMPARE(menus, 2);
        QTest::mouseClick(port, Qt::MiddleButton, {}, at("folder"));
        QCOMPARE(tabs, 1);
        // A double-click still opens the one clicked, once, and not the
        // others selected; the same with the buttons as they come.
        QStringList opened;
        FolderTab::setOpener([&](const QString &path) { opened << path; return true; });
        QTest::mouseClick(port, Qt::LeftButton, {}, at("a"));
        QTest::mouseDClick(port, Qt::LeftButton, {}, at("a"));
        QCOMPARE(opened, QStringList{canonical(dir.path()) + "/a"});
        options.mouse.left = Action::Toggle;
        w.setTabOptions(options);
        tab->selectNames({"c", "d"});
        QTest::mouseClick(port, Qt::LeftButton, {}, at("b"));
        QTest::mouseDClick(port, Qt::LeftButton, {}, at("b"));
        QCOMPARE(opened.size(), 2);
        QVERIFY(opened.last().endsWith("/b"));
        opened.removeLast();
        options.mouse.left = Action::Add;
        // A single click only selects in this mode, whatever it does in others.
        options.singleClickOpens = true;
        w.setTabOptions(options);
        QTest::qWait(QApplication::doubleClickInterval() + 100);
        QTest::mouseClick(port, Qt::LeftButton, {}, at("b"));
        QTest::qWait(50);
        QCOMPARE(opened.size(), 1);
        FolderTab::setOpener({});

        // Selecting one at a time, like the other modes.
        options.mouse = {};
        options.singleClickOpens = false;
        options.mouse.left = Action::Usual;
        w.setTabOptions(options);
        QTest::mouseClick(port, Qt::LeftButton, {}, at("c"));
        QCOMPARE(selected(), QString("c"));
        // In the other modes the buttons do what they always did.
        options.mouse.middle = options.mouse.right = Action::Add;
        w.setTabOptions(options);
        tab->setViewMode(ViewFormat::Mode::Details);
        rightClick("a", {});
        QCOMPARE(menus, 3);
        w.setTabOptions({});
    }

    void hoveringSelectsAndUnderlines()
    {
        QTemporaryDir dir;
        for (const char *name : {"a.txt", "b.txt", "c.txt", "d.txt"})
            write(dir.path() + '/' + name, "x");
        QSettings settings(dir.path() + "/.c.conf", QSettings::IniFormat);
        MainWindow w(dir.path(), &settings);
        w.resize(900, 600);
        w.show();
        w.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 4);
        TabOptions options = w.tabOptions();
        options.mouse.hoverSelect = 50;
        options.mouse.hoverUnderline = true;
        w.setTabOptions(options);
        for (auto mode : {ViewFormat::Mode::Details, ViewFormat::Mode::List}) {
            tab->setViewMode(mode);
            QAbstractItemView *view = tab->fileView();
            view->setFocus();
            const auto over = [&](int row) {
                const QPoint at = view->visualRect(tab->proxy()->index(row, 0)).center();
                QTest::mouseMove(view->viewport(), at);
                QMouseEvent move(QEvent::MouseMove, QPointF(at), QPointF(view->viewport()->mapToGlobal(at)), Qt::NoButton,
                                 Qt::NoButton, {});
                QApplication::sendEvent(view->viewport(), &move);
            };
            options.singleClickOpens = false;
            w.setTabOptions(options);
            tab->selectNone();
            over(0);
            QTest::qWait(150);
            QCOMPARE(tab->selectedCount(), 0); // only with single clicks
            options.singleClickOpens = true;
            w.setTabOptions(options);
            over(1);
            QTRY_COMPARE(tab->selectedPaths(), QStringList{canonical(dir.path()) + "/b.txt"});
            // Passing over doesn't.
            over(0);
            over(2);
            QTRY_COMPARE(tab->selectedPaths(), QStringList{canonical(dir.path()) + "/c.txt"});
            // What's selected isn't lost by resting on part of it.
            tab->selectNames({"a.txt", "b.txt"});
            over(0);
            QTest::qWait(150);
            QCOMPARE(tab->selectedCount(), 2);
        }
        // The name is underlined under the pointer, and only with a click
        // that opens. The cells are painted by themselves, so it doesn't
        // depend on where the pointer is.
        const auto painted = [&](QStyle::State state) {
            QAbstractItemView *view = tab->fileView();
            const QModelIndex index = tab->proxy()->index(0, 0);
            QStyleOptionViewItem option;
            option.initFrom(view->viewport());
            option.widget = view;
            option.rect = QRect(0, 0, 200, 40);
            option.state = QStyle::State_Enabled | state;
            QImage image(200, 40, QImage::Format_RGB32);
            image.fill(Qt::white);
            QPainter painter(&image);
            view->itemDelegate()->paint(&painter, option, index);
            return image;
        };
        for (auto mode : {ViewFormat::Mode::Details, ViewFormat::Mode::List, ViewFormat::Mode::Tiles}) {
            tab->setViewMode(mode);
            const QImage with = painted(QStyle::State_MouseOver), apart = painted({});
            options.mouse.hoverUnderline = false;
            w.setTabOptions(options);
            QVERIFY(painted(QStyle::State_MouseOver) != with);
            QCOMPARE(painted({}), apart);
            options.mouse.hoverUnderline = true;
            w.setTabOptions(options);
        }
        w.setTabOptions({});
    }

    void draggingAcrossNamesSelects()
    {
        QTemporaryDir dir;
        for (const char *name : {"a.txt", "b.txt", "c.txt", "d.txt"})
            write(dir.path() + '/' + name, "x");
        FolderTab tab(dir.path());
        tab.resize(700, 500);
        tab.show();
        QVERIFY(QTest::qWaitForWindowExposed(&tab));
        QTRY_COMPARE(tab.itemCount(), 4);
        for (auto mode : {ViewFormat::Mode::Details, ViewFormat::Mode::Tiles}) {
            tab.setViewMode(mode);
            QAbstractItemView *view = tab.fileView();
            // On the name itself, where a press would start a drag.
            const auto name = [&](int row) {
                const QRect r = view->visualRect(tab.proxy()->index(row, 0));
                return QPoint(r.left() + 30, r.center().y());
            };
            tab.selectNone();
            QTest::mousePress(view->viewport(), Qt::LeftButton, {}, name(0));
            QVERIFY(view->dragEnabled());
            QTest::mouseRelease(view->viewport(), Qt::LeftButton, {}, name(0));
            tab.selectNone();
            ListMouseOptions options;
            options.lassoNames = true;
            ListMouse::setOptions(options);
            QTest::mousePress(view->viewport(), Qt::LeftButton, {}, name(0));
            QVERIFY(!view->dragEnabled());
            for (int row : {0, 1, 1}) {
                const QPoint at = name(row) + QPoint(20, 3);
                QMouseEvent move(QEvent::MouseMove, QPointF(at), QPointF(view->viewport()->mapToGlobal(at)), Qt::NoButton,
                                 Qt::LeftButton, {});
                QApplication::sendEvent(view->viewport(), &move);
            }
            QTest::mouseRelease(view->viewport(), Qt::LeftButton, {}, name(1));
            QCOMPARE(tab.selectedCount(), 2);
            // What's selected is dragged.
            QTest::mousePress(view->viewport(), Qt::LeftButton, {}, name(1));
            QVERIFY(view->dragEnabled());
            QTest::mouseRelease(view->viewport(), Qt::LeftButton, {}, name(1));
            ListMouse::setOptions({});
        }
    }

    // --- Filtered copies, moves and deletes (FILT-07, COPY-12, DEL-07) ----

    void filteredFilesArePickedFirst()
    {
        using W = FileFilter::What;
        using O = FileFilter::Op;
        // Undo puts copies in the trash: one of its own.
        const FakeHome dir;
        QDir().mkpath(dir.path() + "/.local/share");
        const QString d = dir.path() + "/from", to = dir.path() + "/to";
        for (const char *f : {"one/deep", "two", "node_modules/x", "photos.jpg", "bare"})
            QDir(d).mkpath(f);
        QDir().mkpath(to);
        write(d + "/one/a.jpg", "1");
        write(d + "/one/deep/a.jpg", "22");
        write(d + "/two/A.JPG", "333");
        write(d + "/two/a (2).jpg", "4444");
        write(d + "/two/notes.txt", "x");
        write(d + "/node_modules/x/skip.jpg", "x");
        write(d + "/photos.jpg/inside.txt", "x");
        QVERIFY(QFile::link(d + "/two", d + "/one/link.jpg"));
        const FileFilter jpg = group(O::All, {rule(W::Name, O::Wildcards, "*.jpg")});
        const FileFilter::Matcher matcher(jpg);
        FilterScan::Options options;
        options.exclude = "node_modules; .git";
        const auto found = [&](const FilterScan &scan) {
            QStringList list;
            for (const FilterScan::File &f : scan.files)
                list << f.path.mid(d.size() + 1) + '>' + f.folder + '>' + f.newName;
            list.sort();
            return list;
        };
        // Folders that match aren't picked, nor links followed.
        QCOMPARE(found(FilterScan::of({d + "/one", d + "/two", d + "/node_modules", d + "/photos.jpg"}, matcher, options)),
                 QStringList({"one/a.jpg>one>", "one/deep/a.jpg>one/deep>", "one/link.jpg>one>", "two/A.JPG>two>",
                              "two/a (2).jpg>two>"}));
        options.subfolders = false;
        QCOMPARE(found(FilterScan::of({d + "/one", d + "/two/A.JPG"}, matcher, options)), QStringList({"two/A.JPG>>"}));
        // All into one folder: no two names alike, however they're made.
        options.subfolders = options.flatten = true;
        const FilterScan flat = FilterScan::of({d + "/one", d + "/two"}, matcher, options);
        QCOMPARE(flat.files.size(), 5);
        // In name order, so the numbers come out the same each time.
        QStringList order;
        for (const FilterScan::File &f : flat.files)
            order << f.path.mid(d.size() + 1);
        QCOMPARE(order, QStringList({"one/a.jpg", "one/deep/a.jpg", "one/link.jpg", "two/a (2).jpg", "two/A.JPG"}));
        QCOMPARE(flat.bytes, 10);
        QSet<QString> names;
        for (const FilterScan::File &f : flat.files)
            names.insert((f.newName.isEmpty() ? QFileInfo(f.path).fileName() : f.newName).toLower());
        QCOMPARE(names, QSet<QString>({"a.jpg", "a (2).jpg", "a (3).jpg", "a (4).jpg", "link.jpg"}));
        // The same file twice is one.
        QCOMPARE(FilterScan::of({d + "/one", d + "/one/a.jpg"}, matcher, options).files.size(), 3);
        // Items from sub-folders, as Flat View lists them, keep their
        // folders under the destination, whichever comes first.
        options.flatten = false;
        options.root = d;
        QCOMPARE(found(FilterScan::of({d + "/one/deep/a.jpg", d + "/two/A.JPG", d + "/one"}, matcher, options)),
                 QStringList({"one/a.jpg>one>", "one/deep/a.jpg>one/deep>", "one/link.jpg>one>", "two/A.JPG>two>"}));
        // All in one folder, they don't.
        options.flatten = true;
        QCOMPARE(found(FilterScan::of({d + "/one/deep/a.jpg", d + "/two/A.JPG"}, matcher, options)),
                 QStringList({"one/deep/a.jpg>>", "two/A.JPG>>A (2).JPG"}));
        options.root.clear();

        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        MainWindow w(d, &settings);
        w.show();
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 5);
        // Runs the window: looks, checks what it says, then goes ahead.
        QString said, button;
        bool defaultOk = false;
        QStringList listed;
        const auto act = [&](const std::function<OperationRunner *()> &start, const FileFilter &filter,
                             const FilterScan::Options &with) {
            QTimer::singleShot(0, &w, [&] {
                auto *dialog = w.findChild<FilteredFilesDialog *>();
                QVERIFY(dialog);
                dialog->editor()->setFilter(filter);
                dialog->setOptions(with);
                dialog->accept();
                QVERIFY(QTest::qWaitFor([&] { return !dialog->isWorking() && dialog->hasLooked(); }));
                auto *ok = dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
                // Changing anything means looking again.
                dialog->editor()->setFilter(filter);
                QVERIFY(!dialog->hasLooked());
                dialog->accept();
                QVERIFY(QTest::qWaitFor([&] { return !dialog->isWorking() && dialog->hasLooked(); }));
                said = dialog->findChild<QLabel *>("filterError")->text();
                button = ok->text();
                defaultOk = ok->isDefault() && dialog->focusWidget() == ok;
                listed.clear();
                auto *list = dialog->findChild<QListWidget *>("filterFound");
                for (int i = 0; i < list->count(); ++i)
                    listed << list->item(i)->text();
                listed.sort();
                dialog->accept();
            });
            OperationRunner *runner = start();
            if (!runner)
                return false;
            QSignalSpy done(runner, &OperationRunner::finished);
            return done.wait(5000);
        };

        // Copied with their folders; what isn't picked makes none.
        tab->selectNames({"one", "two", "node_modules", "bare"});
        options.flatten = false;
        QVERIFY(act([&] { return w.copyFiltered(false, to); }, jpg, options));
        QCOMPARE(button.remove('&'), QString("Copy 5 Files"));
        QVERIFY(defaultOk);
        QVERIFY(said.contains("5 files"));
        QVERIFY(listed.contains("one/deep/a.jpg"));
        QCOMPARE(read(to + "/one/deep/a.jpg"), QByteArray("22"));
        QCOMPARE(read(to + "/two/a (2).jpg"), QByteArray("4444"));
        QVERIFY(QFileInfo(to + "/one/link.jpg").isSymLink());
        QCOMPARE(QDir(to).entryList(QDir::AllEntries | QDir::NoDotAndDotDot), QStringList({"one", "two"}));
        QVERIFY(!QFileInfo::exists(to + "/two/notes.txt"));
        QVERIFY(QFileInfo::exists(d + "/one/a.jpg"));
        // It can be undone, folders and all. Sleeping once the jobs are
        // done waits for it too (CFG-08).
        Jobs::instance()->setAfterwards(Jobs::Afterwards::Sleep);
        QVERIFY(w.undo());
        QVERIFY(!AfterJobs::countdown());
        QTRY_VERIFY(AfterJobs::countdown());
        AfterJobs::cancel();
        QTRY_VERIFY(QDir(to).isEmpty());
        QVERIFY(QFileInfo::exists(d + "/one/a.jpg"));

        // Moved into one folder, every one of them still there, even with
        // everything set to be replaced without asking.
        TabOptions replace = w.tabOptions();
        replace.whenExists = WhenExistsNames::id(WhenExists::Replace);
        w.setTabOptions(replace);
        options.flatten = true;
        const FileFilter files = group(O::All, {rule(W::Name, O::Wildcards, "*.jpg"), rule(W::Kind, O::Is, "link", 0, true)});
        tab->selectNames({"one", "two"});
        QVERIFY(act([&] { return w.copyFiltered(true, to); }, files, options));
        QCOMPARE(button.remove('&'), QString("Move 4 Files"));
        QSet<QByteArray> texts;
        for (const QString &name : QDir(to).entryList(QDir::Files))
            texts.insert(read(to + '/' + name));
        QCOMPARE(texts, QSet<QByteArray>({"1", "22", "333", "4444"}));
        QVERIFY(!QFileInfo::exists(d + "/one/a.jpg"));
        QVERIFY(QFileInfo::exists(d + "/two/notes.txt"));
        QVERIFY(w.undo());
        QTRY_VERIFY(QFileInfo::exists(d + "/one/a.jpg") && QDir(to).entryList(QDir::Files).isEmpty());
        QCOMPARE(read(d + "/two/A.JPG"), QByteArray("333"));

        // Deleted: the files and not their folders. With nothing selected,
        // from everything here.
        tab->selectNone();
        options = {};
        options.exclude = "node_modules";
        QVERIFY(act([&] { return w.deleteFiltered(true); }, group(O::All, {rule(W::Name, O::Wildcards, "*.txt")}), options));
        QCOMPARE(button.remove('&'), QString("Delete 2 Files Permanently"));
        QVERIFY(!defaultOk);
        QVERIFY(!QFileInfo::exists(d + "/two/notes.txt"));
        QVERIFY(!QFileInfo::exists(d + "/photos.jpg/inside.txt"));
        QVERIFY(QFileInfo(d + "/photos.jpg").isDir());
        QVERIFY(QFileInfo::exists(d + "/two/A.JPG"));

        // Switched on for every copy and delete, F5 asks for the filter.
        QVERIFY(!w.filtersCopies() && !w.filtersDeletes());
        w.setFiltersDeletes(true);
        tab->selectNames({"two"});
        bool asked = false;
        QTimer::singleShot(0, &w, [&] {
            auto *dialog = w.findChild<FilteredFilesDialog *>();
            asked = dialog;
            // It starts with the filter used last.
            if (dialog) {
                QCOMPARE(dialog->filter().rules.first().text, QString("*.txt"));
                QCOMPARE(dialog->options().exclude, QString("node_modules"));
                dialog->reject();
            }
        });
        for (QAction *a : w.findChildren<QAction *>())
            if (a->shortcut() == QKeySequence(Qt::Key_Delete))
                a->trigger();
        QVERIFY(asked);
        QVERIFY(QFileInfo::exists(d + "/two/A.JPG"));
    }

    // --- Filters (FILT-06, FIND-02) ----------------------------------------

    void filterRulesDecide()
    {
        using W = FileFilter::What;
        using O = FileFilter::Op;
        QTemporaryDir dir;
        const QString d = dir.path();
        QDir(d).mkpath("folder/void");
        write(d + "/big.JPG", QByteArray(3000, 'x'));
        write(d + "/small.png", "x");
        write(d + "/notes.txt", "The Ünique word");
        write(d + "/blank.txt", "");
        write(d + "/run.sh", "#!/bin/sh\n");
        write(d + "/box.zip", "x");
        write(d + "/.dot", "x");
        QVERIFY(QFile::link(d + "/nowhere", d + "/broken"));
        QVERIFY(QFile::setPermissions(d + "/run.sh", QFile::ReadOwner | QFile::ExeOwner));
        const QDateTime now = QDateTime::currentDateTime();
        {
            QFile old(d + "/small.png");
            QVERIFY(old.open(QIODevice::ReadWrite));
            QVERIFY(old.setFileTime(now.addDays(-10), QFileDevice::FileModificationTime));
        }
        const QMimeDatabase mimes;
        const auto found = [&](const FileFilter &filter) {
            if (const QString wrong = filter.error(); !wrong.isEmpty())
                return QStringList{"error: " + wrong};
            const FileFilter::Matcher matcher(filter, {}, now);
            QStringList names;
            for (const QFileInfo &info :
                 QDir(d).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot))
                if (matcher.matches(FileModel::readEntry(info, mimes), info.filePath()))
                    names << info.fileName();
            names.sort();
            return names;
        };
        QCOMPARE(found({}).size(), 9);
        QCOMPARE(found(rule(W::Name, O::Wildcards, "*.jpg; *.png")), QStringList({"big.JPG", "small.png"}));
        FileFilter exact = rule(W::Name, O::Wildcards, "*.jpg");
        exact.matchCase = true;
        QCOMPARE(found(exact), QStringList());
        QCOMPARE(found(rule(W::Name, O::Contains, "o")), QStringList({".dot", "box.zip", "broken", "folder", "notes.txt"}));
        QCOMPARE(found(rule(W::Name, O::Regex, "^[bn].*t$")), QStringList({"blank.txt", "notes.txt"}));
        QCOMPARE(found(rule(W::Kind, O::Is, "folder")), QStringList({"folder"}));
        QCOMPARE(found(rule(W::Kind, O::Is, "link")), QStringList({"broken"}));
        QCOMPARE(found(rule(W::Type, O::Is, "picture")), QStringList({"big.JPG", "small.png"}));
        QCOMPARE(found(rule(W::Type, O::Is, "archive")), QStringList({"box.zip"}));
        QCOMPARE(found(rule(W::Type, O::Is, "program")), QStringList({"run.sh"}));
        QCOMPARE(found(rule(W::Size, O::AtLeast, {}, 3000)), QStringList({"big.JPG"}));
        QCOMPARE(found(rule(W::Size, O::AtLeast, {}, 3001)), QStringList());
        QCOMPARE(found(rule(W::Size, O::Exactly, {}, 0)), QStringList({"blank.txt", "broken"}));
        // A folder has no size to compare, whichever way it's asked.
        QVERIFY(!found(rule(W::Size, O::Exactly, {}, 5, true)).contains("folder"));
        QVERIFY(!found(rule(W::Size, O::AtMost, {}, 5)).contains("folder"));

        QCOMPARE(found(rule(W::Attribute, O::Is, "hidden")), QStringList({".dot"}));
        QCOMPARE(found(rule(W::Attribute, O::Is, "executable")), QStringList({"run.sh"}));
        QCOMPARE(found(rule(W::Attribute, O::Is, "broken")), QStringList({"broken"}));
        // "folder" holds a folder, so it isn't empty.
        QVERIFY(found(rule(W::Attribute, O::Is, "empty")).contains("blank.txt"));
        QVERIFY(!found(rule(W::Attribute, O::Is, "empty")).contains("folder"));
        // Root can write to anything, so there this one says nothing.
        if (::geteuid() != 0)
            QCOMPARE(found(rule(W::Attribute, O::Is, "readonly")), QStringList({"run.sh"}));

        FileFilter lately = rule(W::Modified, O::InTheLast, {}, 9);
        QVERIFY(!found(lately).contains("small.png"));
        QVERIFY(found(lately).contains("big.JPG"));
        lately.number = 11;
        QVERIFY(found(lately).contains("small.png"));
        FileFilter day = rule(W::Modified, O::On);
        QVERIFY(found(day).first().startsWith("error: "));
        day.date = now.addDays(-10).date();
        QCOMPARE(found(day), QStringList({"small.png"}));
        day.op = O::Before;
        QCOMPARE(found(day), QStringList());
        day.op = O::After;
        QVERIFY(!found(day).contains("small.png"));
        QVERIFY(found(day).contains("big.JPG"));

        FileFilter text = rule(W::Content, O::Contains, "ünique WORD");
        QCOMPARE(found(text), QStringList({"notes.txt"}));
        text.matchCase = true;
        QCOMPARE(found(text), QStringList());
        text = rule(W::Content, O::Regex, "wor.$");
        QCOMPARE(found(text), QStringList({"notes.txt"}));
        text = rule(W::Content, O::Contains, "wor");
        text.wholeWords = true;
        QCOMPARE(found(text), QStringList());

        // Groups, inside each other and turned round.
        const FileFilter pictures = rule(W::Name, O::Wildcards, "*.jpg;*.png");
        const FileFilter small = rule(W::Size, O::AtMost, {}, 100);
        QCOMPARE(found(group(O::All, {pictures, small})), QStringList({"small.png"}));
        QCOMPARE(found(group(O::Any, {pictures, rule(W::Kind, O::Is, "folder")})),
                 QStringList({"big.JPG", "folder", "small.png"}));
        QCOMPARE(found(group(O::All, {pictures, group(O::Any, {small}, true)})), QStringList({"big.JPG"}));
        QCOMPARE(found(group(O::All, {rule(W::Kind, O::Is, "file"), rule(W::Type, O::Is, "picture", 0, true),
                                      rule(W::Name, O::Contains, "t", 0, true)})),
                 QStringList({"box.zip", "broken", "run.sh"}));

        // What can't be answered lets nothing through, even turned round:
        // a filtered delete mustn't take a file because it can't be read.
        if (::geteuid() != 0) {
            QVERIFY(QFile::setPermissions(d + "/notes.txt", QFile::WriteOwner));
            const QStringList without = found(rule(W::Content, O::Contains, "zebra", 0, true));
            QVERIFY(!without.contains("notes.txt"));
            QVERIFY(without.contains("big.JPG"));
            QVERIFY(!found(group(O::Any, {rule(W::Content, O::Contains, "zebra")}, true)).contains("notes.txt"));
            // Another rule can still settle it.
            QVERIFY(found(group(O::Any, {rule(W::Content, O::Contains, "zebra"), rule(W::Name, O::Contains, "notes")}))
                        .contains("notes.txt"));
        }

        // Mistakes are said, and match nothing.
        for (const FileFilter &wrong : {rule(W::Name, O::Regex, "(["), rule(W::Name, O::Wildcards, " "),
                                        rule(W::Content, O::Regex, "(["), rule(W::Saved, O::Is, "gone"),
                                        rule(W::Type, O::Is, "spaceship"), rule(W::Size, O::Contains)}) {
            QVERIFY(!wrong.error().isEmpty());
            QVERIFY(!FileFilter::Matcher(wrong).matches(FileModel::readEntry(QFileInfo(d + "/big.JPG"), mimes),
                                                        d + "/big.JPG"));
            QVERIFY(!group(O::Any, {pictures, wrong}).error().isEmpty());
        }
    }

    void filtersAreSavedAndShared()
    {
        using W = FileFilter::What;
        using O = FileFilter::Op;
        QTemporaryDir dir;
        QSettings settings(dir.path() + "/a.conf", QSettings::IniFormat);
        FileFilter dated = rule(W::Created, O::Before);
        dated.date = QDate(2026, 2, 28);
        FileFilter recent = rule(W::Accessed, O::InTheLast, {}, 3, true);
        recent.unit = FileFilter::Unit::Weeks;
        FileFilter text = rule(W::Content, O::Regex, "a \"b\" ü");
        text.matchCase = text.wholeWords = true;
        const FileFilter big = group(O::All, {rule(W::Size, O::AtLeast, {}, qint64(5) << 30), dated, recent,
                                              group(O::Any, {text, rule(W::Type, O::Is, "video")}, true)});
        FileFilter back;
        QVERIFY(FileFilter::fromJson(big.toJson(), &back));
        QCOMPARE(back, big);
        QCOMPARE(big.ruleCount(), 5);
        // Anything not understood refuses the whole filter.
        for (const char *odd : {"{}", "{\"rule\":\"aura\",\"is\":\"is\"}", "{\"rule\":\"name\",\"is\":\"atleast\"}",
                                "{\"rule\":\"name\",\"is\":\"contains\",\"text\":\"a\",\"moon\":1}",
                                "{\"rule\":\"group\",\"is\":\"all\",\"rules\":[{\"rule\":\"aura\"}]}",
                                "{\"rule\":\"group\",\"is\":\"all\",\"rules\":[7]}"}) {
            back = big;
            QVERIFY2(!FileFilter::fromJson(QJsonDocument::fromJson(odd).object(), &back), odd);
            QCOMPARE(back, big);
        }

        // The global filters, kept beside them, aren't taken for any.
        TabOptions().save(settings);
        QVERIFY(SavedFilters::names(settings).isEmpty());
        SavedFilters::save(settings, "Big / old", big);
        SavedFilters::save(settings, "Uses it", group(O::All, {rule(W::Saved, O::Is, "Big / old", 0, true)}));
        QCOMPARE(SavedFilters::names(settings), QStringList({"Big / old", "Uses it"}));
        const FileFilter::Lookup lookup = SavedFilters::lookup(settings);
        FileFilter uses;
        QVERIFY(SavedFilters::load(settings, "Uses it", &uses));
        QVERIFY(uses.error(lookup).isEmpty());
        QVERIFY(!uses.error().isEmpty());
        QVERIFY(uses.expanded(lookup).error().isEmpty());
        QCOMPARE(uses.expanded(lookup).ruleCount(), 5);
        FileEntry e;
        e.name = "a";
        QVERIFY(FileFilter::Matcher(group(O::All, {rule(W::Saved, O::Is, "Plain")}), [](const QString &, FileFilter *f) {
                    *f = rule(W::Name, O::Contains, "a");
                    return true;
                }).matches(e, "/a"));

        // Shared with what it uses, into settings where a name is taken.
        const QByteArray data = SavedFilters::exported(settings, {"Uses it"});
        QSettings other(dir.path() + "/b.conf", QSettings::IniFormat);
        SavedFilters::save(other, "Big / old", rule(W::Name, O::Contains, "mine"));
        QString error;
        QCOMPARE(SavedFilters::import(other, data, &error), QStringList({"Big / old (2)", "Uses it"}));
        QVERIFY(SavedFilters::load(other, "Big / old", &back));
        QCOMPARE(back.text, QString("mine"));
        QVERIFY(SavedFilters::load(other, "Uses it", &back));
        QCOMPARE(back.savedNames(), QStringList({"Big / old (2)"}));
        QVERIFY(SavedFilters::import(other, "nonsense", &error).isEmpty());
        QVERIFY(!error.isEmpty());

        // The editor gives back just what it was given, and won't save a
        // filter that uses itself or delete one that's used.
        FilterEditor editor(&settings);
        QSignalSpy changed(&editor, &FilterEditor::changed);
        editor.setFilter(big);
        QCOMPARE(editor.filter(), big);
        QVERIFY(!changed.isEmpty());
        editor.setFilter(group(O::All, {rule(W::Saved, O::Is, "Uses it")}));
        QVERIFY(editor.error().isEmpty());
        QVERIFY(!editor.saveAs("Big / old", &error));
        QVERIFY(error.contains("itself"));
        QVERIFY(!editor.removeSaved("Big / old", &error));
        QVERIFY(error.contains("Uses it"));
        QVERIFY(editor.removeSaved("Uses it"));
        QVERIFY(!editor.error().isEmpty());
        QVERIFY(editor.loadSaved("Big / old"));
        QCOMPARE(editor.filter(), big);
        QVERIFY(editor.saveAs("Copy"));
        QVERIFY(editor.exportTo(dir.path() + "/f.json"));
        {
            FilterEditor there(&other);
            QVERIFY(there.importFrom(dir.path() + "/f.json", &error));
            QVERIFY(there.savedNames().contains("Copy"));
            QVERIFY(!there.importFrom(dir.path() + "/none.json", &error));
        }
    }

    void filterEditorBuildsRules()
    {
        using W = FileFilter::What;
        using O = FileFilter::Op;
        FilterDialog dialog({}, nullptr);
        dialog.show();
        FilterEditor *editor = dialog.editor();
        auto *ok = dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        // It starts with one rule, waiting to be filled in.
        QVERIFY(!ok->isEnabled());
        const auto rows = [&] { return editor->findChildren<QWidget *>("filterRule"); };
        QCOMPARE(rows().size(), 1);
        QWidget *row = rows().first();
        auto *text = row->findChild<QLineEdit *>("filterText");
        QTRY_VERIFY(text->hasFocus());
        QTest::keyClicks(text, "*.log");
        QVERIFY(ok->isEnabled());
        QCOMPARE(dialog.filter(), group(O::All, {rule(W::Name, O::Wildcards, "*.log")}));

        // A second one, by size, in megabytes.
        editor->findChild<QPushButton *>("filterAddRule")->click();
        QCOMPARE(rows().size(), 2);
        row = rows().last();
        QTRY_VERIFY(row->findChild<QLineEdit *>("filterText")->hasFocus());
        auto *what = row->findChild<QComboBox *>("filterWhat");
        what->setCurrentIndex(what->findData(int(W::Size)));
        QVERIFY(row->findChild<QLineEdit *>("filterText")->isHidden());
        QVERIFY(row->findChild<QDoubleSpinBox *>("filterNumber")->isVisible());
        row->findChild<QDoubleSpinBox *>("filterNumber")->setValue(2.5);
        QCOMPARE(dialog.filter().rules.last(), rule(W::Size, O::AtLeast, {}, 5 << 19));
        // By date: a number of days, or a day.
        what->setCurrentIndex(what->findData(int(W::Modified)));
        QCOMPARE(dialog.filter().rules.last(), rule(W::Modified, O::InTheLast, {}, 7));
        auto *op = row->findChild<QComboBox *>("filterOp");
        op->setCurrentIndex(op->count() - 1);
        QVERIFY(row->findChild<QDateEdit *>("filterDate")->isVisible());
        QCOMPARE(dialog.filter().rules.last().op, O::After);
        QVERIFY(ok->isEnabled());

        // A group, which starts with a rule of its own.
        editor->findChild<QPushButton *>("filterAddGroup")->click();
        QCOMPARE(dialog.filter().rules.size(), 3);
        QCOMPARE(dialog.filter().rules.last().op, O::Any);
        QVERIFY(!ok->isEnabled());
        const auto groups = editor->findChildren<QWidget *>("filterGroup");
        QCOMPARE(groups.size(), 2);
        // Taking it out again, then everything else.
        groups.last()->findChild<QToolButton *>("filterRemove", Qt::FindDirectChildrenOnly)->click();
        QTRY_COMPARE(dialog.filter().rules.size(), 2);
        QVERIFY(ok->isEnabled());
        while (!rows().isEmpty()) {
            const qsizetype before = rows().size();
            rows().first()->findChild<QToolButton *>("filterRemove")->click();
            QTRY_COMPARE(rows().size(), before - 1);
        }
        QVERIFY(dialog.filter().isEmpty());
        QVERIFY(ok->isEnabled());
    }

    void findUsesRules()
    {
        using W = FileFilter::What;
        using O = FileFilter::Op;
        QTemporaryDir dir;
        const QString d = dir.path() + "/files";
        QDir(d).mkpath("sub");
        write(d + "/a.jpg", QByteArray(5000, 'x'));
        write(d + "/sub/b.jpg", QByteArray(50, 'x'));
        write(d + "/sub/c.txt", QByteArray(5000, 'y'));
        QVERIFY(makeArchive(d + "/box.zip", "zip", {{"in.txt", QByteArray(6000, 'y')}, {"tiny.txt", "y"}}));
        FindQuery q;
        q.filter = group(O::All, {rule(W::Size, O::AtLeast, {}, 4000), rule(W::Kind, O::Is, "file")});
        q.archives = true;
        QCOMPARE(foundNames(q, d), QStringList({"a.jpg", "box.zip/in.txt", "sub/c.txt"}));
        // With the name and the text as well.
        q.text = "yy";
        QCOMPARE(foundNames(q, d), QStringList({"box.zip/in.txt", "sub/c.txt"}));
        q.text.clear();
        q.name = "jpg";
        QCOMPARE(foundNames(q, d), QStringList({"a.jpg"}));
        // Contents, inside the archive too.
        q = {};
        q.archives = true;
        q.filter = group(O::All, {rule(W::Content, O::Contains, "y"), rule(W::Size, O::AtMost, {}, 5500)});
        // (The zip holds its own files' names, so "y" is in it as well.)
        QCOMPARE(foundNames(q, d), QStringList({"box.zip", "box.zip/tiny.txt", "sub/c.txt"}));
        // A saved filter not written out can't be searched with.
        q.filter = rule(W::Saved, O::Is, "Large");
        q.folders = {d};
        QVERIFY(!q.error().isEmpty());

        // In the panel: kept with the search, and following the saved one.
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        SavedFilters::save(settings, "Large", rule(W::Size, O::AtLeast, {}, 4000));
        FindPanel panel(&settings);
        panel.setFolder(d);
        auto *says = panel.findChild<QLabel *>("findRulesText");
        QCOMPARE(says->text(), QString("None"));
        panel.setFilter(group(O::All, {rule(W::Saved, O::Is, "Large"), rule(W::Type, O::Is, "picture")}));
        QCOMPARE(says->text(), QString("2 rules"));
        QSignalSpy done(&panel, &FindPanel::searchFinished);
        QVERIFY(panel.find());
        QTRY_COMPARE(done.size(), 1);
        QCOMPARE(panel.resultPaths(), QStringList({d + "/a.jpg"}));
        {
            FindPanel again(&settings);
            QCOMPARE(again.query(), panel.query());
            QCOMPARE(again.query().filter.ruleCount(), 2);
        }
        SavedFilters::save(settings, "Large", rule(W::Size, O::AtMost, {}, 100));
        QVERIFY(panel.find());
        QTRY_COMPARE(done.size(), 2);
        QCOMPARE(panel.resultPaths(), QStringList({d + "/sub/b.jpg"}));
        SavedFilters::remove(settings, "Large");
        QVERIFY(!panel.find());
        QVERIFY(panel.statusText().contains("Large"));
    }

    void findLooksInsideFiles()
    {
        QTemporaryDir dir;
        const QString d = dir.path();
        write(d + "/a.txt", "The quick brown fox");
        write(d + "/b.txt", "quickly, a FOX");
        write(d + "/c.md", "nothing here");
        // Across the join between two pieces read.
        QByteArray big((1 << 20) - 3, 'x');
        big += "needle in the haystack";
        write(d + "/big.log", big);
        FindQuery q;
        q.text = "quick";
        QCOMPARE(foundNames(q, d), QStringList({"a.txt", "b.txt"}));
        q.textWholeWords = true;
        QCOMPARE(foundNames(q, d), QStringList({"a.txt"}));
        q.textWholeWords = false;
        q.text = "fox";
        q.textCase = true;
        QCOMPARE(foundNames(q, d), QStringList({"a.txt"}));
        q.textCase = false;
        q.text = "brown nothing";
        QCOMPARE(foundNames(q, d), QStringList());
        q.textAnyWord = true;
        QCOMPARE(foundNames(q, d), QStringList({"a.txt", "c.md"}));
        q = {};
        q.text = "q[a-z]+ly";
        q.textRegex = true;
        QCOMPARE(foundNames(q, d), QStringList({"b.txt"}));
        q = {};
        q.text = "needle in the";
        QCOMPARE(foundNames(q, d), QStringList({"big.log"}));
        // With a name too.
        q.text = "fox";
        q.nameMode = FindQuery::NameMode::Wildcards;
        q.name = "a*";
        QCOMPARE(foundNames(q, d), QStringList({"a.txt"}));
    }

    void findLooksInsideArchives()
    {
        QTemporaryDir dir;
        const QString d = dir.path();
        QVERIFY(makeArchive(d + "/box.zip", "zip",
                            {{"docs/", {}}, {"docs/invoice.txt", "pay me"}, {"photos/invoice.jpg", "x"}}));
        FindQuery q;
        q.name = "invoice";
        QCOMPARE(foundNames(q, d), QStringList());
        q.archives = true;
        QCOMPARE(foundNames(q, d), QStringList({"box.zip/docs/invoice.txt", "box.zip/photos/invoice.jpg"}));
        q.text = "pay";
        QCOMPARE(foundNames(q, d), QStringList({"box.zip/docs/invoice.txt"}));
        // Starting inside one.
        q = {};
        q.name = "invoice";
        QCOMPARE(foundNames(q, d + "/box.zip/docs"), QStringList({"invoice.txt"}));
    }

    void findEmptyFolders()
    {
        QTemporaryDir dir;
        const QString d = dir.path();
        for (const char *f : {"empty", "shell/inner", "hidden", "full", "zero"})
            QDir(d).mkpath(f);
        write(d + "/hidden/.keep", "");
        write(d + "/full/a.txt", "x");
        write(d + "/zero/blank.txt", "");
        QVERIFY(QFile::link(d + "/full", d + "/linked"));
        FindQuery q;
        q.kind = FindQuery::Kind::EmptyFolders;
        // A folder holding an empty folder isn't empty itself; a hidden
        // file counts, though hidden items aren't listed.
        QCOMPARE(foundNames(q, d), QStringList({"empty", "shell/inner"}));
        q.kind = FindQuery::Kind::NoDataFolders;
        QCOMPARE(foundNames(q, d), QStringList({"empty", "hidden", "shell", "shell/inner", "zero"}));
        q.name = "sh";
        QCOMPARE(foundNames(q, d), QStringList({"shell"}));
        QVERIFY(makeArchive(d + "/full/box.zip", "zip", {{"void/", {}}, {"docs/a.txt", "a"}}));
        QVERIFY(Finder::isEmptyFolder(d + "/full/box.zip/void"));
        QVERIFY(!Finder::isEmptyFolder(d + "/full/box.zip/docs"));

        // SEL-10, in the list.
        MainWindow w(d);
        FolderTab *tab = w.activeTab();
        QTRY_VERIFY(!tab->model()->isLoading() && tab->model()->rowCount() > 0);
        tab->selectNames({"full"});
        QVERIFY(w.selectEmptyFolders());
        QCOMPARE(tab->selectedPaths(), QStringList({d + "/empty"}));
        QVERIFY(tab->reselectPrevious());
        QCOMPARE(tab->selectedPaths(), QStringList({d + "/full"}));
        MainWindow none(d + "/full");
        QTRY_VERIFY(!none.activeTab()->model()->isLoading());
        QVERIFY(!none.selectEmptyFolders());
    }

    void findUsesTheIndex()
    {
        QTemporaryDir dir;
        const QString d = dir.path();
        QDir(d).mkpath("root/docs");
        QDir(d).mkpath("root/.git");
        QDir(d).mkpath("elsewhere");
        write(d + "/root/docs/Plan.txt", "x");
        write(d + "/root/plan b.md", "x");
        write(d + "/root/.git/plan", "x");
        write(d + "/elsewhere/plan.txt", "x");
        // A stand-in for plocate: it notes its arguments and gives back
        // the list, which has an item gone since the index was made.
        QByteArray list;
        for (const char *p : {"/root/docs/Plan.txt", "/root/plan b.md", "/root/.git/plan", "/root/gone plan.txt",
                              "/elsewhere/plan.txt", "/root/docs"})
            list += (d + p).toUtf8() + '\0';
        write(d + "/list", list);
        write(d + "/locate", "#!/bin/sh\nprintf '%s\\n' \"$@\" > \"$(dirname \"$0\")/args\"\ncat \"$(dirname \"$0\")/list\"\n");
        QFile::setPermissions(d + "/locate", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        Finder::setLocateCommand({d + "/locate"});
        auto args = [&] { return QString::fromUtf8(read(d + "/args")).split('\n', Qt::SkipEmptyParts); };
        FindQuery q;
        q.useIndex = true;
        q.name = "plan";
        // Matched here as a search of the folders would be, so accents
        // and case work the same; the folder and the words narrow the
        // index, the words with every accented form of their letters.
        QCOMPARE(foundNames(q, d + "/root"), QStringList({"docs/Plan.txt", "plan b.md"}));
        QCOMPARE(args().mid(0, 2), QStringList({"-0", d + "/root/"}));
        QVERIFY(args().at(2).startsWith("*[pP][lLĹ"));
        QVERIFY(args().at(2).contains("[aAÀÁ"));
        QVERIFY(args().at(2).contains("ñ"));
        QVERIFY(args().at(2).endsWith("]*"));
        // Matching accents and case exactly, the words narrow it too.
        q.ignoreAccents = false;
        q.nameCase = true;
        QCOMPARE(foundNames(q, d + "/root"), QStringList({"plan b.md"}));
        QCOMPARE(args(), QStringList({"-0", d + "/root/", "plan"}));
        // Any word will do: only the folder narrows it.
        q.nameMode = FindQuery::NameMode::AnyWord;
        QCOMPARE(foundNames(q, d + "/root"), QStringList({"plan b.md"}));
        QCOMPARE(args(), QStringList({"-0", d + "/root/"}));
        q.nameMode = FindQuery::NameMode::AllWords;
        q.nameCase = false;
        q.subfolders = false;
        QCOMPARE(foundNames(q, d + "/root"), QStringList({"plan b.md"}));
        QCOMPARE(args(), QStringList({"-0", "-i", d + "/root/", "plan"}));
        q = {};
        q.useIndex = true;
        q.hidden = true;
        q.kind = FindQuery::Kind::Files;
        q.exclude = "docs";
        QCOMPARE(foundNames(q, d + "/root"), QStringList({".git/plan", "plan b.md"}));
        Finder::setLocateCommand({});
    }

    void findPanelSearchesAndActs()
    {
        QTemporaryDir dir;
        const QString d = dir.path();
        QDir(d).mkpath("sub");
        write(d + "/sub/plan one.txt", "x");
        write(d + "/plan two.txt", "x");
        write(d + "/other.txt", "x");
        QSettings settings(d + "/c.conf", QSettings::IniFormat);
        MainWindow w(d, &settings);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QVERIFY(!w.isUtilityShown());
        FindPanel *panel = w.findFiles();
        QVERIFY(w.isUtilityShown());
        QCOMPARE(panel->query().folders, QStringList({d}));
        QTRY_VERIFY(panel->findChild<QComboBox *>("findName")->lineEdit()->hasFocus());
        panel->findChild<QComboBox *>("findName")->setCurrentText("plan");
        QSignalSpy done(panel, &FindPanel::searchFinished);
        QVERIFY(panel->find());
        QTRY_COMPARE(done.size(), 1);
        QStringList found = panel->resultPaths();
        found.sort();
        QCOMPARE(found, QStringList({d + "/plan two.txt", d + "/sub/plan one.txt"}));
        QVERIFY(panel->statusText().contains("2 found"));
        // The name is remembered, and the search is there next time.
        QCOMPARE(settings.value("find/names").toStringList(), QStringList({"plan"}));
        // Typing the start of an earlier name keeps what was typed, so
        // Enter doesn't look for the longer, earlier one.
        QLineEdit *nameEdit = panel->findChild<QComboBox *>("findName")->lineEdit();
        nameEdit->clear();
        QTest::keyClicks(nameEdit, "pl");
        QCOMPARE(nameEdit->text(), QString("pl"));
        nameEdit->setText("plan");
        {
            FindPanel again(&settings);
            QCOMPARE(again.query(), panel->query());
        }
        // Saved searches.
        panel->savePreset("Plans");
        panel->findChild<QComboBox *>("findName")->setCurrentText("other");
        QCOMPARE(panel->presets(), QStringList({"Plans"}));
        QVERIFY(panel->loadPreset("Plans"));
        QCOMPARE(panel->query().name, QString("plan"));
        panel->deletePreset("Plans");
        QVERIFY(panel->presets().isEmpty());
        // Errors say what's wrong.
        panel->findChild<QLineEdit *>("findFolder")->setText(d + "/nowhere");
        QVERIFY(!panel->find());
        QVERIFY(panel->statusText().contains("nowhere"));
        // A search of the whole computer passes by the kernel's folders.
        QVERIFY(Finder::passesBy("/proc") && Finder::passesBy("/sys"));
        QVERIFY(!Finder::passesBy("/usr") && !Finder::passesBy("/proc/1"));
        panel->setFolder(d);

        // Enter on a folder goes there; Show in Folder picks the item out.
        QTreeView *view = panel->resultsView();
        auto selectRow = [&](const QString &path) {
            const int row = int(panel->resultPaths().indexOf(path));
            QVERIFY(row >= 0);
            view->setCurrentIndex(view->model()->index(row, 0));
            view->selectionModel()->select(view->model()->index(row, 0),
                                           QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        };
        selectRow(d + "/sub/plan one.txt");
        view->setFocus();
        QTest::keyClick(view, Qt::Key_Return, Qt::ControlModifier);
        QTRY_COMPARE(w.activeTab()->currentPath(), d + "/sub");
        QTRY_COMPARE(w.activeTab()->selectedPaths(), QStringList({d + "/sub/plan one.txt"}));
        // Delete in the list deletes the found item, not the tab's
        // selection, and takes it off the list.
        TabOptions options = w.tabOptions();
        options.confirmDelete = false;
        w.setTabOptions(options);
        selectRow(d + "/plan two.txt");
        QTest::keyClick(view, Qt::Key_Delete, Qt::ShiftModifier);
        QTRY_VERIFY(!QFileInfo::exists(d + "/plan two.txt"));
        QVERIFY(QFileInfo::exists(d + "/sub/plan one.txt"));
        QTRY_COMPARE(panel->resultPaths(), QStringList({d + "/sub/plan one.txt"}));
        // Closing the panel is remembered with the window.
        QCOMPARE(w.state().utility.page, QString("find"));
        QVERIFY(w.state().utility.shown);
        w.setUtilityShown(false);
        QVERIFY(!w.state().utility.shown);
    }

    // --- Duplicates (FIND-07, FIND-08) -----------------------------------

    void duplicatesAreFound()
    {
        Duplicates::forgetChecksums();
        QTemporaryDir dir;
        const QString d = dir.path();
        QDir(d).mkpath("a");
        QDir(d).mkpath("b");
        write(d + "/a/photo.jpg", "same picture");
        write(d + "/b/copy of photo.jpg", "same picture");
        write(d + "/b/other.jpg", "same lengthy");  // same size, other contents
        write(d + "/a/notes.txt", "one");
        write(d + "/b/notes.txt", "two");
        write(d + "/a/empty1", "");
        write(d + "/b/empty2", "");
        // Big files alike at both ends, unlike in the middle; and two the
        // same all through.
        QByteArray big(400 * 1024, 'x');
        write(d + "/a/big1.bin", big);
        big[200 * 1024] = 'y';
        write(d + "/b/big2.bin", big);
        write(d + "/b/big3.bin", big);
        QVERIFY(QFile::link(d + "/a/photo.jpg", d + "/a/link.jpg"));
        QCOMPARE(::link(QFile::encodeName(d + "/b/big2.bin").constData(),
                        QFile::encodeName(d + "/a/hard.bin").constData()),
                 0);
        DuplicateQuery q;
        q.folders = {d};
        // Biggest waste first; a symbolic link isn't a copy, and a hard
        // link to one counts once, by the path first in order.
        QCOMPARE(duplicateNames(q, d), QList<QStringList>({{"a/hard.bin", "b/big3.bin"},
                                                            {"a/photo.jpg", "b/copy of photo.jpg"}}));
        q.linksOnce = false;
        QCOMPARE(duplicateNames(q, d).first(), QStringList({"a/hard.bin", "b/big2.bin", "b/big3.bin"}));
        q.linksOnce = true;
        q.minSize = 0;
        QCOMPARE(duplicateNames(q, d).last(), QStringList({"a/empty1", "b/empty2"}));
        q.minSize = 100 * 1024;
        QCOMPARE(duplicateNames(q, d).size(), 1);
        // By name, or by size alone.
        q = {};
        q.folders = {d + "/a", d + "/b"};
        q.byContents = false;
        q.byName = true;
        QCOMPARE(duplicateNames(q, d), QList<QStringList>({{"a/notes.txt", "b/notes.txt"}}));
        q.byName = false;
        q.bySize = true;
        q.minSize = 1;
        QVERIFY(duplicateNames(q, d).contains(QStringList({"a/photo.jpg", "b/copy of photo.jpg", "b/other.jpg"})));
        // A folder given twice, or inside another, adds no copies.
        q = {};
        q.folders = {d, d + "/a"};
        QCOMPARE(duplicateNames(q, d).size(), 2);
        q.byContents = q.byName = q.bySize = q.byDate = false;
        QVERIFY(!q.error().isEmpty());
    }

    void duplicatesPanelMarksAndDeletes()
    {
        QTemporaryDir dir;
        const QString d = dir.path();
        QDir(d).mkpath("keep");
        QDir(d).mkpath("old");
        write(d + "/keep/a.txt", "alpha");
        write(d + "/old/a.txt", "alpha");
        write(d + "/old/a copy.txt", "alpha");
        write(d + "/old/b.txt", "bravo");
        write(d + "/keep/b.txt", "bravo");
        QFile f(d + "/old/a copy.txt");
        QVERIFY(f.open(QIODevice::ReadWrite));
        QVERIFY(f.setFileTime(QDateTime::currentDateTime().addDays(1), QFileDevice::FileModificationTime));
        f.close();
        QSettings settings(d + "/c.conf", QSettings::IniFormat);
        MainWindow w(d + "/keep", &settings);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        DuplicatesPanel *panel = w.findDuplicates();
        QVERIFY(w.isUtilityShown());
        QCOMPARE(panel->query().folders, QStringList({d + "/keep"}));
        panel->setFolders({d});
        QSignalSpy done(panel, &DuplicatesPanel::searchFinished);
        QVERIFY(panel->find());
        QTRY_COMPARE(done.size(), 1);
        QCOMPARE(panel->groups(), QList<QStringList>({{d + "/keep/a.txt", d + "/old/a copy.txt", d + "/old/a.txt"},
                                                     {d + "/keep/b.txt", d + "/old/b.txt"}}));
        QVERIFY(panel->statusText().contains("2 groups"));
        panel->markAllBut(DuplicatesPanel::Keep::First);
        QCOMPARE(panel->marked(), QStringList({d + "/old/a copy.txt", d + "/old/a.txt", d + "/old/b.txt"}));
        panel->markAllBut(DuplicatesPanel::Keep::Newest);
        QCOMPARE(panel->marked(), QStringList({d + "/keep/a.txt", d + "/old/a.txt", d + "/old/b.txt"}));
        // Keeping what's in a folder marks the copies elsewhere; marking
        // a folder's copies always leaves one of each.
        panel->markByFolder(d + "/old", true);
        QCOMPARE(panel->marked(), QStringList({d + "/keep/a.txt", d + "/keep/b.txt"}));
        panel->unmarkAll();
        panel->markByFolder(d, false);
        QCOMPARE(panel->marked(), QStringList({d + "/old/a copy.txt", d + "/old/a.txt", d + "/old/b.txt"}));
        // Every copy marked: nothing is deleted.
        panel->setMarked(d + "/keep/b.txt", true);
        QCOMPARE(panel->wholeGroupsMarked(), QStringList({d + "/keep/b.txt"}));
        QVERIFY(!panel->deleteMarked(true));
        QVERIFY(panel->statusText().contains("unmark"));
        QVERIFY(QFileInfo::exists(d + "/keep/b.txt"));
        panel->setMarked(d + "/keep/b.txt", false);
        TabOptions options = w.tabOptions();
        options.confirmDelete = false;
        w.setTabOptions(options);
        QVERIFY(panel->deleteMarked(true));
        QTRY_VERIFY(!QFileInfo::exists(d + "/old/a.txt"));
        QTRY_VERIFY(!QFileInfo::exists(d + "/old/b.txt"));
        QVERIFY(QFileInfo::exists(d + "/keep/a.txt") && QFileInfo::exists(d + "/keep/b.txt"));
        // What went leaves the list, and so do groups left with one.
        QTRY_COMPARE(panel->groups(), QList<QStringList>());
        QCOMPARE(w.state().utility.page, QString("duplicates"));
    }

    // --- Synchronise (FIND-09) and the other side (SEL-05) ---------------

    void syncComparesFolders()
    {
        QTemporaryDir dir;
        const QString l = dir.path() + "/left", r = dir.path() + "/right";
        const QDateTime then = QDateTime::currentDateTime().addDays(-10);
        for (const QString &side : {l, r})
            QDir().mkpath(side + "/sub");
        write(l + "/new.txt", "only left");
        write(r + "/extra.txt", "only right");
        write(l + "/same.txt", "same");
        write(r + "/same.txt", "same");
        write(l + "/changed.txt", "newer here");
        write(r + "/changed.txt", "old");
        write(l + "/sub/a.txt", "a");
        write(r + "/sub/a.txt", "a!");
        QDir().mkpath(l + "/folder only/inner");
        write(l + "/folder only/inner/x", "x");
        write(l + "/clash", "file");
        QDir().mkpath(r + "/clash");
        setDate(l + "/same.txt", then);
        setDate(r + "/same.txt", then);
        setDate(r + "/changed.txt", then);
        setDate(l + "/sub/a.txt", then);
        setDate(r + "/sub/a.txt", then.addSecs(60));
        SyncQuery q;
        q.left = l;
        q.right = r;
        int same = 0;
        auto actions = [&](const SyncQuery &query) {
            QStringList list;
            for (const SyncItem &item : Sync::compareAll(query, &same)) {
                static const char *names[] = {"right", "left", "trash left", "trash right", "conflict"};
                list << item.path + ' ' + names[int(item.action)];
            }
            return list;
        };
        // One way: what's new or changed goes right; the right's newer
        // file is a conflict; a folder new on the left goes whole.
        QCOMPARE(actions(q), QStringList({"changed.txt right", "clash conflict", "folder only right",
                                          "new.txt right", "sub/a.txt conflict"}));
        QCOMPARE(same, 1);
        q.deleteExtras = true;
        QVERIFY(actions(q).contains("extra.txt trash right"));
        // Both ways, the newer wins and each side gets what it hasn't.
        q.direction = SyncQuery::Direction::BothWays;
        QCOMPARE(actions(q), QStringList({"changed.txt right", "clash conflict", "extra.txt left",
                                          "folder only right", "new.txt right", "sub/a.txt left"}));
        q.direction = SyncQuery::Direction::ToLeft;
        q.subfolders = false;
        QCOMPARE(actions(q),
                 QStringList({"changed.txt conflict", "clash conflict", "extra.txt left", "new.txt trash left"}));
        // Dates an hour out, as summer time leaves them on some drives.
        q = {};
        q.left = l;
        q.right = r;
        setDate(r + "/same.txt", then.addSecs(3600));
        QVERIFY(actions(q).contains("same.txt conflict"));
        q.ignoreHour = true;
        QVERIFY(!actions(q).join(' ').contains("same.txt"));
        // By contents, the dates don't matter.
        q.ignoreHour = false;
        q.byContents = true;
        QVERIFY(!actions(q).join(' ').contains("same.txt"));
        QVERIFY(actions(q).contains("sub/a.txt conflict"));
        q.right = l + "/sub";
        QVERIFY(!q.error().isEmpty());
        q.right = l;
        QVERIFY(!q.error().isEmpty());
    }

    void syncPanelSynchronises()
    {
        const FakeHome home;
        QDir().mkpath(home.path() + "/.local/share");
        const QString l = home.path() + "/left", r = home.path() + "/right";
        QDir().mkpath(l + "/photos");
        QDir().mkpath(r);
        write(l + "/a.txt", "new a");
        write(r + "/a.txt", "old a");
        setDate(r + "/a.txt", QDateTime::currentDateTime().addDays(-3));
        write(l + "/photos/p.jpg", "p");
        write(r + "/stale.txt", "s");
        write(r + "/keep.txt", "k");
        QDir().mkpath(r + "/old");
        write(r + "/old/o.txt", "o");
        QSettings settings(home.path() + "/c.conf", QSettings::IniFormat);
        MainWindow w(l, &settings);
        TabOptions options = w.tabOptions();
        options.fullFolders = "leave"; // for Delete, not for this (DEL-03)
        w.setTabOptions(options);
        // If it were, the box saying so would wait for an answer for ever.
        QTimer answer;
        connect(&answer, &QTimer::timeout, &w, [] {
            if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                box->reject();
        });
        answer.start(200);
        w.setDual(true);
        w.display(1)->currentTab()->openPath(r);
        QTRY_COMPARE(w.display(1)->currentTab()->currentPath(), r);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        SyncPanel *panel = w.synchroniseFolders();
        QCOMPARE(panel->query().left, l);
        QCOMPARE(panel->query().right, r);
        QVERIFY(!panel->synchronise());
        SyncQuery q = panel->query();
        q.deleteExtras = true;
        panel->setQuery(q);
        QSignalSpy compared(panel, &SyncPanel::comparisonFinished);
        QVERIFY(panel->compare());
        QTRY_COMPARE(compared.size(), 1);
        QCOMPARE(panel->listed(), QStringList({"a.txt: copy right", "keep.txt: delete right", "old: delete right", "photos: copy right",
                                              "stale.txt: delete right"}));
        // Left alone, and changed.
        panel->setIncluded("keep.txt", false);
        QVERIFY(!panel->setAction("keep.txt", SyncItem::Action::CopyRight));
        QVERIFY(panel->setAction("keep.txt", SyncItem::Action::CopyLeft));
        QVERIFY(panel->statusText().contains("2 to copy right"));
        QVERIFY(panel->synchronise());
        QTRY_VERIFY(w.lastSync());
        w.lastSync()->setQuiet(true);
        QTRY_COMPARE(compared.size(), 2); // compared again after
        QCOMPARE(read(r + "/a.txt"), QByteArray("new a"));
        QCOMPARE(read(r + "/photos/p.jpg"), QByteArray("p"));
        QCOMPARE(read(l + "/keep.txt"), QByteArray("k"));
        QVERIFY(!QFileInfo::exists(r + "/stale.txt"));
        QVERIFY(!QFileInfo::exists(r + "/old"));
        QVERIFY(QFileInfo::exists(home.path() + "/.local/share/Trash/files/stale.txt"));
        // Compared again, the folders are in line.
        QCOMPARE(panel->listed(), QStringList());
        QVERIFY(panel->statusText().contains("in line"));

        // SEL-05 on the two sides.
        FolderTab *left = w.display(0)->currentTab();
        w.activateSide(0);
        write(l + "/b.txt", "b");
        QTRY_VERIFY(left->model()->rowOf("b.txt") >= 0);
        QVERIFY(w.selectAgainstOtherSide(MainWindow::Against::Missing));
        QCOMPARE(left->selectedPaths(), QStringList({l + "/b.txt"}));
        QVERIFY(w.selectAgainstOtherSide(MainWindow::Against::Shared));
        QCOMPARE(left->selectedPaths(), QStringList({l + "/photos", l + "/a.txt", l + "/keep.txt"}));
        setDate(l + "/keep.txt", QDateTime::currentDateTime().addDays(1));
        left->model()->refresh();
        QTRY_VERIFY(w.selectAgainstOtherSide(MainWindow::Against::Newer));
        QCOMPARE(left->selectedPaths(), QStringList({l + "/keep.txt"}));
    }

    // --- Collections (COLL-01, COLL-02, COPY-16, FIND-04) ----------------

    void collectionsHoldLinks()
    {
        QTemporaryDir dir;
        const QString d = dir.path();
        Collections::setRoot(d + "/collections");
        QDir().mkpath(d + "/a");
        QDir().mkpath(d + "/b");
        write(d + "/a/photo.jpg", "a");
        write(d + "/b/photo.jpg", "b");
        QDir().mkpath(d + "/folder");
        QVERIFY(!Collections::create(""));
        QVERIFY(!Collections::create("../escape"));
        QVERIFY(Collections::create("Trip"));
        QCOMPARE(Collections::names(), QStringList({"Trip"}));
        const QString trip = Collections::folderOf("Trip");
        // Same names get free ones; what's in already isn't added twice.
        QCOMPARE(Collections::add(trip, {d + "/a/photo.jpg", d + "/b/photo.jpg", d + "/folder"}),
                 QStringList({trip + "/photo.jpg", trip + "/photo (2).jpg", trip + "/folder"}));
        QCOMPARE(Collections::add(trip, {d + "/a/photo.jpg"}), QStringList());
        QVERIFY(Collections::isMember(trip + "/photo (2).jpg"));
        QVERIFY(!Collections::isMember(d + "/a/photo.jpg"));
        QCOMPARE(Collections::resolve({trip + "/photo (2).jpg", d + "/x"}), QStringList({d + "/b/photo.jpg", d + "/x"}));
        // A member of one collection added to another stands for its file.
        QVERIFY(Collections::create("Trip/Best"));
        QCOMPARE(Collections::add(trip + "/Best", {trip + "/photo.jpg"}), QStringList({trip + "/Best/photo.jpg"}));
        QCOMPARE(QFileInfo(trip + "/Best/photo.jpg").symLinkTarget(), d + "/a/photo.jpg");
        // Taking out only takes out: the files stay.
        QCOMPARE(Collections::remove({trip + "/photo.jpg", trip + "/Best"}), 2);
        QVERIFY(QFileInfo::exists(d + "/a/photo.jpg"));
        QVERIFY(!QFileInfo::exists(trip + "/Best"));
        // Something real in a collection's folder is never removed with it.
        QDir().mkpath(trip + "/odd");
        write(trip + "/odd/real.txt", "r");
        QCOMPARE(Collections::remove({trip + "/odd"}), 0);
        QVERIFY(QFileInfo::exists(trip + "/odd/real.txt"));
        QCOMPARE(Collections::remove({d + "/a/photo.jpg"}), 0);
        QVERIFY(QFileInfo::exists(d + "/a/photo.jpg"));
        // Members whose files have gone are pruned.
        QFile::remove(d + "/b/photo.jpg");
        QCOMPARE(Collections::prune(trip), 1);
        QCOMPARE(Collections::fill(trip, {d + "/a/photo.jpg"}), QStringList({trip + "/photo.jpg"}));
        QVERIFY(!QFileInfo::exists(trip + "/folder"));
        QVERIFY(Collections::isInside(trip + "/photo.jpg"));
        QVERIFY(!Collections::isInside(d + "/a"));
        QCOMPARE(FolderAliases::expand("~collections"), Collections::root());
        Collections::setRoot(m_state.filePath("collections"));
    }

    void collectionsWorkInTheWindow()
    {
        QTemporaryDir dir;
        const QString d = dir.path();
        Collections::setRoot(d + "/collections");
        QDir().mkpath(d + "/files");
        QDir().mkpath(d + "/out");
        write(d + "/files/one.txt", "1");
        write(d + "/files/two.txt", "2");
        MainWindow w(d + "/files");
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_VERIFY(tab->model()->rowOf("two.txt") >= 0);
        const QString name = "Keep";
        const QString keep = w.newCollection(&name);
        QCOMPARE(keep, Collections::folderOf("Keep"));
        tab->selectNames({"one.txt"});
        QVERIFY(w.addToCollection(keep));
        // The message saying so isn't drawn over the bar's own text.
        QTRY_VERIFY(!w.statusBar()->currentMessage().isEmpty());
        for (const QLabel *label : w.statusBar()->findChildren<QLabel *>())
            QVERIFY(!label->isVisible());
        w.statusBar()->clearMessage();
        QVERIFY(std::any_of(w.statusBar()->findChildren<QLabel *>().cbegin(),
                            w.statusBar()->findChildren<QLabel *>().cend(),
                            [](const QLabel *label) { return label->isVisible(); }));
        // Copying onto a collection on the other side adds to it too.
        w.setDual(true);
        w.display(1)->currentTab()->openPath(keep);
        QTRY_COMPARE(w.display(1)->currentTab()->currentPath(), keep);
        w.activateSide(0);
        tab->selectNames({"two.txt"});
        QVERIFY(!w.copySelection(false));
        QVERIFY(QFileInfo(keep + "/two.txt").isSymLink());
        QCOMPARE(read(d + "/files/two.txt"), QByteArray("2"));
        // From the collection, a copy is of the file itself.
        FolderTab *coll = w.display(1)->currentTab();
        QTRY_COMPARE(coll->model()->rowCount(), 2);
        // Opening a member opens the file itself, not the link, so an
        // editor that saves by replacing the file changes the real one.
        QStringList opened;
        FolderTab::setOpener([&](const QString &path) {
            opened << path;
            return true;
        });
        coll->openName("one.txt");
        QStringList failed;
        FolderTab::openFiles({keep + "/two.txt", keep + "/one.txt"}, &failed);
        FolderTab::setOpener({});
        QCOMPARE(opened, QStringList({d + "/files/one.txt", d + "/files/two.txt", d + "/files/one.txt"}));
        // Date Added is the link's own date.
        QVERIFY(!coll->model()->text(coll->model()->rowOf("one.txt"), Column::Added).isEmpty());
        QVERIFY(tab->model()->text(tab->model()->rowOf("one.txt"), Column::Added).isEmpty());
        tab->openPath(d + "/out");
        QTRY_COMPARE(tab->currentPath(), d + "/out");
        w.activateSide(1);
        coll->selectNames({"one.txt"});
        OperationRunner *runner = w.copySelection(false);
        QVERIFY(runner);
        runner->setQuiet(true);
        QTRY_VERIFY(QFileInfo::exists(d + "/out/one.txt"));
        QVERIFY(!QFileInfo(d + "/out/one.txt").isSymLink());
        // Delete there takes it out of the collection, and nothing else.
        coll->selectNames({"one.txt"});
        QVERIFY(!w.deleteSelection(false));
        QVERIFY(!QFileInfo(keep + "/one.txt").isSymLink());
        QVERIFY(QFileInfo::exists(d + "/files/one.txt"));
        QVERIFY(!w.newFile());
        // FIND-04: results in a tab of their own, the same one each time.
        const int tabs = w.display(1)->tabCount();
        FolderTab *found = w.showFoundInTab({d + "/files/one.txt", d + "/files/two.txt"});
        QVERIFY(found);
        QTRY_COMPARE(found->model()->rowCount(), 2);
        QCOMPARE(w.display(1)->tabCount(), tabs + 1);
        QCOMPARE(w.showFoundInTab({d + "/files/two.txt"}), found);
        QTRY_COMPARE(found->model()->rowCount(), 1);
        QCOMPARE(w.display(1)->tabCount(), tabs + 1);
        Collections::setRoot(m_state.filePath("collections"));
    }

    // --- When things go wrong (COPY-10) ---------------------------------

    void failedItemsCanBeRetried()
    {
        QTemporaryDir dir;
        const QString d = dir.path();
        QDir().mkpath(d + "/from");
        QDir().mkpath(d + "/to");
        for (const char *name : {"a.txt", "b.txt", "c.txt"})
            write(d + "/from/" + name, name);
        const QStringList files{d + "/from/a.txt", d + "/from/b.txt", d + "/from/c.txt"};
        auto lock = [&](bool locked) {
            QFile::setPermissions(d + "/to", locked ? QFile::ReadOwner | QFile::ExeOwner
                                                    : QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        };
        // Freed up and tried again, it works and leaves no error.
        lock(true);
        int asked = 0;
        {
            FileOperation op(FileOperation::Kind::Copy, files, d + "/to");
            op.setErrorResolver([&](const QString &message) {
                ++asked;
                [&] { QVERIFY(message.contains("a.txt")); }();
                lock(false);
                return FileOperation::ErrorAnswer::Retry;
            });
            op.run();
            QCOMPARE(asked, 1);
            QVERIFY2(op.errors().isEmpty(), qPrintable(op.errors().join('\n')));
            QCOMPARE(read(d + "/to/c.txt"), QByteArray("c.txt"));
        }
        for (const char *name : {"a.txt", "b.txt", "c.txt"})
            QFile::remove(d + "/to/" + name);
        // Skip All asks once and notes every failure.
        lock(true);
        asked = 0;
        {
            FileOperation op(FileOperation::Kind::Copy, files, d + "/to");
            op.setErrorResolver([&](const QString &) {
                ++asked;
                return FileOperation::ErrorAnswer::SkipAll;
            });
            op.run();
            QCOMPARE(asked, 1);
            QCOMPARE(op.errors().size(), 3);
        }
        // Stop ends it there.
        asked = 0;
        {
            FileOperation op(FileOperation::Kind::Copy, files, d + "/to");
            op.setErrorResolver([&](const QString &) {
                ++asked;
                return FileOperation::ErrorAnswer::Stop;
            });
            op.run();
            QCOMPARE(asked, 1);
            QVERIFY(op.isCancelled());
            QCOMPARE(op.errors().size(), 1);
        }
        // Deleting from a folder that can't be changed, then can.
        write(d + "/to-delete.txt", "x");
        QDir().mkpath(d + "/locked");
        write(d + "/locked/x.txt", "x");
        QFile::setPermissions(d + "/locked", QFile::ReadOwner | QFile::ExeOwner);
        {
            FileOperation op(FileOperation::Kind::Delete, {d + "/locked/x.txt"});
            op.setErrorResolver([&](const QString &) {
                QFile::setPermissions(d + "/locked", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
                return FileOperation::ErrorAnswer::Retry;
            });
            op.run();
            QVERIFY(op.errors().isEmpty());
            QVERIFY(!QFileInfo::exists(d + "/locked/x.txt"));
        }
        lock(false);
    }

    void identicalFilesAreSkipped()
    {
        QTemporaryDir dir;
        const QString d = dir.path();
        QDir().mkpath(d + "/to");
        const QDateTime when = QDateTime::currentDateTime().addDays(-1);
        write(d + "/same.txt", "new");
        write(d + "/to/same.txt", "old");
        setDate(d + "/same.txt", when);
        setDate(d + "/to/same.txt", when.addSecs(1));
        write(d + "/changed.txt", "new");
        write(d + "/to/changed.txt", "old");
        setDate(d + "/to/changed.txt", when);
        FileOperation op(FileOperation::Kind::Copy, {d + "/same.txt", d + "/changed.txt"}, d + "/to");
        op.setWhenExists(WhenExists::Replace);
        op.setSkipIdentical(true);
        op.run();
        QVERIFY(op.errors().isEmpty() && op.skipped().isEmpty());
        // Same size and date: taken to be the same file, and left alone.
        QCOMPARE(read(d + "/to/same.txt"), QByteArray("old"));
        QCOMPARE(read(d + "/to/changed.txt"), QByteArray("new"));
    }

    void updateRuleDecides()
    {
        const QDateTime then = QDateTime::fromSecsSinceEpoch(1700000000);
        const auto takes = [&](const UpdateRule &rule, int seconds, qint64 from, qint64 to, bool link = false) {
            return rule.replaces({!link, from, then.addSecs(seconds)}, {true, to, then});
        };
        UpdateRule rule;
        QVERIFY(takes(rule, 3, 10, 10));
        QVERIFY(!takes(rule, 2, 10, 10));
        QVERIFY(!takes(rule, 0, 99, 10));
        QVERIFY(!takes(rule, -3, 99, 10));
        rule.seconds = 0;
        QVERIFY(takes(rule, 1, 10, 10));
        QVERIFY(!takes(rule, 0, 10, 10));
        // An hour newer is the same time on a drive that keeps local time;
        // an hour and a bit isn't.
        rule.seconds = 2;
        QVERIFY(takes(rule, 3600, 10, 10));
        rule.ignoreHour = true;
        QVERIFY(!takes(rule, 3600, 10, 10));
        QVERIFY(!takes(rule, 3602, 10, 10));
        QVERIFY(takes(rule, 3603, 10, 10));
        QVERIFY(takes(rule, 3597, 10, 10));
        // Sizes, whatever the dates.
        rule.newer = false;
        QVERIFY(!takes(rule, 9999, 10, 10));
        rule.larger = true;
        QVERIFY(takes(rule, -9999, 11, 10));
        QVERIFY(!takes(rule, 0, 9, 10));
        QVERIFY(!takes(rule, 0, 99, 10, true));
        rule.kilobytes = 1;
        QVERIFY(!takes(rule, 0, 1034, 10));
        QVERIFY(takes(rule, 0, 1035, 10));
        rule.larger = false;
        rule.smaller = true;
        QVERIFY(!takes(rule, 0, 10, 1034));
        QVERIFY(takes(rule, 0, 10, 1035));
        QVERIFY(!takes(rule, 0, 1035, 10));
        // Kept as it was, and nonsense in the file is made sense of.
        QTemporaryDir dir;
        QSettings settings(dir.path() + "/u.conf", QSettings::IniFormat);
        rule.missing = false;
        rule.save(settings);
        const UpdateRule back = UpdateRule::load(settings);
        QVERIFY(!back.missing && !back.newer && !back.larger && back.smaller && back.ignoreHour);
        QCOMPARE(back.seconds, 2);
        QCOMPARE(back.kilobytes, 1);
        settings.setValue("seconds", -5);
        QCOMPARE(UpdateRule::load(settings).seconds, 0);
    }

    void updateCopyTakesOnlyWhatsNeeded()
    {
        QTemporaryDir dir;
        const QString d = dir.path(), from = d + "/from", to = d + "/to/from";
        const QDateTime then = QDateTime::fromSecsSinceEpoch(1700000000);
        const auto put = [&](const QString &path, const QByteArray &data, int seconds) {
            QDir().mkpath(QFileInfo(path).path());
            write(path, data);
            setDate(path, then.addSecs(seconds));
        };
        const auto lay = [&] {
            QDir(d + "/to").removeRecursively();
            put(from + "/new.txt", "new", 0);
            put(from + "/sub/newer.txt", "newer", 60);
            put(to + "/sub/newer.txt", "old", 0);
            put(from + "/sub/same.txt", "source", 1);
            put(to + "/sub/same.txt", "target", 0);
            put(from + "/older.txt", "older but longer", -60);
            put(to + "/older.txt", "later", 0);
            put(from + "/fresh/deep/a.txt", "a", 0);
            put(to + "/only-there.txt", "stays", 0);
            QDir().mkpath(from + "/void");
        };
        lay();
        const auto run = [&](FileOperation &op, const UpdateRule &rule) {
            // Every answer it might ask for, and the other way of skipping
            // files, are beside the point: the rule has decided.
            op.setWhenExists(WhenExists::Skip);
            op.setAskBeforeMerging(true);
            op.setSkipIdentical(true);
            op.setResolver([](const FileOperation::Conflict &) {
                QTest::qFail("It asked", __FILE__, __LINE__);
                return FileOperation::Resolution();
            });
            op.setUpdate(rule);
            QSignalSpy progress(&op, &FileOperation::progress);
            op.run();
            QVERIFY2(op.errors().isEmpty() && op.skipped().isEmpty(), qPrintable(op.errors().join('\n')));
            // Only what it copied counts, and all of it was.
            QCOMPARE(progress.last().at(0).toLongLong(), progress.last().at(1).toLongLong());
            QCOMPARE(progress.first().at(1).toLongLong(), progress.last().at(1).toLongLong());
        };
        {
            FileOperation op(FileOperation::Kind::Copy, {from}, d + "/to");
            QSignalSpy progress(&op, &FileOperation::progress);
            run(op, {});
            QCOMPARE(progress.last().at(1).toLongLong(), qint64(3 + 5 + 1));
            QCOMPARE(op.updated(), 3);
            QCOMPARE(op.upToDate(), 2);
        }
        QCOMPARE(read(to + "/new.txt"), QByteArray("new"));
        QCOMPARE(read(to + "/sub/newer.txt"), QByteArray("newer"));
        QCOMPARE(read(to + "/sub/same.txt"), QByteArray("target"));
        QCOMPARE(read(to + "/older.txt"), QByteArray("later"));
        QCOMPARE(read(to + "/fresh/deep/a.txt"), QByteArray("a"));
        QCOMPARE(read(to + "/only-there.txt"), QByteArray("stays"));
        QVERIFY(QFileInfo(to + "/void").isDir());
        // Again, and there's nothing left to do.
        {
            FileOperation op(FileOperation::Kind::Copy, {from}, d + "/to");
            run(op, {});
            QCOMPARE(op.updated(), 0);
            QCOMPARE(op.upToDate(), 5);
            QVERIFY(op.steps().isEmpty());
        }
        // Only what's there already: no new files, and no new folders.
        lay();
        {
            UpdateRule rule;
            rule.missing = false;
            FileOperation op(FileOperation::Kind::Copy, {from}, d + "/to");
            run(op, rule);
            QCOMPARE(op.updated(), 1);
            QCOMPARE(read(to + "/sub/newer.txt"), QByteArray("newer"));
            QVERIFY(!QFileInfo::exists(to + "/new.txt"));
            QVERIFY(!QFileInfo::exists(to + "/fresh"));
            QVERIFY(!QFileInfo::exists(to + "/void"));
            // Nor the folders items would go into.
            FileOperation apart(FileOperation::Kind::Copy, {from + "/fresh/deep/a.txt"}, d + "/to");
            apart.setTargets({d + "/to/nowhere/deep"});
            run(apart, rule);
            QVERIFY(!QFileInfo::exists(d + "/to/nowhere"));
        }
        // To the second: same.txt is a second newer, and the same size.
        {
            UpdateRule rule;
            rule.missing = false;
            rule.seconds = 0;
            FileOperation op(FileOperation::Kind::Copy, {from + "/sub/same.txt"}, to + "/sub");
            run(op, rule);
            QCOMPARE(read(to + "/sub/same.txt"), QByteArray("source"));
        }
        // Larger, though older.
        {
            UpdateRule rule;
            rule.missing = rule.newer = false;
            rule.larger = true;
            FileOperation op(FileOperation::Kind::Copy, {from}, d + "/to");
            run(op, rule);
            QCOMPARE(op.updated(), 1);
            QCOMPARE(read(to + "/older.txt"), QByteArray("older but longer"));
        }
        // A file where a folder should go is said, and the rest carries on.
        lay();
        QDir(to + "/sub").removeRecursively();
        write(to + "/sub", "a file");
        {
            FileOperation op(FileOperation::Kind::Copy, {from}, d + "/to");
            op.setUpdate({});
            op.run();
            QCOMPARE(op.errors().size(), 1);
            QCOMPARE(read(to + "/sub"), QByteArray("a file"));
            QCOMPARE(read(to + "/new.txt"), QByteArray("new"));
        }
    }

    // The same tree brought up to date by rsync, file for file.
    void updateCopyAgreesWithRsync()
    {
        const QString rsync = QStandardPaths::findExecutable("rsync");
        if (rsync.isEmpty())
            QSKIP("rsync isn't installed");
        QTemporaryDir dir;
        const QString d = dir.path();
        QRandomGenerator random(4);
        const QDateTime then = QDateTime::fromSecsSinceEpoch(1700000000);
        for (int i = 0; i < 300; ++i) {
            const QString name = QString("%1/%2/f%3").arg(random.bounded(6)).arg(random.bounded(4)).arg(i);
            const int where = random.bounded(4);
            // Within the slack, rsync goes on to compare sizes, so there
            // they're given the same one.
            const int apart = random.bounded(-6, 7);
            const auto put = [&](const QString &side, const QByteArray &data, int seconds) {
                const QString path = d + '/' + side + '/' + name;
                QDir().mkpath(QFileInfo(path).path());
                write(path, data);
                setDate(path, then.addSecs(seconds));
            };
            if (where != 0)
                put("from", QByteArray("from") + QByteArray(qAbs(apart) > 2 ? random.bounded(50) : 0, 'x'), apart);
            if (where != 1)
                for (const char *side : {"ours", "theirs"})
                    put(side, "to--", 0);
        }
        for (const char *side : {"ours", "theirs"})
            QDir().mkpath(d + '/' + side);
        QCOMPARE(QProcess::execute(rsync, {"-a", "--update", "--modify-window=2", d + "/from/", d + "/theirs/"}), 0);
        QStringList sources;
        for (const QString &name : QDir(d + "/from").entryList(QDir::AllEntries | QDir::NoDotAndDotDot))
            sources << d + "/from/" + name;
        FileOperation op(FileOperation::Kind::Copy, sources, d + "/ours");
        op.setUpdate({});
        op.run();
        QVERIFY(op.errors().isEmpty());
        const auto tree = [&](const QString &side) {
            QStringList lines;
            QDirIterator it(d + '/' + side, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                const QString path = it.next();
                lines << path.mid(d.size() + side.size() + 2) + ' ' + QString::fromUtf8(read(path)) + ' ' +
                             QString::number(QFileInfo(path).lastModified().toSecsSinceEpoch());
            }
            lines.sort();
            return lines;
        };
        QVERIFY(op.updated() > 50 && op.upToDate() > 50);
        QCOMPARE(tree("ours"), tree("theirs"));
    }

    void updateCopyFromTheMenu()
    {
        const FakeHome home;
        const QString d = home.path(), a = d + "/a", b = d + "/b";
        const QDateTime then = QDateTime::fromSecsSinceEpoch(1700000000);
        QDir().mkpath(a + "/sub");
        QDir().mkpath(d + "/.local/share");
        QDir().mkpath(b + "/sub");
        write(a + "/one.txt", "new");
        write(b + "/one.txt", "old");
        setDate(b + "/one.txt", then);
        write(a + "/sub/x.txt", "x");
        write(a + "/sub/y.txt", "new");
        write(b + "/sub/y.txt", "old");
        setDate(a + "/sub/y.txt", then);
        OperationLog::instance()->clear();
        QSettings settings(d + "/c.conf", QSettings::IniFormat);
        MainWindow w(a, &settings);
        w.setDual(true);
        w.show();
        // The same folder on both sides: said, and no window opens.
        w.display(1)->currentTab()->openPath(a);
        QTRY_COMPARE(w.display(1)->currentTab()->currentPath(), a);
        w.activateSide(0);
        FolderTab *tab = w.display(0)->currentTab();
        QTRY_COMPARE(tab->itemCount(), 2);
        QVERIFY(!w.updateCopy());
        QVERIFY(tab->statusText().contains("already in that folder"));
        w.display(1)->currentTab()->openPath(b);
        QTRY_COMPARE(w.display(1)->currentTab()->currentPath(), b);
        w.activateSide(0);

        const auto act = [&](const std::function<void(UpdateCopyDialog *)> &with) {
            bool seen = false;
            QTimer::singleShot(0, &w, [&] {
                auto *dialog = w.findChild<UpdateCopyDialog *>();
                QVERIFY(dialog);
                seen = true;
                with(dialog);
            });
            OperationRunner *runner = w.updateCopy();
            if (!seen || !runner)
                return false;
            runner->setQuiet(true);
            QSignalSpy done(runner, &OperationRunner::finished);
            return done.wait(5000);
        };
        // Cancel does nothing.
        QVERIFY(!act([](UpdateCopyDialog *dialog) { dialog->reject(); }));
        QCOMPARE(read(b + "/one.txt"), QByteArray("old"));
        // Nothing selected: the whole folder. Nothing ticked: no Copy.
        QVERIFY(act([](UpdateCopyDialog *dialog) {
            QPushButton *ok = dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
            QVERIFY(ok->isEnabled());
            dialog->findChild<QCheckBox *>("updateMissing")->setChecked(false);
            dialog->findChild<QCheckBox *>("updateNewer")->setChecked(false);
            QVERIFY(!ok->isEnabled());
            QVERIFY(!dialog->findChild<QSpinBox *>("updateSeconds")->isEnabled());
            dialog->findChild<QCheckBox *>("updateNewer")->setChecked(true);
            QVERIFY(ok->isEnabled());
            ok->click();
        }));
        QCOMPARE(read(b + "/one.txt"), QByteArray("new"));
        QCOMPARE(read(b + "/sub/y.txt"), QByteArray("old"));
        QVERIFY(!QFileInfo::exists(b + "/sub/x.txt"));
        QCOMPARE(w.statusBar()->currentMessage(), QString("1 files copied. 1 files were already up to date."));
        // From Flat View, files keep their folders, and the choices are kept.
        tab->setFlat(ViewFormat::Flat::Mixed);
        QTRY_VERIFY(tab->model()->rowOf("sub/x.txt") >= 0);
        QVERIFY(act([](UpdateCopyDialog *dialog) {
            UpdateRule rule = dialog->rule();
            QVERIFY(!rule.missing && rule.newer);
            rule.missing = true;
            dialog->setRule(rule);
            dialog->accept();
        }));
        QCOMPARE(read(b + "/sub/x.txt"), QByteArray("x"));
        QVERIFY(!QFileInfo::exists(b + "/x.txt"));
        QCOMPARE(w.statusBar()->currentMessage(), QString("1 files copied. 2 files were already up to date."));
        QVERIFY(w.undo());
        QTRY_VERIFY(!QFileInfo::exists(b + "/sub/x.txt"));
        QCOMPARE(read(b + "/one.txt"), QByteArray("new"));
        QTRY_VERIFY(!MainWindow::isTurning());
        // One file picked from its sub-folder goes into the same one there.
        tab->selectNames({"sub/x.txt"});
        QCOMPARE(tab->selectedCount(), 1);
        QVERIFY(act([](UpdateCopyDialog *dialog) { dialog->accept(); }));
        QCOMPARE(read(b + "/sub/x.txt"), QByteArray("x"));
        QVERIFY(!QFileInfo::exists(b + "/x.txt"));
        OperationLog::instance()->clear();
    }

    void filesAreCountedFirst()
    {
        QTemporaryDir dir;
        const QString d = dir.path();
        QDir().mkpath(d + "/from/deep/void");
        write(d + "/from/a.txt", "12345");
        write(d + "/from/deep/b.txt", "678");
        // Stopped while it counts, nothing is touched: not even the folder
        // it was going to make.
        for (const auto kind : {FileOperation::Kind::Copy, FileOperation::Kind::Move, FileOperation::Kind::Delete}) {
            FileOperation op(kind, {d + "/from"}, kind == FileOperation::Kind::Delete ? QString() : d + "/new");
            QSignalSpy progress(&op, &FileOperation::progress);
            QSignalSpy files(&op, &FileOperation::fileStarted);
            connect(&op, &FileOperation::counting, &op, [&] { op.cancel(); });
            op.run();
            QVERIFY(op.isCancelled());
            QVERIFY(files.isEmpty() && op.errors().isEmpty() && op.steps().isEmpty());
            // The count itself stopped.
            QCOMPARE(progress.last().at(1).toLongLong(), qint64(0));
            QVERIFY(!QFileInfo::exists(d + "/new"));
            QCOMPARE(read(d + "/from/deep/b.txt"), QByteArray("678"));
        }
        const auto run = [&](FileOperation &op, qint64 total, int count, qint64 done) {
            QSignalSpy counting(&op, &FileOperation::counting);
            QSignalSpy progress(&op, &FileOperation::progress);
            QSignalSpy files(&op, &FileOperation::fileStarted);
            op.run();
            QVERIFY(op.errors().isEmpty());
            QCOMPARE(counting.isEmpty(), total == 0);
            for (const auto &signal : std::as_const(progress))
                QCOMPARE(signal.at(1).toLongLong(), total);
            QCOMPARE(progress.last().at(0).toLongLong(), done);
            QCOMPARE(files.first().at(0).toInt(), 1);
            QCOMPARE(files.first().at(1).toInt(), count);
        };
        for (const bool first : {true, false}) {
            FileOperation copy(FileOperation::Kind::Copy, {d + "/from"}, d + "/to");
            copy.setCountFirst(first);
            run(copy, first ? 8 : 0, first ? 2 : 0, 8);
            QCOMPARE(read(d + "/to/from/deep/b.txt"), QByteArray("678"));
            // Files left alone aren't work done when nothing was counted.
            FileOperation again(FileOperation::Kind::Copy, {d + "/from"}, d + "/to");
            again.setCountFirst(first);
            again.setWhenExists(WhenExists::Skip);
            QSignalSpy progress(&again, &FileOperation::progress);
            again.run();
            QCOMPARE(progress.last().at(0).toLongLong(), qint64(first ? 8 : 0));
            // Moved whole within the drive.
            FileOperation move(FileOperation::Kind::Move, {d + "/to/from/deep", d + "/to/from/a.txt"}, d + "/moved");
            move.setCountFirst(first);
            QSignalSpy moved(&move, &FileOperation::progress);
            move.run();
            QCOMPARE(moved.last().at(0).toLongLong(), qint64(first ? 8 : 5));
            QCOMPARE(read(d + "/moved/deep/b.txt"), QByteArray("678"));
            // Folders are things to delete too: deep, void, b.txt and a.txt.
            FileOperation remove(FileOperation::Kind::Delete, {d + "/moved/deep", d + "/moved/a.txt"});
            remove.setCountFirst(first);
            run(remove, first ? 4 : 0, first ? 4 : 0, 4);
            QVERIFY(QDir(d + "/moved").isEmpty());
            QDir(d + "/to").removeRecursively();
        }
    }

    void countingShowsAndCanBeStopped()
    {
        QTemporaryDir dir;
        const QString d = dir.path();
        QDir().mkpath(d + "/from");
        write(d + "/from/a.txt", "a");
        const auto said = [](ProgressWindow *window) {
            QStringList texts;
            for (QLabel *label : window->findChildren<QLabel *>())
                texts << label->text();
            return texts.join('|');
        };
        const auto button = [](ProgressWindow *window, const char *text) {
            for (QPushButton *b : window->findChildren<QPushButton *>())
                if (b->text().remove('&') == QLatin1String(text))
                    return b;
            return static_cast<QPushButton *>(nullptr);
        };
        {
            FileOperation op(FileOperation::Kind::Copy, {d + "/from"}, d + "/to");
            ProgressWindow window(&op);
            window.setCounting(1200, 3000000);
            QCOMPARE(window.windowTitle(), QString("Counting · Copying"));
            QVERIFY(said(&window).contains("1200 items  ·  " + FileModel::sizeText(3000000)));
            QVERIFY(!button(&window, "Skip File")->isEnabled());
            int busy = 0;
            for (QProgressBar *bar : window.findChildren<QProgressBar *>())
                busy += bar->maximum() == 0;
            QCOMPARE(busy, 1);
            window.setProgress(250, 1000, 10, 20, "a.txt");
            QCOMPARE(window.windowTitle(), QString("25% · Copying"));
            QVERIFY(button(&window, "Skip File")->isEnabled());
            for (QProgressBar *bar : window.findChildren<QProgressBar *>())
                QCOMPARE(bar->maximum(), 1000);
        }
        // Not counted: what's done, and no share of anything.
        {
            FileOperation op(FileOperation::Kind::Copy, {d + "/from"}, d + "/to");
            op.setCountFirst(false);
            ProgressWindow window(&op);
            window.setFile(7, 0, "/x/a.txt");
            window.setProgress(250, 0, 10, 20, "a.txt");
            QCOMPARE(window.windowTitle(), QString("Copying"));
            QVERIFY(said(&window).contains(FileModel::sizeText(250) + "  ·  item 7"));
            QVERIFY(!said(&window).contains(" of "));
        }
        // In the jobs bar, held while it counts and then stopped there.
        QSettings settings(d + "/c.conf", QSettings::IniFormat);
        MainWindow w(d, &settings);
        QVERIFY(w.tabOptions().countFirst);
        // It waits its turn behind another, so the hold goes on after the
        // runner is listening.
        auto *first = new FileOperation(FileOperation::Kind::Copy, {d + "/from/a.txt"}, d + "/other");
        first->setPaused(true);
        OperationRunner *ahead = OperationRunner::start(first, &w);
        ahead->setQuiet(true);
        QSignalSpy aheadDone(ahead, &OperationRunner::finished);
        auto *op = new FileOperation(FileOperation::Kind::Copy, {d + "/from"}, d + "/to");
        OperationRunner *runner = OperationRunner::start(op, &w);
        runner->setQuiet(true);
        QSignalSpy done(runner, &OperationRunner::finished);
        std::atomic<bool> hold{true};
        QPointer<FileOperation> guard = first;
        auto release = qScopeGuard([&] {
            hold = false;
            if (guard)
                guard->setPaused(false);
        });
        QVERIFY(runner->isWaiting());
        connect(op, &FileOperation::counting, op, [&hold] {
            while (hold)
                QThread::msleep(5);
        }, Qt::DirectConnection);
        runner->startNow();
        QTRY_VERIFY(runner->isCounting());
        QTRY_VERIFY(w.jobsBar()->status(1).startsWith("Counting"));
        runner->showProgress();
        QCOMPARE(runner->progressWindow()->windowTitle(), QString("Counting · Copying"));
        button(runner->progressWindow(), "Abort")->click();
        hold = false;
        QVERIFY(done.wait(5000));
        QVERIFY(!QFileInfo::exists(d + "/to"));
        first->setPaused(false);
        QVERIFY(aheadDone.wait(5000));
        // The choice is kept.
        TabOptions options = w.tabOptions();
        options.countFirst = false;
        options.save(settings);
        QVERIFY(!TabOptions::load(settings).countFirst);
    }

    // --- Moving within a drive, and names for copies (COPY-13, COPY-19) ---

    void duplicatesAreNamedByTemplate()
    {
        const QDateTime when(QDate(2026, 12, 17), QTime(14, 30, 5));
        QSet<QString> there;
        auto named = [&](const QString &pattern, const QString &name, bool folder = false) {
            return CopyNames::duplicate(pattern, name, folder, when, [&](const QString &n) { return there.contains(n); });
        };
        // The usual, as it has always been.
        QCOMPARE(named({}, "a.txt"), QString("a (2).txt"));
        QCOMPARE(named({}, "archive.tar.gz"), QString("archive.tar (2).gz"));
        QCOMPARE(named({}, ".bashrc"), QString(".bashrc (2)"));
        // A folder has no extension.
        QCOMPARE(named({}, "v1.2", true), QString("v1.2 (2)"));
        there = {"a (2).txt", "a (3).txt", "Copy of a.txt"};
        QCOMPARE(named({}, "a.txt"), QString("a (4).txt"));
        QCOMPARE(named("Copy of {name}", "b.txt"), QString("Copy of b.txt"));
        QCOMPARE(named("Copy of {name}", "a.txt"), QString("Copy of a (2).txt"));
        QCOMPARE(named("{name} copy {n}", "a.txt"), QString("a copy 2.txt"));
        QCOMPARE(named(CopyNames::datedDuplicate(), "a.txt"), QString("a 2026-12-17 14.30.05.txt"));
        // What's in the original's name isn't a code; unknown ones stay.
        QCOMPARE(named("{name}-{date}-{what}", "{n}{date}.txt"), QString("{n}{date}-2026-12-17-{what}.txt"));
        // Never another folder, nor nothing at all.
        QCOMPARE(named("x/{name}", "a.txt"), QString("x-a.txt"));
        QCOMPARE(named("..", "a.txt"), QString("a (4).txt"));
        QCOMPARE(named("   ", "c.txt"), QString("c (2).txt"));
        // Too long with the date: the original's name gives way.
        const QString longName = QString(248, 'x') + ".txt";
        const QString dated = named(CopyNames::datedDuplicate(), longName);
        QCOMPARE(dated.size(), 255);
        QVERIFY(dated.endsWith("x 2026-12-17 14.30.05.txt"));
        QVERIFY(QFile::encodeName(named({}, QString(125, QChar(0xe9)) + ".txt")).size() <= 255);
        // An extension that long on its own gives way too.
        const QString longEnd = "a." + QString(253, 'e');
        const QString shortened = named({}, longEnd);
        QVERIFY(CopyNames::fits(shortened));
        QVERIFY(shortened.startsWith("a.eee"));
        QVERIFY(shortened.endsWith("e (2)"));
        const QString longDated = named(CopyNames::datedDuplicate(), longEnd);
        QVERIFY(CopyNames::fits(longDated));
        QVERIFY(longDated.endsWith("e (2)")); // the usual, not a cut date
        QVERIFY(CopyNames::fits(named({}, "a." + QString(200, QChar(0xe9)))));
        // Four-byte letters aren't cut in half.
        QString faces;
        for (int i = 0; i < 70; ++i)
            faces += QString::fromUcs4(U"\U0001F600");
        const QString smiled = named({}, faces);
        QVERIFY(CopyNames::fits(smiled));
        QVERIFY(smiled.endsWith(" (2)"));
        QVERIFY(!smiled.contains(QChar::ReplacementCharacter));
        QCOMPARE(smiled.size() % 2, 0); // 2 UTF-16 units a face, plus " (2)"
        // A pattern too long on its own: the usual instead, at once or once
        // its number makes it so.
        QCOMPARE(named(QString(300, 'p') + "{name}", "a.txt"), QString("a (4).txt"));
        const QString justFits = QString(249, 'p') + "{name}";
        QVERIFY(named(justFits, "q.txt").startsWith("ppp"));
        there.insert(named(justFits, "q.txt"));
        QCOMPARE(named(justFits, "q.txt"), QString("q (2).txt"));

        // On the disk, from the window, as Preferences say.
        const FakeHome home;
        const QString d = home.path() + "/d";
        QDir().mkpath(d + "/v1.2");
        write(d + "/a.txt", "a");
        QSettings settings(home.path() + "/c.conf", QSettings::IniFormat);
        MainWindow w(d, &settings);
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 2);
        auto run = [&](OperationRunner *runner) {
            QVERIFY(runner);
            runner->setQuiet(true);
            QSignalSpy done(runner, &OperationRunner::finished);
            QVERIFY(done.wait(5000));
        };
        tab->selectNames({"a.txt", "v1.2"});
        run(w.duplicateSelection());
        QCOMPARE(read(d + "/a (2).txt"), QByteArray("a"));
        QVERIFY(QFileInfo(d + "/v1.2 (2)").isDir());
        w.showPreferences();
        auto *field = qobject_cast<QLineEdit *>(w.preferences()->control("Duplicates are called:"));
        QVERIFY(field);
        QCOMPARE(field->text(), QString("{name} ({n})"));
        field->setText("Copy of {name}");
        emit field->editingFinished();
        QCOMPARE(w.tabOptions().duplicateNames, QString("Copy of {name}"));
        w.tabOptions().save(settings);
        QCOMPARE(TabOptions::load(settings).duplicateNames, QString("Copy of {name}"));
        w.preferences()->close();
        tab->selectNames({"a.txt"});
        run(w.duplicateSelection());
        QCOMPARE(read(d + "/Copy of a.txt"), QByteArray("a"));
        // Pasted beside the original, the same.
        FileClipboard::instance()->setFiles({d + "/a.txt"}, false);
        run(w.pasteFiles());
        QCOMPARE(read(d + "/Copy of a (2).txt"), QByteArray("a"));
        // With the date, whatever Preferences say.
        tab->selectNames({"a.txt"});
        run(w.duplicateSelection(true));
        const QStringList made = QDir(d).entryList({"a 2*.txt"}, QDir::Files);
        QCOMPARE(made.size(), 1);
        QVERIFY2(QRegularExpression("^a \\d{4}-\\d\\d-\\d\\d \\d\\d\\.\\d\\d\\.\\d\\d\\.txt$").match(made.first()).hasMatch(),
                 qPrintable(made.first()));
        // Emptied, it's the usual again.
        w.showPreferences();
        field = qobject_cast<QLineEdit *>(w.preferences()->control("Duplicates are called:"));
        field->clear();
        emit field->editingFinished();
        QCOMPARE(w.tabOptions().duplicateNames, QString());
    }

    void itemsMoveIntoANewFolder()
    {
        const FakeHome home;
        QDir().mkpath(home.path() + "/.local/share");
        const QString d = home.path() + "/d";
        QDir().mkpath(d + "/sub");
        for (const char *name : {"a.txt", "b.txt", "c.txt", "e.txt"})
            write(d + '/' + name, name);
        OperationLog::instance()->clear();
        QSettings settings(home.path() + "/c.conf", QSettings::IniFormat);
        MainWindow w(d, &settings);
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 5);
        auto run = [&](OperationRunner *runner) {
            QVERIFY(runner);
            runner->setQuiet(true);
            QSignalSpy done(runner, &OperationRunner::finished);
            QVERIFY(done.wait(5000));
        };
        auto turn = [&](bool undoing) {
            QVERIFY(undoing ? w.undo() : w.redo());
            QTRY_VERIFY(!MainWindow::isTurning());
        };
        auto answer = [&](const QString &name, bool ok) {
            QTimer::singleShot(0, &w, [name, ok] {
                auto *dialog = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                QCOMPARE(dialog->textValue(), QString("New Folder"));
                dialog->setTextValue(name);
                ok ? dialog->accept() : dialog->reject();
            });
        };
        // Nothing selected: said, and nothing asked.
        tab->selectNames({});
        QVERIFY(!w.moveIntoNewFolder());
        QVERIFY(tab->statusText().contains("Select the items"));
        tab->selectNames({"a.txt", "sub"});
        answer("x", false);
        QVERIFY(!w.moveIntoNewFolder());
        QVERIFY(!QFileInfo::exists(d + "/x"));
        // A name that leads elsewhere is refused.
        QVERIFY(!w.moveIntoFolder("../x"));
        QVERIFY(QFileInfo::exists(d + "/a.txt"));

        answer("out/er", true);
        run(w.moveIntoNewFolder());
        QCOMPARE(read(d + "/out/er/a.txt"), QByteArray("a.txt"));
        QVERIFY(QFileInfo(d + "/out/er/sub").isDir());
        QVERIFY(!QFileInfo::exists(d + "/a.txt"));
        QTRY_COMPARE(tab->selectedPaths(), QStringList{d + "/out"});
        // Undone, the folders made for it go as well; redone, they're back,
        // and undone again, gone again.
        for (int i = 0; i < 2; ++i) {
            turn(true);
            QCOMPARE(read(d + "/a.txt"), QByteArray("a.txt"));
            QVERIFY(!QFileInfo::exists(d + "/out"));
            turn(false);
            QCOMPARE(read(d + "/out/er/a.txt"), QByteArray("a.txt"));
        }
        // With something of the user's in it since, it stays.
        write(d + "/out/er/.mine", "mine");
        turn(true);
        QCOMPARE(read(d + "/a.txt"), QByteArray("a.txt"));
        QCOMPARE(read(d + "/out/er/.mine"), QByteArray("mine"));

        // Into one that's there: nothing made, so nothing to take away.
        QTRY_VERIFY(tab->model()->rowOf("b.txt") >= 0 && tab->model()->rowOf("out") >= 0);
        tab->selectNames({"b.txt"});
        run(w.moveIntoFolder("out"));
        QCOMPARE(read(d + "/out/b.txt"), QByteArray("b.txt"));
        turn(true);
        QVERIFY(QFileInfo::exists(d + "/out/er") && QFileInfo::exists(d + "/b.txt"));

        // Nothing could be moved: no folder is left over.
        FileOperation none(FileOperation::Kind::Move, {d + "/gone.txt"}, d + "/empty/deep");
        none.setIntoNewFolder(true);
        none.run();
        QCOMPARE(none.errors().size(), 1);
        QVERIFY(none.steps().isEmpty());
        QVERIFY(!QFileInfo::exists(d + "/empty"));

        // Dated: by the day, the second lot joins the first.
        TabOptions options = w.tabOptions();
        options.datedFolders = "Sorted {date}";
        w.setTabOptions(options);
        options.save(settings);
        QCOMPARE(TabOptions::load(settings).datedFolders, QString("Sorted {date}"));
        for (const char *name : {"b.txt", "c.txt"}) {
            QTRY_VERIFY(tab->model()->rowOf(name) >= 0);
            tab->selectNames({name});
            run(w.moveIntoDatedFolder());
        }
        QStringList sorted = QDir(d).entryList({"Sorted *"}, QDir::Dirs);
        // (Or two, if midnight passed in between.)
        QVERIFY(sorted.size() == 1 || sorted.size() == 2);
        QVERIFY(QRegularExpression("^Sorted \\d{4}-\\d\\d-\\d\\d$").match(sorted.first()).hasMatch());
        QVERIFY(QFileInfo::exists(d + '/' + sorted.last() + "/c.txt"));
        if (sorted.size() == 1)
            QVERIFY(QFileInfo::exists(d + '/' + sorted.first() + "/b.txt"));
        // That folder itself goes into another.
        QTRY_VERIFY(tab->model()->rowOf(sorted.last()) >= 0);
        tab->selectNames({sorted.last()});
        run(w.moveIntoDatedFolder());
        QVERIFY(QFileInfo::exists(d + '/' + sorted.last() + " (2)/" + sorted.last() + "/c.txt"));
        // As usual, the time as well.
        options.datedFolders.clear();
        w.setTabOptions(options);
        QTRY_VERIFY(tab->model()->rowOf("e.txt") >= 0);
        tab->selectNames({"e.txt"});
        run(w.moveIntoDatedFolder());
        const QStringList dated = QDir(d).entryList({"2*"}, QDir::Dirs);
        QCOMPARE(dated.size(), 1);
        QVERIFY(QRegularExpression("^\\d{4}-\\d\\d-\\d\\d \\d\\d\\.\\d\\d\\.\\d\\d$").match(dated.first()).hasMatch());
        // A pattern too long for a name: the usual instead.
        write(d + "/f.txt", "f");
        options.datedFolders = QString(300, 'p') + " {date}";
        w.setTabOptions(options);
        QTRY_VERIFY(tab->model()->rowOf("f.txt") >= 0);
        tab->selectNames({"f.txt"});
        run(w.moveIntoDatedFolder());
        QVERIFY(QDir(d).entryList({"p*"}, QDir::Dirs).isEmpty());
        QVERIFY(!QFileInfo::exists(d + "/f.txt"));
        bool found = false;
        for (const QString &folder : QDir(d).entryList({"2*"}, QDir::Dirs))
            found = found || QFileInfo::exists(d + '/' + folder + "/f.txt");
        QVERIFY(found);
    }

    void copyMovesWithinADriveOrWithShift()
    {
        const FakeHome home;
        const QString a = home.path() + "/a", b = home.path() + "/b";
        QDir().mkpath(a);
        QDir().mkpath(b);
        for (int i = 1; i <= 6; ++i)
            write(a + QString("/%1.txt").arg(i), "x");
        MainWindow w(a);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        w.setDual(true);
        w.display(1)->currentTab()->openPath(b);
        QTRY_COMPARE(w.display(1)->currentTab()->currentPath(), b);
        w.activateSide(0);
        FolderTab *tab = w.display(0)->currentTab();
        QTRY_COMPARE(tab->itemCount(), 6);
        auto run = [&](OperationRunner *runner) {
            QVERIFY(runner);
            runner->setQuiet(true);
            QSignalSpy done(runner, &OperationRunner::finished);
            QVERIFY(done.wait(5000));
        };
        // The same drive: moved.
        tab->selectNames({"1.txt"});
        run(w.moveOrCopySelection());
        QVERIFY(QFileInfo::exists(b + "/1.txt") && !QFileInfo::exists(a + "/1.txt"));
        // Another: copied.
        QTemporaryDir other("/dev/shm/cargohatch-XXXXXX");
        struct stat x {}, y {};
        ::stat(QFile::encodeName(a).constData(), &x);
        if (other.isValid() && ::stat(QFile::encodeName(other.path()).constData(), &y) == 0 && x.st_dev != y.st_dev) {
            w.display(1)->currentTab()->openPath(other.path());
            QTRY_COMPARE(w.display(1)->currentTab()->currentPath(), other.path());
            w.activateSide(0);
            tab->selectNames({"2.txt"});
            run(w.moveOrCopySelection());
            QVERIFY(QFileInfo::exists(other.path() + "/2.txt") && QFileInfo::exists(a + "/2.txt"));
            w.display(1)->currentTab()->openPath(b);
            QTRY_COMPARE(w.display(1)->currentTab()->currentPath(), b);
            w.activateSide(0);
        }

        // Copy to Other Side picked from a menu: with Shift it moves, with
        // the mouse or with Enter; without, it copies.
        int times = 0;
        auto pick = [&](QMenu *menu, Qt::KeyboardModifiers modifiers, bool mouse) {
            QAction *copy = nullptr;
            for (QAction *action : menu->actions())
                if (action->text() == "Copy to Other Side")
                    copy = action;
            QVERIFY(copy);
            // Elsewhere each time: a menu takes no click from a mouse that
            // hasn't moved since it opened.
            ++times;
            menu->popup(w.mapToGlobal(QPoint(20 * times, 10 * times)));
            QVERIFY(QTest::qWaitForWindowExposed(menu));
            if (mouse) {
                const QPoint at = menu->actionGeometry(copy).center();
                QTest::mouseMove(menu, at);
                QTest::mouseClick(menu, Qt::LeftButton, modifiers, at);
            } else {
                menu->setActiveAction(copy);
                QTest::keyClick(menu, Qt::Key_Return, modifiers);
            }
        };
        tab->selectNames({"5.txt"});
        pick(w.contextMenu(true), Qt::NoModifier, true);
        QTRY_VERIFY(QFileInfo::exists(b + "/5.txt"));
        QTRY_VERIFY(tab->selectedPaths().isEmpty());
        QVERIFY(QFileInfo::exists(a + "/5.txt"));
        tab->selectNames({"3.txt"});
        pick(w.contextMenu(true), Qt::ShiftModifier, true);
        QTRY_VERIFY(QFileInfo::exists(b + "/3.txt") && !QFileInfo::exists(a + "/3.txt"));
        tab->selectNames({"4.txt"});
        pick(w.contextMenu(true), Qt::ShiftModifier, false);
        QTRY_VERIFY(QFileInfo::exists(b + "/4.txt") && !QFileInfo::exists(a + "/4.txt"));
        // And its key still copies after a Shift+click.
        tab->selectNames({"6.txt"});
        tab->setFocus();
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_F5);
        QTRY_VERIFY(QFileInfo::exists(b + "/6.txt"));
        QTRY_VERIFY(tab->selectedPaths().isEmpty());
        QVERIFY(QFileInfo::exists(a + "/6.txt"));
    }

    // --- The operations log and Undo (FCMD-15, FCMD-16) -------------------

    void operationsCanBeUndone()
    {
        const FakeHome home;
        QDir().mkpath(home.path() + "/.local/share");
        const QString a = home.path() + "/a", b = home.path() + "/b";
        QDir().mkpath(a + "/sub");
        QDir().mkpath(b);
        write(a + "/one.txt", "1");
        write(a + "/two.txt", "2");
        write(a + "/sub/x.txt", "x");
        write(b + "/taken.txt", "old");
        write(a + "/taken.txt", "new");
        OperationLog::instance()->clear();
        MainWindow w(a);
        w.setDual(true);
        w.display(1)->currentTab()->openPath(b);
        QTRY_COMPARE(w.display(1)->currentTab()->currentPath(), b);
        w.activateSide(0);
        FolderTab *tab = w.display(0)->currentTab();
        QTRY_VERIFY(tab->model()->rowOf("two.txt") >= 0);
        auto run = [&](OperationRunner *runner) {
            QVERIFY(runner);
            runner->setQuiet(true);
            QSignalSpy done(runner, &OperationRunner::finished);
            QVERIFY(done.wait(5000));
        };
        auto undoTitle = [] {
            const LoggedOperation *op = OperationLog::instance()->nextUndo();
            return op ? op->title : QString();
        };
        auto redoTitle = [] {
            const LoggedOperation *op = OperationLog::instance()->nextRedo();
            return op ? op->title : QString();
        };
        auto turn = [&](bool undoing) {
            QVERIFY(undoing ? w.undo() : w.redo());
            QTRY_VERIFY(!MainWindow::isTurning());
        };

        // A copy: undone, its copies go to the trash; redone, they're back.
        tab->selectNames({"one.txt", "sub"});
        run(w.copySelection(false));
        QCOMPARE(undoTitle(), QString("Copy of 2 Items"));
        turn(true);
        QVERIFY(!QFileInfo::exists(b + "/one.txt") && !QFileInfo::exists(b + "/sub"));
        QVERIFY(QFileInfo::exists(home.path() + "/.local/share/Trash/files/sub/x.txt"));
        QCOMPARE(redoTitle(), QString("Copy of 2 Items"));
        turn(false);
        QCOMPARE(read(b + "/sub/x.txt"), QByteArray("x"));
        // Changed since, a copy is somebody's work: it stays.
        write(b + "/one.txt", "changed");
        turn(true);
        QCOMPARE(read(b + "/one.txt"), QByteArray("changed"));
        QVERIFY(!QFileInfo::exists(b + "/sub"));
        QTRY_VERIFY(w.activeTab()->statusText().contains("changed since"));

        // A move goes back; the trash gives back what went in.
        tab->selectNames({"two.txt"});
        run(w.copySelection(true));
        QVERIFY(QFileInfo::exists(b + "/two.txt"));
        turn(true);
        QCOMPARE(read(a + "/two.txt"), QByteArray("2"));
        QVERIFY(!QFileInfo::exists(b + "/two.txt"));
        tab->selectNames({"one.txt"});
        run(w.deleteSelection(false));
        QVERIFY(!QFileInfo::exists(a + "/one.txt"));
        turn(true);
        QCOMPARE(read(a + "/one.txt"), QByteArray("1"));

        // Written over can't come back, and says so.
        TabOptions options = w.tabOptions();
        options.whenExists = WhenExistsNames::id(WhenExists::Replace);
        options.confirmDelete = false;
        w.setTabOptions(options);
        tab->selectNames({"taken.txt"});
        run(w.copySelection(false));
        QCOMPARE(read(b + "/taken.txt"), QByteArray("new"));
        QCOMPARE(undoTitle(), QString("Copy"));
        turn(true);
        QTRY_VERIFY(w.activeTab()->statusText().contains("written over"));
        // A permanent delete can't be undone, and Undo stops there rather
        // than undoing something older by surprise.
        write(a + "/doomed.txt", "d");
        QTRY_VERIFY(tab->model()->rowOf("doomed.txt") >= 0);
        tab->selectNames({"doomed.txt"});
        run(w.deleteSelection(true));
        QAction *undo = menuEntry(w, {"Edit", "Can't Undo Delete"});
        QVERIFY(undo && !undo->isEnabled());
        QVERIFY(!w.undo());

        // All of it is in the log, newest first.
        LogPanel *log = w.showLog();
        // IDEA-33: each row names what it was done to, and where.
        QCOMPARE(log->listed().mid(0, 2), QStringList({"Delete doomed.txt: Done", "Copy taken.txt to b: Undone"}));
        QVERIFY(log->listed().contains("Move one.txt to the trash: Undone"));
        QVERIFY(log->listed().contains("Move two.txt to b: Undone"));
        QVERIFY(log->listed().contains("Copy 2 items to b: Undone"));
        // A rename names the old and new names.
        const QString pieces = "pieces";
        QVERIFY(w.renameFolder(a + "/sub", &pieces));
        QCOMPARE(log->listed().first(), QString("Rename sub to pieces: Done"));
        // Kept in its file, but what came before this run can't be undone.
        OperationLog::setFile(OperationLog::file());
        QVERIFY(OperationLog::instance()->entries().size() >= 5);
        QVERIFY(!OperationLog::instance()->nextUndo());
        QCOMPARE(log->listed().first(), QString("Rename sub to pieces: Done"));
        // An entry from before the rows named things shows its title.
        BackgroundSave::flush();
        {
            QFile f(OperationLog::file());
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write(R"([{"when":"2026-12-01T10:00:00.000","title":"Copy","steps":[{"kind":"created","to":"/x/y"}]}])");
        }
        OperationLog::setFile(OperationLog::file());
        QCOMPARE(log->listed(), QStringList({"Copy: Done"}));
        const QString sub = "sub";
        QVERIFY(w.renameFolder(a + "/pieces", &sub));
        BackgroundSave::flush();
        QVERIFY(read(OperationLog::file()).contains("\"what\":\"Rename pieces to sub\""));
        // Off, nothing more is noted.
        options.logOperations = false;
        w.setTabOptions(options);
        const qsizetype before = OperationLog::instance()->entries().size();
        tab->selectNames({"one.txt"});
        run(w.copySelection(false));
        QCOMPARE(OperationLog::instance()->entries().size(), before);
        options.logOperations = true;
        w.setTabOptions(options);
        OperationLog::instance()->clear();
    }

    // --- Jobs taking turns, and the jobs bar (COPY-07, LST-13) ------------

    void filesWrittenInPlaceShowTheirNewSize()
    {
        // Saved over in place (not written beside and renamed), a file's new
        // size and date showed only when the folder was read again.
        QTemporaryDir dir;
        write(dir.path() + "/log.txt", "a");
        FileModel model;
        model.setFolder(dir.path());
        QTRY_COMPARE(model.rowCount(), 1);
        const int row = model.rowOf("log.txt");
        QCOMPARE(model.entry(row).size, qint64(1));
        QFile file(dir.path() + "/log.txt");
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Append));
        file.write("bcdef");
        file.close();
        QTRY_COMPARE(model.entry(model.rowOf("log.txt")).size, qint64(6));
    }

    void utilityPanelComesBackAtItsHeight()
    {
        // LST-11: a panel taller than half the window came back short.
        QTemporaryDir dir;
        ListerState state;
        state.sides[0].tabs << ListerState::Tab::at(canonical(dir.path()));
        state.utility.shown = true;
        state.utility.page = "find";
        state.utility.size = 600;
        MainWindow w(state);
        w.resize(1000, 1000);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QTRY_VERIFY(w.findChild<UtilityPanel *>()->isVisible());
        QTRY_VERIFY2(qAbs(w.findChild<UtilityPanel *>()->height() - 600) < 40,
                     qPrintable(QString::number(w.findChild<UtilityPanel *>()->height())));
    }

    void undoingAFolderRenameTakesItsTabsBack()
    {
        // TREE-10: a tab inside a folder renamed from the tree follows the
        // name, and follows it back when the rename is undone.
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        QDir().mkpath(base + "/old/inner");
        MainWindow w(base + "/old/inner");
        QTRY_COMPARE(w.activeTab()->currentPath(), base + "/old/inner");
        const QString name = "new";
        QVERIFY(w.renameFolder(base + "/old", &name));
        QTRY_COMPARE(w.activeTab()->currentPath(), base + "/new/inner");
        QVERIFY(w.undo());
        QTRY_VERIFY(!MainWindow::isTurning());
        QVERIFY(QFileInfo::exists(base + "/old/inner"));
        QTRY_COMPARE(w.activeTab()->currentPath(), base + "/old/inner");
        QVERIFY(w.redo());
        QTRY_VERIFY(!MainWindow::isTurning());
        QTRY_COMPARE(w.activeTab()->currentPath(), base + "/new/inner");
    }

    void aWholeDriveCantBeCutRenamedOrDeletedFromTheTree()
    {
        // TREE-11: a drive's or share's own menu in the folder tree leaves
        // out what can't apply to it, and the keys refuse.
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        const QString gvfs = base + "/gvfs";
        const QString share = gvfs + "/smb-share:server=nas,share=photos";
        QDir().mkpath(share + "/2024");
        Devices::setGvfsFolder(gvfs);
        auto restore = qScopeGuard([] { Devices::setGvfsFolder({}); });
        QVERIFY(Drives::isWholeDrive(share));
        QVERIFY(Drives::isWholeDrive(share + "/"));
        QVERIFY(Drives::isWholeDrive("/"));
        QVERIFY(!Drives::isWholeDrive(share + "/2024"));
        QVERIFY(!Drives::isWholeDrive(base));
        QVERIFY(!Drives::isWholeDrive({}));

        MainWindow w(base);
        w.resize(900, 600);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTree *tree = w.windowTree();
        auto menuFor = [&](const QString &path) {
            const auto before = w.findChildren<QMenu *>();
            emit tree->menuRequested(path, w.mapToGlobal(QPoint(50, 50)));
            QStringList texts;
            for (QMenu *menu : w.findChildren<QMenu *>())
                if (!before.contains(menu)) {
                    for (QAction *a : menu->actions())
                        texts << a->text().section('\t', 0, 0);
                    menu->close();
                }
            return texts;
        };
        const QStringList folder = menuFor(base);
        QVERIFY2(folder.contains("Copy") && folder.contains("Cut") && folder.contains("Rename…") &&
                     folder.contains("Move to Trash") && folder.contains("Delete Permanently"),
                 qPrintable(folder.join('|')));
        const QStringList drive = menuFor(share);
        QVERIFY2(drive.contains("Copy") && drive.contains("Open in New Tab"), qPrintable(drive.join('|')));
        for (const char *gone : {"Cut", "Rename…", "Move to Trash", "Delete Permanently"})
            QVERIFY2(!drive.contains(gone), gone);

        // The keys go through the same signals: nothing happens to the share.
        FileClipboard::instance()->clear();
        emit tree->cutRequested(share);
        QVERIFY(FileClipboard::instance()->files().paths.isEmpty());
        emit tree->trashRequested(share);
        emit tree->deleteRequested(share);
        QTest::qWait(200);
        QVERIFY(QFileInfo(share + "/2024").isDir());
        QVERIFY(w.statusBar()->currentMessage().contains("whole drive"));
    }

    void jobsTakeTurnsOnADrive()
    {
        QTemporaryDir dir;
        const QString d = dir.path();
        QDir().mkpath(d + "/to");
        write(d + "/a.txt", "a");
        write(d + "/b.txt", "b");
        write(d + "/c.txt", "c");
        MainWindow w(d);
        JobsBar *bar = w.jobsBar();
        QCOMPARE(bar->count(), 0);
        // The first, held paused, keeps the drive busy.
        auto *first = new FileOperation(FileOperation::Kind::Copy, {d + "/a.txt"}, d + "/to");
        first->setPaused(true);
        // Whatever happens, nothing is left paused, or the test can't end.
        QPointer<FileOperation> firstGuard = first;
        auto resume = qScopeGuard([firstGuard] {
            if (firstGuard)
                firstGuard->setPaused(false);
        });
        OperationRunner *one = OperationRunner::start(first, &w);
        one->setQuiet(true);
        QVERIFY(!one->isWaiting());
        OperationRunner *two = OperationRunner::start(new FileOperation(FileOperation::Kind::Copy, {d + "/b.txt"}, d + "/to"), &w);
        two->setQuiet(true);
        QVERIFY(two->isWaiting());
        // A trip to the trash doesn't queue.
        QVERIFY(Jobs::instance()->jobs().contains(two));
        QCOMPARE(bar->count(), 2);
        QTRY_VERIFY(bar->status(1).contains("Waiting"));
        QVERIFY(!QFileInfo::exists(d + "/to/b.txt"));
        // When the first is done, the second starts by itself.
        QSignalSpy started(two, &OperationRunner::started);
        QSignalSpy twoDone(two, &OperationRunner::finished);
        first->setPaused(false);
        QVERIFY(twoDone.wait(5000));
        QCOMPARE(started.size(), 1);
        QVERIFY(QFileInfo::exists(d + "/to/a.txt") && QFileInfo::exists(d + "/to/b.txt"));
        QTRY_COMPARE(bar->count(), 0);
        QVERIFY(bar->isHidden());

        // Start Now and Stop on one that's waiting.
        auto *held = new FileOperation(FileOperation::Kind::Copy, {d + "/a.txt"}, d + "/to2");
        held->setPaused(true);
        QPointer<FileOperation> heldGuard = held;
        auto resumeHeld = qScopeGuard([heldGuard] {
            if (heldGuard)
                heldGuard->setPaused(false);
        });
        OperationRunner *three = OperationRunner::start(held, &w);
        three->setQuiet(true);
        OperationRunner *four = OperationRunner::start(new FileOperation(FileOperation::Kind::Copy, {d + "/c.txt"}, d + "/to2"), &w);
        four->setQuiet(true);
        QVERIFY(four->isWaiting());
        QSignalSpy fourDone(four, &OperationRunner::finished);
        four->startNow();
        QVERIFY(fourDone.wait(5000));
        QVERIFY(QFileInfo::exists(d + "/to2/c.txt"));
        OperationRunner *five = OperationRunner::start(new FileOperation(FileOperation::Kind::Copy, {d + "/b.txt"}, d + "/to2"), &w);
        five->setQuiet(true);
        QVERIFY(five->isWaiting());
        QSignalSpy fiveDone(five, &OperationRunner::finished);
        five->stop();
        QVERIFY(fiveDone.wait(5000));
        QVERIFY(!QFileInfo::exists(d + "/to2/b.txt"));
        // Only where a job writes counts: copies from one drive to two
        // others run at once.
        FileOperation toStick(FileOperation::Kind::Copy, {"/home/me/a.txt"}, "/run/media/me/STICK");
        QCOMPARE(OperationRunner::turnPlaces(&toStick), QStringList({"/run/media/me/STICK"}));
        // Off, nothing waits.
        Jobs::instance()->setOnePerDrive(false);
        OperationRunner *six = OperationRunner::start(new FileOperation(FileOperation::Kind::Copy, {d + "/b.txt"}, d + "/to3"), &w);
        six->setQuiet(true);
        QVERIFY(!six->isWaiting());
        QSignalSpy sixDone(six, &OperationRunner::finished);
        QVERIFY(sixDone.wait(5000));
        Jobs::instance()->setOnePerDrive(true);
        QSignalSpy threeDone(three, &OperationRunner::finished);
        held->setPaused(false);
        QVERIFY(threeDone.wait(5000));
        QTRY_COMPARE(bar->count(), 0);
    }

    // --- The shared thumbnail cache (VIEW-10) ----------------------------

    void thumbnailsAreSharedInTheCache()
    {
        QTemporaryDir dir;
        const QString d = dir.path();
        Thumbnails::setCacheFolder(d + "/cache");
        auto restore = qScopeGuard([this] {
            Thumbnails::setCacheFolder(m_state.filePath("thumbnails"));
            Thumbnails::setThumbnailerFolders({m_state.filePath("no-thumbnailers")});
            Thumbnails::setSaving(true);
        });
        QImage red(300, 200, QImage::Format_RGB32);
        red.fill(Qt::red);
        const QString picture = d + "/a picture.png";
        QVERIFY(red.save(picture));
        // Named as every other program names it.
        const QByteArray uri = "file://" + QFile::encodeName(d) + "/a%20picture.png";
        QCOMPARE(Thumbnails::cacheName(picture),
                 QString(QCryptographicHash::hash(uri, QCryptographicHash::Md5).toHex()) + ".png");
        const QImage made = Thumbnails::thumbnail(picture, "image/png", 100);
        QCOMPARE(made.width(), 100);
        QCOMPARE(made.pixelColor(50, 30), QColor(Qt::red));
        const QString cached = d + "/cache/normal/" + Thumbnails::cacheName(picture);
        const QImage stored(cached);
        QCOMPARE(stored.text("Thumb::URI").toUtf8(), uri);
        QCOMPARE(stored.text("Thumb::MTime").toLongLong(), QFileInfo(picture).lastModified().toSecsSinceEpoch());
        QCOMPARE(stored.size(), QSize(128, 85));
        QCOMPARE(QFile::permissions(cached) & (QFile::ReadOther | QFile::ReadGroup), QFile::Permissions());
        // In plain text, which is all GLib reads: compressed (as Qt writes
        // text over 40 characters), GNOME's programs took it for out of
        // date. GLib's own check says so where it's installed.
        QFile png(cached);
        QVERIFY(png.open(QIODevice::ReadOnly));
        QVERIFY(png.readAll().contains(QByteArray("tEXtThumb::URI") + '\0' + uri));
        png.close();
        if (const QString gio = QStandardPaths::findExecutable("gio"); !gio.isEmpty()) {
            QVERIFY(QDir().mkpath(d + "/xdg"));
            QVERIFY(QFile::link(d + "/cache", d + "/xdg/thumbnails"));
            QProcess info;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert("XDG_CACHE_HOME", d + "/xdg");
            info.setProcessEnvironment(env);
            info.start(gio, {"info", "-a", "thumbnail::is-valid-normal", picture});
            QVERIFY(info.waitForFinished(10000));
            const QString said = QString::fromUtf8(info.readAllStandardOutput());
            QVERIFY2(said.contains("thumbnail::is-valid-normal: TRUE"), qPrintable(said));
        }
        // One already there for the file as it is now is used...
        QImage blue = stored;
        blue.fill(Qt::blue);
        blue.setText("Thumb::URI", QString::fromUtf8(uri));
        blue.setText("Thumb::MTime", stored.text("Thumb::MTime"));
        QVERIFY(blue.save(cached));
        QCOMPARE(Thumbnails::thumbnail(picture, "image/png", 100).pixelColor(50, 30), QColor(Qt::blue));
        // ...but not once the file has changed.
        setDate(picture, QDateTime::currentDateTime().addDays(-1));
        QCOMPARE(Thumbnails::thumbnail(picture, "image/png", 100).pixelColor(50, 30), QColor(Qt::red));
        // A big size comes from a big thumbnail.
        QCOMPARE(Thumbnails::thumbnail(picture, "image/png", 200).width(), 200);
        QVERIFY(QFileInfo::exists(d + "/cache/large/" + Thumbnails::cacheName(picture)));
        // Not saved, when that's off.
        Thumbnails::setSaving(false);
        const QString other = d + "/other.png";
        QVERIFY(red.save(other));
        QVERIFY(!Thumbnails::thumbnail(other, "image/png", 100).isNull());
        QVERIFY(!QFileInfo::exists(d + "/cache/normal/" + Thumbnails::cacheName(other)));
        Thumbnails::setSaving(true);

        // A thumbnailer for a type Qt can't draw: run once, kept after.
        QDir().mkpath(d + "/thumbnailers");
        const QString made2 = d + "/made.png";
        QVERIFY(red.save(made2));
        write(d + "/thumb.sh", "#!/bin/sh\necho run >> \"" + QFile::encodeName(d) + "/runs\"\n"
                               "case \"$1\" in *bad*) exit 1;; esac\ncp \"" + QFile::encodeName(made2) + "\" \"$2\"\n");
        QFile::setPermissions(d + "/thumb.sh", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        write(d + "/thumbnailers/test.thumbnailer",
              "[Thumbnailer Entry]\nTryExec=sh\nExec=" + QFile::encodeName(d) + "/thumb.sh %i %o %s\n"
              "MimeType=video/x-first;text/x-cargohatch-test;video/x-last;\n");
        Thumbnails::setThumbnailerFolders({d + "/thumbnailers"});
        // Every type on the line, not only the first: real thumbnailers list
        // dozens, and only video/3gpp's and comic books' once got them.
        QVERIFY(Thumbnails::canMake("text/x-cargohatch-test"));
        QVERIFY(Thumbnails::canMake("video/x-last"));
        QVERIFY(!Thumbnails::canMake("text/x-something-else"));
        write(d + "/good.dat", "g");
        write(d + "/bad.dat", "b");
        QCOMPARE(Thumbnails::thumbnail(d + "/good.dat", "text/x-cargohatch-test", 64).pixelColor(10, 10), QColor(Qt::red));
        QVERIFY(Thumbnails::thumbnail(d + "/bad.dat", "text/x-cargohatch-test", 64).isNull());
        QCOMPARE(read(d + "/runs").count('\n'), 2);
        // Neither runs the thumbnailer again: one is kept, one failed.
        QVERIFY(!Thumbnails::thumbnail(d + "/good.dat", "text/x-cargohatch-test", 64).isNull());
        QVERIFY(Thumbnails::thumbnail(d + "/bad.dat", "text/x-cargohatch-test", 64).isNull());
        QCOMPARE(read(d + "/runs").count('\n'), 2);
        Thumbnails::setThumbnailers(false);
        QVERIFY(!Thumbnails::canMake("text/x-cargohatch-test"));
        Thumbnails::setThumbnailers(true);
        QVERIFY(Thumbnails::cacheSize() > 0);
        QVERIFY(Thumbnails::clearCache());
        QVERIFY(!QFileInfo::exists(cached));
    }

    // --- Network shares through gio (NET-14) ------------------------------

    void networkSharesConnect()
    {
        QTemporaryDir dir;
        const QString d = dir.path();
        const QString gvfs = d + "/gvfs";
        QDir().mkpath(gvfs);
        Devices::setGvfsFolder(gvfs);
        auto restore = qScopeGuard([] {
            Devices::setGvfsFolder({});
            Devices::setGioCommand({});
        });
        QVERIFY(Devices::isRemoteAddress("smb://nas/photos"));
        QVERIFY(Devices::isRemoteAddress(" SFTP://me@box/home"));
        QVERIFY(!Devices::isRemoteAddress("/home/me"));
        QVERIFY(!Devices::isRemoteAddress("mtp://phone"));
        // Where gvfs puts each kind of share.
        for (const char *f : {"sftp:host=box,user=me", "dav:host=web,ssl=true,prefix=%2Fdav"})
            QDir(gvfs).mkpath(f);
        QCOMPARE(Devices::localPathFor("sftp://me@box/home/me"), gvfs + "/sftp:host=box,user=me/home/me");
        QCOMPARE(Devices::localPathFor("sftp://you@box/"), QString());
        QCOMPARE(Devices::localPathFor("davs://web/dav/notes"), gvfs + "/dav:host=web,ssl=true,prefix=%2Fdav/notes");
        QCOMPARE(Devices::localPathFor("dav://web/dav"), QString());
        QCOMPARE(Devices::localPathFor("smb://nas/photos"), QString());

        // A stand-in for gio, asking for a login as it does for Windows
        // shares, and mounting with the right password.
        write(d + "/gio", "#!/bin/sh\n"
                          "echo \"$*\" >> \"" + QFile::encodeName(d) + "/calls\"\n"
                          "[ \"$1 $2\" = \"mount -li\" ] && exit 0\n"
                          "echo 'Authentication Required'\n"
                          "echo 'Enter user and password for share “photos” on “nas”:'\n"
                          "printf 'User [greg]: '; read user\n"
                          "printf 'Domain [WORKGROUP]: '; read domain\n"
                          "printf 'Password: '; read password\n"
                          "if [ \"$user/$domain/$password\" = \"me/WORKGROUP/secret\" ]; then\n"
                          "  mkdir -p \"" + QFile::encodeName(gvfs) + "/smb-share:server=nas,share=photos/2024\"; exit 0\n"
                          "fi\n"
                          "echo \"gio: $2: Failed to mount Windows share: Permission denied\" >&2; exit 2\n");
        QFile::setPermissions(d + "/gio", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        Devices::setGioCommand(d + "/gio");
        MainWindow w(d);
        FolderTab *tab = w.activeTab();
        QList<Devices::Prompt> asked;
        QString password = "wrong";
        bool cancel = false;
        w.setPromptAnswerer([&](const Devices::Prompt &p) -> std::optional<QString> {
            asked << p;
            if (cancel)
                return std::nullopt;
            if (p.label == "User")
                return QString("me");
            if (p.label == "Domain")
                return p.preset;
            return password;
        });
        // A wrong password: it says why, and stays where it was.
        QVERIFY(tab->openPath("smb://nas/photos/2024"));
        QTRY_VERIFY(tab->statusText().contains("Permission denied"));
        QCOMPARE(tab->currentPath(), QFileInfo(d).canonicalFilePath());
        QCOMPARE(asked.size(), 3);
        QCOMPARE(asked.at(0).label, QString("User"));
        QCOMPARE(asked.at(0).preset, QString("greg"));
        QVERIFY(asked.at(0).message.contains("Enter user and password"));
        QCOMPARE(asked.at(1).preset, QString("WORKGROUP"));
        QVERIFY(asked.at(2).secret);
        // Cancelling stops it.
        cancel = true;
        QVERIFY(tab->openPath("smb://nas/photos/2024"));
        QTRY_VERIFY(tab->statusText().contains("Not connected"));
        // The right one opens the share's folder.
        cancel = false;
        password = "secret";
        QVERIFY(tab->openPath("smb://nas/photos/2024"));
        QTRY_COMPARE(tab->currentPath(), gvfs + "/smb-share:server=nas,share=photos/2024");
        QCOMPARE(w.tabOptions().recentServers, QStringList({"smb://nas/photos/2024"}));
        // Connected already, it goes straight there without gio.
        const int calls = int(read(d + "/calls").count('\n'));
        tab->openPath(d);
        QTRY_COMPARE(tab->currentPath(), QFileInfo(d).canonicalFilePath());
        w.connectToServer("smb://nas/photos");
        QTRY_COMPARE(tab->currentPath(), gvfs + "/smb-share:server=nas,share=photos");
        QCOMPARE(int(read(d + "/calls").count('\n')), calls);

        // A server not seen before: gio asks whether to trust it, with its
        // choices numbered from 1, and takes the number back.
        write(d + "/gio", "#!/bin/sh\n"
                          "[ \"$1 $2\" = \"mount -li\" ] && exit 0\n"
                          "echo \"The authenticity of host 'box' can't be established.\"\n"
                          "echo 'Key fingerprint: SHA256:abc'\n"
                          "echo '[1] Log In Anyway'\n"
                          "echo '[2] Cancel Login'\n"
                          "printf 'Choice: '; read c\n"
                          "[ \"$c\" = 1 ] && mkdir -p \"" + QFile::encodeName(gvfs) + "/sftp:host=box,user=new\" && exit 0\n"
                          "echo 'gio: sftp://new@box/: Login dialog cancelled' >&2; exit 2\n");
        asked.clear();
        w.setPromptAnswerer([&](const Devices::Prompt &p) -> std::optional<QString> {
            asked << p;
            return QString("1");
        });
        w.connectToServer("sftp://new@box/");
        QTRY_COMPARE(tab->currentPath(), gvfs + "/sftp:host=box,user=new");
        QCOMPARE(asked.size(), 1);
        QCOMPARE(asked.at(0).label, QString("Choice"));
        QCOMPARE(asked.at(0).choices, QStringList({"Log In Anyway", "Cancel Login"}));
        QVERIFY(asked.at(0).message.contains("authenticity of host 'box'"));
        QVERIFY(asked.at(0).message.contains("SHA256:abc"));
    }

    void preferencesWindowChangesSettings()
    {
        QTemporaryDir dir;
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        ListerManager manager(&settings);
        MainWindow *first = manager.openDefault(dir.path());
        MainWindow *second = manager.openDefault(dir.path());
        first->showPreferences();
        PreferencesDialog *prefs = first->preferences();
        QVERIFY(prefs);
        // One window for the program.
        second->showPreferences();
        QCOMPARE(second->preferences(), prefs);
        const QStringList pages = prefs->pages();
        for (const char *page : {"Copying and moving", "Deleting", "File lists", "Finding", "Tabs", "Windows",
                                 "Mouse and keyboard", "Folder tree", "Viewer", "Favourites and history", "Desktop"})
            QVERIFY2(pages.contains(page), page);

        // A tick applies at once, to every window, and is saved.
        auto *parent = qobject_cast<QCheckBox *>(prefs->control("Show .. at the top of the list"));
        QVERIFY(parent);
        QVERIFY(!parent->isChecked());
        parent->click();
        QVERIFY(first->tabOptions().parentItem);
        QVERIFY(second->tabOptions().parentItem);
        QVERIFY(settings.value("list/parentItem").toBool());

        // A change made elsewhere shows in the window.
        TabOptions options = second->tabOptions();
        options.useTrash = false;
        second->setTabOptions(options);
        auto *trash = qobject_cast<QCheckBox *>(prefs->control("Delete moves to the trash"));
        QVERIFY(trash);
        QVERIFY(!trash->isChecked());

        // Drop-down lists.
        auto *position = qobject_cast<QComboBox *>(prefs->control("Tabs go at the:"));
        QVERIFY(position);
        QCOMPARE(position->currentText(), QString("Top"));
        position->setCurrentIndex(1);
        emit position->activated(1);
        QCOMPARE(first->tabOptions().position, TabOptions::Position::Bottom);
        auto *tabKey = qobject_cast<QComboBox *>(prefs->control("The Tab key:"));
        tabKey->setCurrentIndex(1);
        emit tabKey->activated(1);
        QVERIFY(second->tabOptions().tabMovesThroughWindow);

        // Settings that depend on another follow it.
        QWidget *popup = prefs->control("Show a list");
        QVERIFY(popup->parentWidget()->isEnabled() && popup->isEnabled());
        qobject_cast<QCheckBox *>(prefs->control("Complete paths"))->click();
        QVERIFY(!first->tabOptions().completePaths);
        QVERIFY(!popup->isEnabled());

        // Tree settings, which had their own dialog.
        auto *indent = qobject_cast<QSpinBox *>(prefs->control("Indent:"));
        QVERIFY(indent);
        indent->setValue(30);
        QCOMPARE(second->tabOptions().tree.indent, 30);

        // Settings for the windows themselves.
        auto *remember = qobject_cast<QCheckBox *>(prefs->control("Remember a window when it's closed"));
        QVERIFY(remember);
        const bool was = manager.remembersOnClose();
        remember->click();
        QCOMPARE(manager.remembersOnClose(), !was);
        prefs->close();
    }

    void preferencesWindowSearches()
    {
        QTemporaryDir dir;
        MainWindow w(dir.path());
        w.showPreferences();
        PreferencesDialog *prefs = w.preferences();
        QVERIFY(prefs);
        const int all = int(prefs->pages().size());
        QVERIFY(prefs->showPage("Tabs"));
        QCOMPARE(prefs->currentPage(), QString("Tabs"));

        // Only pages with a match stay, and on them only what matches.
        prefs->setSearch("trash");
        QVERIFY(prefs->pages().contains("Deleting"));
        QVERIFY(prefs->pages().contains("Folder tree"));
        QVERIFY(!prefs->pages().contains("Tabs"));
        QVERIFY(!prefs->pages().contains("Finding"));
        QVERIFY(prefs->currentPage() == "Deleting" || prefs->currentPage() == "Folder tree");
        QVERIFY(prefs->showPage("Deleting"));
        QVERIFY(prefs->shownSettings().contains("Delete moves to the trash"));
        QVERIFY(!prefs->shownSettings().contains("Ask about each file"));
        // Every word has to match, in any order, ignoring case.
        prefs->setSearch("TRASH ask");
        QCOMPARE(prefs->shownSettings(), QStringList{"Ask before moving to the trash"});
        // A page's or a group's name finds everything on it.
        prefs->setSearch("filter bar");
        QVERIFY(prefs->pages().contains("Finding"));
        QCOMPARE(prefs->shownSettings().size(), 3);
        // Tool tips and extra words count too.
        prefs->setSearch("default file manager");
        QCOMPARE(prefs->pages(), QStringList{"Desktop"});
        prefs->setSearch("overwrite");
        QCOMPARE(prefs->shownSettings(), QStringList{"When a name is already taken:"});
        prefs->setSearch("nothing like this");
        QVERIFY(prefs->pages().isEmpty());
        QVERIFY(prefs->currentPage().isEmpty());
        QVERIFY(prefs->shownSettings().isEmpty());
        prefs->setSearch(QString());
        QCOMPARE(prefs->pages().size(), all);
        QVERIFY(prefs->showPage("Deleting"));
        QVERIFY(prefs->shownSettings().contains("Delete moves to the trash"));
        QVERIFY(prefs->shownSettings().contains("Ask about each file"));
        prefs->close();
    }

    void sharedSettingsFileIsFollowed()
    {
        // Two CargoHatches with one settings file, as two people (or two
        // computers, through a synced folder) would have.
        QTemporaryDir dir;
        const QString file = dir.path() + "/shared/cargohatch.conf";
        QSettings mine(file, QSettings::IniFormat);
        QSettings theirs(file, QSettings::IniFormat);
        ListerManager first(&mine);
        ListerManager second(&theirs);
        MainWindow *window = second.openDefault(dir.path());
        TabOptions options = first.tabOptions();
        QVERIFY(!options.parentItem);
        options.parentItem = true;
        options.colorRules = {{"~/Shared", "green"}};
        first.setTabOptions(options);
        QTRY_VERIFY_WITH_TIMEOUT(second.tabOptions().parentItem, 5000);
        QVERIFY(window->tabOptions().parentItem);
        QCOMPARE(window->tabOptions().colorRules.size(), 1);
        // A change made by hand is picked up too.
        {
            QSettings editor(file, QSettings::IniFormat);
            editor.setValue("tabs/position", "bottom");
        }
        QTRY_COMPARE_WITH_TIMEOUT(window->tabOptions().position, TabOptions::Position::Bottom, 5000);
        QTRY_COMPARE_WITH_TIMEOUT(first.tabOptions().position, TabOptions::Position::Bottom, 5000);
        // Its own changes don't make it apply the options again.
        QVERIFY(second.tabOptions().parentItem);
    }

    void systemSettingsAreTheStartingPoint()
    {
        // /etc/xdg/cargohatch/cargohatch.ini gives every user's settings
        // until they change them.
        QTemporaryDir dir;
        QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, dir.path() + "/etc");
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path() + "/home");
        {
            QSettings system(QSettings::IniFormat, QSettings::SystemScope, "cargohatch", "cargohatch");
            QCOMPARE(system.fileName(), dir.path() + "/etc/cargohatch/cargohatch.ini");
            system.setValue("tabs/position", "left");
            system.setValue("list/parentItem", true);
        }
        TabOptions options;
        QString userFile;
        {
            QSettings settings(QSettings::IniFormat, QSettings::UserScope, "cargohatch", "cargohatch");
            userFile = settings.fileName();
            options = TabOptions::load(settings);
            QCOMPARE(options.position, TabOptions::Position::Left);
            QVERIFY(options.parentItem);
            options.parentItem = false;
            options.save(settings);
        }
        {
            QSettings settings(QSettings::IniFormat, QSettings::UserScope, "cargohatch", "cargohatch");
            QVERIFY(!TabOptions::load(settings).parentItem);
            QCOMPARE(TabOptions::load(settings).position, TabOptions::Position::Left);
        }
        QVERIFY(userFile.startsWith(dir.path() + "/home/"));
        QCOMPARE(Instance::defaultConfigFile(), userFile);
        // Back as the other tests expect.
        QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, "/etc/xdg");
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,
                           QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation));
    }

    void foldersVisitedAreRemembered()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath("history/folders.json");
        FolderHistory::setFile(file);
        FolderHistory *history = FolderHistory::instance();
        FolderHistory::setTransitMs(0);
        history->setOptions({});
        int who = 0;
        for (const char *path : {"/a", "/b", "/a", "/c", "/a", "/b"})
            history->visit(&who, path);
        QList<FolderHistory::Visit> recent = history->recent(10);
        QCOMPARE(recent.size(), 3);
        QCOMPARE(recent.at(0).path, QString("/b"));
        QCOMPARE(history->recent(1).size(), 1);
        // Frequent: often enough, and not excluded or skipped.
        QList<FolderHistory::Visit> often = history->frequent(10, 2, {});
        QCOMPARE(often.size(), 2);
        QCOMPARE(often.at(0).path, QString("/a"));
        QCOMPARE(often.at(0).count, 3);
        QCOMPARE(history->frequent(10, 3, {}).size(), 1);
        QVERIFY(history->frequent(10, 2, {"/a"}).at(0).path == "/b");
        QCOMPARE(history->frequent(10, 2, {}, {"/a", "/b"}).size(), 0);
        // Inside archives only when asked.
        write(dir.path() + "/x.zip", "not really");
        history->visit(&who, dir.path() + "/x.zip/inner");
        QCOMPARE(history->recent(10).size(), 3);
        // Kept, and read back.
        history->save();
        BackgroundSave::flush();
        QVERIFY(QFile::exists(file));
        FolderHistory::setFile(file);
        QCOMPARE(history->recent(10).size(), 3);
        // FAV-04: off, nothing is recorded.
        history->setOptions({false, false, true});
        history->visit(&who, "/d");
        QCOMPARE(history->recent(10).size(), 3);
        history->setOptions({});
        history->clear();
        QVERIFY(history->recent(10).isEmpty());

        // A folder left at once was only passed through.
        FolderHistory::setTransitMs(300);
        history->visit(&who, "/through");
        history->visit(&who, "/stayed");
        int other = 0;
        history->visit(&other, "/elsewhere");
        QTRY_COMPARE(history->recent(10).size(), 2);
        QTest::qWait(700);
        QStringList paths;
        for (const FolderHistory::Visit &v : history->recent(10))
            paths << v.path;
        QVERIFY(paths.contains("/stayed"));
        QVERIFY(paths.contains("/elsewhere"));
        QVERIFY(!paths.contains("/through"));
        FolderHistory::setTransitMs(2000);
        FolderHistory::setFile(m_state.filePath("folders.json"));
    }

    void historyMenusAndForgetting()
    {
        QTemporaryDir dir;
        for (const char *n : {"one", "two", "three"})
            QDir(dir.path()).mkdir(n);
        const QString root = canonical(dir.path());
        FolderHistory::setFile(dir.filePath("folders.json"));
        FolderHistory::setTransitMs(0);
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        ListerManager manager(&settings);
        MainWindow *w = manager.openDefault(root);
        FolderTab *tab = w->activeTab();
        for (const char *n : {"one", "two", "one", "three", "one", "two", "one"})
            QVERIFY(tab->openPath(root + "/" + n));

        // Go → Recent Folders: newest first, not the one shown.
        QMenu *recent = menuEntry(w->menuBar()->actions().at(3)->menu(), "Recent Folders")->menu();
        emit recent->aboutToShow();
        QCOMPARE(recent->actions().at(0)->toolTip(), root + "/two");
        QCOMPARE(recent->actions().at(1)->toolTip(), root + "/three");
        recent->actions().at(1)->trigger();
        QCOMPARE(tab->currentPath(), root + "/three");

        // Favourites → Frequent Folders: four visits make one.
        QAction *frequentEntry = nullptr;
        for (QAction *a : w->menuBar()->actions())
            if (a->menu() && !frequentEntry)
                frequentEntry = menuEntry(a->menu(), "Frequent Folders");
        QVERIFY(frequentEntry);
        QMenu *frequent = frequentEntry->menu();
        emit frequent->aboutToShow();
        QCOMPARE(frequent->actions().at(0)->toolTip().section(',', 0, 0), root + "/one");
        QVERIFY(!frequent->actions().at(1)->isEnabled() || frequent->actions().at(1)->isSeparator());
        // Never suggest one.
        QVERIFY(tab->openPath(root + "/one"));
        emit frequent->aboutToShow();
        menuEntry(frequent, "Never Suggest This Folder")->trigger();
        QCOMPARE(w->tabOptions().frequentExclusions, QStringList{root + "/one"});
        emit frequent->aboutToShow();
        QVERIFY(!frequent->actions().at(0)->isEnabled()); // "None yet"

        // FAV-04: forgetting.
        QVERIFY(tab->history().canGoBack());
        w->clearBackAndForward();
        QVERIFY(!tab->history().canGoBack());
        QCOMPARE(tab->currentPath(), root + "/one");
        TabOptions options = w->tabOptions();
        options.selectPatterns = {"*.txt"};
        options.createNames = {"New"};
        w->setTabOptions(options);
        w->clearTyped();
        QVERIFY(w->tabOptions().selectPatterns.isEmpty());
        QVERIFY(w->tabOptions().createNames.isEmpty());
        w->display(0)->addTab(root);
        w->display(0)->closeTab(1);
        QCOMPARE(w->closedTabs().size(), 1);
        w->clearClosed();
        QVERIFY(w->closedTabs().isEmpty());
        w->clearFoldersVisited();
        emit recent->aboutToShow();
        QVERIFY(!recent->actions().at(0)->isEnabled()); // "No folders yet"

        FolderHistory::setTransitMs(2000);
        FolderHistory::setFile(m_state.filePath("folders.json"));
    }

    void tabColorRulesCanBeEdited()
    {
        const QString home = QDir::homePath();
        TabColorsDialog dialog({{"~/Work", "green"}, {"/mnt/*", "red"}}, home + "/Music");
        QCOMPARE(dialog.rules().size(), 2);
        QCOMPARE(dialog.rules().at(0).pattern, QString("~/Work"));
        QCOMPARE(dialog.rules().at(1).color, QString("red"));

        // The current folder is written with ~, once.
        dialog.addCurrentFolder();
        dialog.addCurrentFolder();
        QCOMPARE(dialog.rules().size(), 3);
        QCOMPARE(dialog.rules().at(2).pattern, QString("~/Music"));
        QVERIFY(Theme::hueNames().contains(dialog.rules().at(2).color));

        // Order matters: the first match wins.
        dialog.moveSelected(-1);
        dialog.moveSelected(-1);
        dialog.moveSelected(-1); // already at the top
        QCOMPARE(dialog.rules().at(0).pattern, QString("~/Music"));
        QCOMPARE(dialog.rules().at(1).pattern, QString("~/Work"));
        QCOMPARE(dialog.rules().at(1).color, QString("green")); // the colour moved with it
        auto *colour = qobject_cast<QComboBox *>(dialog.list()->itemWidget(dialog.list()->topLevelItem(1), 1));
        QVERIFY(colour);
        colour->setCurrentIndex(colour->findData("blue"));
        QCOMPARE(dialog.rules().at(1).color, QString("blue"));

        dialog.list()->setCurrentItem(dialog.list()->topLevelItem(2));
        dialog.removeSelected();
        QCOMPARE(dialog.rules().size(), 2);
        // A rule without a folder is left out.
        dialog.addRule("  ");
        QCOMPARE(dialog.rules().size(), 2);

        TabOptions options;
        options.colorRules = dialog.rules();
        QCOMPARE(options.colorFor(home + "/Work/cargohatch"), QString("blue"));
        QCOMPARE(options.colorFor(home + "/Music"), dialog.rules().at(0).color);
        QVERIFY(options.colorFor("/mnt/usb").isEmpty());
    }

    void favoritesBarTakesDropsAndMoves()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        for (const char *n : {"one", "two", "three"})
            QDir().mkpath(base + "/" + n);
        write(base + "/note.txt", "n");
        MainWindow w(base);
        TabOptions options = w.tabOptions();
        options.favoritesBar = true;
        options.favoritesAutoSort = false;
        options.favorites.bar = {Favorite::folder(base + "/one"), Favorite::folder(base + "/two")};
        w.setTabOptions(options);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FavoritesBar *bar = w.favoritesBar();
        QTRY_VERIFY(bar->isVisible());
        auto paths = [&] {
            QStringList list;
            for (const Favorite &f : w.tabOptions().favorites.bar)
                list << QFileInfo(f.path).fileName();
            return list;
        };
        // Dropped at the far end: added last; at the start: first.
        QVERIFY(drop(bar, QPoint(bar->width() - 5, bar->height() / 2), {base + "/three"}));
        QTRY_COMPARE(paths(), QStringList({"one", "two", "three"}));
        QVERIFY(drop(bar, QPoint(1, bar->height() / 2), {base + "/note.txt"}));
        QTRY_COMPARE(paths(), QStringList({"note.txt", "one", "two", "three"}));
        QCOMPARE(w.tabOptions().favorites.bar.first().type, Favorite::Type::File);
        // A favourite dragged along the bar: "three" to the front.
        QMimeData move;
        move.setData("application/x-cargohatch-favorite-index", "3");
        const QPoint front(1, bar->height() / 2);
        QDragEnterEvent enter(front, Qt::MoveAction, &move, Qt::LeftButton, {});
        QApplication::sendEvent(bar, &enter);
        QDropEvent dropped(front, Qt::MoveAction, &move, Qt::LeftButton, {});
        QApplication::sendEvent(bar, &dropped);
        QTRY_COMPARE(paths(), QStringList({"three", "note.txt", "one", "two"}));
        // Kept in name order, it says so rather than moving.
        options = w.tabOptions();
        options.favoritesAutoSort = true;
        w.setTabOptions(options);
        move.setData("application/x-cargohatch-favorite-index", "0");
        QApplication::sendEvent(bar, &enter);
        QDropEvent again(QPoint(bar->width() - 5, bar->height() / 2), Qt::MoveAction, &move, Qt::LeftButton, {});
        QApplication::sendEvent(bar, &again);
        QTRY_VERIFY(w.statusBar()->currentMessage().contains("name order"));
        // Text that isn't files is turned away.
        QMimeData text;
        text.setText("hello");
        QDragEnterEvent plain(front, Qt::CopyAction, &text, Qt::LeftButton, {});
        QApplication::sendEvent(bar, &plain);
        QVERIFY(!plain.isAccepted());
    }

    void listSelectsFirstAndArrivals()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        QDir().mkpath(base + "/from");
        QDir().mkpath(base + "/to");
        write(base + "/from/b.txt", "b");
        write(base + "/from/a.txt", "a");
        write(base + "/to/z.txt", "z");
        MainWindow w(base);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 2);
        TabOptions options = w.tabOptions();
        options.selectFirst = true;
        options.selectArrivals = true;
        w.setTabOptions(options);
        // The first item, selected, when a folder opens.
        tab->openPath(base + "/from");
        QTRY_COMPARE(tab->selectedPaths(), QStringList({base + "/from/a.txt"}));
        // Copied to the other side: selected there.
        w.setDual(true);
        FolderTab *other = w.display(1)->currentTab();
        other->openPath(base + "/to");
        QTRY_COMPARE(other->selectedPaths(), QStringList({base + "/to/z.txt"}));
        w.activateSide(0);
        tab->selectAll();
        QTRY_COMPARE(tab->selectedCount(), 2);
        OperationRunner *runner = w.copySelection(false);
        QVERIFY(runner);
        runner->setQuiet(true);
        QTRY_COMPARE(toSet(other->selectedPaths()), QSet<QString>({base + "/to/a.txt", base + "/to/b.txt"}));
        options.selectFirst = false;
        options.selectArrivals = false;
        w.setTabOptions(options);
    }

    void listPutsNewItemsAtTheEnd()
    {
        QTemporaryDir dir;
        write(dir.path() + "/a.txt", "a");
        write(dir.path() + "/c.txt", "c");
        FileModel model;
        FileSortProxy proxy(&model);
        proxy.sort(int(Column::Name), Qt::AscendingOrder);
        model.setFolder(dir.path());
        QTRY_VERIFY(!model.isLoading());
        auto order = [&] {
            QStringList names;
            for (int row = 0; row < proxy.rowCount(); ++row)
                names << proxy.index(row, 0).data().toString();
            return names;
        };
        // Off: sorted into place.
        write(dir.path() + "/b.txt", "b");
        QTRY_COMPARE(order(), QStringList({"a.txt", "b.txt", "c.txt"}));
        FileModel::setNewAtEnd(true);
        write(dir.path() + "/0.txt", "0");
        write(dir.path() + "/aa.txt", "a");
        QTRY_COMPARE(order().size(), 5);
        QCOMPARE(order().mid(0, 3), QStringList({"a.txt", "b.txt", "c.txt"}));
        QCOMPARE(toSet(order().mid(3)), QSet<QString>({"0.txt", "aa.txt"}));
        // Reversed, they're still last.
        proxy.sort(int(Column::Name), Qt::DescendingOrder);
        QCOMPARE(order().mid(0, 3), QStringList({"c.txt", "b.txt", "a.txt"}));
        // Sorting again puts them in place.
        model.forgetArrivals();
        proxy.sort(int(Column::Name), Qt::AscendingOrder);
        QCOMPARE(order(), QStringList({"0.txt", "a.txt", "aa.txt", "b.txt", "c.txt"}));
        FileModel::setNewAtEnd(false);
    }

    void folderChooserNamesItsWindow()
    {
        // Offscreen there's no desktop to name the window to; it says
        // nothing rather than guessing (COPY-23).
        QVERIFY(PortalFolderPicker::windowIdentifier(nullptr).isEmpty());
        QWidget window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(PortalFolderPicker::windowIdentifier(&window).isEmpty());
    }

    void windowsSendFilesByEmail()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/folder");
        write(dir.path() + "/a.txt", "a");
        write(dir.path() + "/b.txt", "b");
        const QString root = canonical(dir.path());
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 3);
        QStringList mailed;
        MainWindow::setMailer([&](const QStringList &files, QString *) {
            mailed = files;
            return true;
        });
        tab->selectNames({"a.txt", "b.txt"});
        QTRY_COMPARE(tab->selectedPaths().size(), 2);
        QMenu *menu = w.contextMenu(true);
        QAction *send = menuEntry(menu, "Send by Email");
        QVERIFY(send);
        send->trigger();
        delete menu;
        QCOMPARE(toSet(mailed), QSet<QString>({root + "/a.txt", root + "/b.txt"}));
        // Folders go in a zip instead.
        tab->selectNames({"a.txt", "folder"});
        QTRY_COMPARE(tab->selectedPaths().size(), 2);
        menu = w.contextMenu(true);
        QVERIFY(!menuEntry(menu, "Send by Email"));
        delete menu;
        QVERIFY(!w.emailSelection());
        QVERIFY(tab->statusText().contains("Archive and Email"));
        MainWindow::setMailer({});
    }

    void archivesMoveItemsOut()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        QTemporaryDir cache;
        const QByteArray before = qgetenv("XDG_CACHE_HOME");
        qputenv("XDG_CACHE_HOME", cache.path().toUtf8());
        const QString zip = dir.path() + "/box.zip";
        QVERIFY(makeArchive(zip, "zip", {{"a.txt", "aaa"}, {"docs/b.txt", "bbb"}, {"c.txt", "ccc"}, {"d.txt", "ddd"}}));
        const QString out = dir.path() + "/out";
        QDir().mkpath(out);

        // Moved: out, then gone from the archive.
        FileOperation move(FileOperation::Kind::Move, {zip + "/a.txt", zip + "/docs"}, out);
        move.run();
        QVERIFY2(move.errors().isEmpty(), qPrintable(move.errors().join('\n')));
        QCOMPARE(read(out + "/a.txt"), QByteArray("aaa"));
        QCOMPARE(read(out + "/docs/b.txt"), QByteArray("bbb"));
        QCOMPARE(namesIn(zip), QStringList({"c.txt", "d.txt"}));
        // Not all of it came out: the archive keeps everything.
        write(out + "/c.txt", "mine");
        FileOperation kept(FileOperation::Kind::Move, {zip + "/c.txt", zip + "/d.txt"}, out);
        kept.setWhenExists(WhenExists::Skip);
        kept.setUnattended(true);
        kept.run();
        QCOMPARE(read(out + "/d.txt"), QByteArray("ddd"));
        QCOMPARE(namesIn(zip), QStringList({"c.txt", "d.txt"}));
        QVERIFY(kept.skipped().join(' ').contains("nothing was taken out"));
        QFile::remove(out + "/c.txt");
        QFile::remove(out + "/d.txt");

        // Through the window: Move To, and cut and paste.
        const QString root = canonical(dir.path());
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QVERIFY(tab->openPath(root + "/box.zip"));
        QTRY_COMPARE(tab->itemCount(), 2);
        tab->selectNames({"d.txt"});
        QTRY_COMPARE(tab->selectedPaths().size(), 1);
        OperationRunner *runner = w.copySelection(true, root + "/out");
        QVERIFY(runner);
        runner->setQuiet(true);
        QSignalSpy moved(runner, &OperationRunner::finished);
        QVERIFY(moved.wait(5000));
        QCOMPARE(read(root + "/out/d.txt"), QByteArray("ddd"));
        QTRY_COMPARE(tab->itemCount(), 1);
        tab->selectNames({"c.txt"});
        QTRY_COMPARE(tab->selectedPaths().size(), 1);
        w.copyToClipboard(true);
        QVERIFY(tab->openPath(root + "/out"));
        QTRY_COMPARE(tab->itemCount(), 3);
        runner = w.pasteFiles();
        QVERIFY(runner);
        runner->setQuiet(true);
        QSignalSpy pasted(runner, &OperationRunner::finished);
        QVERIFY(pasted.wait(5000));
        QCOMPARE(read(root + "/out/c.txt"), QByteArray("ccc"));
        QTRY_VERIFY(w.lastArchiveRemoval());
        QTRY_COMPARE(namesIn(root + "/box.zip"), QStringList());
        qputenv("XDG_CACHE_HOME", before);
    }

    void archivesNewFoldersAndDuplicates()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        const QString zip = dir.path() + "/box.zip";
        QVERIFY(makeArchive(zip, "zip", {{"a.txt", "aaa"}, {"docs/b.txt", "bbb"}, {"run.sh", "#!/bin/sh"}}));
        // New folders, with the ones leading to them.
        FileOperation folders(FileOperation::Kind::NewFolderInArchive, {zip + "/new/deep", zip + "/docs/more"});
        folders.run();
        QVERIFY2(folders.errors().isEmpty(), qPrintable(folders.errors().join('\n')));
        QCOMPARE(namesIn(zip), QStringList({"a.txt", "docs/b.txt", "docs/more/", "new/", "new/deep/", "run.sh"}));
        QCOMPARE(folders.created(), QStringList({zip + "/new/deep", zip + "/docs/more"}));
        // A file in the way says so.
        FileOperation clash(FileOperation::Kind::NewFolderInArchive, {zip + "/a.txt"});
        clash.run();
        QCOMPARE(clash.errors().size(), 1);

        // Duplicates of a file and a folder, under free names.
        FileOperation dup(FileOperation::Kind::DuplicateInArchive, {zip + "/a.txt", zip + "/docs", zip + "/run.sh"});
        dup.run();
        QVERIFY2(dup.errors().isEmpty(), qPrintable(dup.errors().join('\n')));
        QCOMPARE(inside(zip, "a (2).txt"), QByteArray("aaa"));
        QCOMPARE(inside(zip, "docs (2)/b.txt"), QByteArray("bbb"));
        QVERIFY(namesIn(zip).contains("docs (2)/more/"));
        QCOMPARE(inside(zip, "a.txt"), QByteArray("aaa"));
        const QString out = dir.path() + "/out";
        FileOperation extract(FileOperation::Kind::Extract, {zip}, out);
        extract.run();
        QVERIFY(QFileInfo(out + "/run (2).sh").isExecutable());
        // Again: the next free name.
        FileOperation again(FileOperation::Kind::DuplicateInArchive, {zip + "/a.txt"});
        again.run();
        QCOMPARE(again.created(), QStringList{zip + "/a (3).txt"});

        // A hard link inside a copied folder points into the copy.
        const QString tar = dir.path() + "/hard.tar";
        QVERIFY(makeArchive(tar, "pax", {{"d/", {}}, {"d/one.txt", "shared"}, {"d/two.txt", "hardlink:d/one.txt"}}));
        FileOperation hard(FileOperation::Kind::DuplicateInArchive, {tar + "/d"});
        hard.run();
        QVERIFY2(hard.errors().isEmpty(), qPrintable(hard.errors().join('\n')));
        const QString hardOut = dir.path() + "/hard-out";
        FileOperation hardExtract(FileOperation::Kind::Extract, {tar}, hardOut);
        hardExtract.run();
        QCOMPARE(read(hardOut + "/d (2)/two.txt"), QByteArray("shared"));
        QCOMPARE(read(hardOut + "/d/two.txt"), QByteArray("shared"));
    }

    void windowsCheckOutOfArchives()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        QTemporaryDir cache;
        const QByteArray before = qgetenv("XDG_CACHE_HOME");
        qputenv("XDG_CACHE_HOME", cache.path().toUtf8());
        const QString zip = dir.path() + "/box.zip";
        QVERIFY(makeArchive(zip, "zip", {{"notes.txt", "first draft"}, {"docs/plan.txt", "plan"}}));
        QVERIFY(makeArchive(dir.path() + "/old.cpio", "cpio", {{"c.txt", "c"}}));
        const QString root = canonical(dir.path());
        QStringList opened;
        FolderTab::setOpener([&](const QString &path) {
            opened << path;
            return true;
        });
        MainWindow::checkouts()->setSettleTime(50);
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 2);

        // Opened, edited and saved: the archive has the new version.
        OperationRunner *runner = w.openFromArchive(tab, {root + "/box.zip/docs/plan.txt"});
        QVERIFY(runner);
        runner->setQuiet(true);
        QSignalSpy done(runner, &OperationRunner::finished);
        QVERIFY(done.wait(5000));
        QCOMPARE(opened.size(), 1);
        QVERIFY(QFileInfo(opened.first()).isWritable());
        write(opened.first(), "second draft");
        QTRY_COMPARE_WITH_TIMEOUT(inside(root + "/box.zip", "docs/plan.txt"), QByteArray("second draft"), 10000);
        // Saved the way many editors do: a new file renamed over it.
        write(opened.first() + ".tmp", "third draft");
        QVERIFY(::rename(QFile::encodeName(opened.first() + ".tmp").constData(),
                         QFile::encodeName(opened.first()).constData()) == 0);
        QTRY_COMPARE_WITH_TIMEOUT(inside(root + "/box.zip", "docs/plan.txt"), QByteArray("third draft"), 10000);
        QCOMPARE(inside(root + "/box.zip", "notes.txt"), QByteArray("first draft"));
        QVERIFY(!namesIn(root + "/box.zip").contains("docs/plan.txt.tmp"));

        // From a kind that can only be read: read-only, and left alone.
        runner = w.openFromArchive(tab, {root + "/old.cpio/c.txt"});
        runner->setQuiet(true);
        QSignalSpy readOnly(runner, &OperationRunner::finished);
        QVERIFY(readOnly.wait(5000));
        QCOMPARE(opened.size(), 2);
        QVERIFY(!QFileInfo(opened.last()).isWritable());

        // ARC-18: closing the last window while it may still be open warns
        // that later saves won't go back; Cancel keeps CargoHatch running.
        QCOMPARE(MainWindow::checkouts()->items(), QStringList({root + "/box.zip/docs/plan.txt"}));
        QSettings settings(dir.path() + "/c.conf", QSettings::IniFormat);
        ListerManager manager(&settings);
        QPointer<MainWindow> last = manager.openDefault(dir.path());
        QVERIFY(QTest::qWaitForWindowExposed(last));
        QString said;
        auto answer = [&](bool quitAnyway) {
            QTimer::singleShot(0, [&said, quitAnyway] {
                auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                QVERIFY(box);
                said = box->text() + ' ' + box->informativeText();
                for (QAbstractButton *b : box->buttons())
                    if ((box->buttonRole(b) == QMessageBox::DestructiveRole) == quitAnyway &&
                        (quitAnyway || box->standardButton(b) == QMessageBox::Cancel)) {
                        b->click();
                        return;
                    }
            });
        };
        answer(false);
        QVERIFY(!last->close());
        QVERIFY(said.contains("plan.txt (from box.zip)"));
        QVERIFY(said.contains("won't go back into box.zip"));
        QVERIFY(last && last->isVisible());
        // A second window can close without asking; the last one asks.
        MainWindow *other = manager.openDefault(dir.path());
        QVERIFY(other->close());
        answer(true);
        QVERIFY(last->close());
        QTRY_VERIFY(!last);
        FolderTab::setOpener({});
        qputenv("XDG_CACHE_HOME", before);
    }

    // CRC-32 as zip uses it, worked out here to check the zip's own.
    static quint32 crc32(const QByteArray &data)
    {
        quint32 crc = 0xffffffff;
        for (const char c : data) {
            crc ^= quint8(c);
            for (int k = 0; k < 8; ++k)
                crc = (crc >> 1) ^ (0xedb88320 & (0 - (crc & 1)));
        }
        return ~crc;
    }

    void archivesShowZipDetails()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        const QByteArray text = QByteArray("the quick brown fox ").repeated(200);
        const QString zip = dir.path() + "/details.zip";
        QVERIFY(makeArchive(zip, "zip", {{"text.txt", text}, {"docs/a.txt", "aaa"}}));
        ZipDirectory::Listing listing = ZipDirectory::read(zip);
        QVERIFY(listing.ok);
        QCOMPARE(listing.items.size(), 2);
        QCOMPARE(listing.items.value("text.txt").size, text.size());
        QCOMPARE(listing.items.value("text.txt").crc, crc32(text));
        QCOMPARE(listing.items.value("text.txt").method, QString("Deflate"));
        QVERIFY(listing.items.value("text.txt").packedSize < text.size() / 10);
        // As the list shows them.
        bool found = false;
        const FileEntry entry = Archives::entry(zip, "text.txt", &found);
        QVERIFY(found);
        QCOMPARE(entry.packedSize, listing.items.value("text.txt").packedSize);
        QCOMPARE(entry.checksum, QString("%1").arg(crc32(text), 8, 16, QLatin1Char('0')).toUpper());
        QCOMPARE(entry.method, QString("Deflate"));
        QCOMPARE(Columns::title(Column::PackedSize), QString("Packed Size"));
        QCOMPARE(Columns::fromId("crc"), Column::Checksum);

        // Stored, and protected.
        write(dir.path() + "/plain.txt", text);
        ArchiveOptions stored;
        stored.name = "stored";
        stored.level = 0;
        makeArchives({dir.path() + "/plain.txt"}, dir.path(), stored);
        QCOMPARE(ZipDirectory::read(dir.path() + "/stored.zip").items.value("plain.txt").method, QString("Stored"));
        ArchiveOptions locked;
        locked.name = "locked";
        locked.password = "pw";
        makeArchives({dir.path() + "/plain.txt"}, dir.path(), locked);
        QCOMPARE(ZipDirectory::read(dir.path() + "/locked.zip").items.value("plain.txt").method,
                 QString("AES-256 Deflate"));

        // Zip64.
        const QString big = dir.path() + "/zip64.zip";
        archive *a = archive_write_new();
        archive_write_set_format_zip(a);
        archive_write_set_options(a, "zip:zip64");
        QCOMPARE(archive_write_open_filename(a, QFile::encodeName(big).constData()), ARCHIVE_OK);
        archive_entry *e = archive_entry_new();
        archive_entry_set_pathname(e, "inside.txt");
        archive_entry_set_filetype(e, AE_IFREG);
        archive_entry_set_perm(e, 0644);
        archive_entry_set_size(e, text.size());
        archive_write_header(a, e);
        archive_write_data(a, text.constData(), size_t(text.size()));
        archive_entry_free(e);
        archive_write_close(a);
        archive_write_free(a);
        listing = ZipDirectory::read(big);
        QVERIFY(listing.ok);
        QCOMPARE(listing.items.value("inside.txt").size, text.size());
        QCOMPARE(listing.items.value("inside.txt").crc, crc32(text));

        // Not a zip.
        QVERIFY(!ZipDirectory::read(dir.path() + "/plain.txt").ok);
    }

    void archivesKeepZipComments()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        const QString zip = dir.path() + "/c.zip";
        QVERIFY(makeArchive(zip, "zip", {{"a.txt", "aaa"}}));
        QCOMPARE(ZipDirectory::read(zip).comment, QString());
        QString error;
        // UTF-8, several lines, and the end record's own bytes in it.
        const QString comment = QString::fromUtf8("Holiday photos — été 2026\nPK\x05\x06 not an end");
        QVERIFY(ZipDirectory::setComment(zip, comment, &error));
        QCOMPARE(ZipDirectory::read(zip).comment, comment);
        QCOMPARE(inside(zip, "a.txt"), QByteArray("aaa"));
        // Shorter again.
        QVERIFY(ZipDirectory::setComment(zip, "short", &error));
        QCOMPARE(ZipDirectory::read(zip).comment, QString("short"));
        if (!Archives::sevenZip().isEmpty())
            QCOMPARE(sevenZipRun({"t", zip}), 0);
        QVERIFY(!ZipDirectory::setComment(zip, QString(70000, 'x'), &error));
        QVERIFY(error.contains("65,535"));

        // In the window: from the Archive menu, or straight.
        const QString root = canonical(dir.path());
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 1);
        tab->selectNames({"c.zip"});
        QTRY_COMPARE(tab->selectedPaths().size(), 1);
        QMenu *menu = w.contextMenu(true);
        QVERIFY(menuEntry(menu, "Zip Comment…"));
        delete menu;
        const QString text = "Kept by CargoHatch";
        QVERIFY(w.editZipComment(root + "/c.zip", &text));
        QCOMPARE(ZipDirectory::read(root + "/c.zip").comment, text);
        // Inside it too.
        QVERIFY(tab->openPath(root + "/c.zip"));
        QTRY_COMPARE(tab->itemCount(), 1);
        tab->selectNames({"a.txt"});
        QTRY_COMPARE(tab->selectedPaths().size(), 1);
        menu = w.contextMenu(true);
        QVERIFY(menuEntry(menu, "Zip Comment…"));
        delete menu;
    }

    void encryptedZipsAskForTheirPassword()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        for (const char *encryption : {"aes256", "zipcrypt"}) {
            const QString zip = dir.path() + "/locked-" + encryption + ".zip";
            QVERIFY(makeArchive(zip, "zip", {{"notes.txt", "secret notes"}, {"sub/b.txt", "bee"}}, nullptr, "s3cret",
                                encryption));
            // The names show without it; the contents don't.
            QCOMPARE(Archives::list(zip, {}).entries.size(), 2);
            QVERIFY(Archives::needsPassword(zip));
            QString error;
            QVERIFY(Archives::read(zip, "notes.txt", 100, &error).isEmpty());
            QVERIFY2(error.contains("protected by a password"), qPrintable(error));
            QVERIFY(!Archives::checkPassword(zip, "wrong", &error));
            QVERIFY(error.contains("isn't right"));
            QVERIFY(Archives::checkPassword(zip, "s3cret", &error));

            // Extracting asks, and goes on with the answer.
            QStringList asked;
            FileOperation op(FileOperation::Kind::Extract, {zip}, dir.path() + "/out-" + encryption);
            op.setPasswordResolver([&](const QString &archive) {
                asked << archive;
                Archives::setPassword(archive, "s3cret");
                return true;
            });
            op.run();
            QVERIFY2(op.errors().isEmpty(), qPrintable(op.errors().join('\n')));
            QCOMPARE(asked, QStringList({zip}));
            QCOMPARE(read(dir.path() + "/out-" + encryption + "/sub/b.txt"), QByteArray("bee"));
            // Nothing held it but the extraction, so it's forgotten.
            QVERIFY(Archives::needsPassword(zip));

            // Without an answer, its protected files fail and say why.
            FileOperation refused(FileOperation::Kind::Extract, {zip}, dir.path() + "/refused");
            refused.run();
            QCOMPARE(refused.errors().size(), 2);
            QVERIFY2(refused.errors().first().contains("protected by a password"), qPrintable(refused.errors().first()));

            // Held, as by a tab, the password stays for reading.
            Archives::hold(zip);
            Archives::setPassword(zip, "s3cret");
            QCOMPARE(Archives::read(zip, "notes.txt", 100, &error), QByteArray("secret notes"));
            QVERIFY(!Archives::needsPassword(zip));
            Archives::release(zip);
            QVERIFY(Archives::needsPassword(zip));
        }
    }

    void encrypted7zGoesThroughSevenZip()
    {
        if (Archives::sevenZip().isEmpty())
            QSKIP("7-Zip isn't installed");
        Archives::clearCache();
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/src/sub");
        write(dir.path() + "/src/a.txt", "alpha");
        write(dir.path() + "/src/sub/b.txt", "bravo");
        for (const QString &name : {QString("contents.7z"), QString("names.7z")}) {
            QStringList arguments{"a", "-bso0", "-bsp0", "-pk3y", dir.path() + "/" + name, "a.txt", "sub"};
            if (name == "names.7z")
                arguments.insert(4, "-mhe=on");
            QProcess p;
            p.setWorkingDirectory(dir.path() + "/src");
            p.start(Archives::sevenZip(), arguments);
            QVERIFY(p.waitForFinished());
            QCOMPARE(p.exitCode(), 0);
        }
        const QString contents = dir.path() + "/contents.7z";
        const QString names = dir.path() + "/names.7z";
        QVERIFY(Archives::readsThroughSevenZip(contents));
        QCOMPARE(Archives::list(contents, {}).entries.size(), 2);
        // With its names protected, there's nothing to list yet.
        const Archives::Listing hidden = Archives::list(names, {});
        QVERIFY(hidden.entries.isEmpty());
        QVERIFY2(hidden.error.contains("protected by a password"), qPrintable(hidden.error));
        QString error;
        for (const QString &archive : {contents, names}) {
            QVERIFY(Archives::needsPassword(archive));
            QVERIFY(!Archives::checkPassword(archive, "nope", &error));
            QVERIFY2(error.contains("isn't right"), qPrintable(error));
            QVERIFY2(Archives::checkPassword(archive, "k3y", &error), qPrintable(error));
            Archives::hold(archive);
            Archives::setPassword(archive, "k3y");
            QCOMPARE(Archives::list(archive, "sub").entries.size(), 1);
            QCOMPARE(Archives::read(archive, "sub/b.txt", 100, &error), QByteArray("bravo"));
            bool whole = false;
            QCOMPARE(Archives::read(archive, "a.txt", 3, &error, &whole), QByteArray("alp"));
            QVERIFY(!whole);
            FileOperation op(FileOperation::Kind::Extract, {archive}, dir.path() + "/out-" + QFileInfo(archive).baseName());
            op.run();
            QVERIFY2(op.errors().isEmpty(), qPrintable(op.errors().join('\n')));
            QCOMPARE(read(dir.path() + "/out-" + QFileInfo(archive).baseName() + "/sub/b.txt"), QByteArray("bravo"));
            QCOMPARE(read(dir.path() + "/out-" + QFileInfo(archive).baseName() + "/a.txt"), QByteArray("alpha"));
            Archives::release(archive);
        }
        // Forgotten once released: the names are hidden again.
        QVERIFY(Archives::list(names, {}).entries.isEmpty());
    }

    void tabsAskForArchivePasswords()
    {
        Archives::clearCache();
        QTemporaryDir dir;
        const QString zip = dir.path() + "/locked.zip";
        QVERIFY(makeArchive(zip, "zip", {{"notes.txt", "secret notes"}}, nullptr, "s3cret"));
        QStringList answers{"wrong", "s3cret"};
        QList<bool> wrongs;
        PasswordPrompt::setAsker([&](const QString &archive, bool wrong, bool *ok) {
            Q_UNUSED(archive);
            wrongs << wrong;
            *ok = !answers.isEmpty();
            return answers.isEmpty() ? QString() : answers.takeFirst();
        });
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 1);
        tab->openName("locked.zip");
        // Asked on the way in, again after a wrong one.
        QTRY_COMPARE(wrongs, QList<bool>({false, true}));
        QTRY_COMPARE(tab->itemCount(), 1);
        tab->selectNames({"notes.txt"});
        w.setViewerShown(true);
        QTRY_COMPARE(w.viewerPane()->contentText(), QString("secret notes"));
        // Not asked again while it's open.
        QVERIFY(tab->openPath(tab->currentPath()));
        QTest::qWait(50);
        QCOMPARE(wrongs.size(), 2);
        // Leaving forgets it.
        tab->goUp();
        QTRY_VERIFY(Archives::needsPassword(zip));
        PasswordPrompt::setAsker({});
    }

    void cameraRawShowsItsPreview()
    {
        // A tiny DNG made for these tests: a 64 × 48 sensor and a 48 × 32
        // preview, red on the left and blue on the right, with the camera
        // turned a quarter turn clockwise.
        const QString file = QFINDTESTDATA("data/camera.dng");
        QVERIFY(!file.isEmpty());
        const Preview p = Preview::load(file);
        QCOMPARE(p.kind, Preview::Kind::Image);
        QCOMPARE(p.image.size(), QSize(32, 48));
        QCOMPARE(p.imageSize, QSize(48, 64));
        QVERIFY(!p.note.isEmpty());
        // Turned upright: what was on the left is now at the top.
        const QColor top = p.image.pixelColor(16, 4), bottom = p.image.pixelColor(16, 44);
        QVERIFY2(top.red() > 150 && top.blue() < 100, qPrintable(top.name()));
        QVERIFY2(bottom.blue() > 150 && bottom.red() < 100, qPrintable(bottom.name()));

        const ImageFormats::Result small = ImageFormats::read(file, "image/x-adobe-dng", 16);
        QCOMPARE(small.image.size(), QSize(10, 16));
        QVERIFY(ImageFormats::isCameraRaw("image/x-nikon-nef"));
        QVERIFY(!ImageFormats::isCameraRaw("image/png"));
    }

    void imageConvertersReadOtherPictures()
    {
        QTemporaryDir dir;
        const QString root = canonical(dir.path());
        QImage picture(20, 10, QImage::Format_RGB32);
        picture.fill(Qt::green);
        QVERIFY(picture.save(root + "/real.png"));
        // Stands in for a converter: whatever it's given, it writes the PNG.
        write(root + "/convert.sh", QString("#!/bin/sh\ncat '%1'\n").arg(root + "/real.png").toUtf8());
        QFile::setPermissions(root + "/convert.sh", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        write(root + "/pic.xyz", "not a picture anyone knows");
        write(root + "/pic.pcx", "not really a PCX");

        QStringList errors;
        const QList<ImageFormats::Converter> parsed = ImageFormats::parse(
            {"xyz .ABC: " + root + "/convert.sh %f", "", "# a comment", "nocolon", "q: no file", ": x %f"}, &errors);
        QCOMPARE(parsed.size(), 1);
        QCOMPARE(parsed.first().extensions, QStringList({"xyz", "abc"}));
        QCOMPARE(errors.size(), 3);
        QVERIFY(errors.first().startsWith("Line 4"));

        // Nothing reads them yet.
        ImageFormats::setImageMagick(QString());
        ImageFormats::setConverters({}, true);
        Preview p = Preview::load(root + "/pic.pcx");
        QCOMPARE(p.kind, Preview::Kind::Info);
        QVERIFY(p.note.contains("kimageformats"));

        // The user's converter, by extension, even for a type that isn't a picture.
        ImageFormats::setConverters(parsed, true);
        p = Preview::load(root + "/pic.xyz");
        QCOMPARE(p.kind, Preview::Kind::Image);
        QCOMPARE(p.image.size(), QSize(20, 10));

        // ImageMagick, when it's there and allowed, reads the rest.
        ImageFormats::setImageMagick(root + "/convert.sh");
        QCOMPARE(Preview::load(root + "/pic.pcx").kind, Preview::Kind::Image);
        ImageFormats::setConverters(parsed, false);
        QCOMPARE(Preview::load(root + "/pic.pcx").kind, Preview::Kind::Info);

        // A converter that isn't there says so.
        ImageFormats::setConverters(ImageFormats::parse({"xyz: " + root + "/missing %f"}), true);
        p = Preview::load(root + "/pic.xyz");
        QCOMPARE(p.kind, Preview::Kind::Error);
        QVERIFY(p.error.contains("missing"));
        ImageFormats::setConverters({}, true);
        ImageFormats::setImageMagick(QString());

        // The dialog won't take a line it can't use.
        ImageConvertersDialog dialog({"heic: magick %f png:-"}, true);
        auto *ok = dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        QVERIFY(ok->isEnabled());
        dialog.field()->setPlainText("heic: magick png:-");
        QVERIFY(!ok->isEnabled());
        dialog.field()->setPlainText("heic heif: magick %f png:-\n\n");
        QVERIFY(ok->isEnabled());
        QCOMPARE(dialog.lines(), QStringList({"heic heif: magick %f png:-"}));
    }

    void viewerPaneKeepsUpWithItsFile()
    {
        QTemporaryDir dir;
        const QString file = dir.path() + "/log.txt";
        write(file, "first\n");
        ViewerPane pane;
        pane.show();
        QSignalSpy loaded(&pane, &ViewerPane::loaded);
        pane.showPath(file);
        QTRY_COMPARE(pane.contentText(), QString("first\n"));

        // Written to: shown again.
        {
            QFile f(file);
            QVERIFY(f.open(QIODevice::Append));
            f.write("second\n");
        }
        QTRY_COMPARE(pane.contentText(), QString("first\nsecond\n"));
        // Saved the way many editors do: a new file renamed over the old.
        write(dir.path() + "/log.txt.new", "third\n");
        QVERIFY(QFile::remove(file));
        QVERIFY(QFile::rename(dir.path() + "/log.txt.new", file));
        QTRY_COMPARE(pane.contentText(), QString("third\n"));

        // Another file in the folder changing doesn't read it again.
        const int loads = int(loaded.count());
        write(dir.path() + "/other.txt", "x");
        QTest::qWait(600);
        QCOMPARE(int(loaded.count()), loads);

        // Deleted: the pane says so and tells the window.
        QSignalSpy removed(&pane, &ViewerPane::fileRemoved);
        QVERIFY(QFile::remove(file));
        QTRY_COMPARE(removed.count(), 1);
        QCOMPARE(removed.at(0).at(0).toString(), file);
        QVERIFY(pane.messageText().contains("log.txt"));
    }

    void viewerPaneMovesOnWhenItsFileGoes()
    {
        QTemporaryDir dir;
        write(dir.path() + "/a.txt", "a");
        write(dir.path() + "/b.txt", "b");
        MainWindow w(dir.path());
        w.resize(900, 500);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.setViewerShown(true);
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 2);
        tab->selectNames({"a.txt"});
        QTRY_COMPARE(w.viewerPane()->contentText(), QString("a"));
        w.viewerPane()->setLocked(true);
        QVERIFY(QFile::remove(dir.path() + "/a.txt"));
        QTRY_VERIFY(!w.viewerPane()->isLocked());
        // Nothing is selected now, so it says what happened...
        QTest::qWait(800);
        QVERIFY(w.viewerPane()->messageText().contains("a.txt"));
        // ...and follows the selection again.
        tab->selectNames({"b.txt"});
        QTRY_COMPARE(w.viewerPane()->contentText(), QString("b"));
    }

    void viewerPaneShowsAVideosFirstPicture()
    {
        const QString clip = QFINDTESTDATA("data/clip.webm");
        QVERIFY(!clip.isEmpty());
        QTemporaryDir dir;
        QVERIFY(QFile::copy(clip, dir.path() + "/clip.webm"));
        ViewerPane pane;
        pane.resize(400, 300);
        pane.show();
        QVERIFY(QTest::qWaitForWindowExposed(&pane));
        pane.showPath(dir.path() + "/clip.webm");
        QTRY_COMPARE(pane.kind(), Preview::Kind::Media);
        // A picture, then paused there until Play.
        QTRY_VERIFY_WITH_TIMEOUT(pane.hasVideoFrame(), 10000);
        QTRY_VERIFY(!pane.isPlaying());
        QTest::qWait(300);
        QVERIFY(!pane.isPlaying());

        // Or straight away, when asked to.
        pane.setAutoPlay(true);
        pane.showPath(dir.path() + "/clip.webm", true);
        QTRY_VERIFY_WITH_TIMEOUT(pane.isPlaying(), 10000);
        pane.stop();
    }

    void viewerPaneTurnsAndMirrorsAsSeen()
    {
        // Left half red, right half blue, top row marked green.
        QTemporaryDir dir;
        QImage picture(40, 20, QImage::Format_RGB32);
        picture.fill(Qt::red);
        for (int y = 0; y < 20; ++y)
            for (int x = 20; x < 40; ++x)
                picture.setPixel(x, y, qRgb(0, 0, 255));
        QVERIFY(picture.save(dir.path() + "/p.png"));
        ViewerPane pane;
        pane.resize(400, 300);
        pane.show();
        QVERIFY(QTest::qWaitForWindowExposed(&pane));
        pane.showPath(dir.path() + "/p.png");
        QTRY_COMPARE(pane.kind(), Preview::Kind::Image);
        pane.setActualSize(true);
        auto colourAt = [&](double fx, double fy) {
            QWidget *canvas = pane.findChild<QScrollArea *>()->widget();
            const QImage shot = canvas->grab().toImage();
            const QSize size = pane.shownImageSize();
            return QColor(shot.pixel(int(fx * size.width()), int(fy * size.height())));
        };
        // Turned right, the red half is on top; mirrored left to right as
        // seen, it stays on top.
        pane.rotate(1);
        QCOMPARE(colourAt(0.5, 0.25), QColor(Qt::red));
        pane.flip(true);
        QCOMPARE(colourAt(0.5, 0.25), QColor(Qt::red));
        // Mirrored top to bottom as seen, it goes to the bottom.
        pane.flip(false);
        QCOMPARE(colourAt(0.5, 0.75), QColor(Qt::red));
    }

    void viewerPaneZoomsAndTurnsPictures()
    {
        QTemporaryDir dir;
        QImage picture(200, 100, QImage::Format_RGB32);
        picture.fill(Qt::red);
        QVERIFY(picture.save(dir.path() + "/wide.png"));
        QVERIFY(picture.save(dir.path() + "/other.png"));
        ViewerPane pane;
        pane.resize(500, 400);
        pane.show();
        QVERIFY(QTest::qWaitForWindowExposed(&pane));
        pane.showPath(dir.path() + "/wide.png");
        QTRY_COMPARE(pane.kind(), Preview::Kind::Image);
        QCOMPARE(pane.zoom(), 1.0); // small pictures aren't enlarged to fit
        QVERIFY(!pane.detailsText().contains('%'));

        pane.zoomBy(2.0);
        QCOMPARE(pane.zoom(), 2.0);
        QVERIFY2(pane.detailsText().contains("200%"), qPrintable(pane.detailsText()));
        pane.zoomBy(100.0);
        QCOMPARE(pane.zoom(), 16.0); // as far as it goes

        // The wheel zooms too, a notch at a time.
        pane.setActualSize(false);
        QWidget *canvas = pane.findChild<QScrollArea *>()->widget();
        const QPointF at = canvas->rect().center();
        QWheelEvent wheel(at, canvas->mapToGlobal(at), {}, QPoint(0, 120), Qt::NoButton, {}, Qt::NoScrollPhase, false);
        QApplication::sendEvent(canvas, &wheel);
        QCOMPARE(pane.zoom(), 1.25);

        pane.rotate(1);
        QCOMPARE(pane.shownImageSize(), QSize(100, 200));
        QCOMPARE(pane.quarterTurns(), 1);
        pane.flip(true);
        QCOMPARE(pane.shownImageSize(), QSize(100, 200));
        pane.flip(true);
        pane.rotate(-1);
        QCOMPARE(pane.shownImageSize(), QSize(200, 100));
        pane.rotate(1);
        pane.rotate(-1);
        QCOMPARE(pane.shownImageSize(), QSize(200, 100));

        // Written to, it stays as it was turned; a new file starts upright
        // and fitted.
        pane.rotate(1);
        QVERIFY(picture.save(dir.path() + "/wide.png"));
        QTest::qWait(700);
        QCOMPARE(pane.quarterTurns(), 1);
        pane.showPath(dir.path() + "/other.png");
        QTRY_COMPARE(pane.preview().path, dir.path() + "/other.png");
        QCOMPARE(pane.quarterTurns(), 0);
        QCOMPARE(pane.zoom(), 1.0);
        QVERIFY(!pane.isActualSize());
    }

    void viewerPaneLeavesSomeFoldersAlone()
    {
        QTemporaryDir dir;
        const QString d = canonical(dir.path());
        QDir(d).mkpath("private/deeper");
        write(d + "/private/deeper/secret.txt", "hidden words");
        write(d + "/open.txt", "open words");
        QImage picture(8, 8, QImage::Format_RGB32);
        picture.fill(Qt::red);
        QVERIFY(picture.save(d + "/private/pic.png"));

        // Details only: nothing read from the file or folder.
        Preview::Limits details;
        details.detailsOnly = true;
        Preview p = Preview::load(d + "/private/pic.png", details);
        QCOMPARE(p.kind, Preview::Kind::Info);
        QVERIFY(p.image.isNull());
        QCOMPARE(p.mimeName, QString("image/png"));
        QCOMPARE(p.size, QFileInfo(d + "/private/pic.png").size());
        QCOMPARE(Preview::load(d + "/private", details).items, -1);

        QVERIFY(ViewerPane::isExcluded(d + "/private/deeper/secret.txt", {d + "/private"}, false));
        QVERIFY(ViewerPane::isExcluded(d + "/private", {d + "/private"}, false));
        QVERIFY(!ViewerPane::isExcluded(d + "/privateer.txt", {d + "/private"}, false));
        QVERIFY(ViewerPane::isExcluded(d + "/private/pic.png", {"*/priv*"}, false));
        QVERIFY(!ViewerPane::isExcluded(d + "/open.txt", {}, true)); // not a network drive

        ViewerPane pane;
        pane.show();
        pane.setExclusions({d + "/private"}, false);
        pane.showPath(d + "/private/deeper/secret.txt");
        QTRY_COMPARE(pane.kind(), Preview::Kind::Info);
        QVERIFY2(pane.messageText().contains("turned off"), qPrintable(pane.messageText()));
        QVERIFY(!pane.messageText().contains("hidden words"));
        QVERIFY(pane.detailsText().contains(FileModel::sizeText(12)));
        pane.showPath(d + "/open.txt");
        QTRY_COMPARE(pane.contentText(), QString("open words"));
        // Lifting it shows what's there.
        pane.showPath(d + "/private/deeper/secret.txt");
        QTRY_COMPARE(pane.kind(), Preview::Kind::Info);
        pane.setExclusions({}, false);
        QTRY_COMPARE(pane.contentText(), QString("hidden words"));

        // The dialog: one folder a line, tidied; the current folder added
        // with ~ for home.
        ViewerExclusionsDialog dialog({"/mnt/backup*"}, true, QDir::homePath() + "/Private");
        QVERIFY(dialog.network());
        dialog.patternField()->setPlainText(dialog.patternField()->toPlainText() + "\n\n  /srv/x \n/srv/x");
        dialog.addCurrentFolder();
        dialog.addCurrentFolder();
        QCOMPARE(dialog.patterns(), QStringList({"/mnt/backup*", "/srv/x", "~/Private"}));

        TabOptions o;
        o.viewerExclusions = dialog.patterns();
        o.viewerSkipNetwork = true;
        QSettings settings(d + "/c.conf", QSettings::IniFormat);
        o.save(settings);
        const TabOptions back = TabOptions::load(settings);
        QCOMPARE(back.viewerExclusions, o.viewerExclusions);
        QVERIFY(back.viewerSkipNetwork);
    }

    void viewerPaneSitsBesideOrBelow()
    {
        QTemporaryDir dir;
        const QString file = dir.path() + "/cargohatch.conf";
        {
            QSettings settings(file, QSettings::IniFormat);
            MainWindow w(dir.path(), &settings);
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            // F11, from the View menu.
            QAction *show = menuEntry(w, {"View", "Viewer Pane"});
            QVERIFY(show);
            QCOMPARE(show->shortcut(), QKeySequence(Qt::Key_F11));
            show->trigger();
            QVERIFY(w.isViewerShown());
            QVERIFY(show->isChecked());
            ViewerPane *pane = w.viewerPane();
            auto *split = qobject_cast<QSplitter *>(pane->parentWidget());
            QCOMPARE(split->orientation(), Qt::Horizontal);
            QCOMPARE(split->indexOf(pane), 1);
            QVERIFY(pane->width() >= 160 && pane->width() < w.width() / 2);
            menuEntry(w, {"View", "Viewer Pane Layout", "Below the Files"})->trigger();
            QVERIFY(w.isViewerBelow());
            QCOMPARE(split->orientation(), Qt::Vertical);
            QVERIFY(menuEntry(w, {"View", "Viewer Pane Layout", "Below the Files"})->isChecked());
            menuEntry(w, {"View", "Viewer Pane Layout", "Lock Viewer Pane"})->trigger();
            QVERIFY(pane->isLocked());
            w.saveSettings();
        }
        QSettings settings(file, QSettings::IniFormat);
        MainWindow w(dir.path(), &settings);
        QVERIFY(w.isViewerShown());
        QVERIFY(w.isViewerBelow());
        QVERIFY(w.viewerPane()->isLocked());
        QVERIFY(menuEntry(w, {"View", "Viewer Pane"})->isChecked());
        w.setViewerShown(false);
        QVERIFY(!menuEntry(w, {"View", "Viewer Pane"})->isChecked());
    }

    // --- REN-05, REN-10 (Rename Several) ---------------------------------

    void renameSeveralWorksOutNames()
    {
        using C = BatchRename::Case;
        QCOMPARE(BatchRename::changeCase("the BIG sleep", C::Upper), QString("THE BIG SLEEP"));
        QCOMPARE(BatchRename::changeCase("the BIG sleep", C::Lower), QString("the big sleep"));
        QCOMPARE(BatchRename::changeCase("the BIG sleep", C::FirstWord), QString("The big sleep"));
        QCOMPARE(BatchRename::changeCase("01 don't stop-me now", C::EveryWord), QString("01 Don't Stop-Me Now"));
        QCOMPARE(BatchRename::changeCase(QString::fromUtf8("élan vital"), C::EveryWord), QString::fromUtf8("Élan Vital"));

        BatchRename r;
        r.nameCase = C::Upper;
        // The extension is left alone unless asked; it has its own case.
        QCOMPARE(r.apply("holiday photo.jpg", false), QString("HOLIDAY PHOTO.jpg"));
        r.ignoreExtension = false;
        QCOMPARE(r.apply("holiday photo.jpg", false), QString("HOLIDAY PHOTO.JPG"));
        r.extensionCase = BatchRename::ExtensionCase::Lower;
        QCOMPARE(r.apply("holiday photo.JPG", false), QString("HOLIDAY PHOTO.jpg"));
        // Folders and dotfiles have no extension.
        r.ignoreExtension = true;
        QCOMPARE(r.apply("photos.2026", true), QString("PHOTOS.2026"));
        QCOMPARE(r.apply(".bashrc", false), QString(".BASHRC"));

        // Find and replace, in any case unless told otherwise.
        BatchRename f;
        f.find = "img";
        f.replace = "Photo";
        bool matched = false;
        QCOMPARE(f.apply("IMG_0001.img", false, &matched), QString("Photo_0001.img"));
        QVERIFY(matched);
        f.matchCase = true;
        QCOMPARE(f.apply("IMG_0001.img", false, &matched), QString("IMG_0001.img"));
        QVERIFY(!matched);
        // Ignoring the extension keeps Find out of it.
        f.matchCase = false;
        f.find = "jpeg";
        f.replace = "jpg";
        QCOMPARE(f.apply("cat.jpeg", false, &matched), QString("cat.jpeg"));
        QVERIFY(!matched);
        f.ignoreExtension = false;
        QCOMPARE(f.apply("cat.jpeg", false), QString("cat.jpg"));

        // Names Find doesn't match keep their case, unless told otherwise.
        BatchRename a;
        a.find = "draft";
        a.replace = "final";
        a.nameCase = C::EveryWord;
        QCOMPARE(a.apply("my draft.txt", false), QString("My Final.txt"));
        QCOMPARE(a.apply("old notes.txt", false), QString("old notes.txt"));
        a.applyWithoutMatch = true;
        QCOMPARE(a.apply("old notes.txt", false), QString("Old Notes.txt"));
    }

    void renameSeveralFindsProblems()
    {
        BatchRename r;
        r.find = "a";
        r.replace = "";
        const QList<QPair<QString, bool>> items = {{"a.txt", false}, {"b.txt", false}, {"ab.txt", false}, {"ca.txt", false}};
        QList<BatchRename::Item> plan = r.plan(items, {"c.txt", "x"});
        QCOMPARE(plan.size(), 4);
        // "a.txt" would be the hidden ".txt"; "ab.txt" would clash with "b.txt", which
        // stays; "ca.txt" would be "c.txt", which is taken.
        QVERIFY(plan.at(0).problem.contains("hidden"));
        QVERIFY(!plan.at(1).changes());
        QVERIFY(plan.at(2).problem.contains("b.txt"));
        QVERIFY(plan.at(3).problem.contains("already exists"));
        r.replace = "/";
        QVERIFY(r.plan({{"a.txt", false}}, {}).first().problem.contains("/"));
        r.replace = "";
        r.ignoreExtension = false;
        QVERIFY(r.plan({{"a", false}}, {}).first().problem.contains("empty"));
    }

    void renameSeveralUsesWildcards()
    {
        BatchRename w;
        w.mode = BatchRename::Mode::Wildcards;
        w.find = "*.jpeg";
        w.replace = "*.jpg";
        bool matched = false;
        // Patterns cover the whole name, even with extensions left out.
        QVERIFY(w.ignoreExtension);
        QCOMPARE(w.apply("cat.JPEG", false, &matched), QString("cat.jpg"));
        QVERIFY(matched);
        QCOMPARE(w.apply("cat.png", false, &matched), QString("cat.png"));
        QVERIFY(!matched);
        // Each * or ? in Replace takes the next piece Find matched.
        w.find = "IMG_*_?*.png";
        w.replace = "*-?*.png";
        QCOMPARE(w.apply("IMG_2026_0001.png", false), QString("2026-0001.png"));
        // Other characters are only themselves, and the match is for the whole name.
        w.find = "a+b (*)";
        w.replace = "*";
        QCOMPARE(w.apply("a+b (draft)", false), QString("draft"));
        QCOMPARE(w.apply("xa+b (draft)", false), QString("xa+b (draft)"));
        w.matchCase = true;
        QCOMPARE(w.apply("A+B (draft)", false), QString("A+B (draft)"));
        // The capitalisation still leaves the new extension alone.
        w.matchCase = false;
        w.find = "*.jpeg";
        w.replace = "* copy.jpeg";
        w.nameCase = BatchRename::Case::Upper;
        QCOMPARE(w.apply("cat.jpeg", false), QString("CAT COPY.jpeg"));
    }

    void renameSeveralUsesRegularExpressions()
    {
        BatchRename r;
        r.mode = BatchRename::Mode::RegularExpression;
        r.find = "(\\d+)";
        r.replace = "#\\1";
        QCOMPARE(r.apply("track 7 of 12.mp3", false), QString("track #7 of #12.mp3"));
        // The extension is left out, so its digit is safe.
        r.find = "\\d";
        r.replace = "";
        QCOMPARE(r.apply("song3.mp3", false), QString("song.mp3"));
        r.ignoreExtension = false;
        QCOMPARE(r.apply("song3.mp3", false), QString("song.mp"));
        r.ignoreExtension = true;
        r.find = "^";
        r.replace = "New ";
        QCOMPARE(r.apply("song.mp3", false), QString("New song.mp3"));
        r.find = "song";
        r.replace = "tune";
        QCOMPARE(r.apply("SONG.mp3", false), QString("tune.mp3"));
        r.matchCase = true;
        QCOMPARE(r.apply("SONG.mp3", false), QString("SONG.mp3"));
        // A mistake stops everything, and says why.
        r.find = "(";
        QString error;
        const QList<BatchRename::Item> plan = r.plan({{"a(b.txt", false}}, {}, &error);
        QVERIFY(error.contains("regular expression"));
        QVERIFY(!plan.first().changes());
    }

    void renameSeveralRunsScripts()
    {
        BatchRename s;
        s.mode = BatchRename::Mode::Script;
        // An expression on its own gives the new stem.
        s.script = "stem.replace(/_/g, \" \")";
        QCOMPARE(s.apply("my_holiday_photo.jpg", false), QString("my holiday photo.jpg"));
        // Or a function body, with return; nothing given back changes nothing.
        s.script = "if (isFolder)\n  return;\nreturn String(number).padStart(2, '0') + ' ' + name";
        s.ignoreExtension = false;
        const QList<QPair<QString, bool>> items = {{"b.txt", false}, {"Folder", true}, {"a.txt", false}};
        QString error;
        QList<BatchRename::Item> plan = s.plan(items, {}, &error);
        QVERIFY(error.isEmpty());
        QCOMPARE(plan.at(0).newName, QString("01 b.txt"));
        QVERIFY(!plan.at(1).changes());
        QCOMPARE(plan.at(2).newName, QString("03 a.txt"));
        // The extension and name each get their own capitalisation afterwards.
        s.script = "extension + name";
        s.nameCase = BatchRename::Case::Upper;
        QCOMPARE(s.apply("a.txt", false), QString(".TXTA.TXT"));
        s.nameCase = BatchRename::Case::Keep;

        // A mistake in writing it stops everything; one when it runs stops that item.
        s.script = "stem.(";
        plan = s.plan(items, {}, &error);
        QVERIFY(error.contains("line 1"));
        QVERIFY(!plan.first().changes());
        s.script = "isFolder ? nothing() : name";
        plan = s.plan(items, {}, &error);
        QVERIFY(error.isEmpty());
        QVERIFY(plan.at(1).problem.contains("nothing"));
        QVERIFY(!plan.at(1).changes());
        QCOMPARE(plan.at(0).newName, QString("b.txt"));
        // It can't reach files, and one that runs on forever is stopped.
        s.script = "typeof require + typeof Qt + typeof XMLHttpRequest";
        QCOMPARE(s.apply("a", false), QString("undefinedundefinedundefined"));
        s.script = "while (true) {}";
        s.scriptTimeLimitMs = 200;
        QElapsedTimer clock;
        clock.start();
        plan = s.plan(items, {}, &error);
        QVERIFY(clock.elapsed() < 2000);
        for (const BatchRename::Item &item : plan)
            QVERIFY(item.problem.contains("too long"));
        // Names longer than the file system takes, or with a null in them.
        s.script = "'x'.repeat(300)";
        QVERIFY(s.plan({{"a", false}}, {}).first().problem.contains("255"));
        s.script = "'a\\u0000b'";
        QVERIFY(s.plan({{"a", false}}, {}).first().problem.contains("null"));
    }

    void renameSeveralRenamesOnDisk()
    {
        QTemporaryDir dir;
        const QString d = dir.path();
        write(d + "/one.txt", "1");
        write(d + "/two.txt", "2");
        write(d + "/photo.JPG", "p");
        // Trading places goes by way of temporary names.
        BatchRename::Item a{"one.txt", false, "two.txt", true, {}};
        BatchRename::Item b{"two.txt", false, "one.txt", true, {}};
        BatchRename::Item c{"photo.JPG", false, "photo.jpg", true, {}};
        QStringList renamed;
        QCOMPARE(BatchRename::perform(d, {a, b, c}, &renamed), QStringList());
        QCOMPARE(renamed.size(), 3);
        QCOMPARE(read(d + "/one.txt"), QByteArray("2"));
        QCOMPARE(read(d + "/two.txt"), QByteArray("1"));
        QVERIFY(QFile::exists(d + "/photo.jpg"));
        QCOMPARE(QDir(d).entryList(QDir::Files | QDir::Hidden).size(), 3);

        // Never over another file: it keeps its name and says why.
        write(d + "/three.txt", "3");
        BatchRename::Item clash{"three.txt", false, "one.txt", true, {}};
        const QStringList errors = BatchRename::perform(d, {clash});
        QCOMPARE(errors.size(), 1);
        QVERIFY(QFile::exists(d + "/three.txt"));
        QCOMPARE(read(d + "/one.txt"), QByteArray("2"));
        // Items with problems are left alone.
        BatchRename::Item flagged{"three.txt", false, "four.txt", true, "no"};
        QVERIFY(BatchRename::perform(d, {flagged}).isEmpty());
        QVERIFY(QFile::exists(d + "/three.txt"));
    }

    void renameSeveralDialogPreviews()
    {
        BatchRename rules;
        RenameDialog dialog(rules, {{"IMG_1.jpg", false}, {"IMG_2.jpg", false}, {"notes.txt", false}}, {"Photo 1.jpg"});
        QVERIFY(!dialog.canRename());
        QCOMPARE(dialog.previewList()->topLevelItemCount(), 3);
        dialog.findField()->setText("img_");
        dialog.replaceField()->setText("Photo ");
        // "Photo 1.jpg" is taken by another file.
        QVERIFY(!dialog.canRename());
        QVERIFY(dialog.summary().contains("Photo 1.jpg"));
        dialog.replaceField()->setText("Holiday ");
        QVERIFY(dialog.canRename());
        QCOMPARE(dialog.previewList()->topLevelItem(0)->text(1), QString("Holiday 1.jpg"));
        QCOMPARE(dialog.previewList()->topLevelItem(2)->text(1), QString("(unchanged)"));
        QCOMPARE(dialog.summary(), QString("2 of 3 items will be renamed."));
        QCOMPARE(dialog.rules().find, QString("img_"));

        // A script takes the place of Find and Replace.
        dialog.modeBox()->setCurrentIndex(dialog.modeBox()->findData(int(BatchRename::Mode::Script)));
        QVERIFY(dialog.findField()->isHidden());
        QVERIFY(!dialog.scriptField()->isHidden());
        dialog.scriptField()->setPlainText("stem.toLowerCase(");
        dialog.refresh();
        QVERIFY(!dialog.canRename());
        QVERIFY(dialog.summary().contains("mistake"));
        dialog.scriptField()->setPlainText("isFolder ? undefined : stem.toLowerCase()");
        // The preview waits for a pause in the typing.
        QTRY_COMPARE(dialog.previewList()->topLevelItem(0)->text(1), QString("img_1.jpg"));
        QVERIFY(dialog.canRename());
        QCOMPARE(dialog.rules().mode, BatchRename::Mode::Script);
        QCOMPARE(dialog.rules().script, QString("isFolder ? undefined : stem.toLowerCase()"));
    }

    void renameSeveralNumbersNames()
    {
        auto names = [](const QList<BatchRename::Item> &plan) {
            QStringList out;
            for (const BatchRename::Item &item : plan)
                out << item.newName;
            return out;
        };
        const QList<QPair<QString, bool>> photos = {{"x.jpg", false}, {"y.jpg", false}, {"z.jpg", false}};
        // With Find empty, Replace is the whole stem.
        BatchRename r;
        r.replace = "Holiday [##]";
        QCOMPARE(names(r.plan(photos, {})), QStringList({"Holiday 01.jpg", "Holiday 02.jpg", "Holiday 03.jpg"}));
        r.numberFrom = 10;
        r.numberStep = 5;
        r.replace = "[###]-[#]";
        QCOMPARE(names(r.plan(photos, {})), QStringList({"010-10.jpg", "015-15.jpg", "020-20.jpg"}));
        r.numberFrom = 2;
        r.numberStep = -1;
        r.replace = "[#]";
        QCOMPARE(names(r.plan(photos, {})), QStringList({"2.jpg", "1.jpg", "0.jpg"}));
        // Only names Find matches take a number.
        r = BatchRename();
        r.find = "img";
        r.replace = "pic[#]";
        QCOMPARE(names(r.plan({{"img a", false}, {"doc", false}, {"img b", false}}, {})),
                 QStringList({"pic1 a", "doc", "pic2 b"}));
        r.mode = BatchRename::Mode::Wildcards;
        r.find = "*.jpeg";
        r.replace = "[#] *.jpg";
        QCOMPARE(r.apply("cat.jpeg", false), QString("1 cat.jpg"));
        r.mode = BatchRename::Mode::RegularExpression;
        r.find = "^(\\w)";
        r.replace = "\\1[##]";
        QCOMPARE(r.apply("cat.jpeg", false), QString("c01at.jpeg"));

        // Taken names get (2), (3)… when asked, past other names in the folder.
        BatchRename same;
        same.replace = "same";
        const QList<QPair<QString, bool>> mixed = {{"a.txt", false}, {"b.txt", false}, {"Folder", true}, {"c.txt", false}};
        QList<BatchRename::Item> plan = same.plan(mixed, {"same.txt"});
        QVERIFY(!plan.at(0).problem.isEmpty());
        same.numberClashes = true;
        plan = same.plan(mixed, {"same.txt"});
        QCOMPARE(names(plan), QStringList({"same (2).txt", "same (3).txt", "same", "same (4).txt"}));
        for (const BatchRename::Item &item : plan)
            QVERIFY2(item.problem.isEmpty(), qPrintable(item.problem));
    }

    void renameSeveralTakesAListOfNames()
    {
        BatchRename r;
        r.mode = BatchRename::Mode::List;
        // An extension that's already there isn't added twice; empty lines and
        // items past the end of the list keep their names.
        r.names = {"one.txt", "", " three "};
        const QList<QPair<QString, bool>> items = {{"a.txt", false}, {"b.txt", false}, {"c.txt", false}, {"d.txt", false}};
        QList<BatchRename::Item> plan = r.plan(items, {});
        QCOMPARE(plan.at(0).newName, QString("one.txt"));
        QVERIFY(!plan.at(1).changes());
        QCOMPARE(plan.at(2).newName, QString("three.txt"));
        QVERIFY(!plan.at(3).changes());
        r.ignoreExtension = false;
        QCOMPARE(r.plan(items, {}).at(2).newName, QString("three"));
        r.ignoreExtension = true;
        r.nameCase = BatchRename::Case::Upper;
        QCOMPARE(r.plan(items, {}).at(0).newName, QString("ONE.txt"));

        // The dialog starts with the names as they are, and can paste others.
        RenameDialog dialog(BatchRename(), {{"a.txt", false}, {"b.txt", false}}, {});
        QCOMPARE(dialog.listField()->toPlainText(), QString("a.txt\nb.txt"));
        dialog.modeBox()->setCurrentIndex(dialog.modeBox()->findData(int(BatchRename::Mode::List)));
        QVERIFY(dialog.findField()->isHidden());
        QVERIFY(!dialog.listField()->isHidden());
        QVERIFY(!dialog.canRename());
        QGuiApplication::clipboard()->setText("first.txt\r\nsecond\r\n");
        dialog.pasteNames();
        QCOMPARE(dialog.listField()->toPlainText(), QString("first.txt\nsecond"));
        QCOMPARE(dialog.previewList()->topLevelItem(1)->text(1), QString("second.txt"));
        QVERIFY(dialog.canRename());
    }

    void renameSeveralKeepsPresets()
    {
        BatchRename r;
        r.mode = BatchRename::Mode::RegularExpression;
        r.find = "(\\d+)";
        r.replace = "#\\1";
        r.nameCase = BatchRename::Case::EveryWord;
        r.extensionCase = BatchRename::ExtensionCase::Lower;
        r.numberFrom = 7;
        r.numberStep = 2;
        r.numberClashes = true;
        r.matchCase = true;
        r.ignoreExtension = false;
        QCOMPARE(BatchRename::fromMap(r.toMap()).toMap(), r.toMap());

        // In the settings, with the last few renames, newest first and once each.
        QTemporaryDir dir;
        const QString file = dir.path() + "/c.conf";
        {
            QSettings settings(file, QSettings::IniFormat);
            TabOptions o;
            o.renamePresets.insert("Numbers", r);
            o.renameRules = r;
            for (int i = 0; i < 12; ++i) {
                BatchRename recent;
                recent.find = QString::number(i);
                o.rememberRename(recent);
            }
            BatchRename again;
            again.find = "5";
            o.rememberRename(again);
            QCOMPARE(o.renameRecent.size(), 10);
            QCOMPARE(o.renameRecent.first().find, QString("5"));
            QCOMPARE(o.renameRecent.at(1).find, QString("11"));
            o.save(settings);
        }
        QSettings settings(file, QSettings::IniFormat);
        const TabOptions back = TabOptions::load(settings);
        QCOMPARE(back.renamePresets.keys(), QStringList({"Numbers"}));
        QCOMPARE(back.renamePresets.value("Numbers").toMap(), r.toMap());
        QCOMPARE(back.renameRecent.size(), 10);
        QCOMPARE(back.renameRecent.first().find, QString("5"));
        // The last choices come back, but not what was found and replaced.
        QCOMPARE(back.renameRules.mode, BatchRename::Mode::RegularExpression);
        QCOMPARE(back.renameRules.numberFrom, 7);
        QVERIFY(back.renameRules.find.isEmpty());

        // Choices kept by 0.3.0 still come back.
        QSettings old(dir.path() + "/old.conf", QSettings::IniFormat);
        old.setValue("rename/mode", 3);
        old.setValue("rename/script", "stem");
        old.setValue("rename/case", 2);
        const TabOptions migrated = TabOptions::load(old);
        QCOMPARE(migrated.renameRules.mode, BatchRename::Mode::Script);
        QCOMPARE(migrated.renameRules.script, QString("stem"));
        QCOMPARE(migrated.renameRules.nameCase, BatchRename::Case::Upper);

        // The dialog saves, loads and deletes them from its Presets menu.
        RenameDialog dialog(BatchRename(), {{"a1.txt", false}}, {});
        dialog.setRecent({r});
        dialog.findField()->setText("a");
        dialog.replaceField()->setText("b");
        dialog.savePreset("A to B");
        dialog.findField()->clear();
        QMenu *menu = dialog.presetsMenu();
        emit menu->aboutToShow();
        QAction *load = nullptr;
        QMenu *recent = nullptr;
        for (QAction *a : menu->actions()) {
            if (a->text() == "A to B")
                load = a;
            if (a->menu() && a->text() == "Recent")
                recent = a->menu();
        }
        QVERIFY(load);
        QVERIFY(recent);
        QCOMPARE(recent->actions().first()->text(),
                 QString("Regular expression: (\\d+) → #\\1, Every Word Capitalised, extensions lower case"));
        load->trigger();
        QCOMPARE(dialog.findField()->text(), QString("a"));
        QCOMPARE(dialog.previewList()->topLevelItem(0)->text(1), QString("b1.txt"));
        recent->actions().first()->trigger();
        QCOMPARE(dialog.rules().mode, BatchRename::Mode::RegularExpression);
        QCOMPARE(dialog.numberFromBox()->value(), 7);
        QVERIFY(dialog.numberClashesBox()->isChecked());
        dialog.deletePreset("A to B");
        QVERIFY(dialog.presets().isEmpty());
    }

    void renameSeveralFromTheWindow()
    {
        QTemporaryDir dir;
        write(dir.path() + "/a.TXT", "a");
        write(dir.path() + "/b.TXT", "b");
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 2);
        QAction *several = menuEntry(w, {"File", "Rename Several…"});
        QVERIFY(several);
        QCOMPARE(several->shortcut(), QKeySequence(Qt::SHIFT | Qt::Key_F2));
        QVERIFY(!several->isEnabled());
        tab->selectAll();
        QTRY_VERIFY(several->isEnabled());
        const auto items = tab->selectedItems();
        QCOMPARE(items.size(), 2);
        BatchRename r;
        r.extensionCase = BatchRename::ExtensionCase::Lower;
        QVERIFY(tab->renameItems(r.plan(items, {})));
        QVERIFY(QFile::exists(dir.path() + "/a.txt"));
        QTRY_COMPARE(tab->selectedPaths(), QStringList({canonical(dir.path()) + "/a.txt", canonical(dir.path()) + "/b.txt"}));
    }

    void undoRenamePutsNamesBack()
    {
        QTemporaryDir dir;
        const QString d = dir.path();
        write(d + "/a.txt", "a");
        write(d + "/b.txt", "b");
        write(d + "/c.txt", "c");
        MainWindow w(d);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 3);
        OperationLog::instance()->clear();
        QAction *undo = menuEntry(w, {"Edit", "Undo"});
        QVERIFY(undo);
        QCOMPARE(undo->shortcut(), QKeySequence(QKeySequence::Undo));
        QVERIFY(!undo->isEnabled());

        // F2's rename, then Rename Several's, which trades two names.
        QVERIFY(tab->renameItem("c.txt", "see.txt"));
        QVERIFY(undo->isEnabled());
        BatchRename::Item a{"a.txt", false, "b.txt", true, {}};
        BatchRename::Item b{"b.txt", false, "a.txt", true, {}};
        QVERIFY(tab->renameItems({a, b}));
        QCOMPARE(read(d + "/a.txt"), QByteArray("b"));
        QCOMPARE(undo->text(), QString("Undo Rename of 2 Items"));

        // Each undo goes one rename back, and isn't itself kept to undo.
        undo->trigger();
        QTRY_COMPARE(read(d + "/a.txt"), QByteArray("a"));
        QCOMPARE(read(d + "/b.txt"), QByteArray("b"));
        QTRY_COMPARE(undo->text(), QString("Undo Rename"));
        undo->trigger();
        QTRY_VERIFY(QFile::exists(d + "/c.txt"));
        QTRY_VERIFY(!undo->isEnabled());
        QTRY_COMPARE(tab->selectedPaths(), QStringList({canonical(d) + "/c.txt"}));

        // A name taken since stops that one, and says so.
        QVERIFY(tab->renameItem("c.txt", "d.txt"));
        write(d + "/c.txt", "new");
        undo->trigger();
        QTRY_VERIFY(tab->statusText().contains("c.txt"));
        QVERIFY(QFile::exists(d + "/d.txt"));
        QCOMPARE(read(d + "/c.txt"), QByteArray("new"));
    }

    static QAction *menuEntry(QMainWindow &w, const QStringList &path)
    {
        auto plain = [](QString text) { return text.section('\t', 0, 0).remove('&'); };
        QList<QAction *> actions = w.menuBar()->actions();
        QAction *found = nullptr;
        for (const QString &step : path) {
            found = nullptr;
            for (QAction *a : actions)
                if (!a->isSeparator() && plain(a->text()) == step)
                    found = a;
            if (!found)
                return nullptr;
            if (found->menu()) {
                emit found->menu()->aboutToShow();
                actions = found->menu()->actions();
            }
        }
        return found;
    }

    static QStringList entries(QMainWindow &w, const QStringList &path)
    {
        QStringList names;
        QMenu *menu = path.isEmpty() ? nullptr : menuEntry(w, path)->menu();
        const QList<QAction *> actions = menu ? menu->actions() : w.menuBar()->actions();
        for (QAction *a : actions)
            if (!a->isSeparator() && a->isVisible())
                names << a->text().section('\t', 0, 0).remove('&');
        return names;
    }

    void guideCoversEveryMenuCommand()
    {
        // The guide is in English, numbers and all, whatever language an
        // earlier test left set.
        const QLocale before;
        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
        auto restore = qScopeGuard([before] { QLocale::setDefault(before); });
        QTemporaryDir dir;
        MainWindow w(dir.path());
        // Lines of the guide break anywhere, so a name may run onto the next.
        const QString guide = GuideWindow::markdown().simplified();
        QVERIFY(guide.startsWith("# CargoHatch User Guide"));
        // A command added to the menus fails this until the guide says what
        // it does.
        QStringList missing;
        std::function<void(QMenu *)> walk = [&](QMenu *menu) {
            emit menu->aboutToShow();
            for (QAction *a : menu->actions()) {
                if (a->isSeparator())
                    continue;
                QString text = a->text().section('\t', 0, 0).remove('&').trimmed();
                if (text.endsWith(QChar(0x2026)))
                    text.chop(1);
                // Folder aliases are listed by name, not described.
                if (!text.isEmpty() && !text.startsWith('~') && !guide.contains(text) && !missing.contains(text))
                    missing << text;
                if (a->menu())
                    walk(a->menu());
            }
        };
        for (QAction *a : w.menuBar()->actions()) {
            const QString title = a->text().remove('&');
            if (!guide.contains(title))
                missing << title;
            walk(a->menu());
        }
        QVERIFY2(missing.isEmpty(), qPrintable("Not in the guide: " + missing.join(", ")));
    }

    void guideWindowFindsItsWay()
    {
        QCOMPARE(GuideWindow::slug("Sides, source and destination"), QString("sides-source-and-destination"));
        QCOMPARE(GuideWindow::slug("One item: F2"), QString("one-item-f2"));
        QVERIFY(QFile::exists(":/guide/screenshot.png"));
        GuideWindow guide;
        guide.show();
        QVERIFY(QTest::qWaitForWindowExposed(&guide));
        const QStringList headings = guide.headings();
        QVERIFY(headings.contains("Renaming"));
        QVERIFY(headings.contains("Numbering"));
        QVERIFY(!headings.contains("Contents"));
        // Every link within the guide goes to one of its headings.
        static const QRegularExpression link("\\]\\(#([^)]+)\\)");
        int links = 0;
        for (auto it = link.globalMatch(GuideWindow::markdown()); it.hasNext(); ++links) {
            const QString target = it.next().captured(1);
            QVERIFY2(guide.showHeading(target), qPrintable(target));
        }
        QVERIFY(links > 10);
        QVERIFY(guide.showHeading("The viewer pane"));
        QVERIFY(guide.browser()->verticalScrollBar()->value() > 0);
        QCOMPARE(guide.browser()->textCursor().block().text(), QString("The viewer pane"));
        // Finding selects the words, from the top.
        guide.findField()->setText("Ctrl+Shift+D");
        QCOMPARE(guide.browser()->textCursor().selectedText(), QString("Ctrl+Shift+D"));
        QVERIFY(guide.find("Ctrl+Shift+D"));
        QVERIFY(!guide.find("no such words in it"));
    }

    void guideOpensInTheBrowser()
    {
        // The same file on GitHub, for this release, or master between them.
        const QString page = "https://github.com/gsargent70/cargohatch/blob/%1/docs/GUIDE.md";
        QCOMPARE(GuideWindow::onlineUrl("1.6.0"), QUrl(page.arg("v1.6.0")));
        QCOMPARE(GuideWindow::onlineUrl("1.6.0", "renaming"), QUrl(page.arg("v1.6.0") + "#renaming"));
        QCOMPARE(GuideWindow::onlineUrl("1.7.0-dev"), QUrl(page.arg("master")));
        QCOMPARE(GuideWindow::onlineUrl(""), QUrl(page.arg("master")));
        // Every heading has an anchor of its own, there and here.
        QSet<QString> anchors;
        static const QRegularExpression heading("^#{1,6} (.+)$", QRegularExpression::MultilineOption);
        for (auto it = heading.globalMatch(GuideWindow::markdown()); it.hasNext();) {
            const QString anchor = GuideWindow::slug(it.next().captured(1).trimmed());
            QVERIFY2(!anchors.contains(anchor), qPrintable("Two headings make " + anchor));
            anchors << anchor;
        }
        QVERIFY(anchors.size() > 50);

        const QString version = QCoreApplication::applicationVersion();
        QCoreApplication::setApplicationVersion("1.6.0");
        auto restore = qScopeGuard([&] {
            QCoreApplication::setApplicationVersion(version);
            s_browserOpens = true;
            s_opened.clear();
        });
        s_opened.clear();
        GuideWindow guide;
        guide.resize(900, 600);
        guide.show();
        QVERIFY(QTest::qWaitForWindowExposed(&guide));
        QPushButton *button = guide.findChild<QPushButton *>("openInBrowser");
        QVERIFY(button);
        // Where you are in it.
        QVERIFY(guide.showHeading("The viewer pane"));
        QCOMPARE(guide.shownAnchor(), QString("the-viewer-pane"));
        guide.browser()->verticalScrollBar()->setValue(guide.browser()->verticalScrollBar()->value() + 40);
        QCOMPARE(guide.shownAnchor(), QString("the-viewer-pane"));
        button->click();
        QCOMPARE(s_opened, QList<QUrl>{QUrl(page.arg("v1.6.0") + "#the-viewer-pane")});
        QVERIFY(guide.notOpened()->isHidden());
        // No browser: the address is there to copy.
        s_browserOpens = false;
        guide.browser()->verticalScrollBar()->setValue(0);
        QVERIFY(!guide.openInBrowser());
        QCOMPARE(s_opened.size(), 2);
        QVERIFY(guide.notOpened()->isVisible());
        QVERIFY(guide.notOpened()->text().contains(page.arg("v1.6.0")));
        QVERIFY(guide.notOpened()->textInteractionFlags() & Qt::TextSelectableByMouse);
        // And it goes once one does.
        s_browserOpens = true;
        QVERIFY(guide.openInBrowser());
        QVERIFY(guide.notOpened()->isHidden());
    }

    void helpMenuOpensTheGuide()
    {
        QTemporaryDir dir;
        MainWindow w(dir.path());
        w.show();
        QAction *open = menuEntry(w, {"Help", "User Guide"});
        QVERIFY(open);
        QCOMPARE(open->shortcut(), QKeySequence(Qt::SHIFT | Qt::Key_F1));
        open->trigger();
        QTRY_VERIFY(w.findChild<GuideWindow *>() && w.findChild<GuideWindow *>()->isVisible());
        open->trigger();
        QCOMPARE(w.findChildren<GuideWindow *>().size(), 1);
    }

    void menuBarKeepsSettingsApartFromCommands()
    {
        QTemporaryDir dir;
        MainWindow w(dir.path());
        w.show();
        QCOMPARE(entries(w, {}), QStringList({"File", "Edit", "View", "Go", "Tabs", "Favourites", "Window", "Settings", "Help"}));
        // Settings opens the preferences window, with the few choices changed
        // most often beside it; the command menus keep the view's own
        // toggles and the Copy Names format at most.
        QCOMPARE(entries(w, {"Settings"}), QStringList({"Preferences…", "When Names Are Taken", "When Dropping Files",
                                                        "Add Up Folder Sizes Automatically"}));
        QVERIFY(!entries(w, {"Edit"}).contains("Delete Options"));
        QVERIFY(!entries(w, {"Go"}).contains("Path Completion"));
        QCOMPARE(entries(w, {"File"}).mid(0, 5), QStringList({"Open", "Open in New Tab", "Open on Other Side", "Open With…", "Open Terminal Here"}));
        QVERIFY(entries(w, {"File"}).contains("Move to Trash"));
        QVERIFY(entries(w, {"Favourites"}).contains("Folder Aliases"));

        // A setting still applies at once from its new place.
        QAction *ask = menuEntry(w, {"Settings", "When Names Are Taken", "Ask Before Merging Folders"});
        QVERIFY(ask);
        const bool before = ask->isChecked();
        ask->trigger();
        QCOMPARE(menuEntry(w, {"Settings", "When Names Are Taken", "Ask Before Merging Folders"})->isChecked(), !before);
        QCOMPARE(w.tabOptions().askBeforeMerging, !before);

        // Keys work from inside a submenu that was never opened.
        write(dir.path() + "/a.txt", "a");
        write(dir.path() + "/b.txt", "b");
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 2);
        tab->selectNames({"a.txt"});
        tab->fileView()->setFocus();
        QTest::keyClick(tab->fileView(), Qt::Key_I, Qt::ControlModifier);
        QCOMPARE(tab->selectedPaths(), QStringList({dir.path() + "/b.txt"}));
        QVERIFY(menuEntry(w, {"Edit", "Select", "Invert Selection"}));
    }

    void tabsMenuLocksColoursAndReopens()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkdir("x");
        MainWindow w(dir.path());
        w.show();
        FolderTab *tab = w.activeTab();
        // Every kind of lock the tab's own menu has.
        QCOMPARE(entries(w, {"Tabs", "Lock Tab"}),
                 QStringList({"Unlocked", "Locked", "Locked, Changes Allowed", "Locked, Reusing One Tab", "Read Only",
                              "Keep This Format", "Keep Inside This Folder"}));
        menuEntry(w, {"Tabs", "Lock Tab", "Locked, Changes Allowed"})->trigger();
        QCOMPARE(tab->lock(), FolderTab::Lock::AllowChanges);
        QVERIFY(entries(w, {"Tabs", "Lock Tab"}).contains("Return to Locked Folder"));
        menuEntry(w, {"Tabs", "Lock Tab", "Unlocked"})->trigger();
        QCOMPARE(tab->lock(), FolderTab::Lock::None);

        menuEntry(w, {"Tabs", "Colour", "Green"})->trigger();
        QCOMPARE(tab->colorName(), QString("green"));

        QVERIFY(!menuEntry(w, {"Tabs", "Make This Folder the Tab's Home"})->isEnabled() ||
                tab->homePath() != tab->currentPath());
        tab->openPath(dir.path() + "/x");
        QTRY_COMPARE(tab->currentPath(), dir.path() + "/x");
        menuEntry(w, {"Tabs", "Make This Folder the Tab's Home"})->trigger();
        QCOMPARE(tab->homePath(), dir.path() + "/x");

        // Reopening the last closed tab heads the list of closed tabs.
        menuEntry(w, {"Tabs", "New Tab"})->trigger();
        menuEntry(w, {"Tabs", "Close Tab"})->trigger();
        const QStringList closed = entries(w, {"Tabs", "Recently Closed Tabs"});
        QCOMPARE(closed.first(), QString("Reopen Last Closed Tab"));
        QCOMPARE(closed.size(), 2);
    }

    void shortcutsWindowListsEveryKey()
    {
        QTemporaryDir dir;
        MainWindow w(dir.path());
        w.show();
        const QList<ShortcutsDialog::Row> rows = ShortcutsDialog::rows(w.menuBar());
        auto has = [&](const QString &section, const QString &command, const QString &keys) {
            for (const ShortcutsDialog::Row &r : rows)
                if (r.section == section && r.command == command && r.keys == keys)
                    return true;
            return false;
        };
        QVERIFY(has("Edit", "Select ▸ Invert Selection", "Ctrl+I"));
        QVERIFY(has("Edit", "Select ▸ None", "Esc"));
        QVERIFY(has("Go", "Up", "Alt+Up, Backspace"));
        QVERIFY(has("File", "Open", "Enter"));
        QVERIFY(has("While Dragging Files", "Copy", "Ctrl"));
        // The only key there opens the preferences window.
        QVERIFY(has("Settings", "Preferences…", "Ctrl+,"));
        for (const ShortcutsDialog::Row &r : rows)
            QVERIFY2(r.section != "Settings" || r.command == "Preferences…", qPrintable(r.command));

        // F1 opens it, beside the window (? finds files since SEL-12).
        QVERIFY(has("Help", "Keyboard Shortcuts", "F1"));
        QVERIFY(has("Other Keys", "Find Files in This Folder", "?"));
        QVERIFY(QTest::qWaitForWindowActive(&w));
        w.activeTab()->fileView()->setFocus();
        QTest::keyClick(w.activeTab()->fileView(), Qt::Key_F1);
        auto *dialog = w.findChild<ShortcutsDialog *>();
        QVERIFY(dialog);
        QTRY_VERIFY(dialog->isVisible());
        QVERIFY(!dialog->isModal());
        const int all = dialog->shownCount();
        QCOMPARE(all, int(rows.size()));
        dialog->setFilter("trash");
        QVERIFY(dialog->shownCount() > 0 && dialog->shownCount() < all);
        dialog->setFilter("Shift+F5");
        QCOMPARE(dialog->shownCount(), 1);
        dialog->close();
    }

    // --- Opening several items (IDEA-11) --------------------------------

    void openingSeveralItemsOpensThemAll()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        for (const char *name : {"a", "b", "c"})
            QDir().mkpath(base + "/" + name);
        write(base + "/one.txt", "1");
        write(base + "/two.txt", "2");
        QStringList opened;
        FolderTab::setOpener([&](const QString &path) {
            opened << path;
            return !path.endsWith("two.txt");
        });
        MainWindow w(base);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 5);
        FileDisplay *display = w.display(0);

        // Enter on several: files in their applications, folders in tabs
        // after this one, in order, showing the first.
        tab->selectNames({"a", "c", "one.txt", "two.txt"});
        tab->fileView()->setFocus();
        QTest::keyClick(tab->fileView(), Qt::Key_Return);
        QCOMPARE(opened, (QStringList{base + "/one.txt", base + "/two.txt"}));
        QCOMPARE(display->tabCount(), 3);
        QCOMPARE(display->tab(1)->currentPath(), base + "/a");
        QCOMPARE(display->tab(2)->currentPath(), base + "/c");
        QCOMPARE(display->currentIndex(), 1);
        QCOMPARE(tab->currentPath(), base);
        // What couldn't be opened is said where the user was.
        QVERIFY(tab->statusText().contains("two.txt"));

        // From the right-click menu too, where Open comes first.
        opened.clear();
        display->setCurrentIndex(0);
        tab->selectNames({"one.txt", "b"});
        QMenu *menu = w.contextMenu(true);
        QCOMPARE(menu->actions().first()->text(), QString("Open"));
        menu->actions().first()->trigger();
        QCOMPARE(opened, QStringList{base + "/one.txt"});
        QCOMPARE(display->tab(1)->currentPath(), base + "/b");
        delete menu;

        // One item opens as before: a folder in the same tab.
        display->setCurrentIndex(0);
        tab->selectNames({"c"});
        tab->fileView()->setFocus();
        tab->fileView()->setCurrentIndex(tab->proxy()->mapFromSource(tab->model()->index(tab->model()->rowOf("c"), 0)));
        QTest::keyClick(tab->fileView(), Qt::Key_Return);
        QCOMPARE(tab->currentPath(), base + "/c");

        // Many at once asks first.
        for (int i = 0; i <= MainWindow::kOpenWithoutAsking; ++i)
            write(base + "/c/" + QString::number(i) + ".txt", "x");
        QTRY_COMPARE(tab->itemCount(), MainWindow::kOpenWithoutAsking + 1);
        opened.clear();
        QString asked;
        auto answer = [&](bool yes) {
            QTimer::singleShot(0, [&, yes] {
                auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                QVERIFY(box);
                asked = box->text();
                if (yes) {
                    for (QAbstractButton *b : box->buttons())
                        if (b->text() == "Open")
                            b->click();
                }
                else
                    box->reject();
            });
        };
        tab->selectAll();
        answer(false);
        w.openSelection(tab);
        QCOMPARE(asked, QString("Open %1 items?").arg(MainWindow::kOpenWithoutAsking + 1));
        QVERIFY(opened.isEmpty());
        answer(true);
        w.openSelection(tab);
        QCOMPARE(opened.size(), MainWindow::kOpenWithoutAsking + 1);
        FolderTab::setOpener({});
    }

    // --- Terminal (IDEA-10) --------------------------------------------

    void terminalOpensInTheFolder()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        const QString folder = base + "/a folder";
        QDir().mkpath(folder);
        // Stands in for xdg-terminal-exec: notes the folder it was given and
        // prints a "terminal" that notes where it started.
        write(base + "/fake-terminal-exec",
              "#!/bin/sh\nfor a; do case $a in --dir=*) printf '%s' \"${a#--dir=}\" > \"" + base.toUtf8() +
                  "/asked\";; esac; done\nprintf '/bin/sh\\0-c\\0pwd > \"" + base.toUtf8() + "/started\"'\n");
        QFile::setPermissions(base + "/fake-terminal-exec", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        Terminal::setProgram(base + "/fake-terminal-exec");
        MainWindow w(folder);
        QTRY_VERIFY(w.activeTab()->itemCount() >= 0);
        QAction *open = nullptr;
        for (QAction *a : w.findChildren<QAction *>())
            if (a->shortcut() == QKeySequence(Qt::SHIFT | Qt::Key_F4))
                open = a;
        QVERIFY(open);
        QCOMPARE(open->text(), QString("Open Terminal Here"));
        open->trigger();
        QTRY_COMPARE(read(base + "/started").trimmed(), folder.toUtf8());
        QCOMPARE(read(base + "/asked"), folder.toUtf8());

        // What's wrong is said.
        write(base + "/fake-terminal-exec", "#!/bin/sh\necho 'No valid terminal entry was found' >&2\nexit 1\n");
        w.openTerminal();
        QTRY_VERIFY(w.activeTab()->statusText().contains("No valid terminal entry was found"));
        const QByteArray terminal = qgetenv("TERMINAL");
        qunsetenv("TERMINAL");
        Terminal::setProgram(base + "/missing");
        w.openTerminal(base);
        QTRY_VERIFY(w.activeTab()->statusText().contains("No terminal was found"));
        if (!terminal.isNull())
            qputenv("TERMINAL", terminal);
        Terminal::setProgram("xdg-terminal-exec");
    }

    // --- Flat View (VIEW-14) ----------------------------------------------

    void flatViewListsWhatsInEverySubFolder()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        QDir().mkpath(base + "/sub/deep");
        QDir().mkpath(base + "/.secret");
        write(base + "/a.txt", "a");
        write(base + "/sub/b.txt", "b");
        write(base + "/sub/deep/c.txt", "c");
        write(base + "/.secret/d.txt", "d");
        // A link to a folder is listed, but not looked into: it could loop.
        QVERIFY(QFile::link(base + "/sub", base + "/back"));
        FolderTab tab(base);
        QTRY_COMPARE(tab.itemCount(), 3);
        QVERIFY(!tab.format().hasColumn(Column::Location));

        tab.setFlat(ViewFormat::Flat::Mixed);
        QTRY_COMPARE(tab.itemCount(), 6);
        FileModel *model = tab.model();
        const int deep = model->rowOf("sub/deep/c.txt");
        QVERIFY(deep >= 0);
        QCOMPARE(model->filePath(deep), base + "/sub/deep/c.txt");
        QCOMPARE(model->data(model->index(deep, int(Column::Name))).toString(), QString("c.txt"));
        QCOMPARE(model->text(deep, Column::Location), QString("sub/deep"));
        QCOMPARE(model->rowOf("back/b.txt"), -1);
        QCOMPARE(model->rowOf(".secret/d.txt"), -1);
        // Its column comes with it, and the banner says why the list is long.
        QHeaderView *header = tab.detailsView()->header();
        QVERIFY(!header->isSectionHidden(int(Column::Location)));
        QVERIFY(tab.bannerText().contains("Flat View"));
        // But isn't saved: it goes again with Flat View.
        QVERIFY(!tab.format().hasColumn(Column::Location));
        QCOMPARE(tab.format().flat, ViewFormat::Flat::Mixed);

        // Typing finds by the item's own name.
        tab.selectNames({"sub/deep/c.txt"});
        QCOMPARE(tab.selectedPaths(), QStringList{base + "/sub/deep/c.txt"});
        tab.selectMatching(pattern("c.txt"));
        QCOMPARE(tab.selectedPaths(), QStringList{base + "/sub/deep/c.txt"});

        // Without folders.
        tab.setFlat(ViewFormat::Flat::FilesOnly);
        QTRY_COMPARE(tab.itemCount(), 3);
        QCOMPARE(model->rowOf("sub"), -1);
        QVERIFY(model->rowOf("sub/b.txt") >= 0);

        // Hidden folders are looked into when hidden files show.
        GlobalFilter shown;
        shown.showHidden = true;
        tab.setGlobalFilter(shown);
        QTRY_VERIFY(model->rowOf(".secret/d.txt") >= 0);
        QTRY_COMPARE(tab.itemCount(), 4);
        tab.setGlobalFilter(GlobalFilter());
        QTRY_COMPARE(tab.itemCount(), 3);

        // A new file in a sub-folder turns up.
        write(base + "/sub/deep/new.txt", "n");
        QTRY_VERIFY(model->rowOf("sub/deep/new.txt") >= 0);

        // It goes along to the next folder, and comes off again.
        QVERIFY(tab.openPath(base + "/sub"));
        QTRY_VERIFY(model->rowOf("deep/c.txt") >= 0);
        tab.setFlat(ViewFormat::Flat::Off);
        QTRY_COMPARE(tab.itemCount(), 2);
        QVERIFY(header->isSectionHidden(int(Column::Location)));
        QVERIFY(tab.bannerText().isEmpty());
    }

    void flatViewStopsAtItsLimit()
    {
        QTemporaryDir dir;
        for (int i = 0; i < 4; ++i) {
            QDir().mkpath(dir.path() + QString("/f%1").arg(i));
            write(dir.path() + QString("/f%1/x.txt").arg(i), "x");
        }
        const int was = FileModel::flatLimit();
        const auto restore = qScopeGuard([was] { FileModel::setFlatLimit(was); });
        FileModel::setFlatLimit(5);
        FolderTab tab(dir.path());
        tab.setFlat(ViewFormat::Flat::Mixed);
        QTRY_VERIFY(tab.model()->flatStopped());
        QTRY_COMPARE(tab.itemCount(), 5);
        QVERIFY(tab.bannerText().contains("stopped at 5 items"));
    }

    void flatViewFormatIsSaved()
    {
        ViewFormat format;
        QVERIFY(!format.toString().contains("flat"));
        format.flat = ViewFormat::Flat::Grouped;
        QCOMPARE(ViewFormat::fromString(format.toString()).flat, ViewFormat::Flat::Grouped);
        QCOMPARE(ViewFormat::fromString("flat=nonsense").flat, ViewFormat::Flat::Off);
    }

    void flatViewRenamesInsideTheSubFolder()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        QDir().mkpath(base + "/sub");
        write(base + "/sub/b.txt", "b");
        write(base + "/c.txt", "c");
        FolderTab tab(base);
        tab.setFlat(ViewFormat::Flat::FilesOnly);
        QTRY_COMPARE(tab.itemCount(), 2);
        // The editor has only the item's own name.
        const QModelIndex index =
            tab.proxy()->mapFromSource(tab.model()->index(tab.model()->rowOf("sub/b.txt"), int(Column::Name)));
        QCOMPARE(index.data(Qt::EditRole).toString(), QString("b.txt"));
        QCOMPARE(index.data(FileModel::NameRole).toString(), QString("sub/b.txt"));
        QVERIFY(tab.renameItem("sub/b.txt", "sub/e.txt"));
        QVERIFY(QFile::exists(base + "/sub/e.txt"));
        QVERIFY(!QFile::exists(base + "/sub/b.txt"));
        QTRY_VERIFY(tab.model()->rowOf("sub/e.txt") >= 0);
        // Not out of its folder by a slash.
        QVERIFY(!tab.renameItem("sub/e.txt", "sub/x/e.txt"));
        QVERIFY(QFile::exists(base + "/sub/e.txt"));
    }

    void flatViewCopiesKeepTheirFoldersOrNot()
    {
        // COPY-12: asked where items from sub-folders go.
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/left/sub");
        QDir().mkpath(dir.path() + "/right");
        QDir().mkpath(dir.path() + "/flat");
        write(dir.path() + "/left/a.txt", "a");
        write(dir.path() + "/left/sub/b.txt", "b");
        MainWindow w(dir.path() + "/left");
        FolderTab *left = w.display(0)->currentTab();
        left->setFlat(ViewFormat::Flat::FilesOnly);
        QTRY_COMPARE(left->itemCount(), 2);
        const auto copyAnswering = [&](const QString &button, const QString &to) {
            left->selectAll();
            QTimer::singleShot(0, [button] {
                auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                QVERIFY(box);
                box->findChild<QPushButton *>(button)->click();
            });
            OperationRunner *runner = w.copySelection(false, to);
            QVERIFY(runner);
            runner->setQuiet(true);
            QSignalSpy finished(runner, &OperationRunner::finished);
            QVERIFY(finished.wait(5000));
        };
        copyAnswering("keepFolders", dir.path() + "/right");
        QCOMPARE(read(dir.path() + "/right/a.txt"), QByteArray("a"));
        QCOMPARE(read(dir.path() + "/right/sub/b.txt"), QByteArray("b"));
        copyAnswering("oneFolder", dir.path() + "/flat");
        QCOMPARE(read(dir.path() + "/flat/a.txt"), QByteArray("a"));
        QCOMPARE(read(dir.path() + "/flat/b.txt"), QByteArray("b"));
    }

    void flatViewFiltersLookAtFolderNames()
    {
        // A folder the global filters never show keeps what's in it out too.
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/node_modules/x");
        write(dir.path() + "/node_modules/x/y.js", "y");
        write(dir.path() + "/keep.js", "k");
        FolderTab tab(dir.path());
        GlobalFilter filter;
        filter.never = "node_modules";
        tab.setGlobalFilter(filter);
        tab.setFlat(ViewFormat::Flat::FilesOnly);
        QTRY_VERIFY(tab.model()->rowOf("node_modules/x/y.js") >= 0);
        QTRY_COMPARE(tab.itemCount(), 1);
    }

    // --- Grouping (VIEW-15) -------------------------------------------------

    // The names down the list, headings as "[id]".
    static QStringList shownRows(FolderTab &tab)
    {
        QStringList rows;
        for (int row = 0; row < tab.proxy()->rowCount(); ++row) {
            const QModelIndex index = tab.proxy()->index(row, 0);
            const QString group = index.data(FileModel::GroupRole).toString();
            rows << (group.isEmpty() ? index.data(FileModel::NameRole).toString() : "[" + group + "]");
        }
        return rows;
    }

    void groupingPutsItemsUnderHeadings()
    {
        QTemporaryDir dir;
        write(dir.path() + "/b.txt", "b");
        write(dir.path() + "/a.txt", "a");
        write(dir.path() + "/photo.jpg", "p");
        write(dir.path() + "/big.bin", QByteArray(2 * 1024 * 1024, 'x'));
        FolderTab tab(dir.path());
        QTRY_COMPARE(tab.itemCount(), 4);
        tab.setGrouping(true, Column::Extension);
        QTRY_COMPARE(shownRows(tab), (QStringList{"[bin]", "big.bin", "[jpg]", "photo.jpg", "[txt]", "a.txt", "b.txt"}));
        QCOMPARE(tab.itemCount(), 4);
        QCOMPARE(tab.statusText(), QString("4 items"));
        // Headings can't be selected, so nothing takes them for files.
        tab.selectAll();
        QCOMPARE(tab.selectedCount(), 4);
        // Reversed, the items inside keep their order.
        tab.sortBy(Column::Name, true);
        QCOMPARE(shownRows(tab), (QStringList{"[bin]", "big.bin", "[jpg]", "photo.jpg", "[txt]", "b.txt", "a.txt"}));
        tab.sortBy(Column::Name, false);
        tab.setGroupOptions(true, false);
        QCOMPARE(shownRows(tab), (QStringList{"[txt]", "a.txt", "b.txt", "[jpg]", "photo.jpg", "[bin]", "big.bin"}));
        tab.setGroupOptions(false, false);

        // Folded away: the heading stays, its items go, and still count.
        const auto heading = [&](const QString &id) {
            return tab.proxy()->index(int(shownRows(tab).indexOf("[" + id + "]")), 0);
        };
        QVERIFY(tab.toggleGroupAt(heading("txt")));
        QCOMPARE(shownRows(tab), (QStringList{"[bin]", "big.bin", "[jpg]", "photo.jpg", "[txt]"}));
        QCOMPARE(tab.itemCount(), 4);
        tab.selectAll();
        QCOMPARE(tab.selectedCount(), 2);
        QVERIFY(!tab.toggleGroupAt(tab.proxy()->index(1, 0)));
        // A click on the heading opens it again.
        const QRect rect = tab.detailsView()->visualRect(heading("txt"));
        QTest::mouseClick(tab.detailsView()->viewport(), Qt::LeftButton, {}, rect.center());
        QCOMPARE(shownRows(tab).size(), 7);
        // So do the keys, on the heading.
        tab.detailsView()->setCurrentIndex(heading("jpg"));
        QTest::keyClick(tab.detailsView(), Qt::Key_Left);
        QVERIFY(!shownRows(tab).contains("photo.jpg"));
        QTest::keyClick(tab.detailsView(), Qt::Key_Right);
        QVERIFY(shownRows(tab).contains("photo.jpg"));
        tab.collapseAllGroups(true);
        QCOMPARE(shownRows(tab), (QStringList{"[bin]", "[jpg]", "[txt]"}));
        tab.collapseAllGroups(false);

        // The filter bar hides headings with nothing left under them.
        QuickFilter filter;
        filter.text = "photo";
        tab.proxy()->setQuickFilter(filter);
        QTRY_COMPARE(shownRows(tab), (QStringList{"[jpg]", "photo.jpg"}));
        tab.proxy()->setQuickFilter(QuickFilter());

        // A new kind of file gets a heading of its own.
        write(dir.path() + "/notes.md", "n");
        QTRY_VERIFY(shownRows(tab).contains("[md]"));
        QTRY_COMPARE(tab.itemCount(), 5);

        // Folders apart, first.
        QDir(dir.path()).mkdir("folder");
        tab.setGroupOptions(false, true);
        QTRY_COMPARE(shownRows(tab).mid(0, 2), (QStringList{"[\x01" "folders]", "folder"}));
        tab.setGroupOptions(false, false);

        // Only Details and Power have headings.
        tab.setViewMode(ViewFormat::Mode::LargeIcons);
        QTRY_COMPARE(tab.model()->rowCount(), tab.model()->itemCount());
        QVERIFY(!shownRows(tab).contains("[txt]"));
        tab.setViewMode(ViewFormat::Mode::Power);
        QTRY_VERIFY(shownRows(tab).contains("[txt]"));
        tab.setGrouping(false);
        QTRY_COMPARE(tab.model()->rowCount(), tab.model()->itemCount());
    }

    void groupsOfOneCanGoTogether()
    {
        // VIEW-28: items alone in their group go under one heading, last,
        // whichever way the groups are sorted; the rest keep theirs.
        QTemporaryDir dir;
        write(dir.path() + "/a.txt", "a");
        write(dir.path() + "/b.txt", "b");
        write(dir.path() + "/photo.jpg", "p");
        write(dir.path() + "/song.mp3", "s");
        write(dir.path() + "/.hidden.mp3", "h");
        QDir(dir.path()).mkdir("folder");
        FolderTab tab(dir.path());
        QTRY_COMPARE(tab.itemCount(), 5);
        tab.setGrouping(true, Column::Extension);
        QTRY_VERIFY(shownRows(tab).contains("[jpg]"));
        QVERIFY(shownRows(tab).contains("[mp3]"));
        QCOMPARE(tab.proxy()->groupIds().size(), 4);
        const QString ones = "[" + FileSortProxy::onesId() + "]";
        tab.setGroupOptions(false, false, true);
        QTRY_COMPARE(shownRows(tab), (QStringList{"[txt]", "a.txt", "b.txt", ones, "folder", "photo.jpg", "song.mp3"}));
        QVERIFY(tab.format().onesTogether);
        // Its heading says what it is.
        const int at = int(shownRows(tab).indexOf(ones));
        QCOMPARE(tab.proxy()->index(at, 0).data().toString().section(' ', 0, 2), QString("Groups of One"));
        // Last in reverse too.
        tab.setGroupOptions(true, false, true);
        QCOMPARE(shownRows(tab).mid(0, 3), (QStringList{"[txt]", "a.txt", "b.txt"}));
        QCOMPARE(shownRows(tab).at(3), ones);
        // A folder group of one stays the folders' own, first.
        tab.setGroupOptions(false, true, true);
        QTRY_COMPARE(shownRows(tab).mid(0, 2), (QStringList{"[\x01" "folders]", "folder"}));
        QVERIFY(!shownRows(tab).mid(2).contains("folder"));
        tab.setGroupOptions(false, false, true);
        // Showing hidden files, song.mp3 has company: mp3 is a group again.
        GlobalFilter global;
        global.showHidden = true;
        tab.setGlobalFilter(global);
        QTRY_VERIFY(shownRows(tab).contains("[mp3]"));
        QCOMPARE(shownRows(tab).mid(shownRows(tab).indexOf("[mp3]"), 3),
                 (QStringList{"[mp3]", ".hidden.mp3", "song.mp3"}));
        global.showHidden = false;
        tab.setGlobalFilter(global);
        QTRY_VERIFY(!shownRows(tab).contains("[mp3]"));
        // A second one arriving does the same.
        write(dir.path() + "/c.jpg", "c");
        QTRY_VERIFY(shownRows(tab).contains("[jpg]"));
        // The filter bar hides items, but doesn't move any between groups.
        QuickFilter filter;
        filter.text = "photo";
        tab.proxy()->setQuickFilter(filter);
        QTRY_COMPARE(shownRows(tab), (QStringList{"[jpg]", "photo.jpg"}));
        tab.proxy()->setQuickFilter(QuickFilter());
        // Kept with the format, and only said when on.
        QVERIFY(ViewFormat::fromString(tab.format().toString()).onesTogether);
        QVERIFY(!ViewFormat().toString().contains("onesTogether"));
        tab.setGroupOptions(false, false, false);
        QTRY_VERIFY(!shownRows(tab).contains(ones));
    }

    void groupingHasGroupsForEachKindOfColumn()
    {
        using Grouping::dateGroup;
        using Grouping::sizeGroup;
        QCOMPARE(sizeGroup(0).id, QString("empty"));
        QCOMPARE(sizeGroup(16 * 1024 - 1).id, QString("tiny"));
        QCOMPARE(sizeGroup(16 * 1024).id, QString("small"));
        QCOMPARE(sizeGroup(1024 * 1024).id, QString("medium"));
        QCOMPARE(sizeGroup(128LL * 1024 * 1024).id, QString("large"));
        QCOMPARE(sizeGroup(1024LL * 1024 * 1024).id, QString("huge"));
        QCOMPARE(sizeGroup(4LL * 1024 * 1024 * 1024).id, QString("gigantic"));
        QVERIFY(sizeGroup(10).order < sizeGroup(1 << 20).order);

        const QLocale keep;
        const auto restore = qScopeGuard([keep] { QLocale::setDefault(keep); });
        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedKingdom)); // weeks start on Monday
        const QDate today(2026, 12, 24); // a Thursday
        const auto at = [](const QDate &day) { return QDateTime(day, QTime(12, 0)); };
        QCOMPARE(dateGroup(at(today), today).id, QString("today"));
        QCOMPARE(dateGroup(at(today.addDays(1)), today).id, QString("later"));
        QCOMPARE(dateGroup(at(today.addDays(-1)), today).id, QString("yesterday"));
        QCOMPARE(dateGroup(at(QDate(2026, 12, 21)), today).id, QString("this-week"));
        QCOMPARE(dateGroup(at(QDate(2026, 12, 20)), today).id, QString("last-week"));
        QCOMPARE(dateGroup(at(QDate(2026, 12, 14)), today).id, QString("last-week"));
        QCOMPARE(dateGroup(at(QDate(2026, 12, 13)), today).id, QString("this-month"));
        QCOMPARE(dateGroup(at(QDate(2026, 11, 1)), today).id, QString("last-month"));
        QCOMPARE(dateGroup(at(QDate(2026, 3, 1)), today).id, QString("this-year"));
        QCOMPARE(dateGroup(at(QDate(2025, 3, 1)), today).id, QString("last-year"));
        QCOMPARE(dateGroup(at(QDate(2019, 3, 1)), today).title, QString("2019"));
        QVERIFY(dateGroup(at(QDate(2019, 3, 1)), today).order > dateGroup(at(QDate(2023, 3, 1)), today).order);
        QCOMPARE(dateGroup(QDateTime(), today).id, QString("none"));

        // Names by their first letter, accents set aside.
        QTemporaryDir dir;
        for (const QString &name : {"Éclair", "zebra", "9 lives", "★★", "Яблоко"})
            write(dir.path() + "/" + name, "x");
        FolderTab tab(dir.path());
        QTRY_COMPARE(tab.itemCount(), 5);
        tab.setGrouping(true, Column::Name);
        QTRY_COMPARE(shownRows(tab), (QStringList{"[0-9]", "9 lives", "[a-h]", "Éclair", "[q-z]", "zebra", "[Я]",
                                                  "Яблоко", "[other]", "★★"}));
        // Not by columns where every item differs.
        QVERIFY(!Grouping::canGroupBy(Column::FullPath));
        QVERIFY(!Grouping::canGroupBy(Column::Checksum));
    }

    void groupingIsSavedWithTheFormat()
    {
        ViewFormat format;
        format.grouped = true;
        format.groupBy = Column::Modified;
        format.groupsReversed = true;
        format.foldersApart = true;
        const ViewFormat back = ViewFormat::fromString(format.toString());
        QVERIFY(back.grouped);
        QCOMPARE(back.groupBy, Column::Modified);
        QVERIFY(back.groupsReversed);
        QVERIFY(back.foldersApart);
        QVERIFY(!ViewFormat::fromString("group=path").grouped);
        QVERIFY(!ViewFormat().toString().contains("group"));
    }

    void flatViewGroupsByFolder()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/sub");
        write(dir.path() + "/a.txt", "a");
        write(dir.path() + "/sub/b.txt", "b");
        FolderTab tab(dir.path());
        tab.setFlat(ViewFormat::Flat::Grouped);
        QTRY_COMPARE(shownRows(tab), (QStringList{"[sub]", "sub/b.txt", "[\x01" "none]", "a.txt"}));
        QTRY_COMPARE(tab.itemCount(), 2);
        QCOMPARE(tab.proxy()->index(2, 0).data().toString(), QString("This Folder"));
        tab.setFlat(ViewFormat::Flat::Off);
        QTRY_COMPARE(shownRows(tab), (QStringList{"sub", "a.txt"}));
    }

    // --- Folders that open in place (VIEW-13) -------------------------------

    void foldersOpenInPlace()
    {
        ListLook look = ListLook::current();
        const ListLook keep = look;
        const auto restore = qScopeGuard([keep] { ListLook::setCurrent(keep); });
        look.folderArrows = true;
        ListLook::setCurrent(look);

        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/a");
        QDir().mkpath(dir.path() + "/b/deep");
        write(dir.path() + "/a/a1.txt", "1");
        write(dir.path() + "/b/deep/x.txt", "x");
        write(dir.path() + "/z.txt", "z");
        FolderTab tab(dir.path());
        tab.resize(700, 400);
        QTRY_COMPARE(tab.itemCount(), 3);
        QVERIFY(tab.foldersOpenInPlace());

        // What's inside comes right under the folder.
        tab.openInPlace("a");
        QTRY_COMPARE(shownRows(tab), (QStringList{"a", "a/a1.txt", "b", "z.txt"}));
        tab.sortBy(Column::Name, true);
        QCOMPARE(shownRows(tab), (QStringList{"b", "a", "a/a1.txt", "z.txt"}));
        tab.sortBy(Column::Name, false);
        // Every level at once.
        tab.openInPlace("b", true);
        QTRY_COMPARE(shownRows(tab), (QStringList{"a", "a/a1.txt", "b", "b/deep", "b/deep/x.txt", "z.txt"}));
        tab.closeInPlace("b");
        QCOMPARE(shownRows(tab), (QStringList{"a", "a/a1.txt", "b", "z.txt"}));

        // Open folders stay open, and show what changes in them.
        write(dir.path() + "/a/a2.txt", "2");
        QTRY_COMPARE(shownRows(tab), (QStringList{"a", "a/a1.txt", "a/a2.txt", "b", "z.txt"}));
        tab.model()->refresh();
        QTRY_VERIFY(!tab.model()->isLoading());
        QCOMPARE(shownRows(tab), (QStringList{"a", "a/a1.txt", "a/a2.txt", "b", "z.txt"}));
        // Selecting and copying name the item inside.
        const QString inner = QDir(dir.path()).filePath("a/a2.txt");
        tab.selectNames({"a/a2.txt"});
        QCOMPARE(tab.selectedPaths(), QStringList{inner});

        // The arrow opens it with a click, and the keys close it.
        tab.show();
        QVERIFY(QTest::qWaitForWindowExposed(&tab));
        const auto row = [&](const QString &name) { return tab.proxy()->index(int(shownRows(tab).indexOf(name)), 0); };
        const QRect rect = tab.detailsView()->visualRect(row("b"));
        const int step = qMax(12, tab.detailsView()->fontMetrics().height());
        QTest::mouseClick(tab.detailsView()->viewport(), Qt::LeftButton, {}, QPoint(rect.left() + step / 2, rect.center().y()));
        QTRY_VERIFY(shownRows(tab).contains("b/deep"));
        tab.detailsView()->setFocus();
        tab.detailsView()->setCurrentIndex(row("b/deep"));
        QTest::keyClick(tab.detailsView(), Qt::Key_Left);
        QCOMPARE(tab.detailsView()->currentIndex().row(), row("b").row());
        QTest::keyClick(tab.detailsView(), Qt::Key_Left);
        QVERIFY(!shownRows(tab).contains("b/deep"));
        QTest::keyClick(tab.detailsView(), Qt::Key_Right);
        QTRY_VERIFY(shownRows(tab).contains("b/deep"));
        tab.closeInPlace("b");

        // A clicked name, not its arrow, selects as usual.
        QTest::mouseClick(tab.detailsView()->viewport(), Qt::LeftButton, {}, QPoint(rect.left() + step * 3, rect.center().y()));
        QCOMPARE(tab.selectedPaths(), QStringList{QDir(dir.path()).filePath("b")});

        // Grouped, what's inside stays with its folder.
        tab.setGrouping(true, Column::Extension);
        QTRY_VERIFY(shownRows(tab).contains("[txt]"));
        const QStringList grouped = shownRows(tab);
        QCOMPARE(grouped.at(grouped.indexOf("a") + 1), QString("a/a1.txt"));
        tab.setGrouping(false);

        // Other modes and Flat View close them all.
        tab.setViewMode(ViewFormat::Mode::List);
        QTRY_COMPARE(tab.model()->itemCount(), 3);
        QVERIFY(!tab.foldersOpenInPlace());
        tab.setViewMode(ViewFormat::Mode::Details);
        tab.openInPlace("a");
        QTRY_COMPARE(tab.model()->itemCount(), 5);
        tab.setFlat(ViewFormat::Flat::FilesOnly);
        QTRY_COMPARE(shownRows(tab), (QStringList{"a/a1.txt", "a/a2.txt", "b/deep/x.txt", "z.txt"}));
        tab.openInPlace("a");
        QCOMPARE(tab.model()->hasExpanded(), false);
        tab.setFlat(ViewFormat::Flat::Off);
        QTRY_COMPARE(shownRows(tab), (QStringList{"a", "b", "z.txt"}));

        // Off, there are no arrows.
        look.folderArrows = false;
        ListLook::setCurrent(look);
        tab.applyLook();
        QVERIFY(!tab.foldersOpenInPlace());
    }

    // A refresh that removes items and changes one inside an open folder
    // at once: the sort looks folders up by name while the model's signals
    // are handled, so the rows it finds must already be the new ones.
    void foldersOpenInPlaceSurviveARefreshThatRemovesItems()
    {
        ListLook look = ListLook::current();
        const ListLook keep = look;
        const auto restore = qScopeGuard([keep] { ListLook::setCurrent(keep); });
        look.folderArrows = true;
        ListLook::setCurrent(look);

        QTemporaryDir dir;
        QDir().mkpath(dir.path() + "/m");
        write(dir.path() + "/m/inside.txt", "1");
        QStringList gone;
        for (int i = 0; i < 40; ++i) {
            const QString name = QString("f%1.txt").arg(i, 2, 10, QChar('0'));
            write(dir.path() + "/" + name, "x");
            gone << name;
        }
        write(dir.path() + "/zz.txt", "z");
        FolderTab tab(dir.path());
        tab.resize(700, 400);
        QTRY_COMPARE(tab.itemCount(), 42);
        tab.setGrouping(true, Column::Name);
        tab.openInPlace("m");
        QTRY_VERIFY(shownRows(tab).contains("m/inside.txt"));

        for (const QString &name : std::as_const(gone))
            QFile::remove(dir.path() + "/" + name);
        write(dir.path() + "/m/inside.txt", "changed, and longer");
        QFile file(dir.path() + "/m/inside.txt");
        QVERIFY(file.open(QIODevice::ReadWrite));
        file.setFileTime(QDateTime::currentDateTime().addSecs(3600), QFileDevice::FileModificationTime);
        file.close();
        tab.model()->refresh();
        QTRY_VERIFY(!tab.model()->isLoading());

        QStringList rows = shownRows(tab);
        rows.removeIf([](const QString &row) { return row.startsWith('['); });
        QCOMPARE(rows, (QStringList{"m", "m/inside.txt", "zz.txt"}));
        tab.setGrouping(false);
        QCOMPARE(shownRows(tab), (QStringList{"m", "m/inside.txt", "zz.txt"}));
    }

    void foldersOpenInPlaceSaveTheSetting()
    {
        QTemporaryDir dir;
        QSettings settings(dir.path() + "/s.ini", QSettings::IniFormat);
        ListLook look;
        QVERIFY(!look.folderArrows);
        look.folderArrows = true;
        look.save(settings);
        QVERIFY(ListLook::load(settings).folderArrows);
    }

    // --- An order of one's own (SORT-05) ------------------------------------

    void ownOrderMovesNamesIntoPlace()
    {
        using OwnOrder::moved;
        const QStringList abcd{"a", "b", "c", "d"};
        QCOMPARE(moved(abcd, {"d"}, "a"), (QStringList{"d", "a", "b", "c"}));
        QCOMPARE(moved(abcd, {"a", "c"}, "d"), (QStringList{"b", "a", "c", "d"}));
        QCOMPARE(moved(abcd, {"a"}, QString()), (QStringList{"b", "c", "d", "a"}));
        // Before one of those moving: they stay together, at the end.
        QCOMPARE(moved(abcd, {"b", "c"}, "c"), (QStringList{"a", "d", "b", "c"}));
    }

    void ownOrderIsDraggedIntoPlaceAndKept()
    {
        QTemporaryDir data;
        OwnOrder::setFile(data.path() + "/order.json");
        const auto restore = qScopeGuard([] { OwnOrder::setFile({}); });
        QTemporaryDir dir;
        for (const QString &name : {"a.txt", "b.txt", "c.txt", "d.txt"})
            write(dir.path() + "/" + name, "x");
        QDir(dir.path()).mkdir("folder");
        const auto path = [&](const QString &name) { return QDir(dir.path()).filePath(name); };
        FolderTab tab(dir.path());
        tab.resize(700, 400);
        QTRY_COMPARE(tab.itemCount(), 5);

        // Turned on, nothing moves.
        tab.setOwnOrder(true);
        QCOMPARE(shownRows(tab), (QStringList{"folder", "a.txt", "b.txt", "c.txt", "d.txt"}));
        QVERIFY(tab.format().ownOrder);
        tab.putInOrder({path("d.txt")}, path("folder"), false);
        QCOMPARE(shownRows(tab), (QStringList{"d.txt", "folder", "a.txt", "b.txt", "c.txt"}));
        tab.putInOrder({path("a.txt"), path("folder")}, path("c.txt"), true);
        QCOMPARE(shownRows(tab), (QStringList{"d.txt", "b.txt", "c.txt", "folder", "a.txt"}));
        // Kept in CargoHatch's own file, not in the folder.
        QCOMPARE(OwnOrder::load(dir.path()), (QStringList{"d.txt", "b.txt", "c.txt", "folder", "a.txt"}));
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden).size(), 4);

        // Moved a step with the Sort menu's commands.
        tab.selectNames({"c.txt"});
        tab.moveSelectedInOrder(-1);
        QCOMPARE(shownRows(tab), (QStringList{"d.txt", "c.txt", "b.txt", "folder", "a.txt"}));
        tab.moveSelectedInOrder(1);
        tab.moveSelectedInOrder(1);
        QCOMPARE(shownRows(tab), (QStringList{"d.txt", "b.txt", "folder", "c.txt", "a.txt"}));
        QCOMPARE(tab.selectedCount(), 1);

        // Something new goes at the end.
        write(path("e.txt"), "x");
        QTRY_COMPARE(shownRows(tab).size(), 6);
        QCOMPARE(shownRows(tab).last(), QString("e.txt"));

        // Reversed, and dragged into place that way too.
        tab.setReverse(true);
        QCOMPARE(shownRows(tab), (QStringList{"e.txt", "a.txt", "c.txt", "folder", "b.txt", "d.txt"}));
        tab.putInOrder({path("e.txt")}, path("b.txt"), true);
        QCOMPARE(shownRows(tab), (QStringList{"a.txt", "c.txt", "folder", "b.txt", "e.txt", "d.txt"}));
        tab.setReverse(false);
        QCOMPARE(shownRows(tab), (QStringList{"d.txt", "e.txt", "b.txt", "folder", "c.txt", "a.txt"}));

        // Sorting by a column leaves it; it comes back as it was.
        tab.sortBy(Column::Name, false);
        QVERIFY(!tab.format().ownOrder);
        QCOMPARE(shownRows(tab).first(), QString("folder"));
        tab.setOwnOrder(true);
        QCOMPARE(shownRows(tab).first(), QString("d.txt"));
        // Saved with the format, and found again by another tab.
        QVERIFY(ViewFormat::fromString(tab.format().toString()).ownOrder);
        FolderTab other(dir.path());
        other.setFormat(tab.format());
        QTRY_COMPARE(shownRows(other), shownRows(tab));

        // Dropped between items: before or after them; on a folder's
        // middle: into it.
        MainWindow w(dir.path());
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        FolderTab *shown = w.activeTab();
        shown->setFormat(tab.format());
        QTRY_COMPARE(shownRows(*shown), shownRows(tab));
        FileDropTarget::pretendSource(shown->detailsView());
        const auto unpretend = qScopeGuard([] { FileDropTarget::pretendSource(nullptr); });
        QWidget *area = shown->detailsView()->viewport();
        const auto rect = [&](const QString &name) {
            return shown->detailsView()->visualRect(shown->proxy()->index(int(shownRows(*shown).indexOf(name)), 0));
        };
        QRect r = rect("d.txt");
        QVERIFY(drop(area, QPoint(r.center().x(), r.top() + 2), {path("a.txt")}));
        QTRY_COMPARE(shownRows(*shown).first(), QString("a.txt"));
        r = rect("b.txt");
        QVERIFY(drop(area, QPoint(r.center().x(), r.bottom() - 2), {path("a.txt")}));
        QTRY_COMPARE(shownRows(*shown), (QStringList{"d.txt", "e.txt", "b.txt", "a.txt", "folder", "c.txt"}));
        QVERIFY(QFile::exists(path("a.txt")));
        r = rect("folder");
        QVERIFY(drop(area, QPoint(r.left() + 30, r.center().y()), {path("c.txt")}));
        QTRY_VERIFY(QFile::exists(path("folder/c.txt")));
        // From somewhere else: copied or moved in, as ever.
        FileDropTarget::pretendSource(nullptr);
        QTemporaryDir elsewhere;
        write(elsewhere.path() + "/new.txt", "x");
        r = rect("d.txt");
        QVERIFY(drop(area, QPoint(r.center().x(), r.top() + 2), {elsewhere.path() + "/new.txt"}));
        QTRY_VERIFY(QFile::exists(path("new.txt")));

        // Forgotten: back to the column's order, and out of the file.
        tab.forgetOwnOrder();
        QVERIFY(!tab.format().ownOrder);
        QVERIFY(OwnOrder::load(dir.path()).isEmpty());
    }

    // --- Drag and drop (IDEA-18) ----------------------------------------

    // COPY-20: files held over a folder open it, and it's left again unless
    // they are dropped there.
    void holdingFilesOverAFolderOpensIt()
    {
        QTemporaryDir dir;
        const QString root = canonical(dir.path());
        QDir(root).mkpath("here/a/deep");
        // Below the list's edge, where it would scroll.
        for (const char *n : {"b", "c", "d", "e"})
            QDir(root + "/here").mkdir(n);
        for (int i = 0; i < 60; ++i)
            write(root + QString("/here/f%1.txt").arg(i, 2, 10, QChar('0')), "x");
        write(root + "/new.txt", "n");
        MainWindow w(root + "/here");
        w.resize(900, 500);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        TabOptions options = w.tabOptions();
        QCOMPARE(options.folderDragOpenMs, 700);
        QVERIFY(options.dropIntoFolders);
        options.folderDragOpenMs = 100;
        w.setTabOptions(options);
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 65);
        QWidget *area = tab->detailsView()->viewport();
        const auto at = [&](const QString &name) {
            const int row = int(shownRows(*tab).indexOf(name));
            return tab->detailsView()->visualRect(tab->proxy()->index(row, 0)).center();
        };
        HeldFiles held({root + "/new.txt"});

        // Looked into, and back as it was: selection, place and history.
        tab->selectNames({"f03.txt", "f05.txt"});
        tab->detailsView()->verticalScrollBar()->setValue(1);
        const int scrolled = tab->detailsView()->verticalScrollBar()->value();
        const QStringList history = tab->history().entries();
        held.over(area, at("e"));
        QTRY_COMPARE(tab->currentPath(), root + "/here/e");
        QVERIFY(tab->isSprung());
        QCOMPARE(tab->history().entries(), history);
        held.leave();
        QTRY_COMPARE(tab->currentPath(), root + "/here");
        QVERIFY(!tab->isSprung());
        QTRY_COMPARE(tab->selectedPaths().size(), 2);
        QCOMPARE(tab->detailsView()->verticalScrollBar()->value(), scrolled);
        QCOMPARE(tab->history().entries(), history);
        tab->detailsView()->verticalScrollBar()->setValue(0);

        // Only passing over it does nothing.
        held.over(area, at("e"));
        held.over(area, at("f01.txt"));
        QTest::qWait(250);
        QCOMPARE(tab->currentPath(), root + "/here");

        // What came up under the pointer isn't where they go, nor does it
        // open in its turn, until the pointer moves.
        const QPoint first = at("a");
        held.over(area, first);
        QTRY_COMPARE(tab->currentPath(), root + "/here/a");
        QTRY_COMPARE(tab->itemCount(), 1);
        QCOMPARE(at("deep"), first);
        held.over(area, first + QPoint(1, 0));
        QTest::qWait(300);
        QCOMPARE(tab->currentPath(), root + "/here/a");
        QVERIFY(held.drop(area, first));
        QTRY_VERIFY(QFile::exists(root + "/here/a/new.txt"));
        QVERIFY(!QFile::exists(root + "/here/a/deep/new.txt"));
        // It stays there, which Back leaves; what arrived is selected.
        QTest::qWait(500);
        QCOMPARE(tab->currentPath(), root + "/here/a");
        QVERIFY(!tab->isSprung());
        QCOMPARE(tab->history().entries(), history + QStringList{root + "/here/a"});
        QTRY_COMPARE(tab->selectedPaths(), QStringList{root + "/here/a/new.txt"});
        QVERIFY(tab->goBack());
        QCOMPARE(tab->currentPath(), root + "/here");
        QTRY_COMPARE(tab->itemCount(), 65);

        // Moved on, the next one opens; and up again by the location bar,
        // without the tab going back on the way there.
        held.over(area, at("a"));
        QTRY_COMPARE(tab->currentPath(), root + "/here/a");
        QTRY_COMPARE(tab->itemCount(), 2);
        held.over(area, at("deep") + QPoint(40, 0));
        QTRY_COMPARE(tab->currentPath(), root + "/here/a/deep");
        auto *crumbs = static_cast<QWidget *>(tab->breadcrumb()->dropTarget()->parent());
        QPoint up;
        for (QWidget *child : crumbs->findChildren<QWidget *>(Qt::FindDirectChildrenOnly))
            if (auto *button = qobject_cast<QAbstractButton *>(child); button && button->isVisible() && button->text() == "a")
                up = button->geometry().center();
        QVERIFY(!up.isNull());
        held.over(crumbs, up);
        QTRY_COMPARE(tab->currentPath(), root + "/here/a");
        QTest::qWait(500);
        QCOMPARE(tab->currentPath(), root + "/here/a");
        held.leave();
        QTRY_COMPARE(tab->currentPath(), root + "/here");
    }

    void foldersThatDontOpenUnderFiles()
    {
        QTemporaryDir dir;
        const QString root = canonical(dir.path());
        QDir(root).mkpath("here/a");
        QDir(root).mkpath("here/b");
        write(root + "/new.txt", "n");
        MainWindow w(root + "/here");
        w.resize(900, 500);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        TabOptions options = w.tabOptions();
        options.folderDragOpenMs = 100;
        w.setTabOptions(options);
        FolderTab *tab = w.activeTab();
        QTRY_COMPARE(tab->itemCount(), 2);
        QWidget *area = tab->detailsView()->viewport();
        const auto at = [&](const QString &name) {
            const int row = int(shownRows(*tab).indexOf(name));
            return tab->detailsView()->visualRect(tab->proxy()->index(row, 0)).center();
        };
        const auto opens = [&](const QStringList &files, const QString &name) {
            HeldFiles held(files);
            held.over(area, at(name));
            QTest::qWait(250);
            const bool opened = tab->currentPath() != root + "/here";
            held.leave();
            // Time to go back.
            for (int i = 0; i < 100 && tab->isSprung(); ++i)
                QTest::qWait(20);
            QTest::qWait(50);
            return opened;
        };
        const QStringList file{root + "/new.txt"};
        QVERIFY(opens(file, "a"));
        // The folder being dragged.
        QVERIFY(!opens({root + "/here/a"}, "a"));
        QVERIFY(opens({root + "/here/a"}, "b"));
        // A locked tab, a read-only one, and one kept inside a folder.
        tab->setLock(FolderTab::Lock::Locked);
        QVERIFY(!opens(file, "a"));
        tab->setLock(FolderTab::Lock::None);
        tab->setReadOnly(true);
        QVERIFY(!opens(file, "a"));
        tab->setReadOnly(false);
        tab->setLimit(root + "/here");
        QVERIFY(opens(file, "a"));
        tab->setLimit({});
        // Turned off.
        options.folderDragOpenMs = 0;
        w.setTabOptions(options);
        QVERIFY(!opens(file, "a"));

        // Not dropping into folders in the list, they still open.
        options.folderDragOpenMs = 100;
        options.dropIntoFolders = false;
        w.setTabOptions(options);
        QVERIFY(opens(file, "a"));
        QVERIFY(opens(file, "b"));
        // From beside them, too, where the drop goes to the same place.
        {
            HeldFiles held(file);
            held.over(area, QPoint(at("a").x(), area->height() - 30));
            QTest::qWait(250);
            QCOMPARE(tab->currentPath(), root + "/here");
            held.over(area, at("a"));
            QTRY_COMPARE(tab->currentPath(), root + "/here/a");
            held.leave();
            QTRY_COMPARE(tab->currentPath(), root + "/here");
            QTRY_COMPARE(tab->itemCount(), 2);
        }
        QVERIFY(drop(area, at("a"), file));
        QTRY_VERIFY(QFile::exists(root + "/here/new.txt"));
        QVERIFY(!QFile::exists(root + "/here/a/new.txt"));

        QTemporaryDir conf;
        QSettings settings(conf.path() + "/c.conf", QSettings::IniFormat);
        options.save(settings);
        QCOMPARE(TabOptions::load(settings).folderDragOpenMs, 100);
        QVERIFY(!TabOptions::load(settings).dropIntoFolders);
    }

    // Back from a folder only looked into, the list is as it was: filtered,
    // and with the folders open in place. And a list that scrolls under the
    // files opens what they're over once it stops.
    void theListIsAsItWasAfterLooking()
    {
        QTemporaryDir dir;
        const QString root = canonical(dir.path());
        QDir(root).mkpath("here/a/in/side");
        for (int i = 0; i < 40; ++i)
            QDir(root + "/here").mkdir(QString("m%1").arg(i, 2, 10, QChar('0')));
        write(root + "/new.txt", "n");
        ListLook look = ListLook::current();
        const auto restore = qScopeGuard([look] { ListLook::setCurrent(look); });
        ListLook arrows = look;
        arrows.folderArrows = true;
        ListLook::setCurrent(arrows);
        FolderTab tab(root + "/here");
        tab.resize(800, 400);
        tab.show();
        QVERIFY(QTest::qWaitForWindowExposed(&tab));
        tab.setDropOptions(100, true);
        QTRY_COMPARE(tab.itemCount(), 41);
        tab.openInPlace("a");
        QTRY_VERIFY(shownRows(tab).contains("a/in"));
        tab.openInPlace("a/in");
        QTRY_VERIFY(shownRows(tab).contains("a/in/side"));
        tab.hideNames({"m01"});
        tab.selectNames({"a/in/side", "m05"});
        const QStringList before = shownRows(tab);
        QWidget *area = tab.detailsView()->viewport();
        const auto rect = [&](const QString &name) {
            return tab.detailsView()->visualRect(tab.proxy()->index(int(shownRows(tab).indexOf(name)), 0));
        };
        HeldFiles held({root + "/new.txt"});
        held.over(area, rect("m03").center());
        QTRY_COMPARE(tab.currentPath(), root + "/here/m03");
        held.leave();
        QTRY_COMPARE(tab.currentPath(), root + "/here");
        QTRY_COMPARE(shownRows(tab), before);
        QTRY_COMPARE(toSet(tab.selectedPaths()), toSet({root + "/here/a/in/side", root + "/here/m05"}));

        // At the top edge it scrolls up to the first one, which opens.
        tab.detailsView()->verticalScrollBar()->setValue(tab.detailsView()->verticalScrollBar()->maximum());
        QVERIFY(tab.detailsView()->indexAt(QPoint(60, 8)).row() > 5);
        held.over(area, QPoint(60, 8));
        QTRY_VERIFY_WITH_TIMEOUT(tab.currentPath() != root + "/here", 10000);
        QCOMPARE(tab.currentPath(), root + "/here/a");
        held.leave();
        QTRY_COMPARE(tab.currentPath(), root + "/here");
    }

    // The other side, under Navigation Lock, only follows once files are
    // dropped.
    void theOtherSideWaitsForTheDrop()
    {
        QTemporaryDir dir;
        const QString root = canonical(dir.path());
        for (const char *n : {"one/sub", "two/sub"})
            QDir(root).mkpath(n);
        write(root + "/new.txt", "n");
        MainWindow w(root + "/one");
        w.resize(1100, 500);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        TabOptions options = w.tabOptions();
        options.folderDragOpenMs = 100;
        w.setTabOptions(options);
        w.setDual(true);
        FolderTab *left = w.display(0)->currentTab();
        FolderTab *right = w.display(1)->currentTab();
        QVERIFY(right->openPath(root + "/two"));
        w.setNavigationLock(true);
        QTRY_COMPARE(left->itemCount(), 1);
        QWidget *area = left->detailsView()->viewport();
        const QPoint sub = left->detailsView()->visualRect(left->proxy()->index(
            int(shownRows(*left).indexOf("sub")), 0)).center();
        HeldFiles held({root + "/new.txt"});
        held.over(area, sub);
        QTRY_COMPARE(left->currentPath(), root + "/one/sub");
        QCOMPARE(right->currentPath(), root + "/two");
        QVERIFY(held.drop(area, sub));
        QTRY_COMPARE(right->currentPath(), root + "/two/sub");
        QTRY_VERIFY(QFile::exists(root + "/one/sub/new.txt"));
    }

    // TREE-06.
    void holdingFilesOverABranchOpensIt()
    {
        const FakeHome home;
        const QString h = home.path();
        QDir().mkpath(h + "/a/b/c");
        QDir().mkpath(h + "/z");
        write(h + "/z/new.txt", "n");
        MainWindow w(h + "/z");
        w.resize(900, 600);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        TabOptions options = w.tabOptions();
        options.folderDragOpenMs = 100;
        w.setTabOptions(options);
        w.focusTree();
        FolderTree *tree = w.windowTree();
        FolderTreeView *view = tree->view();
        QTRY_COMPARE(tree->currentPath(), h + "/z");
        const auto place = [&](const QString &path) {
            QModelIndex at = tree->model()->rootFor(h);
            while (at.isValid() && tree->model()->path(at) != path)
                at = tree->model()->childTowards(at, path);
            return at;
        };
        const auto at = [&](const QString &path) {
            QCoreApplication::processEvents();
            return view->visualRect(place(path)).center();
        };
        QVERIFY(!view->isExpanded(place(h + "/a")));
        HeldFiles held({h + "/z/new.txt"});
        // Opened on the way, and closed when the files go elsewhere.
        held.over(view->viewport(), at(h + "/a"));
        QTRY_VERIFY(view->isExpanded(place(h + "/a")));
        QTRY_VERIFY(place(h + "/a/b").isValid());
        held.over(view->viewport(), at(h + "/a/b"));
        QTRY_VERIFY(view->isExpanded(place(h + "/a/b")));
        held.leave();
        QTRY_VERIFY(!view->isExpanded(place(h + "/a")));
        QVERIFY(!view->isExpanded(place(h + "/a/b")));
        // One that was open stays so.
        view->expand(place(h + "/a"));
        held.over(view->viewport(), at(h + "/a/b"));
        QTRY_VERIFY(view->isExpanded(place(h + "/a/b")));
        held.leave();
        QTRY_VERIFY(!view->isExpanded(place(h + "/a/b")));
        QVERIFY(view->isExpanded(place(h + "/a")));
        view->collapse(place(h + "/a"));
        // Not the folder being dragged.
        HeldFiles folder({h + "/a"});
        folder.over(view->viewport(), at(h + "/a"));
        QTest::qWait(250);
        QVERIFY(!view->isExpanded(place(h + "/a")));
        folder.leave();
        // Dropped, the way there stays open, and no more.
        held.over(view->viewport(), at(h + "/a"));
        QTRY_VERIFY(view->isExpanded(place(h + "/a")));
        QTRY_VERIFY(place(h + "/a/b").isValid());
        held.over(view->viewport(), at(h + "/a/b"));
        QTRY_VERIFY(view->isExpanded(place(h + "/a/b")));
        QVERIFY(held.drop(view->viewport(), at(h + "/a/b")));
        QTRY_VERIFY(QFile::exists(h + "/a/b/new.txt"));
        QVERIFY(view->isExpanded(place(h + "/a")));
        QVERIFY(!view->isExpanded(place(h + "/a/b")));
        QCOMPARE(w.activeTab()->currentPath(), h + "/z");
    }

    void dropsChooseWhatToDo()
    {
        using FileDrag::Action;
        FileDrag::Question q;
        // On the same drive a drag moves; between drives, or from another
        // program, it copies.
        QCOMPARE(FileDrag::choose(q), Action::Move);
        q.sameDevice = false;
        QCOMPARE(FileDrag::choose(q), Action::Copy);
        q.sameDevice = true;
        q.foreign = true;
        QCOMPARE(FileDrag::choose(q), Action::Copy);
        // Keys decide.
        q.modifiers = Qt::ShiftModifier;
        QCOMPARE(FileDrag::choose(q), Action::Move);
        q.modifiers = Qt::ControlModifier;
        QCOMPARE(FileDrag::choose(q), Action::Copy);
        q.modifiers = Qt::ControlModifier | Qt::ShiftModifier;
        QCOMPARE(FileDrag::choose(q), Action::Link);
        q.modifiers = Qt::AltModifier;
        QCOMPARE(FileDrag::choose(q), Action::Ask);
        // What isn't allowed isn't done instead.
        q.modifiers = Qt::ShiftModifier;
        q.possible = Qt::CopyAction;
        QCOMPARE(FileDrag::choose(q), Action::None);
        q.modifiers = {};
        QCOMPARE(FileDrag::choose(q), Action::Copy);
        // Let go where they are, nothing happens unless asked for a copy.
        q = {};
        q.alreadyThere = true;
        QCOMPARE(FileDrag::choose(q), Action::None);
        q.modifiers = Qt::ShiftModifier;
        QCOMPARE(FileDrag::choose(q), Action::None);
        q.modifiers = Qt::ControlModifier;
        QCOMPARE(FileDrag::choose(q), Action::Copy);
        // The options.
        q = {};
        q.behaviour = "copy";
        QCOMPARE(FileDrag::choose(q), Action::Copy);
        q.behaviour = "ask";
        QCOMPARE(FileDrag::choose(q), Action::Ask);
        q.behaviour = "move";
        q.sameDevice = false;
        QCOMPARE(FileDrag::choose(q), Action::Move);
        // Keys held as a drag starts limit what other programs are offered.
        QCOMPARE(FileDrag::offered(Qt::ControlModifier), Qt::DropActions(Qt::CopyAction));
        QCOMPARE(FileDrag::offered(Qt::ShiftModifier), Qt::DropActions(Qt::MoveAction));
        QCOMPARE(FileDrag::offered(Qt::ControlModifier | Qt::ShiftModifier), Qt::DropActions(Qt::LinkAction));
        QCOMPARE(FileDrag::offered(Qt::AltModifier), Qt::CopyAction | Qt::MoveAction | Qt::LinkAction);
        // Ctrl let go of later can't turn the copy into a move.
        q = {};
        q.possible = FileDrag::offered(Qt::ControlModifier);
        QCOMPARE(FileDrag::choose(q), Action::Copy);
        // The trash takes them whatever the keys.
        q = {};
        q.toTrash = true;
        q.modifiers = Qt::ControlModifier;
        QCOMPARE(FileDrag::choose(q), Action::Trash);
    }

    void droppingFilesCopiesAndMovesThem()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        QDir().mkpath(base + "/from");
        QDir().mkpath(base + "/to/inner");
        write(base + "/from/a.txt", "a");
        write(base + "/from/b.txt", "b");
        MainWindow w(base + "/to");
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        FolderTab *tab = w.activeTab();
        tab->setViewMode(ViewFormat::Mode::Details);
        QTRY_COMPARE(tab->itemCount(), 1);
        QWidget *list = tab->fileView()->viewport();

        // From another program: copied, and what arrived is selected.
        QVERIFY(drop(list, QPoint(5, list->height() - 5), {base + "/from/a.txt"}));
        QTRY_COMPARE(tab->selectedPaths(), QStringList{base + "/to/a.txt"});
        QVERIFY(QFileInfo::exists(base + "/from/a.txt"));
        QVERIFY(w.statusBar()->currentMessage().isEmpty());

        // Shift moves, onto a folder's name puts them in it.
        const QModelIndex inner = tab->proxy()->mapFromSource(tab->model()->index(tab->model()->rowOf("inner"), 0));
        const QPoint onInner = tab->detailsView()->visualRect(inner).center();
        QVERIFY(drop(list, onInner, {base + "/from/b.txt"}, Qt::ShiftModifier));
        QTRY_VERIFY(QFileInfo::exists(base + "/to/inner/b.txt"));
        QTRY_VERIFY(!QFileInfo::exists(base + "/from/b.txt"));

        // Not where they already are, nor a folder into itself.
        QVERIFY(!drop(list, QPoint(5, list->height() - 5), {base + "/to/a.txt"}));
        QVERIFY(!drop(list, onInner, {base + "/to/inner"}));
        QVERIFY(!drop(list, QPoint(5, list->height() - 5), {base}));
        // Things that aren't files are turned away.
        QMimeData text;
        text.setText("words");
        QDragEnterEvent enter(QPointF(5, 5), Qt::CopyAction, &text, Qt::LeftButton, {});
        QApplication::sendEvent(list, &enter);
        QVERIFY(!enter.isAccepted());

        // Onto a tab, into its folder.
        w.display(0)->addTab(base + "/from");
        FolderTabBar *bar = w.display(0)->tabBar();
        QVERIFY(drop(bar, bar->tabRect(1).center(), {base + "/to/inner/b.txt"}, Qt::ShiftModifier));
        QTRY_VERIFY(QFileInfo::exists(base + "/from/b.txt"));
        QTRY_VERIFY(!QFileInfo::exists(base + "/to/inner/b.txt"));
    }

    void droppingCanAskWhatToDo()
    {
        QTemporaryDir dir;
        const QString base = canonical(dir.path());
        QDir().mkpath(base + "/from");
        QDir().mkpath(base + "/to");
        write(base + "/from/a.txt", "a");
        MainWindow w(base + "/to");
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        QTRY_COMPARE(w.activeTab()->itemCount(), 0);
        FileDrag::Drop d;
        d.paths = {base + "/from/a.txt"};
        d.folder = base + "/to";
        d.canMove = false;
        QMenu *menu = w.dropMenu(d);
        QStringList texts;
        for (QAction *a : menu->actions())
            if (!a->isSeparator())
                texts << a->text() + (a->isEnabled() ? "" : " (off)");
        QCOMPARE(texts, (QStringList{"Copy Here", "Move Here (off)", "Link Here", "Cancel"}));
        menu->actions().at(2)->trigger();
        QTRY_VERIFY(QFileInfo(base + "/to/a.txt").isSymLink());
        delete menu;
    }

    void favoritesShowInTheTree()
    {
        const FakeHome home;
        const QString h = home.path();
        QDir().mkpath(h + "/deep/down/here/inside");
        QDir().mkpath(h + "/other");
        MainWindow w(h);
        w.resize(900, 600);
        w.show();
        QVERIFY(QTest::qWaitForWindowActive(&w));
        w.setTreeShown(true);
        FolderTree *tree = w.windowTree();
        FolderTreeModel *model = tree->model();
        auto title = [&](const QModelIndex &i) { return i.data().toString(); };
        QTRY_COMPARE(tree->currentPath(), h);
        QCOMPARE(title(model->index(0, 0)), QString("Home")); // none yet
        TabOptions options = w.tabOptions();
        options.favorites.items = {Favorite::folder("~/deep/down/here", "Here"), Favorite::separator(),
                                   Favorite::branch("More", {Favorite::folder("~/other")})};
        w.setTabOptions(options);
        const QModelIndex group = model->index(0, 0);
        QCOMPARE(title(group), QString("Favourites"));
        QCOMPARE(model->rowCount(group), 2); // separators aren't for the tree
        QCOMPARE(tree->currentPath(), h);

        // Clicking a group opens it up; a favourite opens its folder, and
        // the tree stays there.
        auto click = [&](const QModelIndex &i) {
            QCoreApplication::processEvents();
            QTest::mouseClick(tree->view()->viewport(), Qt::LeftButton, Qt::NoModifier, tree->view()->visualRect(i).center());
        };
        click(group);
        QVERIFY(tree->view()->isExpanded(group));
        QCOMPARE(w.activeTab()->currentPath(), h);
        click(model->index(0, 0, group));
        QCOMPARE(w.activeTab()->currentPath(), h + "/deep/down/here");
        QCOMPARE(title(tree->view()->currentIndex()), QString("Here"));
        // Its sub-folders are followed in place, and back up to it.
        QVERIFY(w.activeTab()->openPath(h + "/deep/down/here/inside"));
        QTRY_COMPARE(tree->currentPath(), h + "/deep/down/here/inside");
        QCOMPARE(title(tree->view()->currentIndex().parent()), QString("Here"));
        w.activeTab()->goUp();
        QTRY_COMPARE(title(tree->view()->currentIndex()), QString("Here"));
        // Above it, or elsewhere, is in Home.
        w.activeTab()->goUp();
        QTRY_COMPARE(tree->currentPath(), h + "/deep/down");
        QCOMPARE(title(model->rootOf(tree->view()->currentIndex())), QString("Home"));
        QVERIFY(w.activeTab()->openPath(h + "/other"));
        QTRY_COMPARE(tree->currentPath(), h + "/other");
        QCOMPARE(title(model->rootOf(tree->view()->currentIndex())), QString("Home"));

        // Changing them keeps what was expanded, and the place.
        options = w.tabOptions();
        options.favorites.items << Favorite::folder("~/deep");
        w.setTabOptions(options);
        QCOMPARE(model->rowCount(model->index(0, 0)), 3);
        QTRY_VERIFY(tree->view()->isExpanded(model->index(0, 0)));
        QCOMPARE(tree->currentPath(), h + "/other");
        // Filters on files being shown don't upset them.
        options.filter.showHidden = true;
        w.setTabOptions(options);
        QCOMPARE(model->rowCount(model->index(0, 0)), 3);
        // Removed while the tree is in them: it finds its folder elsewhere.
        click(model->index(1, 0, model->index(0, 0)));
        QVERIFY(tree->view()->isExpanded(model->index(1, 0, model->index(0, 0))));
        click(model->index(2, 0, model->index(0, 0)));
        QCOMPARE(w.activeTab()->currentPath(), h + "/deep");
        options.tree.favorites = false;
        w.setTabOptions(options);
        QCOMPARE(title(model->index(0, 0)), QString("Home"));
        QTRY_COMPARE(model->path(tree->view()->currentIndex()), h + "/deep");
    }

private:
    QTemporaryDir m_state;

    // A home folder of its own for as long as it lives.
    class FakeHome {
    public:
        FakeHome()
        {
            for (const char *name : kVariables)
                m_before << qgetenv(name);
            qputenv("HOME", path().toUtf8());
            qunsetenv("XDG_CONFIG_HOME");
            qunsetenv("XDG_DATA_HOME");
            qunsetenv("XDG_CACHE_HOME");
            QDir().mkpath(path() + "/.config");
        }
        ~FakeHome()
        {
            for (int i = 0; i < m_before.size(); ++i) {
                if (m_before.at(i).isNull())
                    qunsetenv(kVariables[i]);
                else
                    qputenv(kVariables[i], m_before.at(i));
            }
        }
        QString path() const { return QFileInfo(m_dir.path()).canonicalFilePath(); }

    private:
        static constexpr const char *kVariables[] = {"HOME", "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME"};
        QTemporaryDir m_dir;
        QList<QByteArray> m_before;
    };

    static SelectPattern pattern(const QString &text, SelectPattern::Action action = SelectPattern::Action::Select)
    {
        SelectPattern p;
        p.text = text;
        p.action = action;
        return p;
    }

    static QByteArray read(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("<missing>");
    }

    static QSet<QString> namesOf(const QStringList &paths)
    {
        QSet<QString> names;
        for (const QString &path : paths)
            names << QFileInfo(path).fileName();
        return names;
    }

    // Puts the look of the lists back, which is the whole program's.
    struct LookGuard {
        LookGuard() { ListLook::setCurrent({}); }
        ~LookGuard() { ListLook::setCurrent({}); }
    };

    // Half silence, then half a loud tone, so no other program is needed to
    // make a sound.
    static void writeWav(const QString &path, double seconds)
    {
        const int rate = 8000;
        QByteArray samples;
        for (int i = 0; i < int(rate * seconds); ++i) {
            const qint16 value = i < rate * seconds / 2 ? 0 : qint16(30000 * std::sin(i * 0.5));
            samples.append(reinterpret_cast<const char *>(&value), 2);
        }
        auto number = [](quint32 value, int bytes) {
            QByteArray text;
            for (int i = 0; i < bytes; ++i)
                text.append(char(value >> (8 * i)));
            return text;
        };
        write(path, "RIFF" + number(36 + samples.size(), 4) + "WAVEfmt " + number(16, 4) + number(1, 2) + number(1, 2) +
                        number(rate, 4) + number(rate * 2, 4) + number(2, 2) + number(16, 2) + "data" +
                        number(samples.size(), 4) + samples);
    }

    static void setModified(const QString &path, const QDateTime &when)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.setFileTime(when, QFileDevice::FileModificationTime));
    }

    static QString canonical(const QString &path) { return QFileInfo(path).canonicalFilePath(); }
    static QSet<QString> toSet(const QStringList &list) { return QSet<QString>(list.begin(), list.end()); }

    // Files from another program held over one part of a window after
    // another, as the pointer takes them.
    class HeldFiles {
    public:
        explicit HeldFiles(const QStringList &paths)
        {
            QList<QUrl> urls;
            for (const QString &path : paths)
                urls << QUrl::fromLocalFile(path);
            m_mime.setUrls(urls);
        }
        void over(QWidget *area, const QPoint &pos)
        {
            if (area != m_area) {
                leave();
                m_area = area;
                QDragEnterEvent enter(pos, kActions, &m_mime, Qt::LeftButton, {});
                QApplication::sendEvent(area, &enter);
            }
            QDragMoveEvent move(pos, kActions, &m_mime, Qt::LeftButton, {});
            QApplication::sendEvent(area, &move);
        }
        void leave()
        {
            if (!m_area)
                return;
            QDragLeaveEvent leave;
            QApplication::sendEvent(std::exchange(m_area, nullptr), &leave);
        }
        // True if the drop was taken.
        bool drop(QWidget *area, const QPoint &pos)
        {
            over(area, pos);
            m_area = nullptr;
            QDropEvent dropped(pos, kActions, &m_mime, Qt::LeftButton, {});
            QApplication::sendEvent(area, &dropped);
            return dropped.isAccepted();
        }

    private:
        static constexpr Qt::DropActions kActions = Qt::CopyAction | Qt::MoveAction | Qt::LinkAction;
        QMimeData m_mime;
        QWidget *m_area = nullptr;
    };

    // Drags `paths` from another program over `area` to `pos` and lets go.
    // True if the drop was taken.
    static bool drop(QWidget *area, const QPoint &pos, const QStringList &paths, Qt::KeyboardModifiers keys = {})
    {
        QMimeData mime;
        QList<QUrl> urls;
        for (const QString &path : paths)
            urls << QUrl::fromLocalFile(path);
        mime.setUrls(urls);
        const auto actions = Qt::CopyAction | Qt::MoveAction | Qt::LinkAction;
        QDragEnterEvent enter(pos, actions, &mime, Qt::LeftButton, keys);
        QApplication::sendEvent(area, &enter);
        QDragMoveEvent move(pos, actions, &mime, Qt::LeftButton, keys);
        QApplication::sendEvent(area, &move);
        QDropEvent dropped(pos, actions, &mime, Qt::LeftButton, keys);
        QApplication::sendEvent(area, &dropped);
        return dropped.isAccepted();
    }

    static void write(const QString &path, const QByteArray &contents)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
};

QTEST_MAIN(CargoHatchTests)
#include "cargohatch_tests.moc"
