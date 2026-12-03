#include "notify.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QStringList>
#include <QVariantMap>

namespace {

Notify::Sender s_sender;

} // namespace

void Notify::setSender(Sender sender) {
    s_sender = std::move(sender);
}

void Notify::send(const QString &summary, const QString &body, const QString &icon) {
    if (s_sender) {
        s_sender(summary, body, icon);
        return;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.Notifications"),
                                                       QStringLiteral("/org/freedesktop/Notifications"),
                                                       QStringLiteral("org.freedesktop.Notifications"),
                                                       QStringLiteral("Notify"));
    // App name, id to replace (none), icon, summary, body, actions, hints,
    // and how long it shows (-1: the server's choice).
    call << QStringLiteral("CargoHatch") << 0u << (icon.isEmpty() ? QStringLiteral("cargohatch") : icon) << summary
         << body << QStringList() << QVariantMap() << -1;
    // Not waited for: a missing service mustn't hold anything up.
    QDBusConnection::sessionBus().asyncCall(call);
}
