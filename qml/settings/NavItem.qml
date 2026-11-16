import QtQuick
import KafelSettings

Rectangle {
    id: nav
    property string text
    property string glyph
    property bool current: false
    signal clicked()
    width: parent ? parent.width : 200
    height: 40
    color: current ? Theme.hover : area.containsMouse ? Qt.rgba(Theme.hover.r, Theme.hover.g, Theme.hover.b, 0.6) : "transparent"
    Rectangle { visible: nav.current; width: 4; height: parent.height - 16; y: 8; color: Theme.accent }
    Text {
        x: 24; width: 26; anchors.verticalCenter: parent.verticalCenter
        text: nav.glyph; color: Theme.accentInk; font.family: Theme.font; font.pixelSize: 18
    }
    Text {
        x: 58; anchors.verticalCenter: parent.verticalCenter
        text: nav.text; color: Theme.text; font.family: Theme.font; font.pixelSize: 15
    }
    MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; onClicked: nav.clicked() }
}
