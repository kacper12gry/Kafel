#include "shortcutgrab.h"
#include "keyboard-shortcuts-inhibit-unstable-v1-client-protocol.h"

#include <QGuiApplication>
#include <qpa/qplatformnativeinterface.h>

#include <cstring>
#include <wayland-client.h>

static void *resource(const char *name, QWindow *window = nullptr)
{
    if (!QGuiApplication::platformName().startsWith(QLatin1String("wayland"))) return nullptr;
    QPlatformNativeInterface *native = QGuiApplication::platformNativeInterface();
    if (!native) return nullptr;
    return window ? native->nativeResourceForWindow(name, window) : native->nativeResourceForIntegration(name);
}

ShortcutGrab::~ShortcutGrab()
{
    // przy zamykaniu programu połączenie Qt może już nie istnieć – kompozytor sprząta sam
}

void ShortcutGrab::start(QWindow *window)
{
    auto *display = static_cast<wl_display *>(resource("wl_display"));
    if (m_inhibitor || !display || !window) return;
    if (!m_searched) {
        m_searched = true;
        // własna kolejka: zdarzenia Qt czekają nietknięte
        wl_event_queue *queue = wl_display_create_queue(display);
        auto *wrapper = static_cast<wl_display *>(wl_proxy_create_wrapper(display));
        wl_proxy_set_queue(reinterpret_cast<wl_proxy *>(wrapper), queue);
        wl_registry *registry = wl_display_get_registry(wrapper);
        wl_proxy_wrapper_destroy(wrapper);
        static const wl_registry_listener listener {
            [](void *data, wl_registry *r, uint32_t name, const char *interface, uint32_t) {
                if (!strcmp(interface, zwp_keyboard_shortcuts_inhibit_manager_v1_interface.name))
                    static_cast<ShortcutGrab *>(data)->m_manager = static_cast<zwp_keyboard_shortcuts_inhibit_manager_v1 *>(
                        wl_registry_bind(r, name, &zwp_keyboard_shortcuts_inhibit_manager_v1_interface, 1));
            },
            [](void *, wl_registry *, uint32_t) {} };
        wl_registry_add_listener(registry, &listener, this);
        wl_display_roundtrip_queue(display, queue);
        if (m_manager) wl_proxy_set_queue(reinterpret_cast<wl_proxy *>(m_manager), nullptr);
        wl_registry_destroy(registry);
        wl_event_queue_destroy(queue);
    }
    auto *surface = static_cast<wl_surface *>(resource("surface", window));
    auto *seat = static_cast<wl_seat *>(resource("wl_seat"));
    if (!m_manager || !surface || !seat) return;
    m_inhibitor = zwp_keyboard_shortcuts_inhibit_manager_v1_inhibit_shortcuts(m_manager, surface, seat);
    wl_display_flush(display);
    emit activeChanged();
}

void ShortcutGrab::stop()
{
    if (!m_inhibitor) return;
    zwp_keyboard_shortcuts_inhibitor_v1_destroy(m_inhibitor);
    m_inhibitor = nullptr;
    if (auto *display = static_cast<wl_display *>(resource("wl_display"))) wl_display_flush(display);
    emit activeChanged();
}
