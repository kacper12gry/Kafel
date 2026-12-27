#pragma once

#include <QObject>
#include <QPointer>
#include <QtWaylandCompositor/QWaylandCompositor>
#include <QtWaylandCompositor/QWaylandSeat>

// Powierzchnia z fokusem klawiatury dla QML. QWaylandSeat ma keyboardFocus() i setKeyboardFocus() tylko w C++:
// „seat.keyboardFocus” w QML to undefined, a przypisanie niczego nie zmienia.
class SeatFocus : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QWaylandCompositor *compositor READ compositor WRITE setCompositor NOTIFY compositorChanged)
    Q_PROPERTY(QWaylandSurface *surface READ surface NOTIFY surfaceChanged)
public:
    using QObject::QObject;
    QWaylandCompositor *compositor() const { return m_compositor; }
    void setCompositor(QWaylandCompositor *c)
    {
        if (c == m_compositor) return;
        m_compositor = c;
        if (c && c->defaultSeat()) connect(c->defaultSeat(), &QWaylandSeat::keyboardFocusChanged, this, &SeatFocus::surfaceChanged);
        emit compositorChanged();
        emit surfaceChanged();
    }
    QWaylandSurface *surface() const { return m_compositor && m_compositor->defaultSeat() ? m_compositor->defaultSeat()->keyboardFocus() : nullptr; }
    Q_INVOKABLE void clear() { if (surface()) m_compositor->defaultSeat()->setKeyboardFocus(nullptr); }

signals:
    void compositorChanged();
    void surfaceChanged();

private:
    QPointer<QWaylandCompositor> m_compositor;
};
