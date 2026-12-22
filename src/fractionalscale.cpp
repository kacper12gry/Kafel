#include "fractionalscale.h"

#include <QCursor>
#include <QGuiApplication>
#include <QQuickWindow>
#include <QScreen>
#include <QtWaylandCompositor/QWaylandCompositor>
#include <QtWaylandCompositor/QWaylandView>
#include <cmath>

FractionalScaleSurface::FractionalScaleSurface(FractionalScale *owner, wl_client *client, uint32_t id, int version,
                                               QWaylandSurface *surface)
    : QtWaylandServer::wp_fractional_scale_v1(client, id, version), m_owner(owner), m_surface(surface)
{
}

void FractionalScaleSurface::sendScale(uint32_t scale120)
{
    if (scale120 == m_sent) return;
    m_sent = scale120;
    send_preferred_scale(scale120);
}

void FractionalScaleSurface::wp_fractional_scale_v1_destroy(Resource *resource) { wl_resource_destroy(resource->handle); }

void FractionalScaleSurface::wp_fractional_scale_v1_destroy_resource(Resource *)
{
    m_owner->remove(this);
    delete this;
}

FractionalScale::FractionalScale(QWaylandObject *container)
    : QWaylandCompositorExtensionTemplate<FractionalScale>(container)
{
}

void FractionalScale::initialize()
{
    QWaylandCompositorExtensionTemplate::initialize();
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    if (!compositor) { qWarning("kafel: FractionalScale bez kompozytora"); return; }
    init(compositor->display(), 1);
    // po obsłudze zdarzenia: okna Kafla mają już nową skalę
    m_later.setSingleShot(true);
    connect(&m_later, &QTimer::timeout, this, &FractionalScale::update);
    const auto later = [this] { m_later.start(0); };
    connect(qGuiApp, &QGuiApplication::primaryScreenChanged, this, later);
    auto watch = [this, later](QScreen *s) { connect(s, &QScreen::geometryChanged, this, later); };
    for (QScreen *s : QGuiApplication::screens()) watch(s);
    connect(qGuiApp, &QGuiApplication::screenAdded, this, watch);
}

void FractionalScale::update() { for (FractionalScaleSurface *f : std::as_const(m_surfaces)) send(f); }

void FractionalScale::send(FractionalScaleSurface *f)
{
    // widoczny element powierzchni (kursor programu ma element na każdym ekranie), inaczej pierwszy
    QQuickItem *item = nullptr;
    if (f->surface())
        for (QWaylandView *v : f->surface()->views())
            if (auto *i = qobject_cast<QQuickItem *>(v->renderObject()); i && i->window() && (!item || (!item->isVisible() && i->isVisible()))) item = i;
    if (item != f->item) {
        if (f->item) disconnect(f->item, nullptr, &m_later, nullptr);
        f->item = item;
        if (item) {
            connect(item, &QQuickItem::windowChanged, &m_later, [this] { m_later.start(0); });
            connect(item, &QQuickItem::visibleChanged, &m_later, [this] { m_later.start(0); });
        }
    }
    qreal scale = 0;
    if (item) scale = item->window()->devicePixelRatio();
    else if (const QScreen *s = QGuiApplication::screenAt(QCursor::pos())) scale = s->devicePixelRatio();
    else if (const QScreen *s = QGuiApplication::primaryScreen()) scale = s->devicePixelRatio();
    // protokół: licznik ułamka o mianowniku 120 (125 % = 150)
    f->sendScale(uint32_t(std::lround(qBound(1.0, scale, 4.0) * 120.0)));
}

void FractionalScale::wp_fractional_scale_manager_v1_destroy(Resource *resource) { wl_resource_destroy(resource->handle); }

void FractionalScale::wp_fractional_scale_manager_v1_get_fractional_scale(Resource *resource, uint32_t id, wl_resource *surface)
{
    auto *s = QWaylandSurface::fromResource(surface);
    if (!s) return;
    for (FractionalScaleSurface *f : std::as_const(m_surfaces)) {
        if (f->surface() == s) {
            wl_resource_post_error(resource->handle, error_fractional_scale_exists, "powierzchnia ma już skalę ułamkową");
            return;
        }
    }
    auto *f = new FractionalScaleSurface(this, resource->client(), id, resource->version(), s);
    m_surfaces.append(f);
    connect(s, &QWaylandSurface::hasContentChanged, &m_later, [this] { m_later.start(0); });
    send(f);                       // od razu – program rysuje pierwszą klatkę już w dobrej skali
}
