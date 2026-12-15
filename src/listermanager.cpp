#include "listermanager.h"
#include "settingsfile.h"

#include <QDir>
#include <QMessageBox>
#include <QPushButton>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>

#include "devices.h"
#include "filemodel.h"
#include "mainwindow.h"
#include "mountwatcher.h"
#include "savedsets.h"

using Role = FileDisplay::Role;

ListerManager::ListerManager(QSettings *settings, QObject *parent) : QObject(parent), m_settings(settings) {
    if (m_settings) {
        m_tabOptions = TabOptions::load(*m_settings);
        m_rememberOnClose = m_settings->value("listers/rememberOnClose", true).toBool();
        m_pairWindows = m_settings->value("listers/pairWindows", true).toBool();
        // LST-36: the windows closed before the last restart.
        m_closed = SavedSets::loadWindows(*m_settings, QStringLiteral("closedWindows"));
        while (m_closed.size() > kMaxClosedWindows)
            m_closed.removeLast();
        watchSettingsFile();
        m_sessionTimer = new QTimer(this);
        m_sessionTimer->setInterval(kSessionSaveMs);
        connect(m_sessionTimer, &QTimer::timeout, this, &ListerManager::saveSession);
        m_sessionTimer->start();
    }
    // IDEA-37: unfinished copies are looked for when a drive comes back,
    // and when the program starts, as it may have come back meanwhile.
    auto *left = LeftBehind::instance();
    connect(left, &LeftBehind::found, this, &ListerManager::leftoversFound);
    connect(MountWatcher::instance(), &MountWatcher::added, left, &LeftBehind::check);
    // Phones and shares come and go inside gvfs's one mount.
    connect(Devices::Watcher::instance(), &Devices::Watcher::changed, left, &LeftBehind::check);
    QTimer::singleShot(0, left, &LeftBehind::check);
}

namespace {
ListerManager::LeftoverAsker s_leftoverAsker;
}

void ListerManager::setLeftoverAsker(LeftoverAsker asker) {
    s_leftoverAsker = std::move(asker);
}

bool ListerManager::askAboutLeftovers(const QList<LeftBehind::Leftover> &leftovers, QWidget *parent) {
    if (s_leftoverAsker)
        return s_leftoverAsker(leftovers, parent);
    const int n = int(leftovers.size());
    QMessageBox box(QMessageBox::Question, tr("Unfinished Copies"),
                    tr("A drive went away while %n files were being written to it, and the unfinished copies are "
                       "still there. They're of no use, and take up room.",
                       "", n),
                    QMessageBox::NoButton, parent);
    QStringList lines;
    for (const LeftBehind::Leftover &leftover : leftovers)
        lines << tr("%1 (%2), in %3")
                     .arg(QFileInfo(leftover.path).fileName(), FileModel::sizeText(leftover.size),
                          QDir::toNativeSeparators(QFileInfo(leftover.path).absolutePath()));
    box.setInformativeText(lines.mid(0, 8).join('\n') + (n > 8 ? QStringLiteral("\n…") : QString()));
    if (n > 8)
        box.setDetailedText(lines.join('\n'));
    QPushButton *remove = box.addButton(tr("Remove"), QMessageBox::AcceptRole);
    box.addButton(tr("Keep"), QMessageBox::RejectRole);
    box.setDefaultButton(remove);
    box.exec();
    return box.clickedButton() == remove;
}

void ListerManager::leftoversFound(const QList<LeftBehind::Leftover> &leftovers) {
    QWidget *parent = m_lastActive ? m_lastActive.data() : nullptr;
    if (!parent && !windows().isEmpty())
        parent = windows().first();
    if (!askAboutLeftovers(leftovers, parent)) {
        LeftBehind::instance()->keep(leftovers);
        return;
    }
    const QStringList problems = LeftBehind::instance()->remove(leftovers);
    if (!problems.isEmpty()) {
        QMessageBox box(QMessageBox::Warning, tr("Unfinished Copies"), problems.first(), QMessageBox::Ok, parent);
        if (problems.size() > 1)
            box.setDetailedText(problems.join('\n'));
        box.exec();
    }
}

namespace {

// The options as the settings file would hold them, to tell whether a
// change to the file changed them.
QByteArray fingerprint(const TabOptions &options) {
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("o.conf"));
    {
        QSettings settings(path, QSettings::IniFormat);
        options.save(settings);
    }
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

void ListerManager::watchSettingsFile() {
    const QString path = SettingsFile::path(*m_settings);
    if (path.isEmpty())
        return;
    m_watcher = new QFileSystemWatcher(this);
    m_reload = new QTimer(this);
    m_reload->setSingleShot(true);
    m_reload->setInterval(300);
    connect(m_reload, &QTimer::timeout, this, &ListerManager::reloadSettings);
    // The file is replaced rather than written over, which the watcher on
    // the file loses track of; the folder's watcher sees it come back.
    auto rewatch = [this, path] {
        if (!m_watcher->files().contains(path) && QFileInfo::exists(path))
            m_watcher->addPath(path);
        m_reload->start();
    };
    connect(m_watcher, &QFileSystemWatcher::fileChanged, this, rewatch);
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, rewatch);
    const QString folder = QFileInfo(path).absolutePath();
    QDir().mkpath(folder);
    m_watcher->addPath(folder);
    if (QFileInfo::exists(path))
        m_watcher->addPath(path);
}

void ListerManager::reloadSettings() {
    if (!m_settings)
        return;
    // What another program wrote to the real file, into the copy (CFG-07).
    SettingsFile::takeIn(*m_settings);
    m_settings->sync();
    const TabOptions options = TabOptions::load(*m_settings);
    // Most changes to the file are this program's own.
    if (fingerprint(options) == fingerprint(m_tabOptions))
        return;
    m_tabOptions = options;
    m_rememberOnClose = m_settings->value("listers/rememberOnClose", m_rememberOnClose).toBool();
    m_pairWindows = m_settings->value("listers/pairWindows", m_pairWindows).toBool();
    for (MainWindow *window : windows())
        window->applyTabOptions(options);
    updateRoles();
}

ListerManager::~ListerManager() {
    // Windows left open (as in tests) go with the manager, without being
    // remembered.
    m_quitting = true;
    for (const QPointer<MainWindow> &window : m_windows) {
        if (window)
            disconnect(window, nullptr, this, nullptr);
        delete window.data();
    }
}

QList<MainWindow *> ListerManager::windows() const {
    QList<MainWindow *> list;
    for (const QPointer<MainWindow> &window : m_windows)
        if (window && !window->isClosing())
            list << window.data();
    return list;
}

MainWindow *ListerManager::openWindow(const ListerState &state) {
    auto *window = new MainWindow(state, m_settings, this);
    window->setAttribute(Qt::WA_DeleteOnClose);
    m_windows << window;
    connect(window, &QObject::destroyed, this, [this] {
        if (m_quitting)
            return;
        m_windows.removeIf([](const QPointer<MainWindow> &w) { return !w; });
        m_locks.removeIf([this](auto it) { return !windows().contains(it.key()); });
        updateRoles();
    });
    window->show();
    // The new window is where the user is about to work.
    windowActivated(window);
    return window;
}

MainWindow *ListerManager::openDefault(const QString &folder) {
    return openWindow(ListerState::startingIn(defaultState(), folder));
}

MainWindow *ListerManager::duplicateWindow(MainWindow *window) {
    return openWindow(window->state());
}

QList<MainWindow *> ListerManager::openAtStart() {
    QList<MainWindow *> opened;
    if (m_settings && m_tabOptions.startupOpens == QLatin1String("all")) {
        for (const ListerState &state : SavedSets::loadWindows(*m_settings, QStringLiteral("session")))
            opened << openWindow(state);
    } else if (m_tabOptions.startupOpens == QLatin1String("layout") && openLayout(m_tabOptions.startupLayout)) {
        opened = windows();
    }
    if (opened.isEmpty())
        opened << openDefault();
    return opened;
}

void ListerManager::saveSessionOf(const QList<ListerState> &states) {
    if (m_settings && !states.isEmpty())
        SavedSets::saveWindows(*m_settings, QStringLiteral("session"), states);
}

void ListerManager::saveSession() {
    QList<ListerState> states;
    for (MainWindow *window : windows())
        states << window->state();
    saveSessionOf(states);
}

void ListerManager::endSession() {
    if (m_quitting)
        return;
    MainWindow *active = m_lastActive && windows().contains(m_lastActive) ? m_lastActive.data()
                         : windows().isEmpty()                             ? nullptr
                                                                           : windows().constLast();
    quit(active);
}

void ListerManager::clearClosedWindows() {
    m_closed.clear();
    saveClosed();
    emit windowsChanged();
}

void ListerManager::saveClosed() {
    if (m_settings)
        SavedSets::saveWindows(*m_settings, QStringLiteral("closedWindows"), m_closed);
}

MainWindow *ListerManager::reopenClosedWindow(int i) {
    if (i < 0 || i >= m_closed.size())
        return nullptr;
    const ListerState state = m_closed.takeAt(i);
    saveClosed();
    emit windowsChanged();
    return openWindow(state);
}

void ListerManager::saveLayout(const QString &name) {
    if (!m_settings)
        return;
    QList<ListerState> states;
    for (MainWindow *window : windows())
        states << window->state();
    for (ListerState &state : states)
        state.layoutName = name;
    SavedSets::saveLayout(*m_settings, name, states);
    // The windows are that layout now.
    for (MainWindow *window : windows())
        window->setLayoutName(name);
}

bool ListerManager::openLayout(const QString &name) {
    if (!m_settings)
        return false;
    const QList<ListerState> states = SavedSets::loadLayout(*m_settings, name);
    if (states.isEmpty())
        return false;
    const QList<MainWindow *> old = windows();
    for (ListerState state : states) {
        state.layoutName = name;
        openWindow(state);
    }
    for (MainWindow *window : old)
        window->close();
    return true;
}

ListerState ListerManager::defaultState() const {
    if (m_settings && m_settings->childGroups().contains(QStringLiteral("lister")))
        return ListerState::load(*m_settings, "lister");
    // Until a default window is saved, a new one shows the folder tree, so
    // someone starting out sees their folders and drives straight away.
    ListerState state;
    state.treeShown = true;
    return state;
}

void ListerManager::saveAsDefault(MainWindow *window) {
    if (!m_settings)
        return;
    m_settings->remove("lister");
    window->state().save(*m_settings, "lister");
    m_settings->sync();
}

void ListerManager::setRemembersOnClose(bool remember) {
    m_rememberOnClose = remember;
    if (m_settings)
        m_settings->setValue("listers/rememberOnClose", remember);
    emit windowsChanged();
}

void ListerManager::setPairsWindows(bool pair) {
    m_pairWindows = pair;
    if (m_settings)
        m_settings->setValue("listers/pairWindows", pair);
    updateRoles();
}

void ListerManager::setTabOptions(const TabOptions &options) {
    m_tabOptions = options;
    if (m_settings) {
        options.save(*m_settings);
        m_settings->sync();
    }
    for (MainWindow *window : windows())
        window->applyTabOptions(options);
}

MainWindow *ListerManager::sourceWindow() const { return m_source; }

MainWindow *ListerManager::destinationWindow() const { return m_destination; }

Role ListerManager::windowLock(MainWindow *window) const {
    return m_locks.value(window, Role::None);
}

QList<MainWindow *> ListerManager::singleWindows() const {
    QList<MainWindow *> list;
    for (MainWindow *window : windows())
        if (!window->isDual())
            list << window;
    return list;
}

void ListerManager::windowActivated(MainWindow *window) {
    if (window)
        m_lastActive = window;
    if (!window || window->isDual() || !windows().contains(window)) {
        updateRoles();
        return;
    }
    const Role lock = windowLock(window);
    if (lock == Role::Source) {
        m_source = window;
    } else if (lock == Role::None && window != m_source) {
        // An unlocked window becomes the source and the old source its
        // destination, unless something else is locked into those roles.
        if (m_source && windowLock(m_source) == Role::Source) {
            if (!m_destination || windowLock(m_destination) != Role::Destination)
                m_destination = window;
        } else {
            if (!m_destination || windowLock(m_destination) != Role::Destination)
                m_destination = m_source;
            m_source = window;
        }
    }
    updateRoles();
}

void ListerManager::lockWindow(MainWindow *window, Role role) {
    if (role == Role::None) {
        m_locks.remove(window);
    } else {
        // Only one window can be locked into each role.
        m_locks.removeIf([role](auto it) { return it.value() == role; });
        m_locks.insert(window, role);
        if (role == Role::Source) {
            if (m_destination == window)
                m_destination = m_source;
            m_source = window;
        } else {
            if (m_source == window)
                m_source = m_destination;
            m_destination = window;
        }
    }
    updateRoles();
}

void ListerManager::windowDualChanged(MainWindow *window) {
    // A dual display is its own source and destination, so it leaves the
    // pairing; going single it joins in again.
    if (window->isDual()) {
        m_locks.remove(window);
        updateRoles();
    } else {
        // It is the window in use, so it comes back as the source.
        windowActivated(window);
    }
}

void ListerManager::updateRoles() {
    const QList<MainWindow *> singles = singleWindows();
    if (!singles.contains(m_source))
        m_source = nullptr;
    if (!singles.contains(m_destination) || m_destination == m_source)
        m_destination = nullptr;
    if (!m_source && !singles.isEmpty())
        m_source = m_destination ? m_destination.data() : singles.first();
    if (m_destination == m_source)
        m_destination = nullptr;
    if (!m_destination)
        for (MainWindow *window : singles)
            if (window != m_source) {
                m_destination = window;
                break;
            }

    const bool paired = m_pairWindows && singles.size() >= 2;
    for (MainWindow *window : windows()) {
        Role role = Role::None;
        if (paired && window == m_source)
            role = Role::Source;
        else if (paired && window == m_destination)
            role = Role::Destination;
        window->setWindowRole(role, paired && m_locks.contains(window));
    }
    emit windowsChanged();
}

void ListerManager::windowClosing(MainWindow *window) {
    if (m_quitting)
        return;
    const ListerState state = window->state();
    if (m_rememberOnClose)
        saveAsDefault(window);
    // The window is already off the list; if it was the last one, the app
    // quits and the default is what comes back.
    if (!windows().isEmpty()) {
        m_closed.prepend(state);
        while (m_closed.size() > kMaxClosedWindows)
            m_closed.removeLast();
        saveClosed();
    } else {
        // The last window: what's open when the program ends.
        saveSessionOf({state});
    }
    m_locks.remove(window);
    updateRoles();
}

void ListerManager::quit(MainWindow *from) {
    for (MainWindow *window : windows())
        window->rememberFormats();
    if (m_rememberOnClose && from)
        saveAsDefault(from);
    saveSession();
    m_quitting = true;
    for (MainWindow *window : windows())
        window->close();
    m_quitting = false;
}
