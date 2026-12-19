#include "gestures.h"

#include <QDir>
#include <cerrno>
#include <cstring>
#include <QEvent>
#include <QGuiApplication>
#include <QTouchEvent>
#include <QWindow>
#include <QFile>
#include <QStandardPaths>
#include <QtMath>

#ifdef KAFEL_HAVE_WLGESTURES
#include <QtGui/qguiapplication_platform.h>
#include <poll.h>
#include <wayland-client.h>
extern "C" {
#include "pointer-gestures-unstable-v1-client-protocol.h"
}
#endif

#ifdef KAFEL_HAVE_LIBINPUT
#include <QSocketNotifier>
#include <fcntl.h>
#include <libinput.h>
#include <unistd.h>
#endif

Gestures::Gestures(QObject *parent) : QObject(parent) {}

Gestures::~Gestures()
{
#ifdef KAFEL_HAVE_WLGESTURES
    m_wlRun = false;
    if (m_wlThread.joinable()) m_wlThread.join();
#endif
#ifdef KAFEL_HAVE_LIBINPUT
    if (m_li) libinput_unref(m_li);
#endif
}

QSizeF Gestures::screenSize() const
{
    const auto wins = QGuiApplication::topLevelWindows();
    return wins.isEmpty() ? QSizeF(1366, 768) : QSizeF(wins.first()->size());
}

QPointF Gestures::centroid(const QHash<int, QPointF> &pts)
{
    QPointF sum;
    for (const QPointF &p : pts) sum += p;
    return pts.isEmpty() ? QPointF() : sum / pts.size();
}

QString Gestures::directionOf(const QPointF &d)
{
    if (qAbs(d.x()) >= qAbs(d.y())) return d.x() < 0 ? QStringLiteral("left") : QStringLiteral("right");
    return d.y() < 0 ? QStringLiteral("up") : QStringLiteral("down");
}

// ---------- ekran dotykowy ----------
bool Gestures::eventFilter(QObject *obj, QEvent *event)
{
    if (!obj->isWindowType()) return false;
    switch (event->type()) {
    case QEvent::TouchBegin: case QEvent::TouchUpdate: case QEvent::TouchEnd: {
        auto *te = static_cast<QTouchEvent *>(event);
        for (const QEventPoint &p : te->points()) {
            const int phase = p.state() == QEventPoint::Pressed ? 0 : p.state() == QEventPoint::Released ? 2 : 1;
            if (phase == 1 && p.state() == QEventPoint::Stationary) continue;
            touchUpdate(p.id(), p.position(), phase);
        }
        break;
    }
    case QEvent::TouchCancel:
        touchReset();
        break;
    default: break;
    }
    return false;       // gesty są dodatkiem – zdarzenia i tak trafiają do interfejsu
}

void Gestures::feedTouch(int id, qreal x, qreal y, int phase) { touchUpdate(id, QPointF(x, y), phase); }

void Gestures::cancelEdge()
{
    if (m_edge.isEmpty()) return;
    m_edge.clear();
    m_topDistance = 0;
    if (m_edgeShown) { m_edgeShown = false; emit edgeEnded(false); }
}

void Gestures::touchReset()
{
    m_pos.clear(); m_maxPoints = 0; m_edge.clear(); m_fired = false; m_topDistance = 0; m_active = false;
}

void Gestures::touchUpdate(int id, const QPointF &p, int phase)
{
    const QSizeF sz = screenSize();
    const qreal zone = 16;                                         // szerokość strefy krawędzi
    const qreal thr = qMax<qreal>(60, 0.05 * qMin(sz.width(), sz.height())) / m_sensitivity;   // próg przeciągnięcia (czułość skraca)

    if (phase == 0) {
        if (!m_active) { touchReset(); m_active = true; }
        m_pos.insert(id, p);
        if (m_pos.size() > m_maxPoints) {
            m_maxPoints = m_pos.size();
            m_base = centroid(m_pos);            // nowy palec – nowa linia odniesienia
            if (m_maxPoints == 1) {
                if (p.x() <= zone) m_edge = QStringLiteral("left");
                else if (p.x() >= sz.width() - zone) m_edge = QStringLiteral("right");
                else if (p.y() <= zone) m_edge = QStringLiteral("top");
                else if (p.y() >= sz.height() - zone) m_edge = QStringLiteral("bottom");
            } else {
                m_edge.clear();                  // drugi palec unieważnia przeciągnięcie od krawędzi
            }
        }
        return;
    }
    if (!m_active) return;

    if (phase == 1) {
        if (m_pos.contains(id)) m_pos[id] = p;
        if (m_fired) return;
        const QPointF d = centroid(m_pos) - m_base;
        if (m_maxPoints == 1 && !m_edge.isEmpty()) {
            // odległość „do wnętrza ekranu”
            qreal inward = m_edge == QLatin1String("left") ? d.x() : m_edge == QLatin1String("right") ? -d.x()
                         : m_edge == QLatin1String("top") ? d.y() : -d.y();
            const qreal lateral = (m_edge == QLatin1String("left") || m_edge == QLatin1String("right")) ? qAbs(d.y()) : qAbs(d.x());
            const qreal longThr = 0.45 * sz.height();
            if (inward > 4 && lateral < qMax<qreal>(30, inward * 1.2)) {
                m_edgeShown = true;
                emit edgeProgress(m_edge, inward, thr, longThr);       // podgląd na żywo
            }
            if (m_edge == QLatin1String("top")) {
                m_topDistance = qMax(m_topDistance, inward);      // decyzja przy puszczeniu: krótko = menu, daleko = zamknij
            } else if (inward >= thr && lateral < inward * 1.2) {
                m_fired = true;
                if (m_edgeShown) { m_edgeShown = false; emit edgeEnded(true); }
                emit edgeSwipe(m_edge);
            }
        } else if (m_maxPoints >= 3) {
            if (qSqrt(d.x() * d.x() + d.y() * d.y()) >= thr * 1.6) {
                m_fired = true;
                emit swipe(m_maxPoints, directionOf(d), QStringLiteral("touch"));
            }
        }
        return;
    }

    // phase == 2: puszczenie
    m_pos.remove(id);
    if (m_pos.isEmpty()) {
        bool firedTop = false;
        if (!m_fired && m_maxPoints == 1 && m_edge == QLatin1String("top")) {
            if (m_topDistance >= 0.45 * sz.height()) { firedTop = true; emit edgeSwipe(QStringLiteral("top-long")); }
            else if (m_topDistance >= thr) { firedTop = true; emit edgeSwipe(QStringLiteral("top")); }
        }
        if (m_edgeShown) { m_edgeShown = false; emit edgeEnded(firedTop); }
        touchReset();
    }
}

// ---------- gładzik (libinput) ----------
void Gestures::setExternalTouchpad()
{
    m_external = true;
    m_touchpadStatus = QStringLiteral("ok");
    qInfo("kafel: gesty gładzika: przez wejście KMS (libinput przez libseat)");
    emit touchpadStatusChanged();
    writeStatusFile();
}

void Gestures::startTouchpad()
{
    if (m_external) return;
#ifdef KAFEL_HAVE_WLGESTURES
    if (m_wlRun) return;
    if (startWaylandGestures()) {
        m_touchpadStatus = QStringLiteral("ok-host");
        qInfo("kafel: gesty gładzika: przez protokół hosta sesji (zwp_pointer_gestures_v1)");
        emit touchpadStatusChanged();
        writeStatusFile();
        return;
    }
#endif
#ifndef KAFEL_HAVE_LIBINPUT
    m_touchpadStatus = QStringLiteral("no-libinput");
    emit touchpadStatusChanged();
    writeStatusFile();
#else
    if (m_li) return;
    static const libinput_interface iface {
        [](const char *path, int flags, void *) -> int { const int fd = ::open(path, flags | O_CLOEXEC); return fd < 0 ? -errno : fd; },
        [](int fd, void *) { ::close(fd); }
    };
    m_li = libinput_path_create_context(&iface, nullptr);
    if (!m_li) { m_touchpadStatus = QStringLiteral("no-libinput"); emit touchpadStatusChanged(); return; }

    bool anyReadable = false, anyTouchpad = false;
    const auto nodes = QDir(QStringLiteral("/dev/input")).entryList({ QStringLiteral("event*") }, QDir::System);
    for (const QString &n : nodes) {
        const QByteArray path = (QStringLiteral("/dev/input/") + n).toLocal8Bit();
        if (::access(path.constData(), R_OK) != 0) continue;
        anyReadable = true;
        libinput_device *dev = libinput_path_add_device(m_li, path.constData());
        if (!dev) continue;
        if (libinput_device_has_capability(dev, LIBINPUT_DEVICE_CAP_GESTURE)) anyTouchpad = true;
        else libinput_path_remove_device(dev);
    }
    if (!anyReadable) m_touchpadStatus = QStringLiteral("no-access");
    else if (!anyTouchpad) m_touchpadStatus = QStringLiteral("no-touchpad");
    else m_touchpadStatus = QStringLiteral("ok");
    emit touchpadStatusChanged();
    qInfo("kafel: gesty gładzika: %s", qPrintable(m_touchpadStatus));
    writeStatusFile();
    if (!anyTouchpad) { libinput_unref(m_li); m_li = nullptr; return; }

    m_notifier = new QSocketNotifier(libinput_get_fd(m_li), QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, [this] { dispatchLibinput(); });
    dispatchLibinput();
#endif
}

#ifdef KAFEL_HAVE_LIBINPUT
void Gestures::dispatchLibinput()
{
    if (!m_li) return;
    libinput_dispatch(m_li);
    while (libinput_event *ev = libinput_get_event(m_li)) {
        const auto type = libinput_event_get_type(ev);
        if (type == LIBINPUT_EVENT_GESTURE_SWIPE_BEGIN) {
            padSwipeBegin(libinput_event_gesture_get_finger_count(libinput_event_get_gesture_event(ev)));
        } else if (type == LIBINPUT_EVENT_GESTURE_SWIPE_UPDATE) {
            auto *g = libinput_event_get_gesture_event(ev);
            padSwipeUpdate(libinput_event_gesture_get_dx(g), libinput_event_gesture_get_dy(g));
        } else if (type == LIBINPUT_EVENT_GESTURE_PINCH_END) {
            auto *g = libinput_event_get_gesture_event(ev);
            padPinchEnd(libinput_event_gesture_get_scale(g), libinput_event_gesture_get_cancelled(g));
        }
        libinput_event_destroy(ev);
    }
}
#endif

// ---------- wspólna logika gładzika (libinput i protokół Wayland) ----------
void Gestures::padSwipeBegin(int fingers) { m_padFingers = fingers; m_padSum = QPointF(); m_padFired = false; }

void Gestures::padSwipeUpdate(double dx, double dy)
{
    m_padSum += QPointF(dx, dy);
    // reagujemy od razu po przekroczeniu progu (suma jednostek „pikseli” libinput)
    if (!m_padFired && m_padFingers >= 3 && QPointF::dotProduct(m_padSum, m_padSum) > (70.0 / m_sensitivity) * (70.0 / m_sensitivity)) {
        m_padFired = true;
        emit swipe(m_padFingers, directionOf(m_padSum), QStringLiteral("touchpad"));
    }
}

void Gestures::padPinchEnd(double scale, bool cancelled)
{
    if (!cancelled && qAbs(scale - 1.0) > 0.2) emit pinch(scale, QStringLiteral("touchpad"));
}

void Gestures::writeStatusFile() const
{
    // Ustawienia (osobny proces) czytają stan stąd
    const QString dir = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (dir.isEmpty()) return;
    QFile f(dir + QStringLiteral("/kafel-gestures.status"));
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) f.write(m_touchpadStatus.toUtf8());
}

// ---------- gładzik: protokół zwp_pointer_gestures_v1 hosta ----------
#ifdef KAFEL_HAVE_WLGESTURES
namespace {
void regGlobal(void *data, wl_registry *reg, uint32_t name, const char *iface, uint32_t version);
void regRemove(void *, wl_registry *, uint32_t) {}
const wl_registry_listener regListener { regGlobal, regRemove };

struct WlState { Gestures *g; zwp_pointer_gestures_v1 **gest; wl_seat **seat; };

void seatCaps(void *data, wl_seat *, uint32_t caps) { static_cast<Gestures *>(data)->wlSeatCaps(caps); }
void seatName(void *, wl_seat *, const char *) {}
const wl_seat_listener seatListener { seatCaps, seatName };

void regGlobal(void *data, wl_registry *reg, uint32_t name, const char *iface, uint32_t version)
{
    auto *st = static_cast<WlState *>(data);
    if (strcmp(iface, zwp_pointer_gestures_v1_interface.name) == 0)
        *st->gest = static_cast<zwp_pointer_gestures_v1 *>(wl_registry_bind(reg, name, &zwp_pointer_gestures_v1_interface, qMin<uint32_t>(version, 1)));
    else if (strcmp(iface, "wl_seat") == 0 && !*st->seat)
        *st->seat = static_cast<wl_seat *>(wl_registry_bind(reg, name, &wl_seat_interface, qMin<uint32_t>(version, 5)));
}

// swipe
void swBegin(void *d, zwp_pointer_gesture_swipe_v1 *, uint32_t, uint32_t, wl_surface *, uint32_t fingers) { static_cast<Gestures *>(d)->wlSwipeBegin(int(fingers)); }
void swUpdate(void *d, zwp_pointer_gesture_swipe_v1 *, uint32_t, wl_fixed_t dx, wl_fixed_t dy) { static_cast<Gestures *>(d)->wlSwipeUpdate(wl_fixed_to_double(dx), wl_fixed_to_double(dy)); }
void swEnd(void *, zwp_pointer_gesture_swipe_v1 *, uint32_t, uint32_t, int32_t) {}
const zwp_pointer_gesture_swipe_v1_listener swipeListener { swBegin, swUpdate, swEnd };

// pinch
void pnBegin(void *, zwp_pointer_gesture_pinch_v1 *, uint32_t, uint32_t, wl_surface *, uint32_t) {}
double g_pinchScale = 1.0;
void pnUpdate(void *, zwp_pointer_gesture_pinch_v1 *, uint32_t, wl_fixed_t, wl_fixed_t, wl_fixed_t scale, wl_fixed_t) { g_pinchScale = wl_fixed_to_double(scale); }
void pnEnd(void *d, zwp_pointer_gesture_pinch_v1 *, uint32_t, uint32_t, int32_t cancelled) { static_cast<Gestures *>(d)->wlPinchEnd(g_pinchScale, cancelled != 0); g_pinchScale = 1.0; }
const zwp_pointer_gesture_pinch_v1_listener pinchListener { pnBegin, pnUpdate, pnEnd };
}

void Gestures::wlSeatCaps(uint32_t caps)
{
    // wywoływane w wątku odczytu; wl_seat.get_pointer tylko przy zgłoszonej zdolności wskaźnika
    const bool hasPointer = caps & WL_SEAT_CAPABILITY_POINTER;
    if (hasPointer && !m_wlPointer) {
        m_wlPointer = wl_seat_get_pointer(m_wlSeat);
        m_wlSwipe = zwp_pointer_gestures_v1_get_swipe_gesture(m_wlGestures, m_wlPointer);
        zwp_pointer_gesture_swipe_v1_add_listener(m_wlSwipe, &swipeListener, this);
        m_wlPinch = zwp_pointer_gestures_v1_get_pinch_gesture(m_wlGestures, m_wlPointer);
        zwp_pointer_gesture_pinch_v1_add_listener(m_wlPinch, &pinchListener, this);
    } else if (!hasPointer && m_wlPointer) {
        zwp_pointer_gesture_swipe_v1_destroy(m_wlSwipe);
        zwp_pointer_gesture_pinch_v1_destroy(m_wlPinch);
        wl_pointer_destroy(m_wlPointer);
        m_wlSwipe = nullptr; m_wlPinch = nullptr; m_wlPointer = nullptr;
    }
}

bool Gestures::startWaylandGestures()
{
    auto *wl = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (!wl || !wl->display()) return false;      // nie jesteśmy klientem Wayland (np. xcb w testach)
    m_wlDisplay = wl->display();
    m_wlQueue = wl_display_create_queue(m_wlDisplay);

    // własna kolejka zdarzeń – nie przeszkadzamy wtyczce Qt
    auto *wrapper = static_cast<wl_display *>(wl_proxy_create_wrapper(m_wlDisplay));
    wl_proxy_set_queue(reinterpret_cast<wl_proxy *>(wrapper), m_wlQueue);
    wl_registry *reg = wl_display_get_registry(wrapper);
    wl_proxy_wrapper_destroy(wrapper);
    static WlState st;
    st = { this, &m_wlGestures, &m_wlSeat };
    wl_registry_add_listener(reg, &regListener, &st);
    wl_display_roundtrip_queue(m_wlDisplay, m_wlQueue);
    if (!m_wlGestures || !m_wlSeat) {
        wl_registry_destroy(reg);
        return false;       // host nie udostępnia gestów (np. cage)
    }
    wl_seat_add_listener(m_wlSeat, &seatListener, this);
    wl_display_roundtrip_queue(m_wlDisplay, m_wlQueue);    // zdolności siedzenia -> get_pointer

    m_wlRun = true;
    m_wlThread = std::thread([this] { waylandLoop(); });
    return true;
}

void Gestures::waylandLoop()
{
    // klasyczny odczyt na własnej kolejce równolegle z wątkiem Qt (prepare_read/read_events koordynują dostęp)
    while (m_wlRun) {
        while (wl_display_prepare_read_queue(m_wlDisplay, m_wlQueue) != 0)
            wl_display_dispatch_queue_pending(m_wlDisplay, m_wlQueue);
        wl_display_flush(m_wlDisplay);
        pollfd pfd { wl_display_get_fd(m_wlDisplay), POLLIN, 0 };
        if (poll(&pfd, 1, 300) > 0) wl_display_read_events(m_wlDisplay);
        else wl_display_cancel_read(m_wlDisplay);
        wl_display_dispatch_queue_pending(m_wlDisplay, m_wlQueue);
    }
}
#endif
