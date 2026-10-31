import QtQuick

// Okrągły przycisk z ikoną i podpisem (pasek poleceń, panel boczny).
Item {
    id: btn
    property string icon
    property string label
    property bool checked: false
    property int diameter: 40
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
        color: area.pressed ? "white" : btn.checked ? Qt.rgba(1, 1, 1, 0.3) : area.containsMouse ? Qt.rgba(1, 1, 1, 0.15) : "transparent"
        border.color: "white"
        border.width: 2
        CharmIcon {
            anchors.centerIn: parent
            width: btn.diameter * 0.5
            height: width
            name: btn.icon
            color: area.pressed ? "black" : "white"
        }
    }
    Text {
        id: labelText
        anchors.top: circle.bottom
        anchors.topMargin: 6
        anchors.horizontalCenter: parent.horizontalCenter
        text: btn.label
        color: "white"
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
