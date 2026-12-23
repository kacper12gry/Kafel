import QtQuick
import Kafel.Ui
import "layout.js" as L

// Dolny pasek poleceń dla zaznaczonego kafelka.
Rectangle {
    id: bar
    property var start
    readonly property var tile: start.selection ? start.selectedTile() : null

    height: 96
    color: KTheme.surface

    MouseArea { anchors.fill: parent } // nie przepuszczaj kliknięć pod spód

    // pasek ekranu Start (bez zaznaczonego kafelka)
    Row {
        x: 40
        anchors.verticalCenter: parent.verticalCenter
        spacing: 12
        visible: !bar.tile
        RoundButton { ink: KTheme.text; inkInverse: KTheme.surface;
            icon: bar.start.customizing ? "open" : "resize"
            label: bar.start.customizing ? qsTr("Gotowe") : qsTr("Dostosuj")
            checked: bar.start.customizing
            onClicked: { bar.start.customizing = !bar.start.customizing; bar.start.startBar = bar.start.customizing }
        }
        RoundButton { ink: KTheme.text; inkInverse: KTheme.surface;
            id: addTileButton
            icon: "pin"
            label: qsTr("Dodaj kafelek")
            checked: liveMenu.visible
            onClicked: liveMenu.visible = !liveMenu.visible
        }
        RoundButton { ink: KTheme.text; inkInverse: KTheme.surface;
            icon: "settings"
            label: qsTr("Personalizuj")
            onClicked: { bar.start.startBar = false; bar.start.customizing = false; bar.start.personalizing = true }
        }
    }

    Row {
        x: 40
        anchors.verticalCenter: parent.verticalCenter
        spacing: 12
        visible: bar.tile !== null

        RoundButton { ink: KTheme.text; inkInverse: KTheme.surface;
            icon: "unpin"
            label: qsTr("Odepnij od ekranu Start")
            onClicked: bar.start.unpinSelected()
        }
        RoundButton { ink: KTheme.text; inkInverse: KTheme.surface;
            readonly property bool taskPinned: bar.tile && bar.start.shell.isTaskPinned(bar.tile.id)
            icon: "pin"
            label: taskPinned ? qsTr("Odepnij od paska zadań") : qsTr("Przypnij do paska zadań")
            enabled: bar.tile && bar.tile.id.indexOf("live:") !== 0
            onClicked: taskPinned ? bar.start.shell.unpinFromTaskbar(bar.tile.id) : bar.start.shell.pinToTaskbar(bar.tile.id)
        }
        RoundButton { ink: KTheme.text; inkInverse: KTheme.surface;
            id: resizeButton
            icon: "resize"
            label: qsTr("Zmień rozmiar")
            checked: sizeMenu.visible
            onClicked: sizeMenu.visible = !sizeMenu.visible
        }
        RoundButton { ink: KTheme.text; inkInverse: KTheme.surface;
            icon: "group"
            label: qsTr("Przenieś do nowej grupy")
            onClicked: bar.start.moveSelectedToNewGroup()
        }
        RoundButton { ink: KTheme.text; inkInverse: KTheme.surface;
            icon: "open"
            label: qsTr("Otwórz")
            enabled: bar.tile && bar.tile.id.indexOf("live:") !== 0
            onClicked: {
                var s = bar.start.selection, t = bar.tile
                bar.start.selection = null
                bar.start.activateTile(t, bar.start.tileItemFor(s.g, s.t))
            }
        }
    }

    onTileChanged: if (!tile) sizeMenu.visible = false
    onVisibleChanged: if (!visible) liveMenu.visible = false

    // żywe kafelki do dodania (te, których jeszcze nie ma na ekranie Start)
    MenuList {
        id: liveMenu
        visible: false
        width: 240
        x: 40 + addTileButton.x
        y: -height - 8
        items: bar.start.liveKinds.map(k => ({ id: k.id, label: k.label, icon: k.icon, enabled: !bar.start.hasTile(k.id) }))
        onTriggered: (item) => { bar.start.addLiveTile(item.id); liveMenu.visible = false }
    }

    Rectangle {
        id: sizeMenu
        visible: false
        x: 40 + resizeButton.x
        y: -height - 4
        width: 160
        height: sizeCol.height + 8
        color: KTheme.surface
        border.color: KTheme.outline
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
                    color: sm.containsMouse ? KTheme.hover : "transparent"
                    Text {
                        x: 14; anchors.verticalCenter: parent.verticalCenter
                        text: (parent.current ? "✓  " : "    ") + L.SIZE_LABELS[parent.modelData]
                        font.family: KTheme.font; font.pixelSize: 14; color: KTheme.text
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
