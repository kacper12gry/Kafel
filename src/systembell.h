#pragma once

#include <QtWaylandCompositor/QWaylandCompositorExtensionTemplate>
#include <QtWaylandCompositor/QWaylandSurface>

#include "qwayland-server-xdg-system-bell-v1.h"

// Serwer xdg_system_bell_v1: dzwonek terminala / GTK 4 („nie da się”, koniec polecenia w tle). Kafel nie gra
// dźwięku – okno w tle prosi o uwagę (pasek zadań), aktywne mignie ramką.
class SystemBell : public QWaylandCompositorExtensionTemplate<SystemBell>, public QtWaylandServer::xdg_system_bell_v1
{
    Q_OBJECT
public:
    explicit SystemBell(QWaylandObject *container = nullptr);
    void initialize() override;
    static const struct wl_interface *interface() { return QtWaylandServer::xdg_system_bell_v1::interface(); }
    static QByteArray interfaceName() { return QtWaylandServer::xdg_system_bell_v1::interfaceName(); }

signals:
    void rang(QWaylandSurface *surface);       // nullptr = dzwonek bez okna

protected:
    void xdg_system_bell_v1_destroy(Resource *resource) override;
    void xdg_system_bell_v1_ring(Resource *resource, wl_resource *surface) override;
};
