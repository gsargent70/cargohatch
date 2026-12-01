#pragma once

#include <QString>

#include <functional>

class QWidget;

// ARC-11: asks for an archive's password, until it's right or the user
// gives up, and hands it to Archives to keep.
namespace PasswordPrompt {

// True once the archive's password is known, whether asked for now or
// given before. On the GUI thread.
bool obtain(const QString &archive, QWidget *parent);

// What asks, for tests: the archive, and whether the last try was wrong;
// `ok` false to give up.
using Asker = std::function<QString(const QString &archive, bool wrong, bool *ok)>;
void setAsker(Asker asker);

} // namespace PasswordPrompt
