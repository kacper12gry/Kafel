#include "notifications.h"

#include <QDBusConnection>
#include <QFile>

NotificationServer::NotificationServer(QObject *parent) : QObject(parent)
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    if (!bus.registerService(QStringLiteral("org.freedesktop.Notifications"))) {
        qInfo("kafel: demon powiadomień już działa w sesji – własny wyłączony");
        return;
    }
    m_active = bus.registerObject(QStringLiteral("/org/freedesktop/Notifications"), this,
                                  QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals);
}

uint NotificationServer::Notify(const QString &appName, uint replacesId, const QString &appIcon, const QString &summary,
                                const QString &body, const QStringList &, const QVariantMap &hints, int expireTimeout)
{
    const uint id = replacesId ? replacesId : m_nextId++;
    QString icon = appIcon;
    if (icon.startsWith(QLatin1String("file://")))
        icon = icon.mid(7);
    if (icon.isEmpty())
        icon = hints.value(QStringLiteral("image-path")).toString();
    // pilne (urgency 2) zostają dłużej
    int timeout = expireTimeout;
    if (hints.value(QStringLiteral("urgency")).toInt() == 2 && timeout > 0)
        timeout = qMax(timeout, 15000);
    emit notified(id, appName, icon, summary, body, timeout);
    return id;
}

void NotificationServer::CloseNotification(uint id)
{
    emit closeRequested(id);
    emit NotificationClosed(id, 3);
}

void NotificationServer::dismiss(uint id, uint reason)
{
    emit NotificationClosed(id, reason);
}

void NotificationServer::GetServerInformation(QString &name, QString &vendor, QString &version, QString &specVersion)
{
    name = QStringLiteral("Kafel");
    vendor = QStringLiteral("Kafel");
    version = QStringLiteral(KAFEL_VERSION);
    specVersion = QStringLiteral("1.2");
}
