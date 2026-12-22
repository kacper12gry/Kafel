#include "fractionalscale.h"

#include <QGuiApplication>
#include <QScreen>
#include <QtWaylandCompositor/QWaylandCompositor>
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
    // skala, w której Kafel naprawdę rysuje (QT_SCALE_FACTOR × skala ekranu) – bufor programu 1:1 z pikselami
    auto follow = [this] { if (const QScreen *s = QGuiApplication::primaryScreen()) setScale(s->devicePixelRatio()); };
    follow();
    connect(qGuiApp, &QGuiApplication::primaryScreenChanged, this, follow);
    // zmiana skali w trakcie sesji zmienia rozmiar logiczny ekranu
    auto watch = [this, follow](QScreen *s) { connect(s, &QScreen::geometryChanged, this, follow); };
    for (QScreen *s : QGuiApplication::screens()) watch(s);
    connect(qGuiApp, &QGuiApplication::screenAdded, this, watch);
}

uint32_t FractionalScale::scale120() const
{
    // protokół: licznik ułamka o mianowniku 120 (125 % = 150)
    return uint32_t(std::lround(qBound(1.0, m_scale, 4.0) * 120.0));
}

void FractionalScale::setScale(qreal s)
{
    if (qFuzzyCompare(s, m_scale)) return;
    m_scale = s;
    emit scaleChanged();
    for (FractionalScaleSurface *f : std::as_const(m_surfaces)) f->sendScale(scale120());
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
    f->sendScale(scale120());      // od razu – program rysuje pierwszą klatkę już w dobrej skali
}
