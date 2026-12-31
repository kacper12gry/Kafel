#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QTimer>

class QWaylandSurface;
class QWaylandView;

// Okna, których nie widać (zminimalizowane, na innym pulpicie, w tle w trybie tabletu, za blokadą): program dostaje wl_surface.frame raz na Interval ms zamiast po każdej klatce
// ekranu, więc nie rysuje na darmo. Rzadki sygnał zostaje, żeby programy, które na niego czekają, nie stanęły.
// O tym, które okno odpoczywa, decyduje WindowChrome.resting.
class RestingWindows : public QObject
{
    Q_OBJECT
public:
    static constexpr int Interval = 1000;
    explicit RestingWindows(QObject *parent = nullptr);
    Q_INVOKABLE void set(QWaylandSurface *surface, bool resting);
    static bool isResting(const QList<QWaylandView *> &views);

private:
    void rest(QWaylandSurface *surface, QList<QPointer<QWaylandView>> &views);
    QHash<QWaylandSurface *, QList<QPointer<QWaylandView>>> m_windows;      // powierzchnia okna -> wstrzymane widoki (z podpowierzchniami)
    QTimer m_timer;
};
