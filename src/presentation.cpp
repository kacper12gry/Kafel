#include "framequeue.h"
#include "presentation.h"

#ifdef KAFEL_HAVE_KMS
#include "kms/kms.h"
#endif

#include <QGuiApplication>
#include <QQuickWindow>
#include <QScreen>
#include <QTimer>
#include <QtWaylandCompositor/QWaylandClient>
#include <QtWaylandCompositor/QWaylandCompositor>
#include <QtWaylandCompositor/QWaylandOutput>
#include <QtWaylandCompositor/QWaylandQuickItem>
#include <QtWaylandCompositor/QWaylandView>

#include <time.h>
#include <wayland-server-core.h>

namespace {
Presentation *g_instance = nullptr;
}

// ================= prośba =================

PresentationFeedback::PresentationFeedback(Presentation *owner, QWaylandSurface *surface, wl_client *client, uint32_t id,
                                           int version)
    : QtWaylandServer::wp_presentation_feedback(client, id, version), owner(owner), surface(surface),
      surfaceResource(surface ? surface->resource() : nullptr)
{
}

void PresentationFeedback::wp_presentation_feedback_destroy_resource(Resource *)
{
    if (owner) owner->feedbackGone(this);
    delete this;
}

// ================= menedżer =================

Presentation::Presentation(QWaylandObject *container) : QWaylandCompositorExtensionTemplate<Presentation>(container) {}

Presentation::~Presentation()
{
#ifdef KAFEL_HAVE_KMS
    Kms::setPageFlipHandler({});
#endif
    QMutexLocker lock(&m_lock);
    for (PresentationFeedback *f : std::as_const(m_feedbacks)) f->owner = nullptr;
    for (PresentationFeedback *f : std::as_const(m_doomed)) f->owner = nullptr;
    if (g_instance == this) g_instance = nullptr;
}

void Presentation::initialize()
{
    QWaylandCompositorExtensionTemplate::initialize();
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    if (!compositor) { qWarning("kafel: Presentation bez kompozytora"); return; }
    init(compositor->display(), qMin(2, QtWaylandServer::wp_presentation::interfaceVersion()));
    g_instance = this;
#ifdef KAFEL_HAVE_KMS
    Kms::setPageFlipHandler([](QScreen *screen, unsigned sequence, unsigned sec, unsigned usec, bool async) {
        if (g_instance) g_instance->pageFlipped(screen, sequence, sec, usec, async);
    });
#endif
}

void Presentation::wp_presentation_bind_resource(Resource *resource)
{
    send_clock_id(resource->handle, CLOCK_MONOTONIC);     // czas page flip z DRM – zegar monotoniczny
}

void Presentation::wp_presentation_destroy(Resource *resource) { wl_resource_destroy(resource->handle); }

void Presentation::wp_presentation_feedback(Resource *resource, wl_resource *surface, uint32_t callback)
{
    QWaylandSurface *s = QWaylandSurface::fromResource(surface);
    auto *f = new PresentationFeedback(this, s, resource->client(), callback, resource->version());
    if (!s) {
        discard(f);
        return;
    }
    {
        QMutexLocker lock(&m_lock);
        m_feedbacks.append(f);
    }
    // powierzchnia zniszczona – jej treść już się nie pokaże
    if (!s->property("kafelPresentationHooked").toBool()) {
        s->setProperty("kafelPresentationHooked", true);
        connect(s, &QWaylandSurface::surfaceDestroyed, this, [this, s] {
            QList<PresentationFeedback *> gone;
            {
                QMutexLocker lock(&m_lock);
                for (PresentationFeedback *x : std::as_const(m_feedbacks))
                    if (x->surface == s || x->surface.isNull()) gone << x;
                for (PresentationFeedback *x : std::as_const(gone)) m_feedbacks.removeAll(x);
            }
            for (PresentationFeedback *x : std::as_const(gone)) discard(x);
        });
    }
    hookWindows();
}

void Presentation::feedbackGone(PresentationFeedback *f)
{
    QMutexLocker lock(&m_lock);
    m_feedbacks.removeAll(f);
    m_doomed.remove(f);       // program zamknięty, zanim zniszczyliśmy obiekt sami
}

void Presentation::discard(PresentationFeedback *f)
{
    // Zniszczenie później – commit woła nas w trakcie obsługi żądań libwayland. Obiekt czeka w
    // m_doomed: gdy program się zamknie wcześniej, libwayland zniszczy go sam (feedbackGone zdejmie go z listy) –
    // dawniej odłożone wl_resource_destroy trafiało wtedy w zwolnioną pamięć (Kafel padał przy zamykaniu mpv).
    f->send_discarded();
    {
        QMutexLocker lock(&m_lock);
        m_doomed.insert(f);
    }
    if (!m_flushQueued) {
        m_flushQueued = true;
        QMetaObject::invokeMethod(this, &Presentation::flushDoomed, Qt::QueuedConnection);
    }
}

void Presentation::flushDoomed()
{
    m_flushQueued = false;
    QSet<PresentationFeedback *> doomed;
    {
        QMutexLocker lock(&m_lock);
        doomed.swap(m_doomed);
    }
    for (PresentationFeedback *f : std::as_const(doomed)) wl_resource_destroy(f->resource()->handle);
}

void Presentation::commitRequested(wl_resource *surface, quint64 number)
{
    if (!g_instance) return;
    QMutexLocker lock(&g_instance->m_lock);
    for (PresentationFeedback *f : std::as_const(g_instance->m_feedbacks))
        if (f->surfaceResource == surface && f->state == PresentationFeedback::Pending) {
            f->state = PresentationFeedback::Queued;
            f->commit = number;
        }
}

void Presentation::commitApplied(wl_resource *surface, quint64 number)
{
    if (!g_instance) return;
    QList<PresentationFeedback *> replaced;
    {
        QMutexLocker lock(&g_instance->m_lock);
        for (PresentationFeedback *f : std::as_const(g_instance->m_feedbacks)) {
            if (f->surfaceResource != surface) continue;
            if (f->state == PresentationFeedback::Committed) replaced << f;      // nowsza treść przed wyświetleniem
            else if (f->state == PresentationFeedback::Queued && f->commit <= number) f->state = PresentationFeedback::Committed;
        }
        for (PresentationFeedback *f : std::as_const(replaced)) g_instance->m_feedbacks.removeAll(f);
    }
    for (PresentationFeedback *f : std::as_const(replaced)) g_instance->discard(f);
}

void Presentation::hookWindows()
{
    for (QWindow *w : QGuiApplication::topLevelWindows())
        if (auto *qw = qobject_cast<QQuickWindow *>(w)) hookWindow(qw);
}

void Presentation::hookWindow(QQuickWindow *window)
{
    for (const QPointer<QQuickWindow> &h : std::as_const(m_hooked))
        if (h == window) return;
    m_hooked << window;
    // wątek renderowania (przy wstrzymanym wątku GUI w czasie synchronizacji) – bez kolejki
    connect(window, &QQuickWindow::beforeSynchronizing, this, [this, window] { latch(window); }, Qt::DirectConnection);
    connect(window, &QQuickWindow::frameSwapped, this, [this, window] { swapped(window); }, Qt::DirectConnection);
    connect(window, &QObject::destroyed, this, [this, window] {
        QMutexLocker lock(&m_lock);
        m_syncs.remove(window);
        for (auto it = m_flips.begin(); it != m_flips.end(); ++it)
            it->removeIf([](const Frame &f) { return f.window.isNull(); });      // w destroyed wskaźniki są już puste
    });
}

bool Presentation::shownIn(QWaylandSurface *surface, QQuickWindow *window) const
{
    if (!surface) return false;
    for (QWaylandView *v : surface->views()) {
        auto *item = qobject_cast<QWaylandQuickItem *>(v->renderObject());
        if (item && item->window() == window && item->isVisible()) return true;
    }
    return false;
}

void Presentation::latch(QQuickWindow *window)
{
    QMutexLocker lock(&m_lock);
    const quint64 frame = ++m_syncs[window];
    for (PresentationFeedback *f : std::as_const(m_feedbacks)) {
        if (f->state != PresentationFeedback::Committed || !shownIn(f->surface, window)) continue;
        f->state = PresentationFeedback::Latched;
        f->window = window;
        f->frame = frame;
    }
}

void Presentation::swapped(QQuickWindow *window)
{
    QScreen *screen = window->screen();
    quint64 frame;
    {
        QMutexLocker lock(&m_lock);
        frame = m_syncs.value(window);
#ifdef KAFEL_HAVE_KMS
        if (Kms::hasPageFlipEvents(screen)) {
            // klatka trafi na ekran z najbliższym page flip – czas poda sterownik
            m_flips[screen].append({ window, frame });
            return;
        }
#endif
    }
    // bez KMS (Kafel w oknie, tryb programowy): chwila zamiany buforów, bez gwarancji vsync
    timespec ts {};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    QPointer<QQuickWindow> w(window);
    const quint32 refresh = screen && screen->refreshRate() > 0 ? quint32(1e9 / screen->refreshRate()) : 0;
    QMetaObject::invokeMethod(this, [this, w, frame, ts, refresh] {
        if (w) present(w, frame, quint64(ts.tv_sec), quint32(ts.tv_nsec), refresh, 0, 0);
    }, Qt::QueuedConnection);
}

void Presentation::pageFlipped(QScreen *screen, unsigned sequence, unsigned sec, unsigned usec, bool async)
{
    Frame f;
    {
        QMutexLocker lock(&m_lock);
        auto it = m_flips.find(screen);
        if (it == m_flips.end() || it->isEmpty()) return;
        f = it->takeFirst();
    }
    const QPointer<QQuickWindow> w = f.window;
    const quint64 frame = f.frame;
    QMetaObject::invokeMethod(this, [this, w, frame, screen, sequence, sec, usec, async] {
        if (!w) return;
        const quint32 refresh = screen && QGuiApplication::screens().contains(screen) && screen->refreshRate() > 0
                                    ? quint32(1e9 / screen->refreshRate()) : 0;
        if (!async) FrameQueue::flipped(w, qint64(sec) * 1000000000 + qint64(usec) * 1000, refresh);
        // czas i numer vblank od sterownika, klatka na ekranie po zakończeniu page flip
        present(w, frame, sec, usec * 1000, refresh, sequence,
                (async ? 0u : quint32(QtWaylandServer::wp_presentation_feedback::kind_vsync)) | QtWaylandServer::wp_presentation_feedback::kind_hw_clock
                    | QtWaylandServer::wp_presentation_feedback::kind_hw_completion);
    }, Qt::QueuedConnection);
}

void Presentation::present(QQuickWindow *window, quint64 frame, quint64 sec, quint32 nsec, quint32 refreshNs, quint64 seq,
                           quint32 flags)
{
    QList<PresentationFeedback *> done;
    {
        QMutexLocker lock(&m_lock);
        for (PresentationFeedback *f : std::as_const(m_feedbacks))
            if (f->state == PresentationFeedback::Latched && f->window == window && f->frame <= frame) done << f;
        for (PresentationFeedback *f : std::as_const(done)) m_feedbacks.removeAll(f);
    }
    if (done.isEmpty()) return;
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    QWaylandOutput *output = nullptr;
    if (compositor)
        for (QWaylandOutput *o : compositor->outputs())
            if (o->window() == window) { output = o; break; }
    for (PresentationFeedback *f : std::as_const(done)) {
        wl_resource *res = f->resource()->handle;
        if (output && compositor)
            if (QWaylandClient *c = QWaylandClient::fromWlClient(compositor, wl_resource_get_client(res)))
                if (wl_resource *out = output->resourceForClient(c)) f->send_sync_output(res, out);
        f->send_presented(res, uint32_t(sec >> 32), uint32_t(sec), nsec, refreshNs, uint32_t(seq >> 32), uint32_t(seq),
                          flags);
        wl_resource_destroy(res);
    }
}
