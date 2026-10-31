import QtQuick
import "layout.js" as L

// Dolny pasek poleceń dla zaznaczonego kafelka.
Rectangle {
    id: bar
    property var start
    readonly property var tile: start.selection ? start.selectedTile() : null

    height: 96
    color: "#1f1f1f"

    MouseArea { anchors.fill: parent } // nie przepuszczaj kliknięć pod spód

    Row {
        x: 40
        anchors.verticalCenter: parent.verticalCenter
        spacing: 12

        RoundButton {
            icon: "unpin"
            label: "Odepnij od ekranu Start"
            onClicked: bar.start.unpinSelected()
        }
        RoundButton {
            id: resizeButton
            icon: "resize"
            label: "Zmień rozmiar"
            checked: sizeMenu.visible
            onClicked: sizeMenu.visible = !sizeMenu.visible
        }
        RoundButton {
            icon: "group"
            label: "Przenieś do nowej grupy"
            onClicked: bar.start.moveSelectedToNewGroup()
        }
        RoundButton {
            icon: "open"
            label: "Otwórz"
            enabled: bar.tile && bar.tile.id.indexOf("live:") !== 0
            onClicked: { var t = bar.tile; bar.start.selection = null; bar.start.activateTile(t) }
        }
    }

    onTileChanged: if (!tile) sizeMenu.visible = false

    Rectangle {
        id: sizeMenu
        visible: false
        x: 40 + resizeButton.x
        y: -height - 4
        width: 160
        height: sizeCol.height + 8
        color: "#f2f2f2"
        border.color: "#bbbbbb"
        Column {
            id: sizeCol
            y: 4
            width: parent.width
            Repeater {
                model: L.SIZE_NAMES
                Rectangle {
                    required property string modelData
                    readonly property bool current: bar.tile && bar.tile.size === modelData
                    width: sizeCol.width; height: 32
                    color: sm.containsMouse ? "#dddddd" : "transparent"
                    Text {
                        x: 14; anchors.verticalCenter: parent.verticalCenter
                        text: (parent.current ? "✓  " : "    ") + L.SIZE_LABELS[parent.modelData]
                        font.family: KTheme.font; font.pixelSize: 14; color: "#111"
                    }
                    MouseArea {
                        id: sm
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: { bar.start.resizeSelected(parent.modelData); sizeMenu.visible = false }
                    }
                }
            }
        }
    }
}
