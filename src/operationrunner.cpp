#include "operationrunner.h"
#include "passwordprompt.h"

#include <QApplication>
#include <QClipboard>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QMessageBox>
#include <QPushButton>
#include <QTimer>
#include <QtConcurrent>

#include <sys/stat.h>

#include "archives.h"
#include "filemodel.h"
#include "jobs.h"
#include "operationlog.h"
#include "progresswindow.h"
#include "replacedialog.h"

namespace {

// How long an operation runs before its progress window appears, so quick
// ones don't flash a window.
constexpr int kProgressDelayMs = 400;

} // namespace

OperationRunner *OperationRunner::start(FileOperation *operation, QWidget *window) {
    return new OperationRunner(operation, window);
}

FileOperation::DeleteAnswer OperationRunner::askDelete(const FileOperation::DeleteQuestion &q, QWidget *parent) {
    const QString name = QFileInfo(q.path).fileName();
    QString text;
    switch (q.reason) {
    case FileOperation::DeleteQuestion::Reason::File:
        text = tr("Delete the file %1 permanently?").arg(name);
        break;
    case FileOperation::DeleteQuestion::Reason::Folder:
        text = tr("Delete the folder %1 and everything in it permanently?").arg(name);
        break;
    case FileOperation::DeleteQuestion::Reason::ReadOnly:
        text = tr("%1 is read-only. Delete it anyway?").arg(name);
        break;
    }
    QMessageBox box(QMessageBox::Question, tr("Delete Permanently"), text, QMessageBox::NoButton, parent);
    box.setInformativeText(QFileInfo(q.path).path());
    QPushButton *yes = box.addButton(tr("Delete"), QMessageBox::DestructiveRole);
    QPushButton *all = box.addButton(tr("Delete All"), QMessageBox::DestructiveRole);
    all->setToolTip(tr("Don't ask again about the rest"));
    QPushButton *skip = box.addButton(tr("Skip"), QMessageBox::RejectRole);
    QPushButton *cancel = box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(skip);
    box.setEscapeButton(cancel);
    box.exec();
    if (box.clickedButton() == yes)
        return FileOperation::DeleteAnswer::Delete;
    if (box.clickedButton() == all)
        return FileOperation::DeleteAnswer::DeleteAll;
    if (box.clickedButton() == skip)
        return FileOperation::DeleteAnswer::Skip;
    return FileOperation::DeleteAnswer::Cancel;
}

QString OperationRunner::title(const FileOperation *op) {
    const int n = int(op->sources().size());
    switch (op->kind()) {
    case FileOperation::Kind::Copy:
        return n > 1 ? tr("Copy of %n Items", "", n) : tr("Copy");
    case FileOperation::Kind::Move:
        return n > 1 ? tr("Move of %n Items", "", n) : tr("Move");
    case FileOperation::Kind::Trash:
        return n > 1 ? tr("Move of %n Items to the Trash", "", n) : tr("Move to the Trash");
    case FileOperation::Kind::Delete:
        return n > 1 ? tr("Deletion of %n Items", "", n) : tr("Delete");
    case FileOperation::Kind::Link:
        return n > 1 ? tr("%n Links", "", n) : tr("Link");
    case FileOperation::Kind::Extract:
        return tr("Extract");
    case FileOperation::Kind::Convert:
        return tr("Conversion of %n Pictures", "", n);
    case FileOperation::Kind::Split:
        return tr("Split");
    case FileOperation::Kind::Join:
        return tr("Join");
    case FileOperation::Kind::Archive:
        return tr("Create Archive");
    case FileOperation::Kind::RenameInArchive:
    case FileOperation::Kind::NewFolderInArchive:
    case FileOperation::Kind::DuplicateInArchive:
        return tr("Change to an Archive");
    }
    return {};
}

QString OperationRunner::description(const FileOperation *op) {
    const QStringList sources = op->sources();
    const int n = int(sources.size());
    const QString one = n == 1 ? OperationLog::nameOf(sources.first()) : QString();
    // Synchronising copies into several folders; then there's no one place.
    QString to = op->destination();
    if (!op->targets().isEmpty()) {
        to = op->targets().first();
        for (const QString &target : op->targets())
            if (target != to)
                to.clear();
    }
    const QString where = to.isEmpty() ? QString() : OperationLog::nameOf(to);
    switch (op->kind()) {
    case FileOperation::Kind::Copy:
        if (where.isEmpty() || n == 0)
            return {};
        return n == 1 ? tr("Copy %1 to %2").arg(one, where) : tr("Copy %n items to %1", "", n).arg(where);
    case FileOperation::Kind::Move:
        if (where.isEmpty() || n == 0)
            return {};
        return n == 1 ? tr("Move %1 to %2").arg(one, where) : tr("Move %n items to %1", "", n).arg(where);
    case FileOperation::Kind::Trash:
        return n == 1 ? tr("Move %1 to the trash").arg(one) : tr("Move %n items to the trash", "", n);
    case FileOperation::Kind::Delete:
        return n == 1 ? tr("Delete %1").arg(one) : tr("Delete %n items", "", n);
    case FileOperation::Kind::Link:
        if (where.isEmpty() || n == 0)
            return {};
        return n == 1 ? tr("Link to %1 in %2").arg(one, where) : tr("%n links in %1", "", n).arg(where);
    case FileOperation::Kind::Extract:
        if (where.isEmpty() || n == 0)
            return {};
        return n == 1 ? tr("Extract %1 to %2").arg(one, where) : tr("Extract %n items to %1", "", n).arg(where);
    case FileOperation::Kind::Convert:
        return n == 1 ? tr("Convert %1").arg(one) : tr("Convert %n pictures", "", n);
    case FileOperation::Kind::Split:
        return tr("Split %1").arg(one);
    case FileOperation::Kind::Join:
        return tr("Join %n files", "", n);
    case FileOperation::Kind::Archive:
    case FileOperation::Kind::RenameInArchive:
    case FileOperation::Kind::NewFolderInArchive:
    case FileOperation::Kind::DuplicateInArchive:
        return {};
    }
    return {};
}

FileOperation::ErrorAnswer OperationRunner::askError(const QString &message, QWidget *parent) {
    QMessageBox box(QMessageBox::Warning, tr("Something Went Wrong"), message, QMessageBox::NoButton, parent);
    box.setInformativeText(tr("Fix it (free some room, or plug the drive back in) and try again, or leave it."));
    QPushButton *retry = box.addButton(tr("Try Again"), QMessageBox::AcceptRole);
    QPushButton *skip = box.addButton(tr("Skip"), QMessageBox::RejectRole);
    QPushButton *all = box.addButton(tr("Skip All"), QMessageBox::RejectRole);
    all->setToolTip(tr("Leave this and any more that go wrong without asking"));
    QPushButton *stop = box.addButton(tr("Stop"), QMessageBox::DestructiveRole);
    box.setDefaultButton(retry);
    box.setEscapeButton(skip);
    box.exec();
    if (box.clickedButton() == retry)
        return FileOperation::ErrorAnswer::Retry;
    if (box.clickedButton() == all)
        return FileOperation::ErrorAnswer::SkipAll;
    if (box.clickedButton() == stop)
        return FileOperation::ErrorAnswer::Stop;
    return FileOperation::ErrorAnswer::Skip;
}

bool OperationRunner::askRoom(const FileOperation::RoomQuestion &question, bool move, QWidget *parent) {
    QMessageBox box(QMessageBox::Warning, tr("Not Enough Room"),
                    tr("This needs %1 on %2, and only %3 is free there.")
                        .arg(FileModel::sizeText(question.needed), question.drive, FileModel::sizeText(question.free)),
                    QMessageBox::Cancel, parent);
    box.setInformativeText(move ? tr("Free some room first, or move fewer items. Moved anyway, what doesn't fit "
                                     "stays where it is.")
                                : tr("Free some room first, or copy fewer items. Copied anyway, the copy stops "
                                     "with an error when the drive is full."));
    QPushButton *anyway = box.addButton(move ? tr("Move Anyway") : tr("Copy Anyway"), QMessageBox::AcceptRole);
    anyway->setObjectName("anyway");
    box.setDefaultButton(qobject_cast<QPushButton *>(box.button(QMessageBox::Cancel)));
    box.exec();
    return box.clickedButton() == anyway;
}

OperationRunner::OperationRunner(FileOperation *operation, QWidget *window)
    : QObject(nullptr), m_operation(operation), m_parent(window) {
    operation->setParent(nullptr);
    // The worker waits in these while the GUI thread asks.
    operation->setResolver([this](const FileOperation::Conflict &c) {
        FileOperation::Resolution r;
        r.cancel = true;
        if (!m_operation->isCancelled())
            QMetaObject::invokeMethod(
                this, [this, &r, &c] { r = ReplaceDialog::ask(c, m_window ? m_window.data() : m_parent.data()); },
                Qt::BlockingQueuedConnection);
        return r;
    });
    operation->setDeleteResolver([this](const FileOperation::DeleteQuestion &q) {
        FileOperation::DeleteAnswer a = FileOperation::DeleteAnswer::Cancel;
        if (!m_operation->isCancelled())
            QMetaObject::invokeMethod(
                this, [this, &a, &q] { a = askDelete(q, m_window ? m_window.data() : m_parent.data()); },
                Qt::BlockingQueuedConnection);
        return a;
    });
    operation->setErrorResolver([this](const QString &message) {
        FileOperation::ErrorAnswer a = FileOperation::ErrorAnswer::Stop;
        if (!m_operation->isCancelled())
            QMetaObject::invokeMethod(
                this, [this, &a, &message] { a = askError(message, m_window ? m_window.data() : m_parent.data()); },
                Qt::BlockingQueuedConnection);
        return a;
    });
    operation->setRoomResolver([this](const FileOperation::RoomQuestion &q) {
        bool anyway = false;
        if (!m_operation->isCancelled())
            QMetaObject::invokeMethod(
                this,
                [this, &anyway, &q] {
                    anyway = askRoom(q, m_operation->kind() == FileOperation::Kind::Move,
                                     m_window ? m_window.data() : m_parent.data());
                },
                Qt::BlockingQueuedConnection);
        return anyway;
    });
    operation->setPasswordResolver([this](const QString &archive) {
        bool known = false;
        if (!m_operation->isCancelled())
            QMetaObject::invokeMethod(
                this,
                [this, &known, &archive] {
                    known = PasswordPrompt::obtain(archive, m_window ? m_window.data() : m_parent.data());
                },
                Qt::BlockingQueuedConnection);
        return known;
    });
    connect(operation, &FileOperation::counting, this, [this](int items, qint64 bytes) {
        m_counting = true;
        m_countedItems = items;
        m_countedBytes = bytes;
        if (m_window)
            m_window->setCounting(items, bytes);
    });
    connect(operation, &FileOperation::progress, this,
            [this](qint64 done, qint64 total, qint64 fileDone, qint64 fileSize, const QString &name) {
                m_counting = false;
                m_done = done;
                m_total = total;
                m_fileDone = fileDone;
                m_fileSize = fileSize;
                if (m_window)
                    m_window->setProgress(done, total, fileDone, fileSize, name);
            });
    connect(operation, &FileOperation::fileStarted, this, [this](int number, int count, const QString &path) {
        m_number = number;
        m_count = count;
        m_path = path;
        if (m_window)
            m_window->setFile(number, count, path);
    });
    // Quitting stops the work at the next file rather than waiting for it.
    connect(qApp, &QCoreApplication::aboutToQuit, operation, [operation] {
        operation->setPaused(false);
        operation->cancel();
    });

    // COPY-07: the drives it writes to, each as the nearest folder that's there.
    for (QString place : turnPlaces(operation)) {
        if (place.isEmpty())
            continue;
        QString archive;
        if (Archives::split(place, &archive))
            place = archive;
        struct stat st;
        while (!place.isEmpty() && ::stat(QFile::encodeName(place).constData(), &st) != 0)
            place = place == QLatin1String("/") ? QString() : QFileInfo(place).path();
        if (!place.isEmpty() && !m_drives.contains(quint64(st.st_dev)))
            m_drives << quint64(st.st_dev);
    }
    Jobs::instance()->add(this);
    if (Jobs::instance()->mustWait(this)) {
        m_waiting = true;
        emit Jobs::instance()->changed();
    } else {
        begin();
    }
}

QStringList OperationRunner::turnPlaces(const FileOperation *operation) {
    QStringList places;
    for (const QString &place : QStringList{operation->destination()} + operation->targets())
        if (!place.isEmpty())
            places << place;
    return places.isEmpty() ? operation->sources() : places;
}

bool OperationRunner::takesTurns() const {
    switch (m_operation->kind()) {
    case FileOperation::Kind::Copy:
    case FileOperation::Kind::Move:
    case FileOperation::Kind::Split:
    case FileOperation::Kind::Join:
    case FileOperation::Kind::Extract:
    case FileOperation::Kind::Archive:
        return true;
    default:
        return false;
    }
}

bool OperationRunner::sharesDriveWith(const OperationRunner *other) const {
    for (quint64 drive : m_drives)
        if (other->m_drives.contains(drive))
            return true;
    return false;
}

void OperationRunner::stop() {
    m_operation->setPaused(false);
    m_operation->cancel();
    if (m_waiting) {
        m_waiting = false;
        m_begun = true;
        QTimer::singleShot(0, this, &OperationRunner::done);
    }
}

void OperationRunner::startNow() {
    if (m_waiting)
        begin();
}

void OperationRunner::begin() {
    if (m_begun)
        return;
    m_begun = true;
    m_clock.start();
    const bool waited = m_waiting;
    m_waiting = false;
    FileOperation *operation = m_operation;
    auto *watcher = new QFutureWatcher<void>(this);
    connect(watcher, &QFutureWatcher<void>::finished, this, &OperationRunner::done);
    watcher->setFuture(QtConcurrent::run([operation] { operation->run(); }));
    if (Jobs::instance()->progressWindows())
        QTimer::singleShot(kProgressDelayMs, this, &OperationRunner::showProgress);
    if (waited)
        emit started();
    emit Jobs::instance()->changed();
}

void OperationRunner::showProgress() {
    if (m_window || m_finished)
        return;
    auto *window = new ProgressWindow(m_operation, m_parent);
    window->setAttribute(Qt::WA_DeleteOnClose);
    if (m_count > 0)
        window->setFile(m_number, m_count, m_path);
    window->setProgress(m_done, m_total, m_fileDone, m_fileSize, {});
    if (m_counting)
        window->setCounting(m_countedItems, m_countedBytes);
    m_window = window;
    window->show();
}

void OperationRunner::done() {
    m_finished = true;
    Jobs::instance()->remove(this);
    if (m_window) {
        // Closing it would count as Abort; the work is over, so just go.
        m_window->disconnect();
        m_window->hide();
        m_window->deleteLater();
    }
    const QStringList errors = m_operation->errors();
    const QStringList skipped = m_operation->skipped();
    if ((!errors.isEmpty() || !skipped.isEmpty()) && !m_quiet) {
        const QStringList all = errors + skipped;
        QString summary;
        if (!errors.isEmpty())
            summary = tr("%n items had a problem.", "", int(errors.size()));
        if (!skipped.isEmpty())
            summary += (summary.isEmpty() ? QString() : QStringLiteral(" ")) +
                       tr("%n items were left alone.", "", int(skipped.size()));
        QMessageBox box(errors.isEmpty() ? QMessageBox::Information : QMessageBox::Warning, tr("CargoHatch"), summary,
                        QMessageBox::Ok, m_parent);
        box.setInformativeText(all.first());
        if (all.size() > 1)
            box.setDetailedText(all.join('\n'));
        // To keep, or to send to whoever can sort it out.
        QPushButton *copy = box.addButton(tr("Copy the List"), QMessageBox::ActionRole);
        box.exec();
        if (box.clickedButton() == copy)
            QGuiApplication::clipboard()->setText(all.join('\n'));
    }
    // Folder sizes shown in lists that hold what changed are out of date
    // (FCMD-10): the items themselves, and where they went.
    QStringList touched = m_operation->sources();
    const QString destination = m_operation->destination();
    if (!destination.isEmpty())
        for (const QString &source : m_operation->sources())
            touched << destination + '/' + QFileInfo(source).fileName();
    FileModel::noteChanged(touched);
    // FCMD-16: kept in the log, and Undo can turn it round (FCMD-15).
    OperationLog::instance()->record(title(m_operation), m_operation->steps(), errors, m_operation->isCancelled(),
                                     description(m_operation));
    emit finished(m_operation);
    m_operation->deleteLater();
    deleteLater();
}
