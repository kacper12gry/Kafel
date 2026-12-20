#pragma once

#include <QList>
#include <QPointer>
#include <QtWaylandCompositor/QWaylandCompositorExtensionTemplate>
#include <QtWaylandCompositor/QWaylandSurface>

#include "qwayland-server-fractional-scale-v1.h"

class FractionalScale;

class FractionalScaleSurface : public QtWaylandServer::wp_fractional_scale_v1
{
public:
    FractionalScaleSurface(FractionalScale *owner, wl_client *client, uint32_t id, int version, QWaylandSurface *surface);
    QWaylandSurface *surface() const { return m_surface; }
    void sendScale(uint32_t scale120);

protected:
    void wp_fractional_scale_v1_destroy(Resource *resource) override;
    void wp_fractional_scale_v1_destroy_resource(Resource *resource) override;

private:
    FractionalScale *m_owner;
    QPointer<QWaylandSurface> m_surface;
    uint32_t m_sent = 0;
};

// Serwer wp_fractional_scale_manager_v1: przy skali 125 % czy 150 % programy (GTK 4, Qt 6, Firefox, Chromium)
// rysują bufor dokładnie w pikselach ekranu i podają rozmiar logiczny przez wp_viewporter – ostro, bez rysowania
// w skali całkowitej (wl_output) i zmniejszania przez Kafla. Skala ta sama na wszystkich ekranach.
class FractionalScale : public QWaylandCompositorExtensionTemplate<FractionalScale>,
                        public QtWaylandServer::wp_fractional_scale_manager_v1
{
    Q_OBJECT
    Q_PROPERTY(qreal scale READ scale NOTIFY scaleChanged)     // ze skali ekranu Kafla
public:
    explicit FractionalScale(QWaylandObject *container = nullptr);
    void initialize() override;
    static const struct wl_interface *interface() { return QtWaylandServer::wp_fractional_scale_manager_v1::interface(); }
    static QByteArray interfaceName() { return QtWaylandServer::wp_fractional_scale_manager_v1::interfaceName(); }

    qreal scale() const { return m_scale; }
    void setScale(qreal s);
    uint32_t scale120() const;

    void remove(FractionalScaleSurface *s) { m_surfaces.removeAll(s); }

signals:
    void scaleChanged();

protected:
    void wp_fractional_scale_manager_v1_destroy(Resource *resource) override;
    void wp_fractional_scale_manager_v1_get_fractional_scale(Resource *resource, uint32_t id, wl_resource *surface) override;

private:
    QList<FractionalScaleSurface *> m_surfaces;
    qreal m_scale = 1.0;
};
