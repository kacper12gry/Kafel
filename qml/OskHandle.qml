import QtQuick
import Kafel.Core
import Kafel.Ui

// Uchwyt nad klawiaturą: przesuwanie ekranu w górę i w dół (gdy klawiatura coś zakrywa).
Rectangle {
    id: oskHandle
    property var shell
    property Item osk
    property var control                   // OskControl
    z: 919000
    visible: control.oskShown && control.oskMaxPan > 0 && !shell.locked && !shell.startOpen
    width: parent.width; height: 30
    y: osk.y - height          // (wysokość wliczona w control.oskTop)
    color: Qt.rgba(0.11, 0.11, 0.13, 0.92)
    property bool dragging: handleArea.pressed
    Rectangle { anchors.centerIn: parent; width: 56; height: 4; color: Qt.rgba(1, 1, 1, handleArea.containsMouse || handleArea.pressed ? 0.8 : 0.45) }
    Text {
        anchors.left: parent.left; anchors.leftMargin: 14; anchors.verticalCenter: parent.verticalCenter
        text: control.oskPan > 0 ? qsTr("Przeciągnij w dół, aby zobaczyć górę ekranu") : qsTr("Przeciągnij w górę, aby zobaczyć dół ekranu")
        color: Qt.rgba(1, 1, 1, 0.6); font.family: KTheme.font; font.pixelSize: 12
    }
    MouseArea {
        id: handleArea
        anchors.fill: parent
        hoverEnabled: true
        preventStealing: true
        property real startY: 0
        property real startPan: 0
        onPressed: (m) => { startY = mapToItem(null, m.x, m.y).y; startPan = control.oskPan; control.oskPanManual = true }
        onPositionChanged: (m) => { if (pressed) control.setOskPan(startPan - (mapToItem(null, m.x, m.y).y - startY)) }
        onWheel: (w) => { control.oskPanManual = true; control.setOskPan(control.oskPan - w.angleDelta.y / 2) }
    }
}
