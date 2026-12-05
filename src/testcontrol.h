#pragma once

#include <QByteArray>
#include <QString>

// A control channel for testing the real program by script, without a
// person and without sending keys or clicks to the desktop. It's only in
// builds made with `bin/build --test-control` (qmake CONFIG+=testcontrol),
// never in the package, and only listens when CARGOHATCH_CONTROL names a
// socket. Commands are one line each; every reply is one line of JSON.
// docs/TEST-CONTROL.md lists the commands, and tools/testctl talks to it.
namespace TestControl {

// Listens on the UNIX socket at `path` (only this user can connect).
bool start(const QString &path);

// Runs one command and returns its reply. Commands that press keys, click
// or trigger actions only queue the input and reply at once, as the input
// may open a window that waits for an answer; `settle` (socket only) waits
// for it to happen.
QByteArray run(const QString &line);

} // namespace TestControl
