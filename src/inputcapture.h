#pragma once

#include <QPointF>
#include <functional>

// Wspólna mysz i klawiatura dla kilku komputerów (portal InputCapture): wskaźnik wypchnięty za krawędź ekranu oddaje prawdziwe
// urządzenia programowi (Deskflow, Input Leap). Zaczepy łączą KmsInput, który ma zdarzenia, z InputCapturePortal, który decyduje.
struct InputCapture
{
    bool active = false;
    // ustawia portal
    std::function<bool(const QPointF &edge, const QPointF &wanted)> crossed;       // wskaźnik zatrzymał się na krawędzi; true = oddany
    std::function<void(const QPointF &delta)> motion;
    std::function<void(uint button, bool pressed)> button;                         // kody evdev
    std::function<void(uint code, bool pressed)> key;
    std::function<void(uint depressed, uint latched, uint locked, uint group)> modifiers;
    std::function<void(const QPointF &delta, bool stop)> scroll;                   // piksele, dodatnie = w dół i w prawo
    std::function<void(int x, int y)> wheel;                                       // 120 = ząbek
    std::function<void()> giveBack;                                                // Super+Esc, inna konsola
    // ustawia KmsInput
    std::function<void(const QPointF &global)> warp;

    static InputCapture &instance() { static InputCapture c; return c; }
    bool available() const { return bool(warp); }
};
