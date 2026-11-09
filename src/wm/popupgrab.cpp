#include "popupgrab.h"

#include <QGuiApplication>
#include <QInputEvent>
#include <QQuickItem>
#include <QWindow>
#include <QtWaylandCompositor/QWaylandClient>
#include <QtWaylandCompositor/QWaylandCompositor>
#include <QtWaylandCompositor/QWaylandQuickItem>
#include <QtWaylandCompositor/QWaylandSeat>
#include <QtWaylandCompositor/QWaylandSurface>
#include <QtWaylandCompositor/QWaylandXdgShell>

#include <cstring>
#include <wayland-server-core.h>
#ifdef KAFEL_HAVE_POPUP_REPOSITION
#include <QtWaylandCompositor/private/qwaylandxdgshell_p.h>
#endif

namespace {
QHash<QObject *, QPointer<QWaylandSurface>> g_roots;   // menu -> powierzchnia okna, do którego należy

// Powierzchnia okna (toplevel), do którego należy menu – także dla menu zagnieżdżonych
QWaylandSurface *rootSurfaceOf(QWaylandXdgPopup *popup)
{
    QWaylandXdgSurface *s = popup ? popup->parentXdgSurface() : nullptr;
    for (int i = 0; s && i < 16; ++i) {
        if (s->toplevel()) return s->surface();
        s = s->popup() ? s->popup()->parentXdgSurface() : nullptr;
    }
    return nullptr;
}

wl_client *clientOf(QWaylandXdgPopup *popup)
{
    if (!popup || !popup->xdgSurface() || !popup->xdgSurface()->surface()) return nullptr;
    QWaylandClient *c = popup->xdgSurface()->surface()->client();
    return c ? c->client() : nullptr;
}

void protocolLogger(void *data, enum wl_protocol_logger_type direction, const struct wl_protocol_logger_message *msg)
{
    if (direction != WL_PROTOCOL_LOGGER_REQUEST || !msg->resource || !msg->message) return;
    const char *cls = wl_resource_get_class(msg->resource);
    if (!cls || std::strcmp(cls, "xdg_popup") != 0) return;
    if (std::strcmp(msg->message->name, "grab") != 0 && std::strcmp(msg->message->name, "reposition") != 0) return;
    auto *self = static_cast<PopupGrab *>(data);
    if (std::strcmp(msg->message->name, "reposition") == 0 && msg->arguments_count >= 2) {
        self->handleReposition(msg->resource, reinterpret_cast<wl_resource *>(msg->arguments[0].o), msg->arguments[1].u);
        return;
    }
    wl_client *client = wl_resource_get_client(msg->resource);
    // obsługa po zakończeniu bieżącego żądania (jesteśmy w środku przetwarzania protokołu)
    QMetaObject::invokeMethod(self, "grabRequested", Qt::QueuedConnection, Q_ARG(quintptr, quintptr(client)));
}
}

PopupGrab::PopupGrab(QObject *parent) : QObject(parent) {}

PopupGrab::~PopupGrab()
{
    if (m_logger) wl_protocol_logger_destroy(m_logger);
    if (m_filterInstalled) qGuiApp->removeEventFilter(this);
}

void PopupGrab::setXdgShell(QWaylandXdgShell *s)
{
    m_shell = s;
    if (!s) return;
    connect(s, &QWaylandXdgShell::popupCreated, this, [this](QWaylandXdgPopup *popup, QWaylandXdgSurface *) {
        if (wl_client *c = clientOf(popup)) m_lastPopup.insert(c, popup);
        g_roots.insert(popup, rootSurfaceOf(popup));
        // Qt nie obsługuje xdg_popup.destroy (obiekt menu żyje dalej) – koniec menu rozpoznajemy po każdym
        // z sygnałów: zniszczenie menu, jego xdg_surface, powierzchni albo odpięcie zawartości (ukrycie)
        auto gone = [this, raw = static_cast<QObject *>(popup)] { popupGone(raw); };
        connect(popup, &QObject::destroyed, this, gone);
        if (QWaylandXdgSurface *xs = popup->xdgSurface()) {
            connect(xs, &QObject::destroyed, this, gone);
            if (QWaylandSurface *surf = xs->surface()) {
                connect(surf, &QObject::destroyed, this, gone);
                connect(surf, &QWaylandSurface::hasContentChanged, this, [surf, gone] { if (!surf->hasContent()) gone(); });
            }
        }
    });
}

void PopupGrab::componentComplete()
{
    if (!m_compositor) return;
    if (m_compositor->isCreated()) install();
    else connect(m_compositor, &QWaylandCompositor::createdChanged, this, [this] { if (m_compositor->isCreated()) install(); });
}

void PopupGrab::install()
{
    if (m_logger || !m_compositor || !m_compositor->display()) return;
    m_logger = wl_display_add_protocol_logger(m_compositor->display(), protocolLogger, this);
}

void PopupGrab::grabRequested(quintptr client)
{
    QWaylandXdgPopup *popup = m_lastPopup.value(reinterpret_cast<wl_client *>(client));
    if (popup) startGrab(popup);
}

void PopupGrab::startGrab(QWaylandXdgPopup *popup)
{
    wl_client *c = clientOf(popup);
    if (!c) return;
    if (m_grabClient && m_grabClient != c) dismissAll();     // grab innego programu – jego menu znikają
    m_grabClient = c;
    for (const auto &p : std::as_const(m_stack)) if (p == popup) return;
    m_stack.append(popup);
    if (!m_filterInstalled) {
        qGuiApp->installEventFilter(this);
        m_filterInstalled = true;
    }
    focusTop();
    emit activeChanged();
}

void PopupGrab::focusTop()
{
    if (!m_compositor || !m_compositor->defaultSeat()) return;
    for (int i = m_stack.size() - 1; i >= 0; --i)
        if (m_stack[i] && m_stack[i]->xdgSurface() && m_stack[i]->xdgSurface()->surface()) {
            m_compositor->defaultSeat()->setKeyboardFocus(m_stack[i]->xdgSurface()->surface());
            return;
        }
}

void PopupGrab::popupGone(QObject *popup)
{
    if (!g_roots.contains(popup)) return;
    const QPointer<QWaylandSurface> root = g_roots.take(popup);
    bool wasGrab = false;
    for (int i = m_stack.size() - 1; i >= 0; --i)
        if (!m_stack[i] || m_stack[i] == popup) { m_stack.removeAt(i); wasGrab = true; }
    for (auto it = m_lastPopup.begin(); it != m_lastPopup.end();)
        it = (!it.value() || it.value() == popup) ? m_lastPopup.erase(it) : std::next(it);
    if (!wasGrab) return;
    if (!m_stack.isEmpty()) {
        focusTop();
        return;
    }
    // ostatnie menu z grab zamknięte: klawiatura wraca do okna
    m_grabClient = nullptr;
    if (m_filterInstalled) { qGuiApp->removeEventFilter(this); m_filterInstalled = false; }
    emit activeChanged();
    emit grabEnded(root);
}

void PopupGrab::dismissAll()
{
    if (m_stack.isEmpty()) return;
    const auto stack = m_stack;
    for (int i = stack.size() - 1; i >= 0; --i)
        if (stack[i]) stack[i]->sendPopupDone();
    // menu znikną, gdy klient je zniszczy (popupGone przywróci wtedy klawiaturę)
}

void PopupGrab::dismissUnlessClientOf(QWaylandXdgSurface *surface)
{
    if (m_stack.isEmpty()) return;
    wl_client *c = nullptr;
    if (surface && surface->surface() && surface->surface()->client()) c = surface->surface()->client()->client();
    if (c != m_grabClient) dismissAll();
}

bool PopupGrab::pressOnGrabClient(QObject *receiver) const
{
    auto *item = qobject_cast<QWaylandQuickItem *>(receiver);
    if (!item || !item->surface() || !item->surface()->client()) return false;
    return item->surface()->client()->client() == m_grabClient;
}

bool PopupGrab::eventFilter(QObject *watched, QEvent *event)
{
    const auto t = event->type();
    if (t != QEvent::MouseButtonPress && t != QEvent::TouchBegin) return false;
    const quint64 stamp = static_cast<QInputEvent *>(event)->timestamp() * 4 + (t == QEvent::TouchBegin ? 1 : 0);
    if (qobject_cast<QWindow *>(watched)) {
        // Kliknięcie dochodzi najpierw do okna. Gdy nie przejmie go żaden element programu z menu (np. tapeta
        // nie przyjmuje lewego przycisku i Qt nie dostarcza go nikomu), menu zamykamy po obsłużeniu zdarzenia.
        m_pendingDismiss = true;
        QMetaObject::invokeMethod(this, [this] { if (m_pendingDismiss) { m_pendingDismiss = false; dismissAll(); } },
                                  Qt::QueuedConnection);
        return false;
    }
    if (!qobject_cast<QQuickItem *>(watched)) return false;
    if (stamp == m_decidedPress) return false;                     // to samo kliknięcie przekazywane niżej
    m_decidedPress = stamp;
    if (pressOnGrabClient(watched)) m_pendingDismiss = false;      // klik w menu albo okno tego programu
    else { m_pendingDismiss = false; dismissAll(); }                // klik gdzie indziej
    return false;
}

// ---------- xdg_popup.reposition (v3) ----------
bool PopupGrab::repositionSupported()
{
#ifdef KAFEL_HAVE_POPUP_REPOSITION
    return true;
#else
    return false;
#endif
}

void PopupGrab::handleReposition(wl_resource *popupResource, wl_resource *positionerResource, uint token)
{
#ifdef KAFEL_HAVE_POPUP_REPOSITION
    // dane pozycjonera trzeba odczytać teraz – klient zwykle niszczy go zaraz po żądaniu
    auto *pos = positionerResource ? QWaylandXdgPositioner::fromResource(positionerResource) : nullptr;
    if (!pos) return;
    const QWaylandXdgPositionerData d = pos->m_data;
    QWaylandXdgPopup *target = nullptr;
    for (auto it = g_roots.cbegin(); it != g_roots.cend() && !target; ++it) {
        auto *popup = qobject_cast<QWaylandXdgPopup *>(it.key());
        auto *res = popup ? QWaylandXdgPopupPrivate::get(popup)->resource() : nullptr;
        if (res && res->handle == popupResource) target = popup;
    }
    if (!target) return;
    const uint c = d.constraintAdjustments;
    const int slide = ((c & XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_X) ? Qt::Horizontal : 0) | ((c & XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_Y) ? Qt::Vertical : 0);
    const int flip = ((c & XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_FLIP_X) ? Qt::Horizontal : 0) | ((c & XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_FLIP_Y) ? Qt::Vertical : 0);
    const int resize = ((c & XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_RESIZE_X) ? Qt::Horizontal : 0) | ((c & XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_RESIZE_Y) ? Qt::Vertical : 0);
    QPointer<QWaylandXdgPopup> p(target);
    QMetaObject::invokeMethod(this, [=, this] {
        if (p) emit repositionRequested(p, d.anchorRect, int(d.anchorEdges), int(d.gravityEdges), d.offset, d.size, flip, slide, resize, token);
    }, Qt::QueuedConnection);
#else
    Q_UNUSED(popupResource); Q_UNUSED(positionerResource); Q_UNUSED(token);
#endif
}

void PopupGrab::sendRepositioned(QWaylandXdgPopup *popup, uint token)
{
#ifdef KAFEL_HAVE_POPUP_REPOSITION
    if (!popup) return;
    auto *priv = QWaylandXdgPopupPrivate::get(popup);
    if (auto *res = priv->resource()) priv->send_repositioned(res->handle, token);
#else
    Q_UNUSED(popup); Q_UNUSED(token);
#endif
}
