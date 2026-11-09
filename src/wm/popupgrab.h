#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QQmlParserStatus>

#include <QtWaylandCompositor/QWaylandCompositor>
#include <QtWaylandCompositor/QWaylandXdgShell>

struct wl_client;
struct wl_protocol_logger;

// Menu z „grab” (xdg_popup.grab) – czego Qt Wayland Compositor nie implementuje („Not implemented”):
//  - wykrycie prośby o grab: logger protokołu libwayland (Qt nie daje sygnału); prośba dotyczy ostatnio
//    utworzonego menu tego klienta (get_popup i grab idą razem przed pierwszym commit),
//  - fokus klawiatury dla menu (strzałki, Enter, Esc w menu GTK), po zamknięciu wraca do rodzica,
//  - zamknięcie menu (popup_done) po kliknięciu poza powierzchniami klienta albo przy przełączeniu okna.
// Menu bez grab (podpowiedzi) nie dostają klawiatury i nie są zamykane przez Kafla.
class PopupGrab : public QObject, public QQmlParserStatus
{
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(QWaylandCompositor *compositor READ compositor WRITE setCompositor)
    Q_PROPERTY(QWaylandXdgShell *xdgShell READ xdgShell WRITE setXdgShell)
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
public:
    explicit PopupGrab(QObject *parent = nullptr);
    ~PopupGrab() override;

    QWaylandCompositor *compositor() const { return m_compositor; }
    void setCompositor(QWaylandCompositor *c) { m_compositor = c; }
    QWaylandXdgShell *xdgShell() const { return m_shell; }
    void setXdgShell(QWaylandXdgShell *s);
    bool active() const { return !m_stack.isEmpty(); }

    // Odpowiedź na xdg_popup.reposition: zdarzenie repositioned(token) – zaraz potem powłoka wysyła konfigurację
    Q_INVOKABLE void sendRepositioned(QWaylandXdgPopup *popup, uint token);
    // Czy Kafel obsługuje przestawianie menu (xdg_wm_base v3) – wymaga prywatnego API Qt Wayland Compositor
    Q_INVOKABLE static bool repositionSupported();

    // Zamknij wszystkie menu z grab (np. przełączenie okna, ekran Start, blokada)
    Q_INVOKABLE void dismissAll();
    // Zamknij, jeśli należą do innego klienta niż podana powierzchnia xdg (aktywacja innego okna)
    Q_INVOKABLE void dismissUnlessClientOf(QWaylandXdgSurface *surface);

    void classBegin() override {}
    void componentComplete() override;

signals:
    void activeChanged();
    // ostatnie menu z grab zniknęło – klawiaturę może dostać z powrotem okno (decyduje powłoka:
    // tylko jeśli to okno nadal jest aktywne, np. nie zostało w międzyczasie zminimalizowane)
    void grabEnded(QWaylandSurface *rootSurface);
    // Program przestawia otwarte menu (xdg_popup.reposition, np. menu Qt Quick ustawiane po utworzeniu):
    // nowe dane pozycjonera (krawędzie jak Qt::Edges, flip/slide/resize jak Qt::Orientations)
    void repositionRequested(QWaylandXdgPopup *popup, const QRect &anchorRect, int anchorEdges, int gravityEdges,
                             const QPoint &offset, const QSize &size, int flip, int slide, int resize, uint token);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    Q_INVOKABLE void grabRequested(quintptr client);    // z loggera protokołu (kolejka zdarzeń)
public:
    void handleReposition(wl_resource *popupResource, wl_resource *positionerResource, uint token);   // z loggera
private:
    void install();
    void startGrab(QWaylandXdgPopup *popup);
    void popupGone(QObject *popup);
    void focusTop();
    bool pressOnGrabClient(QObject *receiver) const;

    QPointer<QWaylandCompositor> m_compositor;
    QPointer<QWaylandXdgShell> m_shell;
    wl_protocol_logger *m_logger = nullptr;
    QHash<wl_client *, QPointer<QWaylandXdgPopup>> m_lastPopup;   // ostatnio utworzone menu klienta
    QList<QPointer<QWaylandXdgPopup>> m_stack;                      // menu z grab, najwyższe na końcu
    wl_client *m_grabClient = nullptr;
    bool m_filterInstalled = false;
    quint64 m_decidedPress = 0;
    bool m_pendingDismiss = false;     // kliknięcie w oknie powłoki, którego nie przejął żaden element programu
};
