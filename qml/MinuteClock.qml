import QtQuick
import Kafel.Core

// Zegar odświeżany raz na minutę, dokładnie na jej początku (z seconds: raz na sekundę), oraz zaraz po skoku
// zegara systemowego i zmianie strefy czasowej (src/timedate.*).
Timer {
    id: clock
    property date now: new Date()
    property bool active: true
    property bool seconds: false

    function msToNext() { const unit = seconds ? 1000 : 60000; return unit - (Date.now() % unit) + 20 }
    function sync() {
        now = new Date()
        interval = msToNext()
        if (active) restart()
    }

    running: active
    repeat: false
    interval: msToNext()
    onTriggered: sync()
    onActiveChanged: if (active) sync()
    onSecondsChanged: sync()

    readonly property Connections jumps: Connections {
        target: TimeDate
        function onClockChanged() { Date.timeZoneUpdated(); clock.sync() }      // silnik JS pamięta przesunięcie strefy
    }
}
