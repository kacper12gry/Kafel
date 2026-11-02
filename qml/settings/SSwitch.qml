import QtQuick
import KafelSettings

Item {
    id: sw
    property bool checked: false
    signal toggled(bool value)
    implicitWidth: 46; implicitHeight: 24
    Rectangle {
        anchors.fill: parent
        color: sw.checked ? Theme.accent : "transparent"
        border.width: 2; border.color: sw.checked ? Theme.accent : Theme.subtext
        Rectangle {
            y: 4; height: parent.height - 8; width: height
            x: sw.checked ? parent.width - width - 4 : 4
            color: sw.checked ? "white" : Theme.subtext
            Behavior on x { NumberAnimation { duration: 120 } }
        }
    }
    MouseArea { anchors.fill: parent; onClicked: sw.toggled(!sw.checked) }
}
