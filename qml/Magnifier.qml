import QtQuick
import Kafel.Core
import Kafel.Ui

// Lupa: powłoka powiększa cały obraz ekranu (transform warstwy głównej), środkiem jest wskaźnik. Dzięki temu punkt pod
// wskaźnikiem zostaje na miejscu: klik, przeciąganie i kursor sprzętowy trafiają tam, gdzie widać, bez przeliczania.
// Dotyk nie przesuwa obrazu (uciekłby spod palca) – robi to palec przytrzymany przy brzegu ekranu.
Item {
    id: lens
    property var shell
    readonly property real maximum: 8
    property real target: 1                 // wybrane powiększenie; zapis po chwili, żeby trzymany skrót nie pisał pliku co krok
    property real shown: target
    Behavior on shown { NumberAnimation { duration: Style.ms(150); easing.type: Easing.OutCubic } }
    readonly property bool active: target > 1 || shown > 1
    // zrzut ekranu: bez powiększenia
    readonly property real level: shell.capturing ? 1 : Math.max(1, shown)

    function set(v) {
        if (target === 1 && v > 1) hosts(h => center(h, ShellKeys.pointer.x, ShellKeys.pointer.y))
        target = Math.max(1, Math.min(maximum, Math.round(v * 100) / 100))
        save.restart()
    }
    function step(direction) { set(direction > 0 ? target * 1.25 : target / 1.25 < 1.1 ? 1 : target / 1.25); shell.showOsd("zoom") }
    function off() { if (target > 1) { set(1); shell.showOsd("zoom") } }
    Timer { id: save; interval: 500; onTriggered: SystemConfig.setAccessibility("zoom", lens.target) }
    Connections {
        target: SystemConfig
        function onAccessibilityChanged() { if (!save.running && SystemConfig.accessibility.zoom !== lens.target) { lens.set(SystemConfig.accessibility.zoom); save.stop() } }
    }
    Component.onCompleted: { set(SystemConfig.accessibility.zoom); save.stop() }

    function hosts(f) { shell.hosts.forEach(f) }
    // środek powiększenia w oknie ekranu h; poza tym ekranem – najbliższy brzeg
    function center(h, gx, gy) {
        h.lensOrigin = Qt.point(Math.max(0, Math.min(h.width, gx - h.x)), Math.max(0, Math.min(h.height, gy - h.y)))
    }
    Binding { target: ShellKeys; property: "followPointer"; value: lens.active }
    Connections {
        target: ShellKeys
        enabled: lens.active
        function onPointerAt(x, y, touch) {
            var h = lens.shell.hostAt(x, y)
            if (!h) return
            if (!touch) { lens.center(h, x, y); return }
            if (lens.edge(h, x, y) && !pan.running) { pan.host = h; pan.ticks = 0; pan.start() }
        }
    }

    // palec przy brzegu: kierunek przesuwania
    function edge(h, gx, gy) {
        var x = (gx - h.x) / h.width, y = (gy - h.y) / h.height, m = 0.08
        var d = Qt.point(x < m ? -1 : x > 1 - m ? 1 : 0, y < m ? -1 : y > 1 - m ? 1 : 0)
        return d.x || d.y ? d : null
    }
    Timer {
        id: pan
        property var host
        property int ticks: 0
        interval: 16; repeat: true
        onTriggered: {
            var p = ShellKeys.pointer, d = ShellKeys.touchHeld() && lens.active && lens.shell.hosts.indexOf(host) >= 0 ? lens.edge(host, p.x, p.y) : null
            if (!d) { stop(); return }
            if (++ticks < 25) return                      // zwykłe stuknięcie przy brzegu niczego nie rusza
            var o = host.lensOrigin, s = 14 / Math.max(0.2, lens.level - 1)
            host.lensOrigin = Qt.point(Math.max(0, Math.min(host.width, o.x + d.x * s)), Math.max(0, Math.min(host.height, o.y + d.y * s)))
        }
    }
}
