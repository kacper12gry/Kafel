#include "tablet.h"

#include <QtWaylandCompositor/QWaylandClient>
#include <QtWaylandCompositor/QWaylandCompositor>
#include <QtWaylandCompositor/QWaylandSeat>
#include <QtWaylandCompositor/QWaylandView>

#include <wayland-server-core.h>

namespace {
TabletManager *g_instance = nullptr;
QWaylandSurfaceRole g_cursorRole("zwp_tablet_tool_v2");

uint32_t unit16(double v) { return uint32_t(qBound(0.0, v, 1.0) * 65535.0 + 0.5); }
}

// ================= TabletInput (wejście) =================

namespace TabletInput {

void deviceAdded(const Device &device) { if (g_instance) g_instance->deviceAdded(device); }
void deviceRemoved(const void *handle) { if (g_instance) g_instance->deviceRemoved(handle); }
void begin(const Event &event) { if (g_instance) g_instance->begin(event); }
void end() { if (g_instance) g_instance->end(); }
bool enabled() { return g_instance; }

} // namespace TabletInput

// ================= tablet =================

void TabletDevice::announce(wl_resource *seat, QtWaylandServer::zwp_tablet_seat_v2 *seatIface)
{
    Resource *r = add(wl_resource_get_client(seat), wl_resource_get_version(seat));
    m_bySeat.insert(seat, r->handle);
    seatIface->send_tablet_added(seat, r->handle);
    send_name(r->handle, m_info.name);
    if (m_info.vid || m_info.pid) send_id(r->handle, m_info.vid, m_info.pid);
    if (!m_info.path.isEmpty()) send_path(r->handle, m_info.path);
    send_done(r->handle);
}

void TabletDevice::sendRemoved()
{
    const auto resources = resourceMap();
    for (Resource *r : resources) send_removed(r->handle);
}

void TabletDevice::zwp_tablet_v2_destroy(Resource *resource) { wl_resource_destroy(resource->handle); }

void TabletDevice::zwp_tablet_v2_destroy_resource(Resource *resource)
{
    for (auto it = m_bySeat.begin(); it != m_bySeat.end();) {
        if (it.value() == resource->handle) it = m_bySeat.erase(it);
        else ++it;
    }
}

// ================= narzędzie =================

void TabletTool::announce(wl_resource *seat, QtWaylandServer::zwp_tablet_seat_v2 *seatIface)
{
    Resource *r = add(wl_resource_get_client(seat), wl_resource_get_version(seat));
    m_bySeat.insert(seat, r->handle);
    seatIface->send_tool_added(seat, r->handle);
    send_type(r->handle, m_info.type);
    if (m_info.serial) send_hardware_serial(r->handle, uint32_t(m_info.serial >> 32), uint32_t(m_info.serial));
    if (m_info.hardwareId) send_hardware_id_wacom(r->handle, uint32_t(m_info.hardwareId >> 32), uint32_t(m_info.hardwareId));
    if (m_info.tilt) send_capability(r->handle, capability_tilt);
    if (m_info.pressure) send_capability(r->handle, capability_pressure);
    if (m_info.distance) send_capability(r->handle, capability_distance);
    if (m_info.rotation) send_capability(r->handle, capability_rotation);
    if (m_info.slider) send_capability(r->handle, capability_slider);
    if (m_info.wheel) send_capability(r->handle, capability_wheel);
    send_done(r->handle);
}

bool TabletTool::knownTo(wl_client *client) const
{
    for (auto it = m_bySeat.cbegin(); it != m_bySeat.cend(); ++it)
        if (wl_resource_get_client(it.key()) == client) return true;
    return false;
}

QList<wl_resource *> TabletTool::focusResources() const
{
    QList<wl_resource *> out;
    if (!m_focusClient) return out;
    for (auto it = m_bySeat.cbegin(); it != m_bySeat.cend(); ++it)
        if (wl_resource_get_client(it.key()) == m_focusClient) out << it.value();
    return out;
}

void TabletTool::enter(QWaylandSurface *surface, TabletDevice *device)
{
    if (!surface || !surface->client() || !device) return;
    m_focus = surface;
    m_focusClient = surface->client()->client();
    m_enterSerial = m_owner->nextSerial();
    for (auto it = m_bySeat.cbegin(); it != m_bySeat.cend(); ++it) {
        if (wl_resource_get_client(it.key()) != m_focusClient) continue;
        if (wl_resource *tablet = device->forSeat(it.key()))
            send_proximity_in(it.value(), m_enterSerial, tablet, surface->resource());
    }
    m_dirty = true;
    m_pos = QPointF(-1e9, -1e9);       // po wejściu zawsze ruch i wszystkie osie
}

void TabletTool::leave(quint32 timeMs)
{
    if (!m_focusClient) return;
    const QList<wl_resource *> res = focusResources();
    for (auto it = m_buttons.cbegin(); it != m_buttons.cend(); ++it) {
        if (!it.value()) continue;
        const uint32_t serial = m_owner->nextSerial();
        for (wl_resource *r : res) send_button(r, serial, it.key(), button_state_released);
    }
    m_buttons.clear();
    if (m_down)
        for (wl_resource *r : res) send_up(r);
    m_down = false;
    for (wl_resource *r : res) {
        send_proximity_out(r);
        send_frame(r, timeMs);
    }
    m_focus = nullptr;
    m_focusClient = nullptr;
    m_dirty = false;
}

void TabletTool::motion(const QPointF &local)
{
    if (local == m_pos) return;
    m_pos = local;
    for (wl_resource *r : focusResources())
        send_motion(r, wl_fixed_from_double(local.x()), wl_fixed_from_double(local.y()));
    m_dirty = true;
}

void TabletTool::axes(const TabletInput::Event &e, bool all)
{
    const QList<wl_resource *> res = focusResources();
    if (res.isEmpty()) return;
    if (m_info.pressure) {
        const uint32_t v = unit16(e.pressure);
        if (all || v != m_pressure) {
            m_pressure = v;
            for (wl_resource *r : res) send_pressure(r, v);
            m_dirty = true;
        }
    }
    if (m_info.distance) {
        const uint32_t v = unit16(e.distance);
        if (all || v != m_distance) {
            m_distance = v;
            for (wl_resource *r : res) send_distance(r, v);
            m_dirty = true;
        }
    }
    if (m_info.tilt && (all || e.tiltX != m_tiltX || e.tiltY != m_tiltY)) {
        m_tiltX = e.tiltX;
        m_tiltY = e.tiltY;
        for (wl_resource *r : res) send_tilt(r, wl_fixed_from_double(e.tiltX), wl_fixed_from_double(e.tiltY));
        m_dirty = true;
    }
    if (m_info.rotation && (all || e.rotation != m_rotation)) {
        m_rotation = e.rotation;
        for (wl_resource *r : res) send_rotation(r, wl_fixed_from_double(e.rotation));
        m_dirty = true;
    }
    if (m_info.slider) {
        const int v = int(qBound(-1.0, e.slider, 1.0) * 65535.0);
        if (all || v != m_slider) {
            m_slider = v;
            for (wl_resource *r : res) send_slider(r, v);
            m_dirty = true;
        }
    }
    if (m_info.wheel && (e.wheelClicks || e.wheelDegrees != 0)) {
        for (wl_resource *r : res) send_wheel(r, wl_fixed_from_double(e.wheelDegrees), e.wheelClicks);
        m_dirty = true;
    }
}

void TabletTool::tip(bool down)
{
    if (down == m_down || !m_focusClient) return;
    m_down = down;
    const uint32_t serial = m_owner->nextSerial();
    for (wl_resource *r : focusResources()) {
        if (down) send_down(r, serial);
        else send_up(r);
    }
    m_dirty = true;
}

void TabletTool::button(quint32 code, bool pressed)
{
    if (!m_focusClient || m_buttons.value(code) == pressed) return;
    if (pressed) m_buttons.insert(code, true);
    else m_buttons.remove(code);
    const uint32_t serial = m_owner->nextSerial();
    for (wl_resource *r : focusResources())
        send_button(r, serial, code, pressed ? button_state_pressed : button_state_released);
    m_dirty = true;
}

void TabletTool::frame(quint32 timeMs)
{
    if (!m_dirty) return;
    m_dirty = false;
    for (wl_resource *r : focusResources()) send_frame(r, timeMs);
}

void TabletTool::sendRemoved()
{
    const auto resources = resourceMap();
    for (Resource *r : resources) send_removed(r->handle);
}

// Kursor rysika (np. obrys pędzla): ta sama ścieżka co wl_pointer.set_cursor – rysuje go kursor powłoki
void TabletTool::zwp_tablet_tool_v2_set_cursor(Resource *resource, uint32_t, wl_resource *surface,
                                               int32_t hotspot_x, int32_t hotspot_y)
{
    if (resource->client() != m_focusClient) return;       // tylko program, nad którym jest rysik
    QWaylandSeat *seat = m_owner->seat();
    if (!seat) return;
    QWaylandClient *client = QWaylandClient::fromWlClient(seat->compositor(), resource->client());
    if (!surface) {
        emit seat->cursorSurfaceRequested(nullptr, 0, 0, client);
        return;
    }
    QWaylandSurface *s = QWaylandSurface::fromResource(surface);
    if (!s) return;
    // ta sama powierzchnia bywa kursorem myszy i rysika (rola wl_pointer) – wtedy bez zmiany roli
    if (QWaylandSurfaceRole *role = s->role()) {
        if (role != &g_cursorRole && role->name() != QByteArrayLiteral("wl_pointer")) {
            wl_resource_post_error(resource->handle, error_role, "powierzchnia ma już inną rolę");
            return;
        }
    } else if (!s->setRole(&g_cursorRole, resource->handle, error_role)) {
        return;
    }
    s->markAsCursorSurface(true);
    emit seat->cursorSurfaceRequested(s, hotspot_x, hotspot_y, client);
}

void TabletTool::zwp_tablet_tool_v2_destroy(Resource *resource) { wl_resource_destroy(resource->handle); }

void TabletTool::zwp_tablet_tool_v2_destroy_resource(Resource *resource)
{
    for (auto it = m_bySeat.begin(); it != m_bySeat.end();) {
        if (it.value() == resource->handle) it = m_bySeat.erase(it);
        else ++it;
    }
}

// ================= seat =================

void TabletSeat::zwp_tablet_seat_v2_destroy(Resource *resource) { wl_resource_destroy(resource->handle); }

void TabletSeat::zwp_tablet_seat_v2_destroy_resource(Resource *resource) { m_owner->seatGone(resource->handle); }

// ================= menedżer =================

TabletManager::TabletManager(QWaylandObject *container)
    : QWaylandCompositorExtensionTemplate<TabletManager>(container), m_seat(this)
{
}

TabletManager::~TabletManager()
{
    if (g_instance == this) g_instance = nullptr;
    qDeleteAll(m_tools);
    qDeleteAll(m_devices);
}

TabletManager *TabletManager::instance() { return g_instance; }

void TabletManager::initialize()
{
    QWaylandCompositorExtensionTemplate::initialize();
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    if (!compositor) { qWarning("kafel: TabletManager bez kompozytora"); return; }
    init(compositor->display(), 1);
    g_instance = this;
}

QWaylandSeat *TabletManager::seat() const
{
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    return compositor ? compositor->defaultSeat() : nullptr;
}

uint32_t TabletManager::nextSerial() const
{
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    return compositor ? compositor->nextSerial() : 0;
}

bool TabletManager::focused() const { return m_focused; }

wl_client *TabletManager::focusClient() const
{
    for (TabletTool *t : m_tools)
        if (t->focus() && t->focus()->client()) return t->focus()->client()->client();
    return nullptr;
}

void TabletManager::toolFocusChanged()
{
    wl_client *c = focusClient();
    if (c == m_focusedClient) return;
    m_focusedClient = c;
    m_focused = c != nullptr;
    emit focusedChanged();
}

void TabletManager::zwp_tablet_manager_v2_get_tablet_seat(Resource *resource, uint32_t tablet_seat, wl_resource *)
{
    auto *r = m_seat.add(resource->client(), tablet_seat, resource->version());
    m_seatResources << r->handle;
    for (TabletDevice *d : std::as_const(m_devices)) d->announce(r->handle, &m_seat);
    for (TabletTool *t : std::as_const(m_tools)) t->announce(r->handle, &m_seat);
}

void TabletManager::zwp_tablet_manager_v2_destroy(Resource *resource) { wl_resource_destroy(resource->handle); }

void TabletManager::seatGone(wl_resource *seat)
{
    m_seatResources.removeAll(seat);
    for (TabletDevice *d : std::as_const(m_devices)) d->forgetSeat(seat);
    for (TabletTool *t : std::as_const(m_tools)) t->forgetSeat(seat);
}

TabletDevice *TabletManager::deviceFor(const void *handle) const
{
    for (TabletDevice *d : m_devices)
        if (d->handle() == handle) return d;
    return nullptr;
}

void TabletManager::deviceAdded(const TabletInput::Device &device)
{
    if (!device.handle || deviceFor(device.handle)) return;
    auto *d = new TabletDevice(device);
    m_devices << d;
    for (wl_resource *s : std::as_const(m_seatResources)) d->announce(s, &m_seat);
}

void TabletManager::deviceRemoved(const void *handle)
{
    TabletDevice *d = deviceFor(handle);
    if (!d) return;
    if (m_inEvent) end();
    // narzędzia bez numeru seryjnego należą do jednego urządzenia (libinput) – znikają razem z nim
    for (auto it = m_tools.begin(); it != m_tools.end();) {
        TabletTool *t = *it;
        if (t->device() != handle) { ++it; continue; }
        t->leave(0);
        if (t->serial()) { t->setDevice(nullptr); ++it; continue; }
        t->sendRemoved();
        if (m_tool == t) m_tool = nullptr;
        delete t;
        it = m_tools.erase(it);
    }
    toolFocusChanged();
    m_devices.removeAll(d);
    d->sendRemoved();
    delete d;
}

TabletTool *TabletManager::toolFor(const TabletInput::Tool &info, const void *device)
{
    for (TabletTool *t : std::as_const(m_tools))
        if (t->handle() == info.handle) {
            t->setDevice(device);
            return t;
        }
    auto *t = new TabletTool(this, info);
    t->setDevice(device);
    m_tools << t;
    for (wl_resource *s : std::as_const(m_seatResources)) t->announce(s, &m_seat);
    return t;
}

void TabletManager::begin(const TabletInput::Event &event)
{
    if (m_inEvent) end();
    if (!deviceFor(event.device.handle)) deviceAdded(event.device);       // urządzenie sprzed powstania menedżera
    m_event = event;
    m_inEvent = true;
    m_target = nullptr;
    m_targetSet = false;
    m_mouseRouted = false;
    m_tool = toolFor(event.tool, event.device.handle);
}

bool TabletManager::routeMove(QWaylandView *view, const QPointF &local)
{
    if (!m_inEvent || !m_tool) return false;
    QWaylandSurface *s = view ? view->surface() : nullptr;
    if (!s || !s->client() || s->isCursorSurface() || !m_tool->knownTo(s->client()->client())) {
        if (view) m_mouseRouted = true;       // program bez rysika: zwykła mysz
        return false;
    }
    m_target = s;
    m_targetSet = true;
    m_targetPos = local;
    return true;
}

bool TabletManager::routeButton()
{
    if (!m_inEvent || !m_tool) return false;
    if (m_targetSet) return !m_target.isNull();
    if (m_mouseRouted) return false;
    // puszczenie bez ruchu (rysik podniesiony w miejscu, odsunięty) – do okna, nad którym jest rysik
    return m_tool->focus() != nullptr;
}

void TabletManager::end()
{
    if (!m_inEvent) return;
    m_inEvent = false;
    TabletTool *t = m_tool;
    if (!t) return;
    const TabletInput::Event &e = m_event;
    if (e.kind == TabletInput::Kind::ProximityOut) {
        // libinput sam zgłasza odsunięcie rysika, który stoi ~50 ms bez ruchu (rysiki spoza Wacoma) – przy powrocie
        // w tym samym miejscu Qt nie dostarczy ruchu, więc pamiętamy okno i położenie
        m_outSurface = t->focus();
        m_outPos = t->position();
        t->leave(e.timeMs);
        toolFocusChanged();
        return;
    }
    const bool moved = e.pos != m_lastScreenPos;
    m_lastScreenPos = e.pos;
    QWaylandSurface *target = nullptr;
    QPointF targetPos = m_targetPos;
    bool hasPos = m_targetSet;
    if (m_targetSet) {
        target = m_target;
    } else if (!moved && !m_mouseRouted) {
        // Qt nie dostarcza ruchu bez zmiany położenia (sam nacisk, nachylenie) – rysik zostaje nad tym samym oknem
        if (e.kind == TabletInput::Kind::ProximityIn) {
            target = m_outSurface;
            targetPos = m_outPos;
            hasPos = true;
        } else {
            target = t->focus();
        }
    }
    m_outSurface = nullptr;

    bool entered = false;
    if (target != t->focus()) {
        t->leave(e.timeMs);
        if (target) {
            t->enter(target, deviceFor(e.device.handle));
            entered = t->focus() != nullptr;
        }
    }
    if (t->focus()) {
        if (hasPos) t->motion(targetPos);
        t->axes(e, entered);
        if (e.kind == TabletInput::Kind::Tip) t->tip(e.tipDown);
        else if (e.kind == TabletInput::Kind::Button) t->button(e.button, e.buttonPressed);
        t->frame(e.timeMs);
    }
    toolFocusChanged();
}

// ================= wskaźnik Kafla =================

void TabletPointer::sendMouseMoveEvent(QWaylandView *view, const QPointF &localPos, const QPointF &outputSpacePos)
{
    if (TabletManager *t = TabletManager::instance(); t && t->routeMove(view, localPos)) return;
    QWaylandPointer::sendMouseMoveEvent(view, localPos, outputSpacePos);
}

uint TabletPointer::sendMousePressEvent(Qt::MouseButton button)
{
    if (TabletManager *t = TabletManager::instance(); t && t->routeButton()) return 0;
    return QWaylandPointer::sendMousePressEvent(button);
}

uint TabletPointer::sendMouseReleaseEvent(Qt::MouseButton button)
{
    if (TabletManager *t = TabletManager::instance(); t && t->routeButton()) return 0;
    return QWaylandPointer::sendMouseReleaseEvent(button);
}
