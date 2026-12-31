#include "framequeue.h"
#include "presentation.h"
#include "restingwindows.h"

#include <QQuickWindow>
#include <QtWaylandCompositor/QWaylandCompositor>
#include <QtWaylandCompositor/QWaylandQuickItem>
#include <QtWaylandCompositor/QWaylandView>
#include <QtWaylandCompositor/private/qwaylandquicksurface_p.h>
#include <QtWaylandCompositor/private/qwlclientbuffer_p.h>

#include <algorithm>
#include <cstring>
#include <time.h>
#include <wayland-server-core.h>

namespace {
FrameQueue *g_instance = nullptr;

qint64 nowNs()
{
    timespec ts {};
    clock_gettime(CLOCK_MONOTONIC, &ts);                // ten sam zegar co wp_presentation.clock_id
    return qint64(ts.tv_sec) * 1000000000 + ts.tv_nsec;
}
}

// ================= powierzchnia z kolejką =================

class FrameSurface : public QWaylandQuickSurface
{
public:
    FrameSurface();
};

class FrameSurfacePrivate : public QWaylandQuickSurfacePrivate
{
public:
    using State = decltype(QWaylandSurfacePrivate::pending);
    struct Constraint { bool set = false, wait = false; qint64 time = 0; };      // time 0 = bez czasu
    struct Update { State state; Constraint c; quint64 number = 0; };

    static FrameSurfacePrivate *of(wl_resource *surface)
    {
        QWaylandSurface *s = QWaylandSurface::fromResource(surface);
        return s ? dynamic_cast<FrameSurfacePrivate *>(QWaylandSurfacePrivate::get(s)) : nullptr;
    }
    ~FrameSurfacePrivate() override { drop(); }

    // Okno, którego rytm obowiązuje: pierwszy widoczny widok (powierzchnia na granicy ekranów jest w dwóch oknach)
    QQuickWindow *window() const
    {
        for (QWaylandView *v : views) {
            auto *item = qobject_cast<QWaylandQuickItem *>(v->renderObject());
            if (item && item->window() && item->isVisible() && item->window()->isExposed()) return item->window();
        }
        return nullptr;
    }
    qint64 hiddenNs() const { return qint64(RestingWindows::isResting(views) ? RestingWindows::Interval : FrameQueue::Hidden) * 1000000; }
    bool ready(const Update &u, qint64 now) const
    {
        // synchroniczna wl_subsurface idzie za rodzicem – ograniczeń nie ma
        if (subsurface && !(FrameQueue::instance() && FrameQueue::instance()->isDesync(subsurface->resource()->handle))) return true;
        if (u.c.wait && barrier) return false;
        return !u.c.time || !FrameQueue::instance() || FrameQueue::instance()->releaseTime(const_cast<FrameSurfacePrivate *>(this), u.c.time) <= now;
    }
    void apply(const Constraint &c, quint64 number)
    {
        QWaylandSurfacePrivate::surface_commit(resource());
        Presentation::commitApplied(resource()->handle, number);
        if (c.set && FrameQueue::instance()) FrameQueue::instance()->barrierSet(this);
    }
    void advance()
    {
        const qint64 now = nowNs();
        while (!queue.isEmpty() && ready(queue.first(), now)) {
            Update u = queue.takeFirst();
            std::swap(pending, u.state);                // to, co program zdążył ustawić na później, wraca po commicie
            apply(u.c, u.number);
            pending = u.state;
        }
    }
    void drop()
    {
        if (dropped) return;
        dropped = true;
        if (FrameQueue *q = FrameQueue::instance()) q->gone(this);
        for (Update &u : queue)                         // bufor z kolejki wraca do programu
            if (auto *b = u.state.buffer.hasBuffer() ? getBuffer(u.state.buffer.wl_buffer()) : nullptr) { QRegion none; b->setCommitted(none); }
        queue.clear();
    }

    QList<Update> queue;
    Constraint next;                                    // do najbliższego commit
    quint64 commits = 0;
    bool barrier = false, hasFifo = false, hasTimer = false, dropped = false;
    qint64 barrierAt = 0;

protected:
    void surface_commit(Resource *res) override
    {
        const Constraint c = std::exchange(next, {});
        const quint64 number = ++commits;
        Presentation::commitRequested(res->handle, number);
        Update u { {}, c, number };
        if (queue.isEmpty() && ready(u, nowNs())) { apply(c, number); return; }
        u.state = pending;
        // jak po commicie w Qt: reszta stanu (skala, wycinek, regiony) obowiązuje dalej
        pending.buffer = QWaylandBufferRef();
        pending.offset = QPoint();
        pending.newlyAttached = false;
        pending.surfaceDamage = QRegion();
        pending.bufferDamage = QRegion();
        queue.append(std::move(u));
        if (FrameQueue *q = FrameQueue::instance()) q->waiting(this);
    }
    void surface_destroy_resource(Resource *res) override
    {
        drop();
        QWaylandSurfacePrivate::surface_destroy_resource(res);
    }
};

FrameSurface::FrameSurface() : QWaylandQuickSurface(*new FrameSurfacePrivate) {}

// ================= obiekty programu =================

namespace {
class Fifo : public QtWaylandServer::wp_fifo_v1
{
public:
    Fifo(QWaylandSurface *s, wl_client *client, uint32_t id, int version) : QtWaylandServer::wp_fifo_v1(client, id, version), surface(s) {}
    QPointer<QWaylandSurface> surface;
    FrameSurfacePrivate *priv() const { return surface && surface->resource() ? FrameSurfacePrivate::of(surface->resource()) : nullptr; }

protected:
    FrameSurfacePrivate *alive(Resource *r)
    {
        FrameSurfacePrivate *p = priv();
        if (!p) wl_resource_post_error(r->handle, error_surface_destroyed, "powierzchnia już nie istnieje");
        return p;
    }
    void wp_fifo_v1_set_barrier(Resource *r) override { if (auto *p = alive(r)) p->next.set = true; }
    void wp_fifo_v1_wait_barrier(Resource *r) override { if (auto *p = alive(r)) p->next.wait = true; }
    void wp_fifo_v1_destroy(Resource *r) override { wl_resource_destroy(r->handle); }
    void wp_fifo_v1_destroy_resource(Resource *) override
    {
        if (auto *p = priv()) p->hasFifo = false;
        delete this;
    }
};

class CommitTimer : public QtWaylandServer::wp_commit_timer_v1
{
public:
    CommitTimer(QWaylandSurface *s, wl_client *client, uint32_t id, int version) : QtWaylandServer::wp_commit_timer_v1(client, id, version), surface(s) {}
    QPointer<QWaylandSurface> surface;
    FrameSurfacePrivate *priv() const { return surface && surface->resource() ? FrameSurfacePrivate::of(surface->resource()) : nullptr; }

protected:
    void wp_commit_timer_v1_set_timestamp(Resource *r, uint32_t hi, uint32_t lo, uint32_t nsec) override
    {
        FrameSurfacePrivate *p = priv();
        if (!p) { wl_resource_post_error(r->handle, error_surface_destroyed, "powierzchnia już nie istnieje"); return; }
        if (nsec >= 1000000000u) { wl_resource_post_error(r->handle, error_invalid_timestamp, "nanosekundy poza zakresem"); return; }
        if (p->next.time) { wl_resource_post_error(r->handle, error_timestamp_exists, "czas już podany"); return; }
        const quint64 sec = quint64(hi) << 32 | lo;
        // dalej niż sto lat to i tak „nigdy” – bez przepełnienia
        p->next.time = qMax<qint64>(1, qint64(qMin<quint64>(sec, 3155760000ull)) * 1000000000 + nsec);
    }
    void wp_commit_timer_v1_destroy(Resource *r) override { wl_resource_destroy(r->handle); }
    void wp_commit_timer_v1_destroy_resource(Resource *) override
    {
        if (auto *p = priv()) p->hasTimer = false;
        delete this;
    }
};
}

// ================= menedżer =================

FrameQueue::FrameQueue(QWaylandObject *container) : QWaylandCompositorExtensionTemplate<FrameQueue>(container)
{
    m_timer.setSingleShot(true);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &FrameQueue::process);
}

FrameQueue::~FrameQueue()
{
    if (m_logger) wl_protocol_logger_destroy(m_logger);
    if (g_instance == this) g_instance = nullptr;
}

FrameQueue *FrameQueue::instance() { return g_instance; }

void FrameQueue::initialize()
{
    QWaylandCompositorExtensionTemplate::initialize();
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    if (!compositor) { qWarning("kafel: FrameQueue bez kompozytora"); return; }
    g_instance = this;
    connect(compositor, &QWaylandCompositor::surfaceRequested, this, [compositor](QWaylandClient *client, uint id, int version) {
        (new FrameSurface)->initialize(compositor, client, id, version);
    });
    m_logger = wl_display_add_protocol_logger(compositor->display(), &FrameQueue::protocolLogger, this);
    QtWaylandServer::wp_fifo_manager_v1::init(compositor->display(), 1);
    QtWaylandServer::wp_commit_timing_manager_v1::init(compositor->display(), 1);
}

// Qt nie mówi, czy wl_subsurface jest synchroniczna
void FrameQueue::protocolLogger(void *data, wl_protocol_logger_type type, const wl_protocol_logger_message *msg)
{
    if (type != WL_PROTOCOL_LOGGER_REQUEST || !msg->resource || std::strcmp(wl_resource_get_class(msg->resource), "wl_subsurface") != 0) return;
    auto *self = static_cast<FrameQueue *>(data);
    const char *name = msg->message->name;
    if (!std::strcmp(name, "set_sync")) self->m_desync.remove(msg->resource);
    else if (!std::strcmp(name, "set_desync") && !self->m_desync.contains(msg->resource)) {
        self->m_desync.insert(msg->resource);
        struct Gone { wl_listener l; };
        auto *g = new Gone;
        g->l.notify = [](wl_listener *l, void *res) {
            if (g_instance) g_instance->m_desync.remove(static_cast<wl_resource *>(res));
            delete reinterpret_cast<Gone *>(l);
        };
        wl_resource_add_destroy_listener(msg->resource, &g->l);
    }
}

void FrameQueue::wp_fifo_manager_v1_destroy(QtWaylandServer::wp_fifo_manager_v1::Resource *r) { wl_resource_destroy(r->handle); }
void FrameQueue::wp_commit_timing_manager_v1_destroy(QtWaylandServer::wp_commit_timing_manager_v1::Resource *r) { wl_resource_destroy(r->handle); }

void FrameQueue::wp_fifo_manager_v1_get_fifo(QtWaylandServer::wp_fifo_manager_v1::Resource *r, uint32_t id, wl_resource *surface)
{
    FrameSurfacePrivate *p = FrameSurfacePrivate::of(surface);
    if (p && p->hasFifo) { wl_resource_post_error(r->handle, QtWaylandServer::wp_fifo_manager_v1::error_already_exists, "powierzchnia ma już wp_fifo"); return; }
    if (p) p->hasFifo = true;
    new Fifo(QWaylandSurface::fromResource(surface), r->client(), id, r->version());
}

void FrameQueue::wp_commit_timing_manager_v1_get_timer(QtWaylandServer::wp_commit_timing_manager_v1::Resource *r, uint32_t id, wl_resource *surface)
{
    FrameSurfacePrivate *p = FrameSurfacePrivate::of(surface);
    if (p && p->hasTimer) { wl_resource_post_error(r->handle, QtWaylandServer::wp_commit_timing_manager_v1::error_commit_timer_exists, "powierzchnia ma już wp_commit_timer"); return; }
    if (p) p->hasTimer = true;
    new CommitTimer(QWaylandSurface::fromResource(surface), r->client(), id, r->version());
}

// ================= bariery i czas =================

void FrameQueue::hookWindow(QQuickWindow *window)
{
    if (m_hooked.contains(window)) return;
    m_hooked.insert(window);
    connect(window, &QQuickWindow::beforeSynchronizing, this, [this, window] { latch(window); }, Qt::DirectConnection);
    connect(window, &QObject::destroyed, this, [this, window] { m_hooked.remove(window); m_vblanks.remove(window); });
}

void FrameQueue::barrierSet(FrameSurfacePrivate *s)
{
    s->barrier = true;
    s->barrierAt = nowNs();
    m_barriers.insert(s);
    if (QQuickWindow *w = s->window()) {
        hookWindow(w);
        w->update();                                    // commit bez nowej treści też musi doczekać się klatki
    }
    schedule();
}

void FrameQueue::latch(QQuickWindow *window)
{
    bool any = false;
    for (auto it = m_barriers.begin(); it != m_barriers.end();) {
        if ((*it)->window() != window) { ++it; continue; }
        (*it)->barrier = false;
        any |= !(*it)->queue.isEmpty();
        it = m_barriers.erase(it);
    }
    if (any) QMetaObject::invokeMethod(this, &FrameQueue::process, Qt::QueuedConnection);
}

void FrameQueue::waiting(FrameSurfacePrivate *s)
{
    m_waiting.insert(s);
    schedule();
}

void FrameQueue::gone(FrameSurfacePrivate *s)
{
    m_barriers.remove(s);
    m_waiting.remove(s);
}

void FrameQueue::process()
{
    const qint64 now = nowNs();
    for (auto it = m_barriers.begin(); it != m_barriers.end();)
        if (now - (*it)->barrierAt >= (*it)->hiddenNs()) { (*it)->barrier = false; it = m_barriers.erase(it); } else ++it;
    const QSet<FrameSurfacePrivate *> todo = m_waiting;
    for (FrameSurfacePrivate *s : todo) {
        if (!m_waiting.contains(s)) continue;           // zniszczona przy okazji poprzedniej
        s->advance();
        if (s->queue.isEmpty()) m_waiting.remove(s);
    }
    schedule();
}

// Budzik na najbliższy czas: treść z podanym czasem albo bariera niewidocznej powierzchni
void FrameQueue::schedule()
{
    qint64 next = -1;
    const auto sooner = [&next](qint64 t) { if (next < 0 || t < next) next = t; };
    for (FrameSurfacePrivate *s : std::as_const(m_waiting)) {
        if (s->queue.isEmpty()) continue;
        const auto &c = s->queue.first().c;
        if (c.wait && s->barrier) sooner(s->barrierAt + s->hiddenNs());
        else sooner(c.time ? releaseTime(s, c.time) : 0);
    }
    if (next < 0) { m_timer.stop(); return; }
    m_timer.start(int(std::clamp<qint64>((next - nowNs() + 999999) / 1000000, 0, 60000)));
}

void FrameQueue::flipped(QQuickWindow *window, qint64 ns, qint64 refresh)
{
    if (g_instance && refresh > 0) g_instance->m_vblanks.insert(window, { ns, refresh });
}

qint64 FrameQueue::releaseTime(FrameSurfacePrivate *s, qint64 target) const
{
    const Vblank v = m_vblanks.value(s->window());
    if (!v.refresh || target <= v.at) return target;    // rytm nieznany (Kafel w oknie, pierwsza klatka): dokładnie o czasie
    constexpr qint64 slack = 500000;                    // czas programu liczony z naszych vblanków bywa o ułamek ms późniejszy
    const qint64 periods = (target - slack - v.at + v.refresh - 1) / v.refresh;
    return v.at + (periods - 1) * v.refresh + slack;
}
