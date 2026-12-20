#pragma once

#include <QPointer>
#include <QPointF>
#include <QRegion>
#include <QtWaylandCompositor/QWaylandCompositorExtensionTemplate>
#include <QtWaylandCompositor/QWaylandSurface>

#include "qwayland-server-pointer-constraints-unstable-v1.h"
#include "qwayland-server-relative-pointer-unstable-v1.h"

class PointerConstraints;
class QWaylandSeat;
class QWaylandView;

// Jedno ograniczenie wskaźnika programu: zablokowany (zwp_locked_pointer_v1 – kursor stoi, program dostaje tylko
// ruch względny: kamera w grze, obracanie w Blenderze) albo zamknięty w oknie (zwp_confined_pointer_v1 – strategie,
// gry w oknie). Działa, gdy okno ma fokus klawiatury i jest pod kursorem, a powłoka nic nie zasłania.
class PointerConstraint
{
public:
    enum Kind { Lock, Confine };
    PointerConstraint(PointerConstraints *owner, Kind kind, QWaylandSurface *surface, bool oneshot)
        : m_owner(owner), m_kind(kind), m_surface(surface), m_oneshot(oneshot) {}
    virtual ~PointerConstraint() = default;

    Kind kind() const { return m_kind; }
    QWaylandSurface *surface() const { return m_surface; }
    bool active() const { return m_active; }
    bool defunct() const { return m_defunct; }
    // obszar w układzie powierzchni; pusty = cała powierzchnia
    QRegion region() const { return m_region; }
    bool hasHint() const { return m_hasHint; }
    QPointF hint() const { return m_hint; }

    void activate();
    void deactivate();

protected:
    virtual void sendActivated() = 0;
    virtual void sendDeactivated() = 0;
    void setRegion(wl_resource *region);
    void setHint(const QPointF &p) { m_hint = p; m_hasHint = true; }
    void destroyed();     // obiekt programu zniszczony

    PointerConstraints *m_owner;

private:
    Kind m_kind;
    QPointer<QWaylandSurface> m_surface;
    bool m_oneshot;
    bool m_active = false;
    bool m_defunct = false;
    QRegion m_region;
    bool m_hasHint = false;
    QPointF m_hint;
    friend class PointerConstraints;
};

class LockedPointer : public PointerConstraint, public QtWaylandServer::zwp_locked_pointer_v1
{
public:
    LockedPointer(PointerConstraints *owner, wl_client *client, uint32_t id, int version, QWaylandSurface *surface,
                  wl_resource *region, bool oneshot);

protected:
    void sendActivated() override { send_locked(); }
    void sendDeactivated() override { send_unlocked(); }
    void zwp_locked_pointer_v1_destroy(Resource *resource) override;
    void zwp_locked_pointer_v1_destroy_resource(Resource *resource) override;
    void zwp_locked_pointer_v1_set_cursor_position_hint(Resource *resource, wl_fixed_t x, wl_fixed_t y) override;
    void zwp_locked_pointer_v1_set_region(Resource *resource, wl_resource *region) override;
};

class ConfinedPointer : public PointerConstraint, public QtWaylandServer::zwp_confined_pointer_v1
{
public:
    ConfinedPointer(PointerConstraints *owner, wl_client *client, uint32_t id, int version, QWaylandSurface *surface,
                    wl_resource *region, bool oneshot);

protected:
    void sendActivated() override { send_confined(); }
    void sendDeactivated() override { send_unconfined(); }
    void zwp_confined_pointer_v1_destroy(Resource *resource) override;
    void zwp_confined_pointer_v1_destroy_resource(Resource *resource) override;
    void zwp_confined_pointer_v1_set_region(Resource *resource, wl_resource *region) override;
};

// zwp_relative_pointer_v1: ruch myszy bez przyspieszenia i bez granic ekranu
class RelativePointer : public QtWaylandServer::zwp_relative_pointer_v1
{
public:
    RelativePointer(PointerConstraints *owner, wl_client *client, uint32_t id, int version, wl_resource *pointer);
    ~RelativePointer() override;
    wl_client *client() const { return m_client; }
    void sendMotion(quint64 usec, const QPointF &delta, const QPointF &unaccel);

protected:
    void zwp_relative_pointer_v1_destroy(Resource *resource) override;
    void zwp_relative_pointer_v1_destroy_resource(Resource *resource) override;

private:
    static void pointerGone(wl_listener *listener, void *data);
    PointerConstraints *m_owner;
    wl_client *m_client;
    struct Listener : wl_listener { RelativePointer *self; } m_pointerListener;
    wl_resource *m_pointer;      // wl_pointer programu – po ruchu wysyłamy wl_pointer.frame
};

class RelativePointerManager : public QtWaylandServer::zwp_relative_pointer_manager_v1
{
public:
    explicit RelativePointerManager(PointerConstraints *owner) : m_owner(owner) {}

protected:
    void zwp_relative_pointer_manager_v1_destroy(Resource *resource) override;
    void zwp_relative_pointer_manager_v1_get_relative_pointer(Resource *resource, uint32_t id, wl_resource *pointer) override;

private:
    PointerConstraints *m_owner;
};

// Serwer zwp_pointer_constraints_v1 i zwp_relative_pointer_manager_v1. Ruch myszy przychodzi z KmsInput
// (PointerInput::motion) albo – Kafel w oknie (X11) – z filtra zdarzeń; zablokowany wskaźnik wraca wtedy na miejsce.
class PointerConstraints : public QWaylandCompositorExtensionTemplate<PointerConstraints>,
                           public QtWaylandServer::zwp_pointer_constraints_v1
{
    Q_OBJECT
    // powłoka pozwala na ograniczenia (bez ekranu Start, nakładek, blokady ekranu…)
    Q_PROPERTY(bool allowed READ allowed WRITE setAllowed NOTIFY allowedChanged)
    // aktywne ograniczenie: "" | "lock" | "confine"
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
public:
    explicit PointerConstraints(QWaylandObject *container = nullptr);
    ~PointerConstraints() override;
    void initialize() override;
    static const struct wl_interface *interface() { return QtWaylandServer::zwp_pointer_constraints_v1::interface(); }
    static QByteArray interfaceName() { return QtWaylandServer::zwp_pointer_constraints_v1::interfaceName(); }
    static PointerConstraints *instance();

    bool allowed() const { return m_allowed; }
    void setAllowed(bool a);
    QString state() const;

    // wejście (PointerInput)
    QPointF motion(const QPointF &pos, const QPointF &delta, const QPointF &unaccel, quint64 usec);
    bool locked() const { return m_active && m_active->kind() == PointerConstraint::Lock; }
    void warp(const QPointF &global);
    bool hasWarp() const { return bool(m_warp); }
    void setWarp(std::function<void(const QPointF &)> w) { m_warp = std::move(w); }

    // obiekty protokołu
    void add(PointerConstraint *c);
    void remove(PointerConstraint *c);
    void addRelative(RelativePointer *r) { m_relative.append(r); }
    void removeRelative(RelativePointer *r) { m_relative.removeAll(r); }
    void update();          // włączenie/wyłączenie ograniczeń po zmianie fokusu, ruchu, nakładek

signals:
    void allowedChanged();
    void stateChanged();

protected:
    void zwp_pointer_constraints_v1_destroy(Resource *resource) override;
    void zwp_pointer_constraints_v1_lock_pointer(Resource *resource, uint32_t id, wl_resource *surface,
                                                 wl_resource *pointer, wl_resource *region, uint32_t lifetime) override;
    void zwp_pointer_constraints_v1_confine_pointer(Resource *resource, uint32_t id, wl_resource *surface,
                                                    wl_resource *pointer, wl_resource *region, uint32_t lifetime) override;
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    bool checkFree(Resource *resource, wl_resource *surface);
    QWaylandSeat *seat() const;
    QWaylandView *viewOf(QWaylandSurface *surface) const;
    QPointF toSurface(QWaylandSurface *surface, const QPointF &global, bool *ok) const;
    QPointF toGlobal(QWaylandSurface *surface, const QPointF &local) const;
    QRectF confineRect(PointerConstraint *c) const;     // globalnie
    void sendRelative(const QPointF &delta, const QPointF &unaccel, quint64 usec);
    void setActive(PointerConstraint *c);

    RelativePointerManager m_relativeManager;
    QList<PointerConstraint *> m_constraints;
    QList<RelativePointer *> m_relative;
    PointerConstraint *m_active = nullptr;
    bool m_allowed = true;
    QPointF m_pos;               // ostatnie położenie kursora (globalnie)
    QPointF m_lockPos;           // Kafel w oknie: tu wraca zablokowany kursor
    bool m_seatHooked = false;
    std::function<void(const QPointF &)> m_warp;
};
