import QtQuick
import Kafel.Core
import "layout.js" as L

// Kafelek ekranu Start (aplikacja lub żywy kafelek).
Item {
    id: tile

    property var start              // StartScreen
    property var tileData           // { id, size }
    property int groupIndex
    property int tileIndex
    property real enterDelay: 0

    readonly property bool isLive: tileData.id.indexOf("live:") === 0
    readonly property string liveKind: isLive ? tileData.id.substring(5) : ""
    readonly property var app: isLive ? ({}) : Apps.get(tileData.id)
    readonly property string label: isLive ? ({ clock: "Zegar", calendar: "Kalendarz", system: "Ten komputer" })[liveKind] || ""
                                           : (app.name || tileData.id)
    readonly property var dims: L.SIZES[tileData.size] || L.SIZES.medium
    readonly property bool selected: start.selection && start.selection.g === groupIndex && start.selection.t === tileIndex
    readonly property bool dragging: mouse.drag.active

    width: KTheme.span(dims.w)
    height: KTheme.span(dims.h)
    z: dragging ? 1000 : 0

    // animacja wejścia (kafelki „wjeżdżają” od prawej, kolumnami)
    opacity: 1
    transform: Translate { id: shift }
    function playEnter() {
        enterAnim.stop()
        tile.opacity = 0
        shift.x = 90
        enterAnim.start()
    }
    SequentialAnimation {
        id: enterAnim
        PauseAnimation { duration: tile.enterDelay }
        ParallelAnimation {
            NumberAnimation { target: shift; property: "x"; to: 0; duration: 420; easing.type: Easing.OutCubic }
            NumberAnimation { target: tile; property: "opacity"; to: 1; duration: 300 }
        }
    }

    Rectangle {
        id: face
        anchors.fill: parent
        color: KTheme.tileColor(tile.tileData.id)
        scale: mouse.pressed && !tile.dragging ? 0.96 : 1
        Behavior on scale { NumberAnimation { duration: 90 } }

        // delikatny gradient dla głębi
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.rgba(1, 1, 1, 0.06) }
                GradientStop { position: 1; color: Qt.rgba(0, 0, 0, 0.06) }
            }
        }

        LiveTile {
            anchors.fill: parent
            visible: tile.isLive
            running: tile.isLive && tile.start.shown
            kind: tile.liveKind
            size: tile.tileData.size
        }

        Image {
            id: iconImage
            visible: !tile.isLive
            readonly property int s: tile.tileData.size === "small" ? 36 : tile.tileData.size === "large" ? 96 : 56
            width: s; height: s
            sourceSize: Qt.size(s, s)
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: tile.tileData.size === "small" ? 0 : -8
            source: !tile.isLive ? "image://icon/" + (tile.app.icon || "application-x-executable") : ""
            asynchronous: true
        }

        Text {
            visible: tile.tileData.size !== "small"
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 8
            text: tile.label
            elide: Text.ElideRight
            color: "white"
            font.family: KTheme.font
            font.pixelSize: 12
        }

        // ramka podświetlenia
        Rectangle {
            anchors.fill: parent
            color: "transparent"
            border.width: tile.selected ? 3 : 2
            border.color: tile.selected ? "white" : Qt.rgba(1, 1, 1, 0.35)
            visible: tile.selected || mouse.containsMouse
        }
        // znacznik zaznaczenia (trójkąt w rogu)
        Canvas {
            visible: tile.selected
            anchors.top: parent.top
            anchors.right: parent.right
            width: 28; height: 28
            onPaint: {
                var c = getContext("2d")
                c.reset()
                c.fillStyle = "white"
                c.beginPath(); c.moveTo(0, 0); c.lineTo(28, 0); c.lineTo(28, 28); c.closePath(); c.fill()
                c.strokeStyle = KTheme.accent; c.lineWidth = 2
                c.beginPath(); c.moveTo(14, 8); c.lineTo(18, 12); c.lineTo(24, 5); c.stroke()
            }
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        drag.target: tile
        drag.threshold: 12
        onClicked: (ev) => {
            if (ev.button === Qt.RightButton || tile.start.selection)
                tile.start.toggleSelection(tile.groupIndex, tile.tileIndex)
            else
                tile.start.activateTile(tile.tileData)
        }
        onPressAndHold: tile.start.toggleSelection(tile.groupIndex, tile.tileIndex)
        onReleased: {
            if (drag.active || tile.x !== tile.homeX || tile.y !== tile.homeY) {
                var p = tile.mapToItem(tile.start.tilesRoot, tile.width / 2, tile.height / 2)
                tile.start.dropTile(tile.groupIndex, tile.tileIndex, p)
            }
        }
    }
    property real homeX
    property real homeY
}
