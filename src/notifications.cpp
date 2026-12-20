#include "notifications.h"
#include "xdgactivation.h"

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
                                const QString &body, const QStringList &actions, const QVariantMap &hints, int expireTimeout)
{
    const uint id = replacesId ? replacesId : m_nextId++;
    // akcje: pary klucz, etykieta; „default” = kliknięcie dymka
    QVariantList buttons;
    QStringList keys;
    bool hasDefault = false;
    for (int i = 0; i + 1 < actions.size(); i += 2) {
        keys << actions.at(i);
        if (actions.at(i) == QLatin1String("default")) hasDefault = true;
        else if (!actions.at(i + 1).isEmpty() && buttons.size() < 3)
            buttons << QVariantMap{ { QStringLiteral("key"), actions.at(i) }, { QStringLiteral("label"), actions.at(i + 1) } };
    }
    if (keys.isEmpty()) m_actions.remove(id);
    else m_actions.insert(id, keys);
    m_appIds.insert(id, hints.value(QStringLiteral("desktop-entry")).toString());
    QString icon = appIcon;
    if (icon.startsWith(QLatin1String("file://")))
        icon = icon.mid(7);
    if (icon.isEmpty())
        icon = hints.value(QStringLiteral("image-path")).toString();
    // pilne (urgency 2) zostają dłużej
    int timeout = expireTimeout;
    if (hints.value(QStringLiteral("urgency")).toInt() == 2 && timeout > 0)
        timeout = qMax(timeout, 15000);
    emit notified(id, appName, icon, summary, body, timeout, buttons, hasDefault);
    return id;
}

void NotificationServer::CloseNotification(uint id)
{
    m_actions.remove(id);
    m_appIds.remove(id);
    emit closeRequested(id);
    emit NotificationClosed(id, 3);
}

void NotificationServer::dismiss(uint id, uint reason)
{
    m_actions.remove(id);
    m_appIds.remove(id);
    emit NotificationClosed(id, reason);
}

void NotificationServer::invoke(uint id, const QString &actionKey)
{
    if (!m_actions.value(id).contains(actionKey)) { dismiss(id, 2); return; }
    // użytkownik kliknął: program może przenieść swoje okno na wierzch (xdg-activation)
    if (XdgActivation *xa = XdgActivation::instance())
        emit ActivationToken(id, xa->issueToken(m_appIds.value(id)));
    emit ActionInvoked(id, actionKey);
    dismiss(id, 2);
}

void NotificationServer::GetServerInformation(QString &name, QString &vendor, QString &version, QString &specVersion)
{
    name = QStringLiteral("Kafel");
    vendor = QStringLiteral("Kafel");
    version = QStringLiteral(KAFEL_VERSION);
    specVersion = QStringLiteral("1.2");
}
