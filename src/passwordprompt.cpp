#include "passwordprompt.h"

#include "archives.h"

#include <QApplication>
#include <QCoreApplication>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>

namespace PasswordPrompt {

namespace {

Asker testAsker;

QString tr(const char *text) {
    return QCoreApplication::translate("PasswordPrompt", text);
}

QString ask(const QString &archive, bool wrong, bool *ok, QWidget *parent) {
    if (testAsker)
        return testAsker(archive, wrong, ok);
    const QString name = QFileInfo(archive).fileName();
    const QString label = wrong ? tr("That password isn't right. Try again for %1:").arg(name)
                                : tr("%1 is protected by a password.").arg(name);
    return QInputDialog::getText(parent, tr("Password"), label, QLineEdit::Password, {}, ok);
}

} // namespace

bool obtain(const QString &archive, QWidget *parent) {
    if (!Archives::needsPassword(archive))
        return true;
    bool wrong = false;
    for (;;) {
        bool ok = false;
        const QString password = ask(archive, wrong, &ok, parent);
        if (!ok)
            return false;
        QString error;
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const bool right = Archives::checkPassword(archive, password, &error);
        QApplication::restoreOverrideCursor();
        if (right) {
            Archives::setPassword(archive, password);
            return true;
        }
        wrong = true;
    }
}

void setAsker(Asker asker) {
    testAsker = std::move(asker);
}

} // namespace PasswordPrompt
