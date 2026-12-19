import QtQuick

// Pozycja nawigacji bocznej: ikona, tekst, pasek akcentu przy bieżącej.
Item {
    id: nav
    property string text
    property string icon
    property bool current: false
    signal clicked()
    width: parent ? parent.width : 240
    height: 42
    Rectangle {
        anchors.fill: parent
        color: nav.current ? Style.accentSoft : ma.pressed ? Style.controlPressed : ma.containsMouse ? Style.controlHover : "transparent"
    }
    Rectangle { visible: nav.current; width: 4; height: parent.height; color: Style.accent }
    Icon {
        id: ic
        x: Style.s5
        anchors.verticalCenter: parent.verticalCenter
        name: nav.icon; size: 20
        color: nav.current ? Style.accentInk : Style.text
    }
    Label {
        x: ic.x + ic.width + Style.s4
        width: parent.width - x - Style.s3
        anchors.verticalCenter: parent.verticalCenter
        text: nav.text; wrapMode: Text.NoWrap; elide: Text.ElideRight
        font.pixelSize: Style.subtitleSize
        color: nav.current ? Style.accentInk : Style.text
    }
    MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; onClicked: nav.clicked() }
}
