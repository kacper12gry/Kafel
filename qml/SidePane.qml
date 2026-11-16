import QtQuick

// Panel wysuwany z prawej krawędzi (Ustawienia, Urządzenia, Udostępnij).
Rectangle {
    id: pane
    property string title
    property bool shown: false
    default property alias content: body.data
    signal closeRequested()

    width: 346
    height: parent.height
    x: shown ? parent.width - width : parent.width
    visible: x < parent.width
    color: KTheme.surface
    Behavior on x { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }

    Rectangle { width: 1; height: parent.height; color: KTheme.accent }

    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons }

    Row {
        x: 20; y: 32
        spacing: 12
        Rectangle {
            width: 32; height: 32; radius: 16
            color: "transparent"
            border.color: KTheme.text; border.width: 2
            CharmIcon { anchors.centerIn: parent; width: 16; height: 16; name: "back"; color: KTheme.text }
            MouseArea { anchors.fill: parent; onClicked: pane.closeRequested() }
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: pane.title
            color: KTheme.text; font.family: KTheme.font; font.pixelSize: 26; font.weight: Font.Light
        }
    }

    Flickable {
        x: 24; y: 100
        width: parent.width - 48
        height: parent.height - y - 20
        contentHeight: body.childrenRect.height
        clip: true
        Item { id: body; width: parent.width }
    }
}
