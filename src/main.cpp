// CargoHatch: a power-user file manager for Linux.

#include <QApplication>
#include <QCommandLineParser>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QImageReader>
#include <QSettings>
#include <QSocketNotifier>
#include <QStyleFactory>
#include <QTimer>

#include <csignal>
#include <memory>
#include <sys/socket.h>
#include <unistd.h>

#include "appimage.h"
#include "applications.h"
#include "archives.h"
#include "folderaliases.h"
#include "guidewindow.h"
#include "instance.h"
#include "listermanager.h"
#include "mainwindow.h"
#include "taboptions.h"
#include "theme.h"
#include "settingsfile.h"
#include "translator.h"
#include "updates.h"
#include "afterjobs.h"
#include "sounds.h"
#ifdef CARGOHATCH_TEST_CONTROL
#include "foldertab.h"
#include "testcontrol.h"
#include <QProcess>
#endif

int main(int argc, char *argv[]) {
    // CFG-18: the AppImage's variables are noted, then kept from every
    // program CargoHatch starts.
    AppImage::takeEnvironment();
    QApplication app(argc, argv);
    // Megabytes for one picture: Qt's own 256 is too few for the biggest
    // cameras.
    QImageReader::setAllocationLimit(1024);
    app.setApplicationName("cargohatch");
    app.setApplicationDisplayName("CargoHatch");
    app.setApplicationVersion("1.6.0");
#ifdef CARGOHATCH_TEST_CONTROL
    // Marked, so a test copy is never taken for the real one.
    app.setApplicationDisplayName("CargoHatch (test control)");
    // Without it (it warns why), the program still runs as usual.
    if (qEnvironmentVariableIsSet("CARGOHATCH_CONTROL"))
        TestControl::start(qEnvironmentVariable("CARGOHATCH_CONTROL"));
    // Files opened with this program instead of through the desktop
    // portal, which asks which application to use, in a window a test
    // desktop without the portal's own can't show.
    if (const QString opener = qEnvironmentVariable("CARGOHATCH_OPENER"); !opener.isEmpty())
        FolderTab::setDesktopOpener([opener](const QString &path) { return QProcess::startDetached(opener, {path}); });
    // A test copy never makes a sound, sleeps or shuts the computer down: it
    // only says it would have, on its error output (LOOK-05, CFG-08).
    Sounds::setPlayer([](Sounds::Event event) {
        fprintf(stderr, "sound: %s\n", event == Sounds::Event::Done ? "done" : "problem");
    });
    // Nor opens a browser (CFG-25).
    GuideWindow::setUrlOpener([](const QUrl &url) {
        fprintf(stderr, "browser: %s\n", qPrintable(url.toString()));
        return true;
    });
    AfterJobs::setPower({[](AfterJobs::Afterwards) { return true; }, [](AfterJobs::Afterwards what) {
                             fprintf(stderr, "power: %s\n", what == AfterJobs::Afterwards::Sleep ? "sleep" : "shut down");
                             return QString();
                         }});
#endif

    // Matches the window to cargohatch.desktop, so the compositor (Wayland
    // app_id) and the launcher pick up the installed icon.
    app.setDesktopFileName("cargohatch");
    // Built in as well, for when the program is run without being installed.
    QIcon icon;
    for (const int size : {16, 32, 48, 64, 128, 256, 512})
        icon.addFile(QStringLiteral(":/icons/%1.png").arg(size), QSize(size, size));
    app.setWindowIcon(QIcon::fromTheme("cargohatch", icon));

    // Fusion draws everything from the palette, so the Omarchy theme colors
    // reach every widget.
    app.setStyle(createAppStyle());

    Translator translator;
    app.installTranslator(&translator);
    // Widgets retranslate on QEvent::LanguageChange, which Qt only sends when
    // a translator is installed, so reinstall it whenever the language moves.
    QObject::connect(&translator, &Translator::changed, &app, [&] {
        QApplication::removeTranslator(&translator);
        QApplication::installTranslator(&translator);
    });

    QCommandLineParser parser;
    parser.setApplicationDescription(QApplication::translate("main", "A power-user file manager."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument("folders", QApplication::translate("main", "Folders to open, or files to show in theirs."),
                                 "[folder…]");
    const QCommandLineOption layoutOption(
        "layout", QApplication::translate("main", "Open the windows saved as layout <name>."), "name");
    parser.addOption(layoutOption);
    const QCommandLineOption separateOption(
        "separate", QApplication::translate("main", "Run on its own, even if CargoHatch is already running."));
    parser.addOption(separateOption);
    const QCommandLineOption configOption(
        "config",
        QApplication::translate("main", "Keep the settings in <file>, which can be shared with other people or "
                                        "computers, instead of ~/.config/cargohatch/cargohatch.ini."),
        "file");
    parser.addOption(configOption);
    // NAV-22: started by D-Bus for "Show in folder" (Instance::serviceFile):
    // no window until it's asked for one.
    QCommandLineOption serviceOption("service");
    serviceOption.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(serviceOption);
    parser.process(app);

    // ~/.config/cargohatch/cargohatch.ini, with /etc/xdg/cargohatch/
    // cargohatch.ini giving the starting settings for every user; or a
    // file chosen to be shared (CFG-07).
    QString configFile = parser.value(configOption);
    if (configFile.isEmpty())
        configFile = qEnvironmentVariable("CARGOHATCH_CONFIG");
    if (!configFile.isEmpty())
        configFile = QFileInfo(FolderAliases::expand(configFile, QDir::currentPath())).absoluteFilePath();
    // Saved without waiting for the disk (SettingsFile).
    std::unique_ptr<QSettings> settingsFile = SettingsFile::open(configFile);
    // However main ends, after the windows (made below, so gone first) have
    // saved what they keep, the last changes reach the disk.
    struct CloseSettings {
        std::unique_ptr<QSettings> &settings;
        ~CloseSettings() { SettingsFile::close(std::move(settings)); }
    } closeSettings{settingsFile};
    QSettings &settings = *settingsFile;
    Theme theme;
    Theme::setApp(&theme);
    theme.setAppearance(Theme::appearanceFromId(TabOptions::load(settings).appearance));
    QApplication::setPalette(theme.palette());
    QObject::connect(&theme, &Theme::changed, &app, [&] { QApplication::setPalette(theme.palette()); });

    // NAV-16: paths as the running CargoHatch would see them, then handed
    // to it if there is one.
    QStringList args;
    for (const QString &arg : parser.positionalArguments())
        args << Instance::pathOf(arg, QDir::currentPath());
    const bool separate = parser.isSet(separateOption) || parser.isSet(layoutOption);
    const bool service = parser.isSet(serviceOption);
    if (!separate && !service && Instance::forward(args, SettingsFile::path(settings)))
        return 0;
    FolderAliases::setUser(TabOptions::load(settings).aliases);
    // Files taken out of archives to be opened, from earlier days (ARC-10).
    Archives::tidyPrivateFolders();
    ListerManager listers(&settings);
    // CFG-08: quitting once the jobs are done, as File → Quit does, still
    // asking first about files opened from archives.
    AfterJobs::setQuitter([&listers] {
        const QList<MainWindow *> windows = listers.windows();
        if (!windows.isEmpty() && windows.first()->mayQuit())
            listers.quit(windows.first());
    });
    Instance instance(&listers);
    instance.setConfigFile(SettingsFile::path(settings));
    if (service) {
        // Another CargoHatch, or another file manager, answers already.
        if (separate || !instance.serve())
            return 1;
        // A window comes with the call that started it; if none does, it
        // ends rather than staying on unseen. The last window closing ends
        // it as usual.
        QTimer::singleShot(60000, &app, [&listers] {
            if (listers.windows().isEmpty())
                QApplication::quit();
        });
    } else if (!separate) {
        instance.serve();
    }
    // An AppImage moved since its launcher entry was written gets it again.
    if (!separate && !AppImage::file().isEmpty() && QFileInfo::exists(AppImage::desktopEntryFile()))
        AppImage::installDesktopEntry();
    if (!separate)
        Instance::syncService(Applications::defaultFor(QStringLiteral("inode/directory")).id ==
                                  QLatin1String("cargohatch.desktop"),
                              Instance::program(), Instance::argumentsFor(SettingsFile::path(settings)));
    if (service)
        return app.exec();
    // The remembered window comes back as it was; a folder given on the
    // command line opens in its active tab, and any more in windows of
    // their own.
    QString folder;
    if (!args.isEmpty()) {
        const QFileInfo info(args.first());
        folder = info.exists() ? info.canonicalFilePath() : args.first();
    }
    const QString layout = parser.value(layoutOption);
    if (layout.isEmpty() || !listers.openLayout(layout)) {
        if (!layout.isEmpty())
            qWarning().noquote() << QApplication::translate("main", "There is no layout called “%1”.").arg(layout);
        if (folder.isEmpty() && layout.isEmpty())
            listers.openAtStart(); // CFG-03
        else
            listers.openDefault(folder);
    }
    for (int i = 1; i < args.size(); ++i)
        listers.openDefault(args.at(i));
    // CFG-09: the AppImage asks once whether to look for new versions, once
    // its window is up, but not over a folder another program asked for.
    QTimer::singleShot(1500, &app, [&settings, &listers, mayAsk = args.isEmpty() && layout.isEmpty()] {
        const QList<MainWindow *> windows = listers.windows();
        Updates::atStart(&settings, windows.isEmpty() ? nullptr : windows.first(), mayAsk);
    });

    // LST-37: logging out ends the program with SIGTERM (SIGHUP from a
    // closing terminal, SIGINT from Ctrl+C); it saves its windows first, as
    // quitting does. The handler only writes to a pipe, which the event
    // loop reads.
    static int pipe[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, pipe) == 0) {
        auto *notifier = new QSocketNotifier(pipe[1], QSocketNotifier::Read, &app);
        QObject::connect(notifier, &QSocketNotifier::activated, &app, [&] {
            char byte;
            [[maybe_unused]] const auto n = ::read(pipe[1], &byte, 1);
            listers.endSession();
            QApplication::quit();
        });
        struct sigaction action = {};
        action.sa_handler = [](int) {
            const char byte = 1;
            [[maybe_unused]] const auto n = ::write(pipe[0], &byte, 1);
        };
        sigemptyset(&action.sa_mask);
        action.sa_flags = SA_RESTART;
        for (int signal : {SIGTERM, SIGHUP, SIGINT})
            sigaction(signal, &action, nullptr);
    }

    return app.exec();
}
