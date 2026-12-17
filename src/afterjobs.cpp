#include "afterjobs.h"

#include "notify.h"

#include <QApplication>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

namespace {

// systemd-logind, which lets the person at the computer sleep or shut it
// down, asking for a password if it must.
QString methodFor(AfterJobs::Afterwards what) {
    return what == AfterJobs::Afterwards::Sleep ? QStringLiteral("Suspend") : QStringLiteral("PowerOff");
}

AfterJobs::Power systemPower() {
    auto manager = [] {
        return new QDBusInterface("org.freedesktop.login1", "/org/freedesktop/login1",
                                  "org.freedesktop.login1.Manager", QDBusConnection::systemBus());
    };
    AfterJobs::Power power;
    power.can = [manager](AfterJobs::Afterwards what) {
        std::unique_ptr<QDBusInterface> login(manager());
        if (!login->isValid())
            return false;
        const QDBusReply<QString> reply = login->call("Can" + methodFor(what));
        return reply.isValid() && (reply.value() == "yes" || reply.value() == "challenge");
    };
    power.act = [manager](AfterJobs::Afterwards what) {
        std::unique_ptr<QDBusInterface> login(manager());
        const QDBusMessage reply = login->call(methodFor(what), true);
        return reply.type() == QDBusMessage::ErrorMessage ? reply.errorMessage() : QString();
    };
    return power;
}

AfterJobs::Power s_power;
std::function<void()> s_quit = [] { QApplication::closeAllWindows(); };
int s_seconds = 60;
int s_tickMs = 1000;
QPointer<QDialog> s_countdown;

AfterJobs::Power &power() {
    if (!s_power.can)
        s_power = systemPower();
    return s_power;
}

QString countdownText(AfterJobs::Afterwards what, int seconds) {
    const QString what_ = what == AfterJobs::Afterwards::Quit
                              ? QApplication::translate("AfterJobs", "The jobs are done, so CargoHatch will quit.")
                          : what == AfterJobs::Afterwards::Sleep
                              ? QApplication::translate("AfterJobs", "The jobs are done, so the computer will go to sleep.")
                              : QApplication::translate("AfterJobs", "The jobs are done, so the computer will shut down.");
    return what_ + '\n' + QApplication::translate("AfterJobs", "In %n seconds.", "", seconds);
}

void act(AfterJobs::Afterwards what) {
    if (what == AfterJobs::Afterwards::Quit) {
        s_quit();
        return;
    }
    const QString error = power().act(what);
    if (!error.isEmpty())
        Notify::send(what == AfterJobs::Afterwards::Sleep
                         ? QApplication::translate("AfterJobs", "Couldn't put the computer to sleep")
                         : QApplication::translate("AfterJobs", "Couldn't shut down the computer"),
                     error);
}

} // namespace

namespace AfterJobs {

bool can(Afterwards what) {
    switch (what) {
    case Afterwards::Nothing:
    case Afterwards::Quit:
        return true;
    default:
        return power().can(what);
    }
}

void finished(Afterwards what, bool troubled) {
    if (what == Afterwards::Nothing)
        return;
    if (troubled) {
        const QString summary = what == Afterwards::Quit ? QApplication::translate("AfterJobs", "CargoHatch didn't quit")
                                : what == Afterwards::Sleep
                                    ? QApplication::translate("AfterJobs", "The computer wasn't put to sleep")
                                    : QApplication::translate("AfterJobs", "The computer wasn't shut down");
        Notify::send(summary, QApplication::translate("AfterJobs", "A job had a problem, or was stopped."));
        return;
    }
    cancel();
    auto *dialog = new QDialog;
    dialog->setObjectName("afterJobs");
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(QApplication::applicationDisplayName());
    auto *layout = new QVBoxLayout(dialog);
    auto *label = new QLabel(countdownText(what, s_seconds), dialog);
    label->setObjectName("countdown");
    layout->addWidget(label);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, dialog);
    QPushButton *now = buttons->addButton(what == Afterwards::Quit    ? QApplication::translate("AfterJobs", "Quit Now")
                                          : what == Afterwards::Sleep ? QApplication::translate("AfterJobs", "Sleep Now")
                                                                      : QApplication::translate("AfterJobs", "Shut Down Now"),
                                          QDialogButtonBox::AcceptRole);
    now->setObjectName("now");
    layout->addWidget(buttons);
    // Cancel is what Enter or Escape does, so a key pressed by chance
    // doesn't shut the computer down.
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    auto *timer = new QTimer(dialog);
    auto left = std::make_shared<int>(s_seconds);
    QObject::connect(timer, &QTimer::timeout, dialog, [dialog, label, what, left] {
        if (--*left > 0) {
            label->setText(countdownText(what, *left));
            return;
        }
        dialog->accept();
    });
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    QObject::connect(dialog, &QDialog::accepted, dialog, [what] {
        // After the window has gone, as quitting closes windows.
        QTimer::singleShot(0, qApp, [what] { act(what); });
    });
    timer->start(s_tickMs);
    dialog->setProperty("afterwards", int(what));
    s_countdown = dialog;
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
}

QDialog *countdown() {
    return s_countdown;
}

void cancel() {
    if (s_countdown) {
        s_countdown->disconnect();
        s_countdown->close();
        s_countdown = nullptr;
    }
}

void setPower(Power power) {
    s_power = std::move(power);
}

void setQuitter(std::function<void()> quit) {
    s_quit = std::move(quit);
}

void setCountdown(int seconds, int tickMs) {
    s_seconds = seconds;
    s_tickMs = tickMs;
}

} // namespace AfterJobs
