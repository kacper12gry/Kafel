#include "restingwindows.h"

#include <QtWaylandCompositor/QWaylandCompositor>
#include <QtWaylandCompositor/QWaylandSurface>
#include <QtWaylandCompositor/QWaylandView>
#include <QtWaylandCompositor/private/qwaylandsurface_p.h>
#include <QtWaylandCompositor/private/qwaylandview_p.h>

#include <wayland-server-core.h>

RestingWindows::RestingWindows(QObject *parent) : QObject(parent)
{
    m_timer.setInterval(Interval);
    connect(&m_timer, &QTimer::timeout, this, [this] {
        for (auto it = m_windows.begin(); it != m_windows.end(); ++it) rest(it.key(), it.value());
    });
}

bool RestingWindows::isResting(const QList<QWaylandView *> &views)
{
    return !views.isEmpty() && QWaylandViewPrivate::get(views.first())->independentFrameCallback;
}

// Przy każdym sygnale od nowa: podpowierzchnie (wideo, przeglądarki) dochodzą i znikają
void RestingWindows::rest(QWaylandSurface *surface, QList<QPointer<QWaylandView>> &views)
{
    auto *d = QWaylandSurfacePrivate::get(surface);
    for (QWaylandView *v : std::as_const(d->views)) {
        QWaylandViewPrivate::get(v)->independentFrameCallback = true;       // Qt pomija je po klatce ekranu
        if (!views.contains(v)) views.append(v);
    }
    surface->sendFrameCallbacks();
    for (const QPointer<QWaylandSurface> &child : std::as_const(d->subsurfaceChildren))
        if (child) rest(child, views);
}

void RestingWindows::set(QWaylandSurface *surface, bool resting)
{
    if (!surface || m_windows.contains(surface) == resting) return;
    if (resting) {
        connect(surface, &QObject::destroyed, this, [this, surface] { m_windows.remove(surface); if (m_windows.isEmpty()) m_timer.stop(); });
        rest(surface, m_windows[surface]);
        if (!m_timer.isActive()) m_timer.start();
        return;
    }
    disconnect(surface, &QObject::destroyed, this, nullptr);
    const auto views = m_windows.take(surface);
    for (const QPointer<QWaylandView> &v : views) {
        if (!v) continue;
        QWaylandViewPrivate::get(v)->independentFrameCallback = false;
        if (v->surface()) v->surface()->sendFrameCallbacks();               // świeża treść od razu, bez czekania na klatkę ekranu
    }
    if (surface->compositor()) wl_display_flush_clients(surface->compositor()->display());
    if (m_windows.isEmpty()) m_timer.stop();
}
