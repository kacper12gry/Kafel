#pragma once

#include <QObject>
#include <QPointer>

class QQuickItem;
class QWaylandCompositor;
class QWaylandSurface;

// Przeciąganie między programami (wl_data_device.start_drag). Qt szuka celu przez QWaylandQuickOutput::
// pickClickableItem, który patrzy tylko na bezpośrednie dzieci okna – okna programów w Kaflu leżą głębiej (warstwy,
// ramki), więc cel nigdy się nie znajdował i upuszczenie było zawsze anulowane. Na czas przeciągania sami
// szukamy powierzchni pod wskaźnikiem (w głąb drzewa, od wierzchu) i przesuwamy przeciąganie (QWaylandDrag::dragMove);
// upuszczenie zostaje po stronie Qt (element źródła przy puszczeniu przycisku).
class DragTracker : public QObject
{
    Q_OBJECT
public:
    explicit DragTracker(QWaylandCompositor *compositor);

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    QQuickItem *surfaceItemAt(QQuickItem *root, const QPointF &scenePos) const;
    QPointer<QWaylandCompositor> m_compositor;
    bool m_active = false;
};
