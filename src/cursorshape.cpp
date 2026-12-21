#include "cursorshape.h"
#include "tablet.h"

#include <QtWaylandCompositor/QWaylandClient>
#include <QtWaylandCompositor/QWaylandCompositor>
#include <QtWaylandCompositor/QWaylandSeat>
#include <QtWaylandCompositor/QWaylandSurface>
#include <QtWaylandCompositor/QWaylandView>

CursorShapeDevice::CursorShapeDevice(CursorShape *owner, wl_client *client, uint32_t id, int version)
    : QtWaylandServer::wp_cursor_shape_device_v1(client, id, version), m_owner(owner), m_client(client)
{
}

void CursorShapeDevice::wp_cursor_shape_device_v1_set_shape(Resource *resource, uint32_t, uint32_t shape)
{
    if (CursorShape::toQt(shape) < 0) {
        wl_resource_post_error(resource->handle, error_invalid_shape, "nieznany kształt kursora %u", shape);
        return;
    }
    m_owner->setShape(m_client, shape);
}

void CursorShapeDevice::wp_cursor_shape_device_v1_destroy(Resource *resource) { wl_resource_destroy(resource->handle); }

void CursorShapeDevice::wp_cursor_shape_device_v1_destroy_resource(Resource *) { delete this; }

CursorShape::CursorShape(QWaylandObject *container) : QWaylandCompositorExtensionTemplate<CursorShape>(container) {}

void CursorShape::initialize()
{
    QWaylandCompositorExtensionTemplate::initialize();
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    if (!compositor) { qWarning("kafel: CursorShape bez kompozytora"); return; }
    init(compositor->display(), qMin(2, QtWaylandServer::wp_cursor_shape_manager_v1::interfaceVersion()));
    hook();
}

void CursorShape::hook()
{
    if (m_hooked) return;
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    QWaylandSeat *seat = compositor ? compositor->defaultSeat() : nullptr;
    if (!seat) return;
    m_hooked = true;
    connect(seat, &QWaylandSeat::mouseFocusChanged, this, &CursorShape::refresh);
    // własna powierzchnia kursora: program wraca do rysowania kursora sam
    connect(seat, &QWaylandSeat::cursorSurfaceRequested, this, &CursorShape::cursorRequested);
}

void CursorShape::watch(wl_client *client)
{
    if (m_watched.contains(client)) return;
    // program zamknięty: jego kursor znika (ten sam adres wl_client może dostać nowy program)
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    QWaylandClient *c = QWaylandClient::fromWlClient(compositor, client);
    if (!c) return;
    m_watched.insert(client);
    connect(c, &QObject::destroyed, this, [this, client] {
        m_watched.remove(client);
        m_shapes.remove(client);
        m_cursors.remove(client);
        refresh();
    }, Qt::SingleShotConnection);
}

void CursorShape::cursorRequested(QWaylandSurface *surface, int x, int y, QWaylandClient *client)
{
    if (!client) return;
    wl_client *c = client->client();
    watch(c);
    m_shapes.remove(c);
    m_cursors.insert(c, { surface, QPoint(x, y) });
    if (surface) connect(surface, &QWaylandSurface::surfaceDestroyed, this, &CursorShape::refresh, Qt::UniqueConnection);
    refresh();
}

wl_client *CursorShape::focusClient() const
{
    // rysik nad programem z zwp_tablet_v2 – kształt ustawiony dla rysika (get_tablet_tool_v2)
    if (TabletManager *t = TabletManager::instance(); t && t->focusClient()) return t->focusClient();
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    QWaylandSeat *seat = compositor ? compositor->defaultSeat() : nullptr;
    QWaylandView *v = seat ? seat->mouseFocus() : nullptr;
    QWaylandSurface *s = v ? v->surface() : nullptr;
    return s && s->client() ? s->client()->client() : nullptr;
}

void CursorShape::refresh()
{
    wl_client *c = focusClient();
    const int s = c ? m_shapes.value(c, -1) : -1;
    if (s != m_shape) {
        m_shape = s;
        emit shapeChanged();
    }
    const auto it = c ? m_cursors.constFind(c) : m_cursors.constEnd();
    const bool has = it != m_cursors.constEnd();
    QWaylandSurface *surface = has ? it->surface.data() : nullptr;
    const QPoint hot = has ? it->hotspot : QPoint();
    if (has == m_hasCursor && surface == m_surface && hot == m_hotspot) return;
    m_hasCursor = has;
    m_surface = surface;
    m_hotspot = hot;
    emit cursorChanged();
}

void CursorShape::setShape(wl_client *client, uint32_t shape)
{
    watch(client);
    m_shapes.insert(client, toQt(shape));
    refresh();
}

void CursorShape::wp_cursor_shape_manager_v1_destroy(Resource *resource) { wl_resource_destroy(resource->handle); }

void CursorShape::wp_cursor_shape_manager_v1_get_pointer(Resource *resource, uint32_t id, wl_resource *)
{
    new CursorShapeDevice(this, resource->client(), id, resource->version());
}

void CursorShape::wp_cursor_shape_manager_v1_get_tablet_tool_v2(Resource *resource, uint32_t id, wl_resource *)
{
    // rysik: kształt idzie do tego samego kursora powłoki (rysik i mysz poruszają jednym kursorem)
    new CursorShapeDevice(this, resource->client(), id, resource->version());
}

int CursorShape::toQt(uint32_t shape)
{
    switch (shape) {
    case 1: return Qt::ArrowCursor;              // default
    case 2: return Qt::ArrowCursor;              // context-menu
    case 3: return Qt::WhatsThisCursor;          // help
    case 4: return Qt::PointingHandCursor;       // pointer
    case 5: return Qt::BusyCursor;               // progress
    case 6: return Qt::WaitCursor;               // wait
    case 7: return Qt::CrossCursor;              // cell
    case 8: return Qt::CrossCursor;              // crosshair
    case 9: return Qt::IBeamCursor;              // text
    case 10: return Qt::IBeamCursor;             // vertical-text
    case 11: return Qt::DragLinkCursor;          // alias
    case 12: return Qt::DragCopyCursor;          // copy
    case 13: return Qt::SizeAllCursor;           // move
    case 14: return Qt::ForbiddenCursor;         // no-drop
    case 15: return Qt::ForbiddenCursor;         // not-allowed
    case 16: return Qt::OpenHandCursor;          // grab
    case 17: return Qt::ClosedHandCursor;        // grabbing
    case 18: case 25: case 26: return Qt::SizeHorCursor;        // e-, w-, ew-resize
    case 19: case 22: case 27: return Qt::SizeVerCursor;        // n-, s-, ns-resize
    case 20: case 24: case 28: return Qt::SizeBDiagCursor;      // ne-, sw-, nesw-resize
    case 21: case 23: case 29: return Qt::SizeFDiagCursor;      // nw-, se-, nwse-resize
    case 30: return Qt::SplitHCursor;            // col-resize
    case 31: return Qt::SplitVCursor;            // row-resize
    case 32: return Qt::SizeAllCursor;           // all-scroll
    case 33: case 34: return Qt::CrossCursor;    // zoom-in, zoom-out (Qt nie ma lupy)
    case 35: return Qt::DragMoveCursor;          // dnd-ask
    case 36: return Qt::SizeAllCursor;           // all-resize
    default: return -1;
    }
}
