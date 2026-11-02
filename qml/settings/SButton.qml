import QtQuick
import KafelSettings

Rectangle {
    id: btn
    property string text
    property bool primary: false
    property bool checked: false
    signal clicked()
    implicitWidth: label.implicitWidth + 28
    implicitHeight: 34
    opacity: enabled ? 1 : 0.45
    color: primary ? (area.containsMouse ? Qt.lighter(Theme.accent, 1.15) : Theme.accent)
                   : checked ? Theme.hover : area.containsMouse ? Theme.hover : "transparent"
    border.width: primary ? 0 : 1
    border.color: checked ? Theme.accent : Theme.line
    Text {
        id: label
        anchors.centerIn: parent
        text: btn.text
        color: btn.primary ? Theme.accentText : Theme.text
        font.family: Theme.font; font.pixelSize: 14
    }
    MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; onClicked: btn.clicked() }
}
