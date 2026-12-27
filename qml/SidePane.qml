import QtQuick
import Kafel.Ui

// Panel wysuwany z prawej krawędzi (Ustawienia, Personalizuj): nagłówek z powrotem, przewijana treść.
Rectangle {
    id: pane
    property string title
    property bool shown: false
    default property alias content: body.data
    signal closeRequested()

    width: 360
    height: parent.height
    x: shown ? parent.width - width : parent.width
    visible: x < parent.width
    color: Style.surface
    Behavior on x { NumberAnimation { duration: Style.ms(220); easing.type: Easing.OutCubic } }

    Rectangle { width: 3; height: parent.height; color: Style.accent }

    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons }

    Row {
        x: Style.s5; y: Style.s6
        spacing: Style.s3
        Button { icon: "arrow-left"; tip: qsTr("Wstecz"); kind: "subtle"; anchors.verticalCenter: parent.verticalCenter; onClicked: pane.closeRequested() }
        Label { anchors.verticalCenter: parent.verticalCenter; text: pane.title; level: "display"; font.pixelSize: 26 }
    }

    Flickable {
        id: flick
        x: Style.s5; y: 100
        width: parent.width - 2 * Style.s5
        height: parent.height - y - Style.s4
        contentHeight: body.childrenRect.height
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        Item { id: body; width: parent.width }
    }
    ScrollBar { flickable: flick; parent: pane }
}
