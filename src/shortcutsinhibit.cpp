#include "shortcutsinhibit.h"

#include <QtWaylandCompositor/QWaylandCompositor>
#include <QtWaylandCompositor/QWaylandSeat>

ShortcutsInhibitor::ShortcutsInhibitor(ShortcutsInhibit *owner, wl_client *client, uint32_t id, int version,
                                       QWaylandSurface *surface)
    : QtWaylandServer::zwp_keyboard_shortcuts_inhibitor_v1(client, id, version), m_owner(owner), m_surface(surface)
{
}

void ShortcutsInhibitor::setActive(bool a)
{
    if (a == m_active) return;
    m_active = a;
    if (a) send_active();
    else send_inactive();
}

void ShortcutsInhibitor::zwp_keyboard_shortcuts_inhibitor_v1_destroy(Resource *resource)
{
    wl_resource_destroy(resource->handle);
}

void ShortcutsInhibitor::zwp_keyboard_shortcuts_inhibitor_v1_destroy_resource(Resource *)
{
    m_owner->remove(this);
    delete this;
}

ShortcutsInhibit::ShortcutsInhibit(QWaylandObject *container)
    : QWaylandCompositorExtensionTemplate<ShortcutsInhibit>(container)
{
}

void ShortcutsInhibit::initialize()
{
    QWaylandCompositorExtensionTemplate::initialize();
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    if (!compositor) { qWarning("kafel: ShortcutsInhibit bez kompozytora"); return; }
    init(compositor->display(), 1);
}

QWaylandSurface *ShortcutsInhibit::focus() const
{
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    return compositor && compositor->defaultSeat() ? compositor->defaultSeat()->keyboardFocus() : nullptr;
}

void ShortcutsInhibit::zwp_keyboard_shortcuts_inhibit_manager_v1_destroy(Resource *resource)
{
    wl_resource_destroy(resource->handle);
}

void ShortcutsInhibit::zwp_keyboard_shortcuts_inhibit_manager_v1_inhibit_shortcuts(Resource *resource, uint32_t id,
                                                                                   wl_resource *surface, wl_resource *)
{
    auto *s = QWaylandSurface::fromResource(surface);
    if (!s) return;
    for (ShortcutsInhibitor *i : std::as_const(m_inhibitors)) {
        if (i->surface() == s) {
            wl_resource_post_error(resource->handle, error_already_inhibited, "skróty tej powierzchni już przejęte");
            return;
        }
    }
    if (!m_hooked) {
        auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
        if (compositor && compositor->defaultSeat()) {
            m_hooked = true;
            connect(compositor->defaultSeat(), &QWaylandSeat::keyboardFocusChanged, this, &ShortcutsInhibit::update);
        }
    }
    m_inhibitors.append(new ShortcutsInhibitor(this, resource->client(), id, resource->version(), s));
    update();
}

void ShortcutsInhibit::remove(ShortcutsInhibitor *i)
{
    m_inhibitors.removeAll(i);
    update();
}

void ShortcutsInhibit::setAllowed(bool a)
{
    if (a == m_allowed) return;
    m_allowed = a;
    // powrót z ekranu Startu czy nakładki do okna = ponowne wejście: Super+Esc przestaje obowiązywać
    if (a) for (ShortcutsInhibitor *i : std::as_const(m_inhibitors)) i->suspended = false;
    emit allowedChanged();
    update();
}

void ShortcutsInhibit::suspend()
{
    for (ShortcutsInhibitor *i : std::as_const(m_inhibitors))
        if (i->active()) i->suspended = true;
    update();
}

void ShortcutsInhibit::update()
{
    QWaylandSurface *f = focus();
    // wyjście z okna kasuje Super+Esc: po powrocie program znów dostaje skróty
    if (f != m_lastFocus) {
        for (ShortcutsInhibitor *i : std::as_const(m_inhibitors))
            if (i->surface() != f) i->suspended = false;
        m_lastFocus = f;
    }
    bool any = false;
    for (ShortcutsInhibitor *i : std::as_const(m_inhibitors)) {
        const bool on = m_allowed && f && i->surface() == f && !i->suspended;
        i->setActive(on);
        if (on && !i->announced) {
            i->announced = true;
            emit announce(f);
        }
        any = any || on;
    }
    if (any != m_active) {
        m_active = any;
        emit activeChanged();
    }
}
