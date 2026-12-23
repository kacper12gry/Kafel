#include "pointerconstraints.h"
#include "pointerinput.h"

#include <QCursor>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QtWaylandCompositor/QWaylandCompositor>
#include <QtWaylandCompositor/QWaylandQuickItem>
#include <QtWaylandCompositor/QWaylandSeat>
#include <QtWaylandCompositor/QWaylandView>
#include <QtWaylandCompositor/private/qwlregion_p.h>

#include <wayland-server-core.h>
#include <wayland-server-protocol.h>

namespace {
PointerConstraints *g_instance = nullptr;
std::function<void(const QPointF &)> g_warp;      // KMS: przeniesienie kursora przez KmsInput
}

// ================= PointerInput (wejście) =================

namespace PointerInput {

QPointF motion(const QPointF &pos, const Motion &m)
{
    if (!g_instance) return pos + m.delta;
    return g_instance->motion(pos, m.delta, m.unaccel, m.usec);
}

bool locked() { return g_instance && g_instance->locked(); }

void setWarp(std::function<void(const QPointF &)> warp)
{
    g_warp = std::move(warp);
}

} // namespace PointerInput

// ================= ograniczenie (wspólne) =================

void PointerConstraint::setRegion(wl_resource *region)
{
    m_region = QRegion();
    if (region)
        if (auto *r = QtWayland::Region::fromResource(region)) m_region = r->region();
}

void PointerConstraint::activate()
{
    if (m_active || m_defunct) return;
    m_active = true;
    sendActivated();
}

void PointerConstraint::deactivate()
{
    if (!m_active) return;
    m_active = false;
    if (m_oneshot) m_defunct = true;      // jednorazowe: po zdjęciu już nie wraca (protokół)
    sendDeactivated();
}

void PointerConstraint::destroyed()
{
    m_owner->remove(this);
}

LockedPointer::LockedPointer(PointerConstraints *owner, wl_client *client, uint32_t id, int version,
                             QWaylandSurface *surface, wl_resource *region, bool oneshot)
    : PointerConstraint(owner, Lock, surface, oneshot), QtWaylandServer::zwp_locked_pointer_v1(client, id, version)
{
    setRegion(region);
}

void LockedPointer::zwp_locked_pointer_v1_destroy(Resource *resource) { wl_resource_destroy(resource->handle); }

void LockedPointer::zwp_locked_pointer_v1_destroy_resource(Resource *)
{
    destroyed();
    delete this;
}

void LockedPointer::zwp_locked_pointer_v1_set_cursor_position_hint(Resource *, wl_fixed_t x, wl_fixed_t y)
{
    setHint(QPointF(wl_fixed_to_double(x), wl_fixed_to_double(y)));
}

void LockedPointer::zwp_locked_pointer_v1_set_region(Resource *, wl_resource *region)
{
    setRegion(region);
    m_owner->update();
}

ConfinedPointer::ConfinedPointer(PointerConstraints *owner, wl_client *client, uint32_t id, int version,
                                 QWaylandSurface *surface, wl_resource *region, bool oneshot)
    : PointerConstraint(owner, Confine, surface, oneshot), QtWaylandServer::zwp_confined_pointer_v1(client, id, version)
{
    setRegion(region);
}

void ConfinedPointer::zwp_confined_pointer_v1_destroy(Resource *resource) { wl_resource_destroy(resource->handle); }

void ConfinedPointer::zwp_confined_pointer_v1_destroy_resource(Resource *)
{
    destroyed();
    delete this;
}

void ConfinedPointer::zwp_confined_pointer_v1_set_region(Resource *, wl_resource *region)
{
    setRegion(region);
    m_owner->update();
}

// ================= ruch względny =================

RelativePointer::RelativePointer(PointerConstraints *owner, wl_client *client, uint32_t id, int version,
                                 wl_resource *pointer)
    : QtWaylandServer::zwp_relative_pointer_v1(client, id, version), m_owner(owner), m_client(client), m_pointer(pointer)
{
    m_pointerListener.self = this;
    m_pointerListener.notify = &RelativePointer::pointerGone;
    if (m_pointer) wl_resource_add_destroy_listener(m_pointer, &m_pointerListener);
    else wl_list_init(&m_pointerListener.link);
    m_owner->addRelative(this);
}

RelativePointer::~RelativePointer()
{
    wl_list_remove(&m_pointerListener.link);
    m_owner->removeRelative(this);
}

void RelativePointer::pointerGone(wl_listener *listener, void *)
{
    auto *self = static_cast<Listener *>(listener)->self;
    wl_list_remove(&self->m_pointerListener.link);
    wl_list_init(&self->m_pointerListener.link);
    self->m_pointer = nullptr;
}

void RelativePointer::sendMotion(quint64 usec, const QPointF &delta, const QPointF &unaccel)
{
    send_relative_motion(uint32_t(usec >> 32), uint32_t(usec & 0xffffffffu),
                         wl_fixed_from_double(delta.x()), wl_fixed_from_double(delta.y()),
                         wl_fixed_from_double(unaccel.x()), wl_fixed_from_double(unaccel.y()));
    if (m_pointer && wl_resource_get_version(m_pointer) >= WL_POINTER_FRAME_SINCE_VERSION)
        wl_pointer_send_frame(m_pointer);
}

void RelativePointer::zwp_relative_pointer_v1_destroy(Resource *resource) { wl_resource_destroy(resource->handle); }

void RelativePointer::zwp_relative_pointer_v1_destroy_resource(Resource *) { delete this; }

void RelativePointerManager::zwp_relative_pointer_manager_v1_destroy(Resource *resource)
{
    wl_resource_destroy(resource->handle);
}

void RelativePointerManager::zwp_relative_pointer_manager_v1_get_relative_pointer(Resource *resource, uint32_t id,
                                                                                  wl_resource *pointer)
{
    new RelativePointer(m_owner, resource->client(), id, resource->version(), pointer);
}

// ================= menedżer =================

PointerConstraints::PointerConstraints(QWaylandObject *container)
    : QWaylandCompositorExtensionTemplate<PointerConstraints>(container), m_relativeManager(this)
{
}

PointerConstraints::~PointerConstraints()
{
    if (g_instance == this) g_instance = nullptr;
}

PointerConstraints *PointerConstraints::instance() { return g_instance; }

void PointerConstraints::initialize()
{
    QWaylandCompositorExtensionTemplate::initialize();
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    if (!compositor) { qWarning("kafel: PointerConstraints bez kompozytora"); return; }
    init(compositor->display(), 1);
    m_relativeManager.init(compositor->display(), 1);
    g_instance = this;
    qApp->installEventFilter(this);      // Kafel w oknie: ruch myszy z okna hosta (w KMS filtr nic nie robi)
    if (const QScreen *s = QGuiApplication::primaryScreen()) m_pos = s->geometry().center();
}

QWaylandSeat *PointerConstraints::seat() const
{
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    return compositor ? compositor->defaultSeat() : nullptr;
}

void PointerConstraints::setAllowed(bool a)
{
    if (a == m_allowed) return;
    m_allowed = a;
    emit allowedChanged();
    update();
}

QString PointerConstraints::state() const
{
    if (!m_active) return QString();
    return m_active->kind() == PointerConstraint::Lock ? QStringLiteral("lock") : QStringLiteral("confine");
}

bool PointerConstraints::checkFree(Resource *resource, wl_resource *surface)
{
    for (PointerConstraint *c : std::as_const(m_constraints)) {
        if (c->surface() && c->surface()->resource() == surface) {
            wl_resource_post_error(resource->handle, error_already_constrained,
                                   "na tej powierzchni jest już ograniczenie wskaźnika");    // bez tłumaczenia
            return false;
        }
    }
    return true;
}

void PointerConstraints::zwp_pointer_constraints_v1_destroy(Resource *resource)
{
    wl_resource_destroy(resource->handle);
}

void PointerConstraints::zwp_pointer_constraints_v1_lock_pointer(Resource *resource, uint32_t id, wl_resource *surface,
                                                                 wl_resource *, wl_resource *region, uint32_t lifetime)
{
    auto *s = QWaylandSurface::fromResource(surface);
    if (!s || !checkFree(resource, surface)) return;
    add(new LockedPointer(this, resource->client(), id, resource->version(), s, region, lifetime == lifetime_oneshot));
}

void PointerConstraints::zwp_pointer_constraints_v1_confine_pointer(Resource *resource, uint32_t id, wl_resource *surface,
                                                                    wl_resource *, wl_resource *region, uint32_t lifetime)
{
    auto *s = QWaylandSurface::fromResource(surface);
    if (!s || !checkFree(resource, surface)) return;
    add(new ConfinedPointer(this, resource->client(), id, resource->version(), s, region, lifetime == lifetime_oneshot));
}

void PointerConstraints::add(PointerConstraint *c)
{
    m_constraints.append(c);
    if (!m_seatHooked) {
        if (QWaylandSeat *st = seat()) {
            m_seatHooked = true;
            connect(st, &QWaylandSeat::mouseFocusChanged, this, &PointerConstraints::update);
            connect(st, &QWaylandSeat::keyboardFocusChanged, this, &PointerConstraints::update);
        }
    }
    update();
}

void PointerConstraints::remove(PointerConstraint *c)
{
    m_constraints.removeAll(c);
    if (m_active == c) {
        // zniszczenie aktywnej blokady = odblokowanie: kursor tam, gdzie program podpowiedział
        m_active = nullptr;
        if (c->kind() == PointerConstraint::Lock && c->hasHint() && c->surface())
            warp(toGlobal(c->surface(), c->hint()));
        emit stateChanged();
    }
    update();
}

QWaylandView *PointerConstraints::viewOf(QWaylandSurface *surface) const
{
    if (QWaylandSeat *st = seat())
        if (QWaylandView *v = st->mouseFocus(); v && v->surface() == surface) return v;
    return surface ? surface->primaryView() : nullptr;
}

// Układ powierzchni ↔ globalny (okna powłoki leżą na ekranach; warstwa okien może być przesunięta, przeskalowana)
QPointF PointerConstraints::toSurface(QWaylandSurface *surface, const QPointF &global, bool *ok) const
{
    *ok = false;
    QWaylandView *v = viewOf(surface);
    auto *item = v ? qobject_cast<QWaylandQuickItem *>(v->renderObject()) : nullptr;
    if (!item || !item->window()) return {};
    const QSizeF size = surface->destinationSize();
    if (size.isEmpty() || item->width() <= 0 || item->height() <= 0) return {};
    const QPointF local = item->mapFromGlobal(global);
    *ok = true;
    return QPointF(local.x() * size.width() / item->width(), local.y() * size.height() / item->height());
}

QPointF PointerConstraints::toGlobal(QWaylandSurface *surface, const QPointF &local) const
{
    QWaylandView *v = viewOf(surface);
    auto *item = v ? qobject_cast<QWaylandQuickItem *>(v->renderObject()) : nullptr;
    const QSizeF size = surface->destinationSize();
    if (!item || size.isEmpty()) return m_pos;
    return item->mapToGlobal(QPointF(local.x() * item->width() / size.width(), local.y() * item->height() / size.height()));
}

// Obszar zamknięcia: powierzchnia ∩ obszar programu (prostokąt go obejmujący – programy podają prostokąty)
QRectF PointerConstraints::confineRect(PointerConstraint *c) const
{
    QWaylandSurface *s = c->surface();
    if (!s) return {};
    QRectF r(QPointF(0, 0), s->destinationSize());
    if (!c->region().isEmpty()) r &= QRectF(c->region().boundingRect());
    if (r.isEmpty()) return {};
    const QPointF a = toGlobal(s, r.topLeft());
    const QPointF b = toGlobal(s, r.bottomRight());
    return QRectF(a, b).normalized();
}

void PointerConstraints::setActive(PointerConstraint *c)
{
    if (c == m_active) return;
    PointerConstraint *old = m_active;
    m_active = c;
    if (old) {
        old->deactivate();
        if (old->kind() == PointerConstraint::Lock && old->hasHint() && old->surface())
            warp(toGlobal(old->surface(), old->hint()));
    }
    if (c) {
        m_lockPos = m_pos;
        c->activate();
    }
    emit stateChanged();
}

void PointerConstraints::update()
{
    QWaylandSeat *st = seat();
    PointerConstraint *want = nullptr;
    if (st && m_allowed) {
        QWaylandView *mf = st->mouseFocus();
        QWaylandSurface *focus = mf ? mf->surface() : nullptr;
        // aktywne zostaje, dopóki okno ma fokus klawiatury (kursor zablokowany i tak z niego nie wyjdzie)
        if (m_active && !m_active->defunct() && m_active->surface() && st->keyboardFocus() == m_active->surface()) {
            want = m_active;
        } else if (focus && st->keyboardFocus() == focus) {
            for (PointerConstraint *c : std::as_const(m_constraints)) {
                if (c->surface() != focus || c->defunct()) continue;
                bool ok = false;
                const QPointF local = toSurface(focus, m_pos, &ok);
                if (!ok) break;
                const QRectF bounds(QPointF(0, 0), focus->destinationSize());
                if (!bounds.contains(local)) break;
                if (!c->region().isEmpty() && !c->region().contains(local.toPoint())) break;
                want = c;
                break;
            }
        }
    }
    setActive(want);
}

QPointF PointerConstraints::motion(const QPointF &pos, const QPointF &delta, const QPointF &unaccel, quint64 usec)
{
    m_pos = pos;
    sendRelative(delta, unaccel, usec);
    if (!m_active) {
        m_pos = pos + delta;
        if (!m_constraints.isEmpty()) update();       // kursor wjechał w obszar ograniczenia
        return m_pos;
    }
    if (m_active->kind() == PointerConstraint::Lock) return pos;
    const QRectF r = confineRect(m_active);
    QPointF to = pos + delta;
    if (!r.isEmpty())
        to = QPointF(qBound(r.left(), to.x(), r.right() - 1), qBound(r.top(), to.y(), r.bottom() - 1));
    m_pos = to;
    return to;
}

void PointerConstraints::sendRelative(const QPointF &delta, const QPointF &unaccel, quint64 usec)
{
    if (m_relative.isEmpty() || (delta.isNull() && unaccel.isNull())) return;
    QWaylandSeat *st = seat();
    QWaylandView *mf = st ? st->mouseFocus() : nullptr;
    QWaylandSurface *s = mf ? mf->surface() : nullptr;
    if (!s || !s->client()) return;
    wl_client *client = s->client()->client();
    for (RelativePointer *r : std::as_const(m_relative))
        if (r->client() == client) r->sendMotion(usec, delta, unaccel);
}

void PointerConstraints::warp(const QPointF &global)
{
    m_pos = global;
    if (g_warp) g_warp(global);
    else QCursor::setPos(global.toPoint());
}

// Kafel w oknie (X11/Wayland hosta): ruch względny z kolejnych położeń, zablokowany kursor wraca na miejsce
bool PointerConstraints::eventFilter(QObject *obj, QEvent *event)
{
    if (g_warp || event->type() != QEvent::MouseMove || !obj->isWindowType()) return false;
    auto *me = static_cast<QMouseEvent *>(event);
    if (me->source() != Qt::MouseEventNotSynthesized) return false;
    const QPointF global = me->globalPosition();
    const QPointF from = m_active && m_active->kind() == PointerConstraint::Lock ? m_lockPos : m_pos;
    const QPointF delta = global - from;
    if (delta.isNull()) return locked();         // nasze przeniesienie kursora – nie do programu
    const QPointF to = motion(from, delta, delta, quint64(me->timestamp()) * 1000);
    if (locked()) {
        QCursor::setPos(m_lockPos.toPoint());
        return true;
    }
    if (to != global) {                          // zamknięty: kursor z powrotem do okna
        QCursor::setPos(to.toPoint());
        return true;
    }
    return false;
}
