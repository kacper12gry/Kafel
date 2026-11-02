import QtQuick
import KafelSettings

// Suwak 0..1; moved(v) przy przeciąganiu użytkownika.
Item {
    id: sl
    property real value: 0
    property bool dragging: area.pressed
    signal moved(real v)
    implicitHeight: 26; implicitWidth: 240
    Rectangle { y: 11; width: parent.width; height: 4; color: Theme.line }
    Rectangle { y: 11; width: parent.width * sl.value; height: 4; color: Theme.accent }
    Rectangle { x: Math.max(0, Math.min(sl.width - 10, sl.width * sl.value - 5)); y: 3; width: 10; height: 20; color: Theme.text }
    MouseArea {
        id: area
        anchors.fill: parent
        function setFrom(m) { sl.moved(Math.max(0, Math.min(1, m.x / width))) }
        onPressed: (m) => setFrom(m)
        onPositionChanged: (m) => { if (pressed) setFrom(m) }
    }
}
