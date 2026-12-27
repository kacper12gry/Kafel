#pragma once

#include <QList>
#include <QPointF>
#include <functional>

// Wejście dla zdalnego sterowania (portal RemoteDesktop): ustawia je KmsInput – w oknie innego pulpitu Kafel nie steruje myszą.
// Zdarzenia idą dalej jak z prawdziwych urządzeń: skróty Kafla, bezczynność, granice ekranów, zablokowany wskaźnik w grach.
struct RemoteInput
{
    std::function<void(uint code, bool pressed)> key;                 // kod evdev
    std::function<QList<uint>(uint keysym)> codes;                    // klawisze dla symbolu w bieżącym układzie: modyfikatory i na końcu właściwy
    std::function<void(const QPointF &delta)> move;
    std::function<void(const QPointF &global)> moveTo;
    std::function<void(int button, bool pressed)> button;             // kod evdev (BTN_LEFT…)
    std::function<void(const QPointF &delta, bool stop)> scroll;      // piksele, dodatnie = w dół i w prawo
    std::function<void(int x, int y)> wheel;                          // ząbki, dodatnie = w dół i w prawo

    static RemoteInput &instance() { static RemoteInput r; return r; }
    bool available() const { return bool(key); }
};
