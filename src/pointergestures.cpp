#include "pointergestures.h"

#include <QtWaylandCompositor/QWaylandClient>
#include <QtWaylandCompositor/QWaylandCompositor>
#include <QtWaylandCompositor/QWaylandSeat>
#include <QtWaylandCompositor/QWaylandView>

#include <wayland-server-core.h>

namespace {

PointerGestures *g_instance = nullptr;

class SwipeGesture : public PadGesture, public QtWaylandServer::zwp_pointer_gesture_swipe_v1
{
public:
    SwipeGesture(PointerGestures *o, wl_client *c, uint32_t id, int v)
        : PadGesture(o, Swipe, c), QtWaylandServer::zwp_pointer_gesture_swipe_v1(c, id, v) {}
    void begin(uint32_t serial, uint32_t time, wl_resource *surface, int fingers) override { send_begin(serial, time, surface, fingers); }
    void update(uint32_t time, const QPointF &d, double, double) override
    {
        send_update(time, wl_fixed_from_double(d.x()), wl_fixed_from_double(d.y()));
    }
    void end(uint32_t serial, uint32_t time, bool cancelled) override { send_end(serial, time, cancelled); }

protected:
    void zwp_pointer_gesture_swipe_v1_destroy(Resource *r) override { wl_resource_destroy(r->handle); }
    void zwp_pointer_gesture_swipe_v1_destroy_resource(Resource *) override { delete this; }
};

class PinchGesture : public PadGesture, public QtWaylandServer::zwp_pointer_gesture_pinch_v1
{
public:
    PinchGesture(PointerGestures *o, wl_client *c, uint32_t id, int v)
        : PadGesture(o, Pinch, c), QtWaylandServer::zwp_pointer_gesture_pinch_v1(c, id, v) {}
    void begin(uint32_t serial, uint32_t time, wl_resource *surface, int fingers) override { send_begin(serial, time, surface, fingers); }
    void update(uint32_t time, const QPointF &d, double scale, double rotation) override
    {
        send_update(time, wl_fixed_from_double(d.x()), wl_fixed_from_double(d.y()), wl_fixed_from_double(scale),
                    wl_fixed_from_double(rotation));
    }
    void end(uint32_t serial, uint32_t time, bool cancelled) override { send_end(serial, time, cancelled); }

protected:
    void zwp_pointer_gesture_pinch_v1_destroy(Resource *r) override { wl_resource_destroy(r->handle); }
    void zwp_pointer_gesture_pinch_v1_destroy_resource(Resource *) override { delete this; }
};

class HoldGesture : public PadGesture, public QtWaylandServer::zwp_pointer_gesture_hold_v1
{
public:
    HoldGesture(PointerGestures *o, wl_client *c, uint32_t id, int v)
        : PadGesture(o, Hold, c), QtWaylandServer::zwp_pointer_gesture_hold_v1(c, id, v) {}
    void begin(uint32_t serial, uint32_t time, wl_resource *surface, int fingers) override { send_begin(serial, time, surface, fingers); }
    void end(uint32_t serial, uint32_t time, bool cancelled) override { send_end(serial, time, cancelled); }

protected:
    void zwp_pointer_gesture_hold_v1_destroy(Resource *r) override { wl_resource_destroy(r->handle); }
    void zwp_pointer_gesture_hold_v1_destroy_resource(Resource *) override { delete this; }
};

} // namespace

PadGesture::~PadGesture() { m_owner->remove(this); }

PointerGestures::PointerGestures(QWaylandObject *container) : QWaylandCompositorExtensionTemplate<PointerGestures>(container) {}

PointerGestures::~PointerGestures()
{
    if (g_instance == this) g_instance = nullptr;
}

PointerGestures *PointerGestures::instance() { return g_instance; }

void PointerGestures::initialize()
{
    QWaylandCompositorExtensionTemplate::initialize();
    QWaylandCompositor *c = wlCompositor();
    if (!c) { qWarning("kafel: PointerGestures bez kompozytora"); return; }
    init(c->display(), 3);
    g_instance = this;
}

QWaylandCompositor *PointerGestures::wlCompositor() const { return qobject_cast<QWaylandCompositor *>(extensionContainer()); }

void PointerGestures::begin(PadGesture::Kind kind, int fingers)
{
    end(true);                  // koniec poprzedniego mógł przepaść (wygaszony ekran)
    if (!m_allowed || (kind == PadGesture::Swipe && fingers >= 3 && m_shellSwipes)) return;
    QWaylandCompositor *c = wlCompositor();
    QWaylandSeat *seat = c ? c->defaultSeat() : nullptr;
    QWaylandView *view = seat ? seat->mouseFocus() : nullptr;
    QWaylandSurface *s = view ? view->surface() : nullptr;
    if (!s || !s->client() || !s->resource()) return;
    wl_client *client = s->client()->client();
    const uint32_t serial = c->nextSerial();
    for (PadGesture *g : std::as_const(m_gestures)) {
        if (g->client() != client || g->kind() != kind) continue;
        g->active = true;
        g->begin(serial, c->currentTimeMsecs(), s->resource(), fingers);
    }
}

void PointerGestures::update(const QPointF &delta, double scale, double rotation)
{
    QWaylandCompositor *c = wlCompositor();
    if (!c) return;
    for (PadGesture *g : std::as_const(m_gestures))
        if (g->active) g->update(c->currentTimeMsecs(), delta, scale, rotation);
}

void PointerGestures::end(bool cancelled)
{
    QWaylandCompositor *c = wlCompositor();
    if (!c) return;
    for (PadGesture *g : std::as_const(m_gestures)) {
        if (!g->active) continue;
        g->active = false;
        g->end(c->nextSerial(), c->currentTimeMsecs(), cancelled);
    }
}

void PointerGestures::zwp_pointer_gestures_v1_get_swipe_gesture(Resource *r, uint32_t id, wl_resource *)
{
    add(new SwipeGesture(this, r->client(), id, r->version()));
}

void PointerGestures::zwp_pointer_gestures_v1_get_pinch_gesture(Resource *r, uint32_t id, wl_resource *)
{
    add(new PinchGesture(this, r->client(), id, r->version()));
}

void PointerGestures::zwp_pointer_gestures_v1_get_hold_gesture(Resource *r, uint32_t id, wl_resource *)
{
    add(new HoldGesture(this, r->client(), id, r->version()));
}

void PointerGestures::zwp_pointer_gestures_v1_release(Resource *r) { wl_resource_destroy(r->handle); }
