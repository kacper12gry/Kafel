import QtQuick
import Kafel.Core
import Kafel.Ui

// Przełącznik okien Alt+Tab (lista i wybór: ShellWindow.switcherStep).
Rectangle {
    id: switcher
    property var shell
    visible: false
    z: 350000
    anchors.centerIn: parent
    readonly property int thumbW: 220
    readonly property int thumbH: 140
    width: Math.min(parent.width - 80, switcherRow.implicitWidth + 40)
    height: thumbH + 90
    color: KTheme.overlay
    border.color: KTheme.accent
    border.width: 2

    Flickable {
        anchors.fill: parent
        anchors.margins: 20
        anchors.bottomMargin: 50
        contentWidth: switcherRow.implicitWidth
        clip: true
        contentX: Math.max(0, Math.min(contentWidth - width, shell.switcherIndex * (switcher.thumbW + 12) - width / 2 + switcher.thumbW / 2))
        Row {
            id: switcherRow
            spacing: 12
            Repeater {
                model: switcher.visible ? shell.switcherList : []
                Rectangle {
                    id: thumb
                    required property var modelData
                    required property int index
                    width: switcher.thumbW
                    height: switcher.thumbH
                    color: index === shell.switcherIndex ? KTheme.hover : "transparent"
                    border.color: index === shell.switcherIndex ? KTheme.text : "transparent"
                    border.width: 2
                    // miniatura na żywo (tylko gdy przełącznik jest widoczny)
                    ShaderEffectSource {
                        anchors.centerIn: parent
                        readonly property real sc: Math.min((parent.width - 16) / Math.max(1, thumb.modelData.width),
                                                            (parent.height - 16) / Math.max(1, thumb.modelData.height))
                        width: thumb.modelData.width * sc
                        height: thumb.modelData.height * sc
                        sourceItem: thumb.modelData.minimized ? null : thumb.modelData
                        visible: !thumb.modelData.minimized
                        live: true
                    }
                    Image {
                        anchors.centerIn: parent
                        visible: thumb.modelData.minimized
                        width: 64; height: 64
                        sourceSize: Qt.size(64, 64)
                        source: KTheme.icon(thumb.modelData.icon || "application-x-executable")
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: { shell.switcherIndex = thumb.index; shell.switcherFinish(true) }
                    }
                }
            }
        }
    }
    Text {
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 16
        anchors.horizontalCenter: parent.horizontalCenter
        width: parent.width - 40
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
        textFormat: Text.PlainText
        text: shell.switcherList[shell.switcherIndex] ? shell.switcherList[shell.switcherIndex].title : ""
        color: KTheme.text; font.family: KTheme.font; font.pixelSize: 15
    }
}
