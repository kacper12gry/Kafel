#pragma once

#include <QHash>
#include <QImage>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

// Demon powiadomień: org.freedesktop.Notifications. Wyświetlaniem zajmuje się QML (dymki w rogu i lista na pasku);
// tu są reguły programów, obrazki i odpowiedzi. Powiadomienie, którego dymek zniknął sam, żyje dalej na liście.
class NotificationServer : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")
    Q_PROPERTY(bool active READ active CONSTANT)
public:
    explicit NotificationServer(QObject *parent = nullptr);
    bool active() const { return m_active; }
    // SystemConfig.notifications: { dnd, sounds, volume, apps: { program: { name, icon, show, sound, priority } } }
    void setConfig(const QVariantMap &config) { m_config = config; }

    Q_INVOKABLE void dismiss(uint id, uint reason = 2);
    Q_INVOKABLE void expired(uint id);                                  // dymek zniknął po czasie
    // kliknięty dymek ("default") albo przycisk akcji – program dostaje token aktywacji i akcję
    Q_INVOKABLE void invoke(uint id, const QString &actionKey);
    Q_INVOKABLE void reply(uint id, const QString &text);

    static QImage picture(const QString &key);                          // image://note/<key>, z dowolnego wątku

public slots:   // interfejs D-Bus: tylko składowe oznaczone Q_SCRIPTABLE
    Q_SCRIPTABLE QStringList GetCapabilities();
    Q_SCRIPTABLE uint Notify(const QString &appName, uint replacesId, const QString &appIcon, const QString &summary,
                             const QString &body, const QStringList &actions, const QVariantMap &hints, int expireTimeout);
    Q_SCRIPTABLE void CloseNotification(uint id);
    Q_SCRIPTABLE void GetServerInformation(QString &name, QString &vendor, QString &version, QString &specVersion);

signals:
    // D-Bus
    Q_SCRIPTABLE void NotificationClosed(uint id, uint reason);
    Q_SCRIPTABLE void ActionInvoked(uint id, const QString &actionKey);
    Q_SCRIPTABLE void ActivationToken(uint id, const QString &activationToken);     // przed ActionInvoked (specyfikacja 1.2)
    Q_SCRIPTABLE void NotificationReplied(uint id, const QString &text);            // rozszerzenie KDE (inline-reply)
    // QML: { nid, app, icon, picture, summary, body, timeout, actions: [{ key, label }], hasDefault, reply, replyHint, replyLabel, banner, progress (-1 = brak) }
    void notified(const QVariantMap &note);
    void closed(uint id);                                               // program nie czeka już na akcje
    void soundWanted(const QString &name, const QString &file);
    void appSeen(const QString &app, const QString &name, const QString &icon);

private:
    struct Live { QStringList keys; QString appId; bool resident = false, expires = false, reply = false; };
    uint m_nextId = 1;
    QHash<uint, Live> m_live;
    QVariantMap m_config;
    bool m_active = false;
};
