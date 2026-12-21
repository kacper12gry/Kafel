#pragma once

#include <QHash>
#include <QList>
#include <QPointer>
#include <QPointF>
#include <QtWaylandCompositor/QWaylandCompositorExtensionTemplate>
#include <QtWaylandCompositor/QWaylandPointer>
#include <QtWaylandCompositor/QWaylandSurface>

#include "qwayland-server-tablet-unstable-v2.h"
#include "tabletinput.h"

class TabletManager;
class QWaylandSeat;
class QWaylandView;

// zwp_tablet_v2: jedno urządzenie z rysikiem; obiekt protokołu dla każdego zwp_tablet_seat_v2 programów
class TabletDevice : public QtWaylandServer::zwp_tablet_v2
{
public:
    explicit TabletDevice(const TabletInput::Device &info) : m_info(info) {}
    const void *handle() const { return m_info.handle; }
    void announce(wl_resource *seat, QtWaylandServer::zwp_tablet_seat_v2 *seatIface);
    void forgetSeat(wl_resource *seat) { m_bySeat.remove(seat); }
    wl_resource *forSeat(wl_resource *seat) const { return m_bySeat.value(seat); }
    void sendRemoved();

protected:
    void zwp_tablet_v2_destroy(Resource *resource) override;
    void zwp_tablet_v2_destroy_resource(Resource *resource) override;

private:
    TabletInput::Device m_info;
    QHash<wl_resource *, wl_resource *> m_bySeat;     // zwp_tablet_seat_v2 → zwp_tablet_v2
};

// zwp_tablet_tool_v2: narzędzie (rysik, gumka) – fokus, stan i osie wysłane programowi
class TabletTool : public QtWaylandServer::zwp_tablet_tool_v2
{
public:
    TabletTool(TabletManager *owner, const TabletInput::Tool &info) : m_owner(owner), m_info(info) {}
    const void *handle() const { return m_info.handle; }
    const void *device() const { return m_device; }
    quint64 serial() const { return m_info.serial; }
    void announce(wl_resource *seat, QtWaylandServer::zwp_tablet_seat_v2 *seatIface);
    void forgetSeat(wl_resource *seat) { m_bySeat.remove(seat); }
    bool knownTo(wl_client *client) const;

    QWaylandSurface *focus() const { return m_focus; }
    QPointF position() const { return m_pos; }        // ostatnie położenie w układzie powierzchni
    // proximity_in na powierzchni (z proximity_out z poprzedniej), ruch, osie, docisk, przyciski
    void enter(QWaylandSurface *surface, TabletDevice *device);
    void leave(quint32 timeMs);
    void motion(const QPointF &local);
    void axes(const TabletInput::Event &e, bool all);
    void tip(bool down);
    void button(quint32 code, bool pressed);
    void frame(quint32 timeMs);
    void sendRemoved();
    void setDevice(const void *device) { m_device = device; }

protected:
    void zwp_tablet_tool_v2_set_cursor(Resource *resource, uint32_t serial, wl_resource *surface,
                                       int32_t hotspot_x, int32_t hotspot_y) override;
    void zwp_tablet_tool_v2_destroy(Resource *resource) override;
    void zwp_tablet_tool_v2_destroy_resource(Resource *resource) override;

private:
    QList<wl_resource *> focusResources() const;      // obiekty narzędzia programu z fokusem

    TabletManager *m_owner;
    TabletInput::Tool m_info;
    const void *m_device = nullptr;                   // ostatnie urządzenie (narzędzia bez numeru seryjnego)
    QHash<wl_resource *, wl_resource *> m_bySeat;     // zwp_tablet_seat_v2 → zwp_tablet_tool_v2
    QPointer<QWaylandSurface> m_focus;
    wl_client *m_focusClient = nullptr;
    uint32_t m_enterSerial = 0;
    bool m_down = false;
    bool m_dirty = false;                             // coś wysłane od ostatniej ramki
    QPointF m_pos;
    // ostatnio wysłane osie (wysyłamy tylko zmiany)
    uint32_t m_pressure = 0, m_distance = 0;
    double m_tiltX = 0, m_tiltY = 0, m_rotation = 0;
    int m_slider = 0;
    QHash<quint32, bool> m_buttons;                   // wciśnięte przyciski (puszczane przy proximity_out)
};

class TabletSeat : public QtWaylandServer::zwp_tablet_seat_v2
{
public:
    explicit TabletSeat(TabletManager *owner) : m_owner(owner) {}

protected:
    void zwp_tablet_seat_v2_destroy(Resource *resource) override;
    void zwp_tablet_seat_v2_destroy_resource(Resource *resource) override;

private:
    TabletManager *m_owner;
};

// Serwer zwp_tablet_manager_v2: rysik z naciskiem i nachyleniem dla programów (Xournal++, Rnote, GIMP,
// Inkscape – programy GTK i Qt). Bez nakładek (pady tabletów graficznych) – laptopy 2 w 1 ich nie mają.
class TabletManager : public QWaylandCompositorExtensionTemplate<TabletManager>,
                      public QtWaylandServer::zwp_tablet_manager_v2
{
    Q_OBJECT
    // rysik jest nad oknem programu, który dostaje zdarzenia rysika (kursor tego programu, nie powłoki)
    Q_PROPERTY(bool focused READ focused NOTIFY focusedChanged)
public:
    explicit TabletManager(QWaylandObject *container = nullptr);
    ~TabletManager() override;
    void initialize() override;
    static const struct wl_interface *interface() { return QtWaylandServer::zwp_tablet_manager_v2::interface(); }
    static QByteArray interfaceName() { return QtWaylandServer::zwp_tablet_manager_v2::interfaceName(); }
    static TabletManager *instance();

    bool focused() const;
    wl_client *focusClient() const;
    QWaylandSeat *seat() const;
    uint32_t nextSerial() const;

    // wejście (TabletInput)
    void deviceAdded(const TabletInput::Device &device);
    void deviceRemoved(const void *handle);
    void begin(const TabletInput::Event &event);
    void end();

    // wskaźnik Kafla (TabletPointer) w trakcie zdarzenia rysika: true = zdarzenie przejęte (bez wl_pointer)
    bool routeMove(QWaylandView *view, const QPointF &local);
    bool routeButton();

    // obiekty protokołu
    void seatGone(wl_resource *seat);
    void toolFocusChanged();

signals:
    void focusedChanged();

protected:
    void zwp_tablet_manager_v2_get_tablet_seat(Resource *resource, uint32_t tablet_seat, wl_resource *seat) override;
    void zwp_tablet_manager_v2_destroy(Resource *resource) override;

private:
    TabletTool *toolFor(const TabletInput::Tool &info, const void *device);
    TabletDevice *deviceFor(const void *handle) const;

    TabletSeat m_seat;
    QList<TabletDevice *> m_devices;
    QList<TabletTool *> m_tools;
    QList<wl_resource *> m_seatResources;

    // bieżące zdarzenie rysika
    bool m_inEvent = false;
    TabletInput::Event m_event;
    TabletTool *m_tool = nullptr;
    QPointer<QWaylandSurface> m_target;     // powierzchnia, do której Qt dostarczył zdarzenie (programu z rysikiem)
    bool m_targetSet = false;
    QPointF m_targetPos;
    bool m_mouseRouted = false;        // zdarzenie poszło do programu bez rysika (zwykła mysz)
    QPointF m_lastScreenPos;
    QPointer<QWaylandSurface> m_outSurface;  // okno, nad którym rysik się odsunął (powrót w tym samym miejscu)
    QPointF m_outPos;
    bool m_focused = false;
    wl_client *m_focusedClient = nullptr;
};

// Wskaźnik Kafla: w trakcie zdarzenia rysika ruch i przyciski dla programu z zwp_tablet_v2 idą jako rysik
class TabletPointer : public QWaylandPointer
{
    Q_OBJECT
public:
    explicit TabletPointer(QWaylandSeat *seat, QObject *parent = nullptr) : QWaylandPointer(seat, parent) {}
    uint sendMousePressEvent(Qt::MouseButton button) override;
    uint sendMouseReleaseEvent(Qt::MouseButton button) override;
    void sendMouseMoveEvent(QWaylandView *view, const QPointF &localPos, const QPointF &outputSpacePos) override;
};
