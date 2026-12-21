#pragma once

#include <QHash>
#include <QtWaylandCompositor/QWaylandCompositorExtensionTemplate>

#include "qwayland-server-cursor-shape-v1.h"

class CursorShape;
class QWaylandClient;
class QWaylandSurface;

class CursorShapeDevice : public QtWaylandServer::wp_cursor_shape_device_v1
{
public:
    CursorShapeDevice(CursorShape *owner, wl_client *client, uint32_t id, int version);

protected:
    void wp_cursor_shape_device_v1_set_shape(Resource *resource, uint32_t serial, uint32_t shape) override;
    void wp_cursor_shape_device_v1_destroy(Resource *resource) override;
    void wp_cursor_shape_device_v1_destroy_resource(Resource *resource) override;

private:
    CursorShape *m_owner;
    wl_client *m_client;
};

// Serwer wp_cursor_shape_manager_v1: program podaje nazwę kształtu (tekst, rączka, zmiana rozmiaru…) zamiast
// rysować kursor sam – Kafel bierze go z motywu kursorów jak swoje (ten sam rozmiar i wygląd w każdym programie).
// Program, który później ustawi własną powierzchnię kursora (wl_pointer.set_cursor), wraca do niej.
class CursorShape : public QWaylandCompositorExtensionTemplate<CursorShape>,
                    public QtWaylandServer::wp_cursor_shape_manager_v1
{
    Q_OBJECT
    // kształt programu pod kursorem jako Qt::CursorShape; -1 = program rysuje kursor sam (albo żaden)
    Q_PROPERTY(int shape READ shape NOTIFY shapeChanged)
public:
    explicit CursorShape(QWaylandObject *container = nullptr);
    void initialize() override;
    static const struct wl_interface *interface() { return QtWaylandServer::wp_cursor_shape_manager_v1::interface(); }
    static QByteArray interfaceName() { return QtWaylandServer::wp_cursor_shape_manager_v1::interfaceName(); }

    int shape() const { return m_shape; }
    static int toQt(uint32_t shape);      // kształt z protokołu → Qt::CursorShape (najbliższy)

    void setShape(wl_client *client, uint32_t shape);
    // ponowne wyliczenie kształtu (zmiana fokusu wskaźnika albo rysika)
    Q_INVOKABLE void refresh();

signals:
    void shapeChanged();

protected:
    void wp_cursor_shape_manager_v1_destroy(Resource *resource) override;
    void wp_cursor_shape_manager_v1_get_pointer(Resource *resource, uint32_t id, wl_resource *pointer) override;
    void wp_cursor_shape_manager_v1_get_tablet_tool_v2(Resource *resource, uint32_t id, wl_resource *tablet_tool) override;

private:
    void hook();
    wl_client *focusClient() const;

    QHash<wl_client *, int> m_shapes;      // program → ostatni kształt (Qt); brak = własna powierzchnia
    int m_shape = -1;
    bool m_hooked = false;
};
