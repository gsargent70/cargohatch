#pragma once

#include "jobs.h"

#include <QString>

#include <functional>

class QDialog;

// CFG-08: what happens once every job is done, as chosen in the jobs bar:
// nothing, quit CargoHatch, put the computer to sleep or shut it down. A
// window counts down first, with a button to do it at once and one to
// cancel. Nothing happens if a job had a problem or was stopped, so it can
// be seen to; a desktop notification says so.
namespace AfterJobs {

using Afterwards = Jobs::Afterwards;

// Whether this computer lets us do it: sleeping and shutting down go through
// systemd-logind.
bool can(Afterwards what);
// The jobs are all done: counts down, then does `what`. `troubled`: one had
// a problem or was stopped.
void finished(Afterwards what, bool troubled);
// The countdown window, while there is one.
QDialog *countdown();
// Ends the countdown without doing anything.
void cancel();

// How sleeping and shutting down are done; `act` returns an error message,
// or nothing if it worked. Tests and test copies of the program put in their
// own, so the computer is never really shut down.
struct Power {
    std::function<bool(Afterwards)> can;
    std::function<QString(Afterwards)> act;
};
void setPower(Power power);
// How CargoHatch quits, as File → Quit does.
void setQuitter(std::function<void()> quit);
// For tests: how long the countdown is.
void setCountdown(int seconds, int tickMs = 1000);

} // namespace AfterJobs
