import QtQuick

// Zegar odświeżany raz na minutę, dokładnie na jej początku (zamiast co sekundę).
Timer {
    id: clock
    property date now: new Date()
    property bool active: true

    function msToNextMinute() { return 60000 - (Date.now() % 60000) + 20 }
    function sync() {
        now = new Date()
        interval = msToNextMinute()
        if (active) restart()
    }

    running: active
    repeat: false
    interval: msToNextMinute()
    onTriggered: sync()
    onActiveChanged: if (active) sync()
}
