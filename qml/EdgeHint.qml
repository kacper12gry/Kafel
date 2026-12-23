import QtQuick
import Kafel.Core
import Kafel.Ui

// Podgląd przeciągnięcia od krawędzi (dotyk): pasek rośnie z krawędzi, na górze czerwienieje przy „zamknij”.
Rectangle {
    id: edgeHint
    property var shell
    z: 380000
    visible: false
    property string edge: ""
    property real size: 0
    property bool closing: false
    property string label: ""
    function show(e, inward, thr, longThr) {
        edge = e
        size = Math.min(inward, e === "top" ? shell.height * 0.5 : 140)
        closing = e === "top" && inward >= longThr
        label = e === "right" ? qsTr("Pasek boczny")
              : e === "left" ? qsTr("Poprzednia aplikacja")
              : e === "bottom" ? (shell.startOpen ? qsTr("Pasek poleceń") : qsTr("Start"))
              : closing ? qsTr("Puść, aby zamknąć okno") : qsTr("Menu okna  (niżej: zamknięcie)")
        visible = true
        fadeOut.stop(); opacity = Math.min(1, inward / thr)
    }
    function hide() { fadeOut.restart() }
    opacity: 0
    color: closing ? Qt.rgba(0.8, 0.1, 0.1, 0.75) : Qt.rgba(KTheme.accent.r, KTheme.accent.g, KTheme.accent.b, 0.8)
    x: edge === "right" ? parent.width - size : 0
    y: edge === "bottom" ? parent.height - size : 0
    width: (edge === "left" || edge === "right") ? size : parent.width
    height: (edge === "top" || edge === "bottom") ? size : parent.height
    NumberAnimation { id: fadeOut; target: edgeHint; property: "opacity"; to: 0; duration: Style.ms(160)
                      onFinished: edgeHint.visible = false }
    Text {
        anchors.centerIn: parent
        visible: edgeHint.size > 50
        text: edgeHint.label
        color: "white"; font.family: KTheme.font; font.pixelSize: 16
        rotation: (edgeHint.edge === "left" || edgeHint.edge === "right") ? -90 : 0
        width: (edgeHint.edge === "left" || edgeHint.edge === "right") ? edgeHint.height : edgeHint.width
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
    }
}
