#pragma once

#include <QPointF>
#include <QString>
#include <QtGlobal>

// Most między wejściem (KmsInput, libinput) a rysikiem w protokole Wayland (src/tablet.*, zwp_tablet_v2).
// Rysik nadal przechodzi przez powłokę jako mysz (paski tytułu, Start, menu działają jak dotąd); zdarzenie
// myszy z rysika jest otoczone begin()/end(). Gdy trafi do okna programu, który zna zwp_tablet_v2, wskaźnik
// Kafla (TabletPointer) nie wysyła go jako wl_pointer, tylko end() wysyła zdarzenia rysika: nacisk, nachylenie,
// przyciski. Bez kompozytora (testy) albo bez TabletManager – wszystko zostaje myszą.
namespace TabletInput {

// tablet (urządzenie z rysikiem: panel dotykowy laptopa 2 w 1, tablet graficzny)
struct Device {
    const void *handle = nullptr;    // libinput_device
    QString name;
    quint32 vid = 0, pid = 0;
    QString path;                    // /dev/input/eventN
};

// narzędzie: rysik, gumka (drugi koniec rysika), pędzel…
struct Tool {
    const void *handle = nullptr;    // libinput_tablet_tool
    quint32 type = 0x140;            // zwp_tablet_tool_v2.type (pen = 0x140)
    quint64 serial = 0;              // numer seryjny (0 = brak)
    quint64 hardwareId = 0;          // identyfikator Wacom (0 = brak)
    bool tilt = false, pressure = false, distance = false, rotation = false, slider = false, wheel = false;
};

enum class Kind { ProximityIn, ProximityOut, Axis, Tip, Button };

struct Event {
    Kind kind = Kind::Axis;
    Device device;
    Tool tool;
    quint32 timeMs = 0;
    QPointF pos;                     // położenie na ekranie (globalnie) – jak kursor
    // osie (wartości bieżące – libinput podaje wszystkie w każdym zdarzeniu)
    double pressure = 0;             // 0…1
    double distance = 0;             // 0…1
    double tiltX = 0, tiltY = 0;     // stopnie
    double rotation = 0;             // stopnie
    double slider = 0;               // -1…1
    double wheelDegrees = 0;
    int wheelClicks = 0;
    // Tip: dociśnięty/podniesiony; Button: kod przycisku (BTN_STYLUS…) i stan
    bool tipDown = false;
    quint32 button = 0;
    bool buttonPressed = false;
};

// urządzenia (libinput DEVICE_ADDED/REMOVED z możliwością TABLET_TOOL)
void deviceAdded(const Device &device);
void deviceRemoved(const void *handle);

// zdarzenie rysika: begin() przed wysłaniem zdarzenia myszy (dostarczanego od razu), end() po nim
void begin(const Event &event);
void end();
// czy ktoś słucha (jest TabletManager) – wtedy KmsInput dostarcza mysz z rysika od razu, nie kolejką
bool enabled();

} // namespace TabletInput
