import QtQuick

// Okrągły przycisk z ikoną i podpisem (pasek poleceń, panel boczny).
Item {
    id: btn
    property string icon
    property string label
    property bool checked: false
    property int diameter: 40
    // kolor kreski i podpisu; inkInverse = ikona na wciśniętym (wypełnionym) kole
    property color ink: "white"
    property color inkInverse: "black"
    signal clicked()

    width: Math.max(diameter + 20, labelText.implicitWidth + 8)
    height: diameter + (label ? 26 : 0)
    opacity: enabled ? 1 : 0.4

    Rectangle {
        id: circle
        anchors.horizontalCenter: parent.horizontalCenter
        width: btn.diameter
        height: width
        radius: width / 2
        color: area.pressed ? btn.ink : btn.checked ? Qt.rgba(btn.ink.r, btn.ink.g, btn.ink.b, 0.3) : area.containsMouse ? Qt.rgba(btn.ink.r, btn.ink.g, btn.ink.b, 0.15) : "transparent"
        border.color: btn.ink
        border.width: 2
        CharmIcon {
            anchors.centerIn: parent
            width: btn.diameter * 0.5
            height: width
            name: btn.icon
            color: area.pressed ? btn.inkInverse : btn.ink
        }
    }
    Text {
        id: labelText
        anchors.top: circle.bottom
        anchors.topMargin: 6
        anchors.horizontalCenter: parent.horizontalCenter
        text: btn.label
        color: btn.ink
        font.family: KTheme.font
        font.pixelSize: 11
    }
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        onClicked: btn.clicked()
    }
}
