#include "gestures.h"

#include <QDir>
#include <cerrno>
#include <QEvent>
#include <QGuiApplication>
#include <QTouchEvent>
#include <QWindow>
#include <QtMath>

#ifdef KAFEL_HAVE_LIBINPUT
#include <QSocketNotifier>
#include <fcntl.h>
#include <libinput.h>
#include <unistd.h>
#endif

Gestures::Gestures(QObject *parent) : QObject(parent) {}

Gestures::~Gestures()
{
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

void Gestures::touchReset()
{
    m_pos.clear(); m_maxPoints = 0; m_edge.clear(); m_fired = false; m_topDistance = 0; m_active = false;
}

void Gestures::touchUpdate(int id, const QPointF &p, int phase)
{
    const QSizeF sz = screenSize();
    const qreal zone = 16;                                         // szerokość strefy krawędzi
    const qreal thr = qMax<qreal>(60, 0.05 * qMin(sz.width(), sz.height()));   // próg przeciągnięcia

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
            if (m_edge == QLatin1String("top")) {
                m_topDistance = qMax(m_topDistance, inward);      // decyzja przy puszczeniu: krótko = menu, daleko = zamknij
            } else if (inward >= thr && lateral < inward * 1.2) {
                m_fired = true;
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
        if (!m_fired && m_maxPoints == 1 && m_edge == QLatin1String("top")) {
            if (m_topDistance >= 0.45 * sz.height()) emit edgeSwipe(QStringLiteral("top-long"));
            else if (m_topDistance >= thr) emit edgeSwipe(QStringLiteral("top"));
        }
        touchReset();
    }
}

// ---------- gładzik (libinput) ----------
void Gestures::startTouchpad()
{
#ifndef KAFEL_HAVE_LIBINPUT
    m_touchpadStatus = QStringLiteral("no-libinput");
    emit touchpadStatusChanged();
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
            auto *g = libinput_event_get_gesture_event(ev);
            m_gestFingers = libinput_event_gesture_get_finger_count(g);
            m_gestSum = QPointF(); m_gestFired = false;
        } else if (type == LIBINPUT_EVENT_GESTURE_SWIPE_UPDATE) {
            auto *g = libinput_event_get_gesture_event(ev);
            m_gestSum += QPointF(libinput_event_gesture_get_dx(g), libinput_event_gesture_get_dy(g));
            // reagujemy od razu po przekroczeniu progu (suma jednostek „pikseli” libinput)
            if (!m_gestFired && m_gestFingers >= 3 && QPointF::dotProduct(m_gestSum, m_gestSum) > 70.0 * 70.0) {
                m_gestFired = true;
                emit swipe(m_gestFingers, directionOf(m_gestSum), QStringLiteral("touchpad"));
            }
        } else if (type == LIBINPUT_EVENT_GESTURE_PINCH_END) {
            auto *g = libinput_event_get_gesture_event(ev);
            if (!libinput_event_gesture_get_cancelled(g)) {
                const double s = libinput_event_gesture_get_scale(g);
                if (qAbs(s - 1.0) > 0.2) emit pinch(s, QStringLiteral("touchpad"));
            }
        }
        libinput_event_destroy(ev);
    }
}
#endif
