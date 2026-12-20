#pragma once

#include <QHash>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

// Demon powiadomień: org.freedesktop.Notifications. Wyświetlaniem zajmuje się QML (dymki w rogu).
class NotificationServer : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")
    Q_PROPERTY(bool active READ active CONSTANT)
public:
    explicit NotificationServer(QObject *parent = nullptr);
    bool active() const { return m_active; }

    // QML: użytkownik zamknął dymek (reason 2) / dymek wygasł (reason 1)
    Q_INVOKABLE void dismiss(uint id, uint reason = 2);
    // QML: kliknięty dymek ("default") albo przycisk akcji – program dostaje token aktywacji i akcję, dymek znika
    Q_INVOKABLE void invoke(uint id, const QString &actionKey);

public slots:   // interfejs D-Bus
    QStringList GetCapabilities() { return { QStringLiteral("body"), QStringLiteral("body-markup"), QStringLiteral("actions") }; }
    uint Notify(const QString &appName, uint replacesId, const QString &appIcon, const QString &summary,
                const QString &body, const QStringList &actions, const QVariantMap &hints, int expireTimeout);
    void CloseNotification(uint id);
    void GetServerInformation(QString &name, QString &vendor, QString &version, QString &specVersion);

signals:
    // D-Bus
    void NotificationClosed(uint id, uint reason);
    void ActionInvoked(uint id, const QString &actionKey);
    void ActivationToken(uint id, const QString &activationToken);      // przed ActionInvoked (specyfikacja 1.2)
    // QML; actions: [{ key, label }] bez akcji domyślnej, hasDefault – kliknięcie dymka coś robi
    void notified(uint id, const QString &app, const QString &icon, const QString &summary, const QString &body, int timeout,
                  const QVariantList &actions, bool hasDefault);
    void closeRequested(uint id);

private:
    uint m_nextId = 1;
    QHash<uint, QStringList> m_actions;       // id -> klucze akcji (tylko takie wolno wywołać)
    QHash<uint, QString> m_appIds;            // id -> desktop-entry (token aktywacji dla tego programu)
    bool m_active = false;
};
