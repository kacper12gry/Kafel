#pragma once

#include <QHash>
#include <QIcon>
#include <QtWaylandCompositor/QWaylandCompositorExtensionTemplate>

#include "qwayland-server-xdg-toplevel-icon-v1.h"

class QWaylandXdgToplevel;

// Ikona tworzona przez program: nazwa z motywu i/lub obrazy (wl_shm) w kilku rozmiarach
class ToplevelIcon : public QtWaylandServer::xdg_toplevel_icon_v1
{
public:
    ToplevelIcon(wl_client *client, uint32_t id, int version) : QtWaylandServer::xdg_toplevel_icon_v1(client, id, version) {}
    QString name;
    QIcon pixels;            // obrazy z buforów (kopie – bufor programu może zniknąć)
    bool immutable = false;

protected:
    void xdg_toplevel_icon_v1_destroy(Resource *resource) override { wl_resource_destroy(resource->handle); }
    void xdg_toplevel_icon_v1_destroy_resource(Resource *) override { delete this; }
    void xdg_toplevel_icon_v1_set_name(Resource *resource, const QString &icon_name) override;
    void xdg_toplevel_icon_v1_add_buffer(Resource *resource, wl_resource *buffer, int32_t scale) override;
};

// Serwer xdg_toplevel_icon_manager_v1: ikona okna podana przez program (AppImage, gry ze Steama, Electron – bez
// pliku .desktop Kafel nie znałby ikony). Pasek zadań, Alt+Tab i lista okien biorą ją z WindowChrome.icon:
// nazwa z motywu albo image://icon/toplevel-icon:N (ToplevelIconManager::pixmap w IconProvider).
class ToplevelIconManager : public QWaylandCompositorExtensionTemplate<ToplevelIconManager>,
                            public QtWaylandServer::xdg_toplevel_icon_manager_v1
{
    Q_OBJECT
public:
    explicit ToplevelIconManager(QWaylandObject *container = nullptr);
    void initialize() override;
    static const struct wl_interface *interface() { return QtWaylandServer::xdg_toplevel_icon_manager_v1::interface(); }
    static QByteArray interfaceName() { return QtWaylandServer::xdg_toplevel_icon_manager_v1::interfaceName(); }

    // obraz ikony dla IconProvider („toplevel-icon:N”); pusty = brak
    static QPixmap pixmap(const QString &id, int size);

signals:
    // icon: nazwa z motywu albo „toplevel-icon:N”; pusty = ikona z pliku .desktop jak dotąd
    void iconChanged(QWaylandXdgToplevel *toplevel, const QString &icon);

protected:
    void xdg_toplevel_icon_manager_v1_bind_resource(Resource *resource) override;
    void xdg_toplevel_icon_manager_v1_destroy(Resource *resource) override;
    void xdg_toplevel_icon_manager_v1_create_icon(Resource *resource, uint32_t id) override;
    void xdg_toplevel_icon_manager_v1_set_icon(Resource *resource, wl_resource *toplevel, wl_resource *icon) override;

private:
    void use(QWaylandXdgToplevel *toplevel, const QString &id);     // poprzedni obraz tego okna nie jest już potrzebny
    QHash<QObject *, QString> m_used;
    static QHash<QString, QIcon> s_icons;
    static int s_next;
};
