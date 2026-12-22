#pragma once

#include <QEvent>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QWindow>
#include <QPointF>
#include <QTimer>
#include <QVariantMap>

#include "../pointerinput.h"
#include "../tabletinput.h"

struct libinput;
struct libinput_event;
struct libinput_device;
struct udev;
struct xkb_context;
struct xkb_keymap;
struct xkb_state;
class QPointingDevice;
class QSocketNotifier;
class QWindow;
class Gestures;

// Wejście w trybie KMS: libinput (urządzenia otwierane przez libseat, bez grupy input) → zdarzenia Qt.
// Klawiatura przez xkbcommon z układem z Ustawień, mysz/gładzik (ruch względny i bezwzględny, przyciski,
// kółko i przewijanie dwoma palcami), ekran dotykowy, gesty gładzika (do Gestures), Ctrl+Alt+F1…F12 = konsola.
class KmsInput : public QObject
{
    Q_OBJECT
public:
    explicit KmsInput(Gestures *gestures, QObject *parent = nullptr);
    ~KmsInput() override;

    bool start();
    void suspend();     // przełączenie na inną konsolę: urządzenia zamykane
    void resume();
    void setKeymap(const QString &layout, const QString &variant, const QString &options);
    void setKeyRepeat(int delay, int rate);      // ms, znaków/s (0 = bez powtarzania)
    // Mysz i gładzik z Ustawień (pola: SystemConfig::normalizePointer) – od razu na podłączonych urządzeniach
    void setPointerConfig(const QVariantMap &mouse, const QVariantMap &touchpad);

private:
    void dispatch();
    void handle(libinput_event *ev);
    void handleKey(libinput_event *ev);
    void sendKey(uint32_t code, bool pressed, bool autoRepeat);
    void handlePointerMotion(const PointerInput::Motion &m);
    void warp(const QPointF &global);
    void handlePointerAbsolute(libinput_event *ev);
    void handleButton(libinput_event *ev);
    void handleScroll(libinput_event *ev);
    void handleTouch(libinput_event *ev);
    void handleTablet(libinput_event *ev);
    void tabletAsMouse(libinput_event *ev);
    static TabletInput::Device tabletDevice(void *dev);
    void configurePointer(libinput_device *dev) const;
    void deviceChanged(libinput_event *ev, bool added);
    QPointF panelToScreen(double nx, double ny) const;   // znormalizowana pozycja na panelu -> ekran (pasy przy innych proporcjach)
    void sendMouse(Qt::MouseButton button, QEvent::Type type);
    QWindow *targetWindow(const QPointF &global) const;
    QRectF screenGeometry() const;
    QPointF clampToScreens(const QPointF &from, const QPointF &to) const;
    Qt::KeyboardModifiers modifiers() const;

    Gestures *m_gestures;
    udev *m_udev = nullptr;
    libinput *m_li = nullptr;
    QSocketNotifier *m_notifier = nullptr;
    xkb_context *m_xkb = nullptr;
    xkb_keymap *m_keymap = nullptr;
    xkb_state *m_state = nullptr;

    QPointF m_pos;
    Qt::MouseButtons m_buttons;
    // okno, w którym wciśnięto przycisk: dostaje ruch i puszczenie, choćby wskaźnik był już na innym ekranie
    QPointer<QWindow> m_grab;
    bool m_tabletSync = false;             // mysz z rysika dostarczana od razu (TabletInput::begin/end wokół niej)
    QPointer<QWindow> m_touchWindow;       // okno, w którym zaczął się dotyk (do puszczenia wszystkich palców)
    QTimer m_repeat;
    uint32_t m_repeatCode = 0;
    int m_repeatDelay = 400, m_repeatRate = 40;
    QVariantMap m_mouseConfig, m_touchpadConfig;
    QPointF m_scrollAngle, m_scrollPixel;  // reszty przewijania poniżej najmniejszego kroku

    QPointingDevice *m_touchDevice = nullptr;
    QHash<void *, int> m_deviceKinds;      // urządzenie -> bity: 1 wskaźnik, 2 klawiatura, 4 dotyk
    struct TouchSlot { QPointF pos; int state; };
    QHash<int, TouchSlot> m_touch;
};
