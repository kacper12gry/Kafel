#pragma once

#include <QHash>
#include <QList>
#include <QMutex>
#include <QPointer>
#include <QSet>
#include <QtWaylandCompositor/QWaylandCompositorExtensionTemplate>
#include <QtWaylandCompositor/QWaylandSurface>

#include "qwayland-server-presentation-time.h"

class Presentation;
class QQuickWindow;
class QScreen;

// Jedna prośba programu (wp_presentation_feedback): dotyczy treści z najbliższego wl_surface.commit.
class PresentationFeedback : public QtWaylandServer::wp_presentation_feedback
{
public:
    enum State { Pending, Queued, Committed, Latched };
    PresentationFeedback(Presentation *owner, QWaylandSurface *surface, wl_client *client, uint32_t id, int version);

    Presentation *owner;
    QPointer<QWaylandSurface> surface;
    wl_resource *surfaceResource;
    State state = Pending;
    quint64 commit = 0;                  // numer commitu powierzchni (Queued)
    QQuickWindow *window = nullptr;      // okno (ekran), w którego klatce treść jest (Latched)
    quint64 frame = 0;                   // numer synchronizacji tego okna

protected:
    void wp_presentation_feedback_destroy_resource(Resource *resource) override;
};

// Serwer wp_presentation: kiedy klatka z treścią programu naprawdę pojawiła się na ekranie. Programy (mpv, Firefox,
// gry, GStreamer) dopasowują do tego tempo wideo i mierzą opóźnienie.
//  - commit powierzchni – prośby czekające na commit dostają jego numer („Queued”); gdy jego treść zostaje zastosowana
//    (od razu albo z kolejki wp_fifo) – „Committed”, a poprzednia, jeszcze niewyświetlona treść – discarded,
//  - synchronizacja sceny okna (beforeSynchronizing, wątek renderowania przy wstrzymanym wątku GUI) – treść
//    widocznych powierzchni wchodzi do klatki tego okna („Latched”, numer klatki),
//  - zamiana buforów (frameSwapped): w trybie KMS czekamy na zakończenie page flip – czas i numer vblank od
//    sterownika (integracja kafel_kms, src/kms/kmsplugin.cpp), flagi vsync | hw_clock | hw_completion; bez KMS
//    (Kafel w oknie) – zegar w chwili zamiany, bez flag.
class Presentation : public QWaylandCompositorExtensionTemplate<Presentation>, public QtWaylandServer::wp_presentation
{
    Q_OBJECT
public:
    explicit Presentation(QWaylandObject *container = nullptr);
    ~Presentation() override;
    void initialize() override;
    static const struct wl_interface *interface() { return QtWaylandServer::wp_presentation::interface(); }
    static QByteArray interfaceName() { return QtWaylandServer::wp_presentation::interfaceName(); }

    void feedbackGone(PresentationFeedback *f);
    // z kolejki klatek (src/framequeue.*): commit przyszedł / jego treść została zastosowana (może później)
    static void commitRequested(wl_resource *surface, quint64 number);
    static void commitApplied(wl_resource *surface, quint64 number);

protected:
    void wp_presentation_bind_resource(Resource *resource) override;
    void wp_presentation_destroy(Resource *resource) override;
    void wp_presentation_feedback(Resource *resource, wl_resource *surface, uint32_t callback) override;

private:
    struct Frame { QPointer<QQuickWindow> window; quint64 frame; };       // wskaźnik powstaje, póki okno na pewno istnieje
    void hookWindows();
    void hookWindow(QQuickWindow *window);
    void latch(QQuickWindow *window);                     // wątek renderowania
    void swapped(QQuickWindow *window);                   // wątek renderowania
    void pageFlipped(QScreen *screen, unsigned sequence, unsigned sec, unsigned usec, bool async);   // wątek DRM
    // wątek GUI: wyślij presented dla treści z klatek okna do numeru `frame` włącznie
    void present(QQuickWindow *window, quint64 frame, quint64 sec, quint32 nsec, quint32 refreshNs, quint64 seq, quint32 flags);
    void discard(PresentationFeedback *f);
    void flushDoomed();
    bool shownIn(QWaylandSurface *surface, QQuickWindow *window) const;

    QMutex m_lock;                                        // prośby, liczniki klatek, kolejki page flip
    QList<PresentationFeedback *> m_feedbacks;
    QHash<QQuickWindow *, quint64> m_syncs;               // liczba synchronizacji okna (numer klatki)
    QHash<QScreen *, QList<Frame>> m_flips;               // klatki czekające na page flip ekranu
    QList<QPointer<QQuickWindow>> m_hooked;
    QSet<PresentationFeedback *> m_doomed;                // discarded – do zniszczenia po obsłudze żądań
    bool m_flushQueued = false;
};
