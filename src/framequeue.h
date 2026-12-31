#pragma once

#include <QHash>
#include <QMutex>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <QtWaylandCompositor/QWaylandCompositorExtensionTemplate>
#include <QtWaylandCompositor/QWaylandQuickSurface>

#include "qwayland-server-commit-timing-v1.h"
#include "qwayland-server-fifo-v1.h"

class FrameSurfacePrivate;
class QQuickWindow;

// wp_fifo_v1 i wp_commit_timing_v1: równe tempo klatek (Vulkan w Mesie, gry, wideo). Program wysyła kilka klatek
// naprzód, a Kafel pokazuje je po kolei – po jednej na odświeżenie albo nie wcześniej niż o podanym czasie.
//
// Qt stosuje każdy wl_surface.commit od razu, dlatego powierzchnie są naszej klasy (sygnał surfaceRequested): commit,
// na który jeszcze nie pora, odkłada zebrany stan (bufor, uszkodzenia, wycinek…) do kolejki powierzchni, a stosuje go
// później ta sama obsługa Qt. Kolejność zostaje: gdy coś czeka, czekają też wszystkie następne commity.
//  - bariera (set_barrier) opada, gdy klatka okna z tą treścią weszła do rysowania (beforeSynchronizing); treść
//    niewidoczna (okno zminimalizowane, blokada) – po Hidden ms (odpoczywająca, RestingWindows – rzadziej), żeby program nie stanął,
//  - czas (set_timestamp): treść stosujemy okres odświeżania przed pierwszym vblank nie wcześniejszym niż podany czas.
// Prośby o wl_surface.frame nie są odkładane – dołączają do najbliższej zastosowanej treści.
class FrameQueue : public QWaylandCompositorExtensionTemplate<FrameQueue>,
                   public QtWaylandServer::wp_fifo_manager_v1,
                   public QtWaylandServer::wp_commit_timing_manager_v1
{
    Q_OBJECT
public:
    static constexpr int Hidden = 100;
    explicit FrameQueue(QWaylandObject *container = nullptr);
    ~FrameQueue() override;
    void initialize() override;
    static const struct wl_interface *interface() { return QtWaylandServer::wp_fifo_manager_v1::interface(); }
    static QByteArray interfaceName() { return QtWaylandServer::wp_fifo_manager_v1::interfaceName(); }

    static FrameQueue *instance();
    // ostatni vblank ekranu z karty (Presentation) – podstawa przewidywania następnych
    static void flipped(QQuickWindow *window, qint64 ns, qint64 refresh);

    // z FrameSurfacePrivate, wątek GUI
    void barrierSet(FrameSurfacePrivate *s);
    void waiting(FrameSurfacePrivate *s);
    void gone(FrameSurfacePrivate *s);
    qint64 releaseTime(FrameSurfacePrivate *s, qint64 target) const;      // kiedy zastosować treść na czas target (ns)
    bool isDesync(wl_resource *subsurface) const { return m_desync.contains(subsurface); }

protected:
    void wp_fifo_manager_v1_destroy(QtWaylandServer::wp_fifo_manager_v1::Resource *resource) override;
    void wp_fifo_manager_v1_get_fifo(QtWaylandServer::wp_fifo_manager_v1::Resource *resource, uint32_t id, wl_resource *surface) override;
    void wp_commit_timing_manager_v1_destroy(QtWaylandServer::wp_commit_timing_manager_v1::Resource *resource) override;
    void wp_commit_timing_manager_v1_get_timer(QtWaylandServer::wp_commit_timing_manager_v1::Resource *resource, uint32_t id, wl_resource *surface) override;

private:
    struct Vblank { qint64 at = 0, refresh = 0; };
    static void protocolLogger(void *data, enum wl_protocol_logger_type type, const struct wl_protocol_logger_message *msg);
    void hookWindow(QQuickWindow *window);
    void latch(QQuickWindow *window);           // wątek renderowania przy wstrzymanym wątku GUI
    void process();
    void schedule();

    wl_protocol_logger *m_logger = nullptr;
    QSet<FrameSurfacePrivate *> m_barriers;     // zastosowane set_barrier, jeszcze nie na ekranie
    QSet<FrameSurfacePrivate *> m_waiting;      // z niepustą kolejką
    QSet<QQuickWindow *> m_hooked;
    QSet<wl_resource *> m_desync;               // wl_subsurface w trybie desync
    QHash<QQuickWindow *, Vblank> m_vblanks;
    QTimer m_timer;
};
