#include "dragdrop.h"

#include <QCoreApplication>
#include <algorithm>
#include <QMouseEvent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QtWaylandCompositor/QWaylandCompositor>
#include <QtWaylandCompositor/QWaylandDrag>
#include <QtWaylandCompositor/QWaylandQuickItem>
#include <QtWaylandCompositor/QWaylandSeat>

DragTracker::DragTracker(QWaylandCompositor *compositor) : QObject(compositor), m_compositor(compositor)
{
    QWaylandSeat *seat = compositor->defaultSeat();
    if (!seat || !seat->drag()) return;
    connect(seat->drag(), &QWaylandDrag::dragStarted, this, [this] {
        if (m_active) return;
        m_active = true;
        qApp->installEventFilter(this);
    });
}

// Najwyżej leżąca widoczna powierzchnia programu w punkcie: w głąb, dzieci od najwyższego z. Gałęzie bez powierzchni
// (pełnoekranowe MouseArea powłoki, przez które kliknięcia i tak przechodzą) pomijamy – szukamy niżej.
QQuickItem *DragTracker::surfaceItemAt(QQuickItem *item, const QPointF &scenePos) const
{
    if (!item || !item->isVisible() || !item->isEnabled()) return nullptr;
    const QPointF p = item->mapFromScene(scenePos);
    if (item->clip() && !item->contains(p)) return nullptr;
    QList<QQuickItem *> children = item->childItems();
    std::stable_sort(children.begin(), children.end(), [](QQuickItem *a, QQuickItem *b) { return a->z() < b->z(); });
    for (auto it = children.crbegin(); it != children.crend(); ++it)
        if (QQuickItem *found = surfaceItemAt(*it, scenePos)) return found;
    auto *w = qobject_cast<QWaylandQuickItem *>(item);
    if (w && w->surface() && w->inputEventsEnabled() && item->contains(p)) return w;
    return nullptr;
}

bool DragTracker::eventFilter(QObject *obj, QEvent *event)
{
    if (!m_active || !obj->isWindowType()) return false;
    if (event->type() == QEvent::MouseButtonRelease || event->type() == QEvent::TouchEnd || event->type() == QEvent::TouchCancel) {
        // upuszczenie robi element źródła (Qt) – po nim koniec śledzenia
        m_active = false;
        qApp->removeEventFilter(this);
        return false;
    }
    QPointF scenePos;
    if (event->type() == QEvent::MouseMove) {
        scenePos = static_cast<QMouseEvent *>(event)->scenePosition();
    } else if (event->type() == QEvent::TouchUpdate) {       // przeciąganie palcem
        const auto *touch = static_cast<QTouchEvent *>(event);
        if (touch->points().isEmpty()) return false;
        scenePos = touch->points().constFirst().scenePosition();
    } else {
        return false;
    }
    auto *window = qobject_cast<QQuickWindow *>(obj);
    QWaylandSeat *seat = m_compositor ? m_compositor->defaultSeat() : nullptr;
    if (!window || !seat || !seat->drag()) return false;
    auto *target = qobject_cast<QWaylandQuickItem *>(surfaceItemAt(window->contentItem(), scenePos));
    if (target) seat->drag()->dragMove(target->surface(), target->mapToSurface(target->mapFromScene(scenePos)));
    else seat->drag()->dragMove(nullptr, QPointF());          // poza oknami: cel opuszczony (leave)
    return false;
}
