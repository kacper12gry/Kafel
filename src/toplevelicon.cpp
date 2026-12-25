#include "toplevelicon.h"

#include <QImage>
#include <QPixmap>
#include <QtWaylandCompositor/QWaylandCompositor>
#include <QtWaylandCompositor/QWaylandXdgToplevel>

#include <wayland-server-core.h>
#include <wayland-server-protocol.h>

QHash<QString, QIcon> ToplevelIconManager::s_icons;
int ToplevelIconManager::s_next = 1;

void ToplevelIcon::xdg_toplevel_icon_v1_set_name(Resource *resource, const QString &icon_name)
{
    if (immutable) { wl_resource_post_error(resource->handle, error_immutable, "ikona już przypisana do okna"); return; }
    name = icon_name;
}

void ToplevelIcon::xdg_toplevel_icon_v1_add_buffer(Resource *resource, wl_resource *buffer, int32_t scale)
{
    if (immutable) { wl_resource_post_error(resource->handle, error_immutable, "ikona już przypisana do okna"); return; }
    wl_shm_buffer *shm = wl_shm_buffer_get(buffer);
    if (!shm) { wl_resource_post_error(resource->handle, error_invalid_buffer, "ikona musi być w wl_shm"); return; }
    const int w = wl_shm_buffer_get_width(shm), h = wl_shm_buffer_get_height(shm);
    const uint32_t format = wl_shm_buffer_get_format(shm);
    if (w != h || w <= 0 || w > 1024) { wl_resource_post_error(resource->handle, error_invalid_buffer, "ikona musi być kwadratowa"); return; }
    if (format != WL_SHM_FORMAT_ARGB8888 && format != WL_SHM_FORMAT_XRGB8888) {
        wl_resource_post_error(resource->handle, error_invalid_buffer, "ikona w formacie ARGB8888/XRGB8888");
        return;
    }
    // kopia od razu – program może potem bufor zniszczyć
    wl_shm_buffer_begin_access(shm);
    const QImage view(static_cast<const uchar *>(wl_shm_buffer_get_data(shm)), w, h, wl_shm_buffer_get_stride(shm),
                      format == WL_SHM_FORMAT_ARGB8888 ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32);
    QPixmap pm = QPixmap::fromImage(view.copy());
    wl_shm_buffer_end_access(shm);
    pm.setDevicePixelRatio(qMax(1, scale));
    pixels.addPixmap(pm);
}

ToplevelIconManager::ToplevelIconManager(QWaylandObject *container)
    : QWaylandCompositorExtensionTemplate<ToplevelIconManager>(container)
{
}

void ToplevelIconManager::initialize()
{
    QWaylandCompositorExtensionTemplate::initialize();
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    if (!compositor) { qWarning("kafel: ToplevelIconManager bez kompozytora"); return; }
    init(compositor->display(), 1);
}

void ToplevelIconManager::xdg_toplevel_icon_manager_v1_bind_resource(Resource *resource)
{
    // rozmiary, w których pokazujemy ikony okien: pasek zadań (24), Alt+Tab, lista okien, ekran Start
    for (int s : { 24, 32, 48, 64 }) send_icon_size(resource->handle, s);
    send_done(resource->handle);
}

void ToplevelIconManager::xdg_toplevel_icon_manager_v1_destroy(Resource *resource) { wl_resource_destroy(resource->handle); }

void ToplevelIconManager::xdg_toplevel_icon_manager_v1_create_icon(Resource *resource, uint32_t id)
{
    new ToplevelIcon(resource->client(), id, resource->version());
}

void ToplevelIconManager::xdg_toplevel_icon_manager_v1_set_icon(Resource *, wl_resource *toplevel, wl_resource *icon)
{
    QWaylandXdgToplevel *t = QWaylandXdgToplevel::fromResource(toplevel);
    if (!t) return;
    QString result, image;
    if (icon) {
        auto *r = QtWaylandServer::xdg_toplevel_icon_v1::Resource::fromResource(icon);
        auto *ic = r ? static_cast<ToplevelIcon *>(r->xdg_toplevel_icon_v1_object) : nullptr;
        if (ic) {
            ic->immutable = true;
            // nazwa z motywu, gdy motyw ją ma; inaczej obrazy od programu
            if (!ic->name.isEmpty() && QIcon::hasThemeIcon(ic->name)) {
                result = ic->name;
            } else if (!ic->pixels.isNull()) {
                result = QStringLiteral("toplevel-icon:%1").arg(s_next++);
                s_icons.insert(result, ic->pixels);
                image = result;
            } else if (!ic->name.isEmpty()) {
                result = ic->name;
            }
        }
    }
    emit iconChanged(t, result);
    use(t, image);
}

void ToplevelIconManager::use(QWaylandXdgToplevel *toplevel, const QString &id)
{
    if (!m_used.contains(toplevel))
        connect(toplevel, &QObject::destroyed, this, [this](QObject *t) { s_icons.remove(m_used.take(t)); });
    s_icons.remove(m_used.value(toplevel));
    m_used.insert(toplevel, id);
}

QPixmap ToplevelIconManager::pixmap(const QString &id, int size)
{
    const auto it = s_icons.constFind(id);
    if (it == s_icons.constEnd()) return {};
    return it->pixmap(QSize(size, size));
}
