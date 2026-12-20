#pragma once

#include <QList>
#include <QTimer>
#include <QtWaylandCompositor/QWaylandCompositorExtensionTemplate>

#include "qwayland-server-ext-idle-notify-v1.h"

class IdleNotify;

// Jedno powiadomienie o bezczynności: „idled” po timeout ms bez wejścia, „resumed” przy pierwszej aktywności
class IdleNotification : public QObject, public QtWaylandServer::ext_idle_notification_v1
{
public:
    IdleNotification(IdleNotify *owner, wl_client *client, uint32_t id, int version, int timeoutMs, bool inputOnly);
    void activity();
    void inhibitionEnded();

protected:
    void ext_idle_notification_v1_destroy(Resource *resource) override;
    void ext_idle_notification_v1_destroy_resource(Resource *resource) override;

private:
    void timeout();
    IdleNotify *m_owner;
    QTimer m_timer;
    bool m_inputOnly;            // get_input_idle_notification (v2): bez względu na wstrzymania
    bool m_idle = false;
    bool m_waiting = false;      // czas minął, ale wstrzymanie (film) trwa
};

// Serwer ext_idle_notifier_v1 (v2): programy wiedzą, że użytkownik odszedł (status „zaraz wracam” w komunikatorze,
// swayidle). Aktywność = wejście w powłoce (ShellKeys.activity); wstrzymania blokady (film, ScreenSaver.Inhibit)
// odkładają „idled” dla powiadomień w wersji 1.
class IdleNotify : public QWaylandCompositorExtensionTemplate<IdleNotify>, public QtWaylandServer::ext_idle_notifier_v1
{
    Q_OBJECT
    Q_PROPERTY(bool inhibited READ inhibited WRITE setInhibited NOTIFY inhibitedChanged)
public:
    explicit IdleNotify(QWaylandObject *container = nullptr);
    void initialize() override;
    static const struct wl_interface *interface() { return QtWaylandServer::ext_idle_notifier_v1::interface(); }
    static QByteArray interfaceName() { return QtWaylandServer::ext_idle_notifier_v1::interfaceName(); }

    bool inhibited() const { return m_inhibited; }
    void setInhibited(bool i);
    Q_INVOKABLE void activity();
    void remove(IdleNotification *n) { m_notifications.removeAll(n); }

signals:
    void inhibitedChanged();

protected:
    void ext_idle_notifier_v1_destroy(Resource *resource) override;
    void ext_idle_notifier_v1_get_idle_notification(Resource *resource, uint32_t id, uint32_t timeout, wl_resource *seat) override;
    void ext_idle_notifier_v1_get_input_idle_notification(Resource *resource, uint32_t id, uint32_t timeout, wl_resource *seat) override;

private:
    QList<IdleNotification *> m_notifications;
    bool m_inhibited = false;
};
