#pragma once

#include <QHash>
#include <QPoint>
#include <QPointer>
#include <QSet>
#include <QtWaylandCompositor/QWaylandCompositorExtensionTemplate>
#include <QtWaylandCompositor/QWaylandSurface>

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
    // Własna powierzchnia kursora programu pod wskaźnikiem (wl_pointer.set_cursor, rysik: set_cursor) – osobno dla
    // każdego programu. WaylandCursorItem z Qt pokazuje ostatnią prośbę dowolnego programu (Qt nie sprawdza numeru
    // seryjnego ani fokusu), więc program w tle podmieniał kursor nad innym oknem (np. strzałki zmiany rozmiaru).
    Q_PROPERTY(QWaylandSurface *surface READ surface NOTIFY cursorChanged)
    Q_PROPERTY(int hotspotX READ hotspotX NOTIFY cursorChanged)
    Q_PROPERTY(int hotspotY READ hotspotY NOTIFY cursorChanged)
    // program pod wskaźnikiem ustawił własny kursor (także pusty – ukryty); false = jeszcze nic, strzałka powłoki
    Q_PROPERTY(bool hasCursor READ hasCursor NOTIFY cursorChanged)
public:
    explicit CursorShape(QWaylandObject *container = nullptr);
    void initialize() override;
    static const struct wl_interface *interface() { return QtWaylandServer::wp_cursor_shape_manager_v1::interface(); }
    static QByteArray interfaceName() { return QtWaylandServer::wp_cursor_shape_manager_v1::interfaceName(); }

    int shape() const { return m_shape; }
    QWaylandSurface *surface() const { return m_surface; }
    int hotspotX() const { return m_hotspot.x(); }
    int hotspotY() const { return m_hotspot.y(); }
    bool hasCursor() const { return m_hasCursor; }
    static int toQt(uint32_t shape);      // kształt z protokołu → Qt::CursorShape (najbliższy)

    void setShape(wl_client *client, uint32_t shape);
    // ponowne wyliczenie kształtu (zmiana fokusu wskaźnika albo rysika)
    Q_INVOKABLE void refresh();

signals:
    void shapeChanged();
    void cursorChanged();

protected:
    void wp_cursor_shape_manager_v1_destroy(Resource *resource) override;
    void wp_cursor_shape_manager_v1_get_pointer(Resource *resource, uint32_t id, wl_resource *pointer) override;
    void wp_cursor_shape_manager_v1_get_tablet_tool_v2(Resource *resource, uint32_t id, wl_resource *tablet_tool) override;

private:
    void hook();
    wl_client *focusClient() const;
    void watch(wl_client *client);         // sprzątanie po zamknięciu programu
    void cursorRequested(QWaylandSurface *surface, int x, int y, QWaylandClient *client);

    struct ClientCursor { QPointer<QWaylandSurface> surface; QPoint hotspot; };
    QHash<wl_client *, ClientCursor> m_cursors;     // program → ostatnia własna powierzchnia kursora
    QSet<wl_client *> m_watched;
    QPointer<QWaylandSurface> m_surface;
    QPoint m_hotspot;
    bool m_hasCursor = false;

    QHash<wl_client *, int> m_shapes;      // program → ostatni kształt (Qt); brak = własna powierzchnia
    int m_shape = -1;
    bool m_hooked = false;
};
