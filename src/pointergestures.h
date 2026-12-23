#pragma once

#include <QPointF>
#include <QtWaylandCompositor/QWaylandCompositorExtensionTemplate>
#include <QtWaylandCompositor/QWaylandSurface>

#include "qwayland-server-pointer-gestures-unstable-v1.h"

class PointerGestures;

// Gest gładzika w programie: przesunięcie, szczypanie z obrotem albo przytrzymanie. Obiekt dostaje zdarzenia tylko między
// swoim początkiem a końcem (program mógł go utworzyć w trakcie gestu).
class PadGesture
{
public:
    enum Kind { Swipe, Pinch, Hold };
    PadGesture(PointerGestures *owner, Kind kind, wl_client *client) : m_owner(owner), m_kind(kind), m_client(client) {}
    virtual ~PadGesture();
    virtual void begin(uint32_t serial, uint32_t time, wl_resource *surface, int fingers) = 0;
    virtual void update(uint32_t, const QPointF &, double, double) {}
    virtual void end(uint32_t serial, uint32_t time, bool cancelled) = 0;

    Kind kind() const { return m_kind; }
    wl_client *client() const { return m_client; }
    bool active = false;

private:
    PointerGestures *m_owner;
    Kind m_kind;
    wl_client *m_client;
};

// Serwer zwp_pointer_gestures_v1 (v3): gesty gładzika dla programu pod kursorem – przybliżanie i obracanie w Blenderze,
// przeglądarce, przeglądarce zdjęć. Zdarzenia z KmsInput. Przesunięcia trzema i więcej palcami należą do Kafla
// (pulpity, Start), dopóki gesty gładzika są włączone w Ustawieniach; po wyłączeniu dostaje je program.
class PointerGestures : public QWaylandCompositorExtensionTemplate<PointerGestures>,
                        public QtWaylandServer::zwp_pointer_gestures_v1
{
    Q_OBJECT
    // powłoka nic nie zasłania (jak PointerConstraints.allowed)
    Q_PROPERTY(bool allowed MEMBER m_allowed NOTIFY changed)
    // przesunięcia trzema i więcej palcami obsługuje Kafel
    Q_PROPERTY(bool shellSwipes MEMBER m_shellSwipes NOTIFY changed)
public:
    explicit PointerGestures(QWaylandObject *container = nullptr);
    ~PointerGestures() override;
    void initialize() override;
    static const struct wl_interface *interface() { return QtWaylandServer::zwp_pointer_gestures_v1::interface(); }
    static QByteArray interfaceName() { return QtWaylandServer::zwp_pointer_gestures_v1::interfaceName(); }
    static PointerGestures *instance();

    void begin(PadGesture::Kind kind, int fingers);
    void update(const QPointF &delta, double scale = 1, double rotation = 0);
    void end(bool cancelled);

    void add(PadGesture *g) { m_gestures.append(g); }
    void remove(PadGesture *g) { m_gestures.removeAll(g); }

signals:
    void changed();

protected:
    void zwp_pointer_gestures_v1_get_swipe_gesture(Resource *resource, uint32_t id, wl_resource *pointer) override;
    void zwp_pointer_gestures_v1_get_pinch_gesture(Resource *resource, uint32_t id, wl_resource *pointer) override;
    void zwp_pointer_gestures_v1_get_hold_gesture(Resource *resource, uint32_t id, wl_resource *pointer) override;
    void zwp_pointer_gestures_v1_release(Resource *resource) override;

private:
    QWaylandCompositor *wlCompositor() const;
    QList<PadGesture *> m_gestures;
    bool m_allowed = true;
    bool m_shellSwipes = true;
};
