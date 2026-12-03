#pragma once

#include <QString>

#include <functional>

// Desktop notifications, through org.freedesktop.Notifications (the
// Omarchy shell shows them), for news that matters after the moment has
// passed, like a drive that can now be pulled out.
namespace Notify {

// Shows `summary`, with `body` under it if given. Nothing happens if no
// notification service is running.
void send(const QString &summary, const QString &body = {}, const QString &icon = {});

// For tests: where notifications go instead of the desktop.
using Sender = std::function<void(const QString &summary, const QString &body, const QString &icon)>;
void setSender(Sender sender);

} // namespace Notify
