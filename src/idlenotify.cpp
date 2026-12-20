#include "idlenotify.h"

#include <QtWaylandCompositor/QWaylandCompositor>

IdleNotification::IdleNotification(IdleNotify *owner, wl_client *client, uint32_t id, int version, int timeoutMs, bool inputOnly)
    : QtWaylandServer::ext_idle_notification_v1(client, id, version), m_owner(owner), m_inputOnly(inputOnly)
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(qMax(0, timeoutMs));
    connect(&m_timer, &QTimer::timeout, this, &IdleNotification::timeout);
    m_timer.start();
}

void IdleNotification::timeout()
{
    if (m_idle) return;
    if (!m_inputOnly && m_owner->inhibited()) { m_waiting = true; return; }      // film gra – jeszcze nie
    m_idle = true;
    send_idled();
}

void IdleNotification::inhibitionEnded()
{
    if (m_waiting) { m_waiting = false; m_timer.start(); }      // od końca filmu liczymy jeszcze raz
}

void IdleNotification::activity()
{
    m_waiting = false;
    if (m_idle) {
        m_idle = false;
        send_resumed();
    }
    m_timer.start();
}

void IdleNotification::ext_idle_notification_v1_destroy(Resource *resource) { wl_resource_destroy(resource->handle); }

void IdleNotification::ext_idle_notification_v1_destroy_resource(Resource *)
{
    m_owner->remove(this);
    delete this;
}

IdleNotify::IdleNotify(QWaylandObject *container) : QWaylandCompositorExtensionTemplate<IdleNotify>(container) {}

void IdleNotify::initialize()
{
    QWaylandCompositorExtensionTemplate::initialize();
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    if (!compositor) { qWarning("kafel: IdleNotify bez kompozytora"); return; }
    init(compositor->display(), qMin(2, QtWaylandServer::ext_idle_notifier_v1::interfaceVersion()));
}

void IdleNotify::setInhibited(bool i)
{
    if (i == m_inhibited) return;
    m_inhibited = i;
    emit inhibitedChanged();
    if (!i)
        for (IdleNotification *n : std::as_const(m_notifications)) n->inhibitionEnded();
}

void IdleNotify::activity()
{
    for (IdleNotification *n : std::as_const(m_notifications)) n->activity();
}

void IdleNotify::ext_idle_notifier_v1_destroy(Resource *resource) { wl_resource_destroy(resource->handle); }

void IdleNotify::ext_idle_notifier_v1_get_idle_notification(Resource *resource, uint32_t id, uint32_t timeout, wl_resource *)
{
    m_notifications.append(new IdleNotification(this, resource->client(), id, resource->version(), int(qMin(timeout, 0x7fffffffu)), false));
}

void IdleNotify::ext_idle_notifier_v1_get_input_idle_notification(Resource *resource, uint32_t id, uint32_t timeout, wl_resource *)
{
    m_notifications.append(new IdleNotification(this, resource->client(), id, resource->version(), int(qMin(timeout, 0x7fffffffu)), true));
}
