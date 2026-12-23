#pragma once

#include <QHash>
#include <QtWaylandCompositor/QWaylandCompositorExtensionTemplate>
#include <QtWaylandCompositor/QWaylandSurface>

#include <memory>

#include "qwayland-server-tearing-control-v1.h"

// Wskazówki programu o treści powierzchni:
//  - wp_tearing_control_v1: gra woli obraz od razu niż czekanie na odświeżenie (Vulkan i OpenGL bez synchronizacji
//    pionowej); dotyczy pełnego ekranu wprost z bufora programu (kms/directscanout.h),
//  - wp_content_type_v1: zdjęcie, film albo gra – telewizor na HDMI dobiera do tego tryb obrazu (Kms::setContentType).
// Obie są stanem podwójnie buforowanym: działają od najbliższego wl_surface.commit.
class SurfaceHints : public QWaylandCompositorExtensionTemplate<SurfaceHints>
{
    Q_OBJECT
    Q_PROPERTY(int revision READ revision NOTIFY changed)          // rośnie przy każdej zmianie wskazówek
public:
    enum Content { None, Photo, Video, Game };                     // jak w protokole
    explicit SurfaceHints(QWaylandObject *container = nullptr);
    ~SurfaceHints() override;
    void initialize() override;
    static const struct wl_interface *interface() { return QtWaylandServer::wp_tearing_control_manager_v1::interface(); }
    static QByteArray interfaceName() { return QtWaylandServer::wp_tearing_control_manager_v1::interfaceName(); }

    int revision() const { return m_revision; }
    Q_INVOKABLE int contentOf(QWaylandSurface *surface) const { return m_states.value(surface).content; }
    Q_INVOKABLE bool tearingOf(QWaylandSurface *surface) const { return m_states.value(surface).async; }
    // Treść na pełnym ekranie monitora o tej nazwie (None: pulpit)
    Q_INVOKABLE void showContent(const QString &screen, int content);

    static void setTearingAllowed(bool on);                        // Ustawienia → Wyświetlacz
    // Czy klatkę tej powierzchni można pokazać od razu (wątek GUI albo rysowania przy wstrzymanym GUI)
    static bool tearing(const QWaylandSurface *surface);

    // z obiektów protokołu; false = powierzchnia ma już taki obiekt
    bool claim(QWaylandSurface *surface, bool tearing);
    void unclaim(QWaylandSurface *surface, bool tearing);
    void setTearing(QWaylandSurface *surface, bool async) { if (surface) m_states[surface].wantAsync = async; }
    void setContent(QWaylandSurface *surface, int content) { if (surface) m_states[surface].wantContent = content; }

signals:
    void changed();

private:
    struct State { bool async = false, wantAsync = false, hasTearing = false, hasContent = false; int content = None, wantContent = None; };
    void commit(QWaylandSurface *surface);
    QHash<QWaylandSurface *, State> m_states;
    int m_revision = 0;
    struct Globals;
    std::unique_ptr<Globals> m_globals;
};
