#include "officepages.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QMutex>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringList>
#include <QUrl>

#include <algorithm>
#include <atomic>
#include <mutex>

#include <fcntl.h>
#include <sched.h>
#include <signal.h>
#include <unistd.h>

namespace OfficePages {

namespace {

QMutex programMutex;
QString programOverride;
bool programSet = false;

constexpr int kLongestMs = 30000;

// Two can't share the settings, so one runs at a time.
QMutex one;
std::atomic<bool> stopping{false};

bool startsWithAny(const QString &name, const QStringList &starts) {
    for (const QString &start : starts)
        if (name.startsWith(start))
            return true;
    return false;
}

bool isSheet(const QString &mime) {
    return startsWithAny(mime, {"application/vnd.oasis.opendocument.spreadsheet",
                                "application/vnd.openxmlformats-officedocument.spreadsheetml",
                                "application/vnd.ms-excel", "application/vnd.sun.xml.calc"});
}

bool isSlides(const QString &mime) {
    return startsWithAny(mime, {"application/vnd.oasis.opendocument.presentation",
                                "application/vnd.openxmlformats-officedocument.presentationml",
                                "application/vnd.ms-powerpoint", "application/vnd.sun.xml.impress"});
}

bool isDrawing(const QString &mime) {
    return startsWithAny(mime, {"application/vnd.oasis.opendocument.graphics", "application/vnd.sun.xml.draw"});
}

bool isLetter(const QString &mime) {
    return startsWithAny(mime, {"application/vnd.oasis.opendocument.text",
                                "application/vnd.openxmlformats-officedocument.wordprocessingml",
                                "application/vnd.ms-word", "application/vnd.sun.xml.writer", "application/msword",
                                "application/rtf", "text/rtf"});
}

// The folder with LibreOffice's settings for this, made if need be; empty if
// they can't be, as it isn't to run without them.
QString settingsFolder() {
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/cargohatch/office";
    const QString path = folder + "/user/registrymodifications.xcu";
    static const char *const kNames[] = {"DisableMacrosExecution", "DisableActiveContent", "BlockUntrustedRefererLinks"};
    // LibreOffice adds to them, so they're never quite as they were written.
    if (QFile old(path); old.open(QIODevice::ReadOnly)) {
        const QByteArray text = old.readAll();
        if (std::all_of(std::begin(kNames), std::end(kNames), [&text](const char *name) { return text.contains(name); }))
            return folder;
    }
    QDir().mkpath(folder + "/user");
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return {};
    QByteArray text = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                      "<oor:items xmlns:oor=\"http://openoffice.org/2001/registry\" "
                      "xmlns:xs=\"http://www.w3.org/2001/XMLSchema\" "
                      "xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\">\n";
    for (const char *name : kNames)
        text += QByteArray("<item oor:path=\"/org.openoffice.Office.Common/Security/Scripting\"><prop oor:name=\"") + name +
                "\" oor:op=\"fuse\"><value>true</value></prop></item>\n";
    file.write(text + "</oor:items>\n");
    return file.commit() ? folder : QString();
}

// Writes to a file under /proc; only calls that are safe after a fork.
void put(const char *path, const char *text, size_t length) {
    const int fd = ::open(path, O_WRONLY | O_CLOEXEC);
    if (fd < 0)
        return;
    [[maybe_unused]] const ssize_t written = ::write(fd, text, length);
    ::close(fd);
}

} // namespace

bool isDocument(const QString &mimeName) {
    return isLetter(mimeName) || isSheet(mimeName) || isSlides(mimeName) || isDrawing(mimeName);
}

QString toPdf(const QString &path, const QString &mimeName, const QString &folder,
              const std::function<bool()> &wanted, bool *slow) {
    *slow = false;
    static const bool ends = [] {
        qAddPostRoutine(stop);
        return true;
    }();
    Q_UNUSED(ends);
    const QString office = program();
    while (!one.tryLock(50))
        if (!wanted() || stopping)
            return {};
    const std::unique_lock lock(one, std::adopt_lock);
    if (office.isEmpty() || !wanted() || stopping)
        return {};

    const QString settings = settingsFolder();
    if (settings.isEmpty())
        return {};
    // By a plain name, whatever the file is called.
    const QString suffix = QMimeDatabase().suffixForFileName(path);
    const QString link = folder + "/document" + (suffix.isEmpty() ? QString() : '.' + suffix);
    if (!QFile::link(QFileInfo(path).absoluteFilePath(), link))
        return {};
    const QString filter = isSheet(mimeName)    ? QStringLiteral("calc")
                           : isSlides(mimeName) ? QStringLiteral("impress")
                           : isDrawing(mimeName) ? QStringLiteral("draw")
                                                 : QStringLiteral("writer");
    QProcess process;
    process.setProgram(office);
    process.setArguments({"-env:UserInstallation=" + QUrl::fromLocalFile(settings).toString(QUrl::FullyEncoded),
                          "--headless", "--norestore", "--convert-to",
                          "pdf:" + filter + "_pdf_Export:{\"PageRange\":{\"type\":\"string\",\"value\":\"1\"}}", "--outdir",
                          folder, link});
    process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    const auto same = [](uint id) { return QByteArray::number(id) + ' ' + QByteArray::number(id) + " 1"; };
    const QByteArray uid = same(getuid()), gid = same(getgid());
    process.setChildProcessModifier([&uid, &gid] {
        // A group of its own, as the program starts others.
        ::setpgid(0, 0);
        // A network with nothing on it, where the system lets a user make
        // one; the settings above are what's left where it doesn't.
        if (::unshare(CLONE_NEWUSER | CLONE_NEWNET) == 0) {
            put("/proc/self/setgroups", "deny", 4);
            put("/proc/self/uid_map", uid.constData(), size_t(uid.size()));
            put("/proc/self/gid_map", gid.constData(), size_t(gid.size()));
        }
    });
    process.start();
    if (!process.waitForStarted(5000))
        return {};
    const pid_t group = pid_t(process.processId());
    const QDeadlineTimer deadline(kLongestMs);
    while (!process.waitForFinished(100)) {
        if (process.state() == QProcess::NotRunning)
            break;
        *slow = deadline.hasExpired();
        if (*slow || !wanted() || stopping) {
            ::kill(-group, SIGKILL);
            process.waitForFinished(1000);
            // The program may be gone before whoever made the folder can.
            if (stopping)
                QDir(folder).removeRecursively();
            return {};
        }
    }
    const QString pdf = folder + "/document.pdf";
    return QFileInfo(pdf).size() > 0 ? pdf : QString();
}

QString program() {
    const QMutexLocker lock(&programMutex);
    return programSet ? programOverride : QStandardPaths::findExecutable("soffice");
}

void setProgram(const QString &program) {
    const QMutexLocker lock(&programMutex);
    programOverride = program;
    programSet = true;
    stopping = false;
}

void stop() {
    stopping = true;
    if (one.tryLock(2000))
        one.unlock();
}

} // namespace OfficePages
