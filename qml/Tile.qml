import QtQuick
import Kafel.Core
import Kafel.Ui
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
    readonly property string label: isLive ? ({ clock: qsTr("Zegar"), calendar: qsTr("Kalendarz"), system: qsTr("Ten komputer"), desktop: qsTr("Pulpit"),
                                                media: Media.available ? Media.player || qsTr("Multimedia") : qsTr("Multimedia"), photos: qsTr("Zdjęcia") })[liveKind] || ""
                                           : (app.name || tileData.id)
    readonly property var dims: L.SIZES[tileData.size] || L.SIZES.medium
    readonly property color tileColor: (!isLive && Apps.iconColor(app.icon || "")) || KTheme.tileColor(tileData.id)
    readonly property bool selected: start.selection && start.selection.g === groupIndex && start.selection.t === tileIndex
    readonly property bool focused: start.kbFocus !== null && start.kbFocus.g === groupIndex && start.kbFocus.t === tileIndex
    readonly property bool dragging: mouse.drag.active

    // żywy kafelek aplikacji: otwarte okna tej aplikacji, miniatura ostatniego
    readonly property var appWindows: isLive ? [] : start.shell.windows.filter(w => w.desktopId === tileData.id)
    readonly property var thumbWindow: {
        for (var i = appWindows.length - 1; i >= 0; --i)
            if (appWindows[i].thumbnail.toString() !== "") return appWindows[i]
        return null
    }
    property int page: 0
    Timer {
        interval: 4500 + Math.random() * 3000
        repeat: true
        running: tile.thumbWindow !== null && tile.start.shown && tile.tileData.size !== "small"
        onTriggered: tile.page = 1 - tile.page
        onRunningChanged: if (!running) tile.page = 0
    }
    function windowsLabel(n) {
        return qsTr("%n okno", "", n)
    }

    // miejsce w siatce grupy (z podglądem przeciągania); kafelek płynnie do niego dojeżdża
    property real slotX
    property real slotY
    x: slotX
    y: slotY
    // przeciąganie ustawia x i y wprost, a to zrywa powiązanie z siatką
    function settle() { x = Qt.binding(() => slotX); y = Qt.binding(() => slotY) }
    Behavior on x { enabled: !tile.dragging && tile.start.dragInfo !== null; NumberAnimation { duration: Style.ms(200); easing.type: Easing.OutCubic } }
    Behavior on y { enabled: !tile.dragging && tile.start.dragInfo !== null; NumberAnimation { duration: Style.ms(200); easing.type: Easing.OutCubic } }

    width: L.px(dims.w, start.grid.unit)
    height: L.px(dims.h, start.grid.unit)
    z: dragging ? 1000 : 0

    // przechylenie w stronę miejsca kliknięcia
    property real tiltX: 0
    property real tiltY: 0
    readonly property bool tilted: mouse.pressed && !dragging

    // animacja wejścia (kafelki „wjeżdżają” od prawej, kolumnami)
    opacity: 1
    transform: [
        Translate { id: shift },
        // przeciągany kafelek zostaje pod palcem, choć jego grupa się przesuwa (podgląd, przewijanie)
        Translate { x: tile.dragging ? tile.start.dragOffset : 0 },
        Rotation {
            origin.x: tile.width / 2
            origin.y: tile.height / 2
            axis { x: -tile.tiltY; y: tile.tiltX; z: 0 }
            angle: tile.tilted && (tile.tiltX !== 0 || tile.tiltY !== 0) ? (tile.dims.w >= 4 ? 4 : 8) : 0
            Behavior on angle { NumberAnimation { duration: Style.ms(90) } }
        }
    ]
    function playEnter() {
        enterAnim.stop()
        tile.opacity = 0
        shift.x = 90
        enterAnim.start()
    }
    SequentialAnimation {
        id: enterAnim
        PauseAnimation { duration: Style.ms(tile.enterDelay) }
        ParallelAnimation {
            NumberAnimation { target: shift; property: "x"; to: 0; duration: Style.ms(420); easing.type: Easing.OutCubic }
            NumberAnimation { target: tile; property: "opacity"; to: 1; duration: Style.ms(300) }
        }
    }

    Rectangle {
        id: face
        anchors.fill: parent
        color: Style.highContrast ? "black" : tile.tileColor
        border.color: "white"; border.width: Style.highContrast ? 2 : 0
        scale: tile.dragging ? 1.05 : tile.tilted ? 0.97 : tile.start.customizing ? 0.94 : 1
        opacity: tile.dragging ? 0.85 : 1
        Behavior on scale { NumberAnimation { duration: Style.ms(90) } }

        // delikatny gradient dla głębi
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.rgba(1, 1, 1, 0.06) }
                GradientStop { position: 1; color: Qt.rgba(0, 0, 0, 0.06) }
            }
        }

        // kafelek „Pulpit”: podgląd tapety, powrót do okien bez ich zmiany
        Item {
            anchors.fill: parent
            visible: tile.liveKind === "desktop"
            clip: true
            Wallpaper {
                anchors.fill: parent
                image: tile.start.shell.settings.wallpaper || ""
            }
            Rectangle { anchors.fill: parent; color: Qt.rgba(0, 0, 0, 0.18) }
            // miniatury otwartych okien na pulpicie bieżącego pulpitu
            Repeater {
                // sama liczba – lista okien jako model jest kosztowna (patrz podgląd w Taskbar.qml)
                model: tile.liveKind === "desktop" ? Math.min(4, tile.start.shell.windowsOn(tile.start.shell.currentWorkspace).length) : 0
                Rectangle {
                    required property int index
                    x: 14 + index * 16; y: 14 + index * 12
                    width: parent.width * 0.38; height: parent.height * 0.42
                    color: Qt.rgba(1, 1, 1, 0.85); border.color: Qt.rgba(0, 0, 0, 0.35)
                    Rectangle { width: parent.width; height: 7; color: KTheme.accent }
                }
            }
            Rectangle {   // pasek zadań na miniaturze
                anchors.bottom: parent.bottom; width: parent.width; height: 6
                color: Qt.rgba(0, 0, 0, 0.5)
            }
        }

        MediaTile {
            anchors.fill: parent
            visible: tile.liveKind === "media"
            size: tile.tileData.size
        }
        PhotosTile {
            anchors.fill: parent
            visible: tile.liveKind === "photos"
            running: visible && tile.start.shown
            size: tile.tileData.size
        }
        LiveTile {
            anchors.fill: parent
            visible: tile.isLive && ["desktop", "media", "photos"].indexOf(tile.liveKind) < 0
            running: tile.isLive && tile.start.shown
            kind: tile.liveKind
            size: tile.tileData.size
        }

        Item {
            id: appPages
            anchors.fill: parent
            clip: true
            visible: !tile.isLive

            Item {
                width: parent.width
                height: parent.height * 2
                y: -tile.page * parent.height
                Behavior on y { NumberAnimation { duration: Style.ms(600); easing.type: Easing.OutCubic } }

                // strona 1: ikona
                Item {
                    width: appPages.width
                    height: appPages.height
        Image {
            id: iconImage
            visible: !tile.isLive
            readonly property int s: tile.tileData.size === "small" ? 36 : tile.tileData.size === "large" ? 96 : 56
            width: s; height: s
            sourceSize: Qt.size(s, s)
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: tile.tileData.size === "small" ? 0 : -8
            source: !tile.isLive ? KTheme.icon(tile.app.icon || "application-x-executable") : ""
        }
                }
                // strona 2: miniatura ostatniego okna aplikacji
                Item {
                    y: appPages.height
                    width: appPages.width
                    height: appPages.height
                    Image {
                        anchors.fill: parent
                        anchors.margins: 6
                        anchors.bottomMargin: 26
                        source: tile.thumbWindow ? tile.thumbWindow.thumbnail : ""
                        fillMode: Image.PreserveAspectFit
                        cache: false
                    }
                }
            }
        }

        Text {
            visible: tile.tileData.size !== "small"
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 8
            textFormat: Text.PlainText
            text: tile.label
            elide: Text.ElideRight
            color: "white"
            font.family: KTheme.font
            font.pixelSize: 12
        }

        // plakietka: liczba otwartych okien aplikacji
        Rectangle {
            visible: tile.appWindows.length > 0
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 6
            width: Math.max(20, badgeText.implicitWidth + 10)
            height: 20
            color: Qt.rgba(0, 0, 0, 0.35)
            Text {
                id: badgeText
                anchors.centerIn: parent
                text: tile.page === 1 && tile.tileData.size !== "small" ? tile.windowsLabel(tile.appWindows.length) : tile.appWindows.length
                color: "white"; font.family: KTheme.font; font.pixelSize: 12; font.bold: true
            }
        }

        // nieprzeczytane (liczbę podaje program)
        CountBadge {
            readonly property var badge: tile.isLive ? null : tile.start.shell.badges[tile.tileData.id] || null
            anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 6
            size: 20
            count: badge ? badge.count : 0
        }

        // podświetlenie pod kursorem: lekkie rozjaśnienie i ramka, wchodzą płynnie
        readonly property bool hovered: mouse.containsMouse && !tile.start.dragInfo && !tile.selected
        Rectangle {
            anchors.fill: parent
            color: Qt.rgba(1, 1, 1, 0.07)
            border.width: 2
            border.color: Qt.rgba(1, 1, 1, 0.4)
            opacity: face.hovered ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Style.ms(120) } }
        }
        // ramka zaznaczenia
        Rectangle {
            anchors.fill: parent
            color: "transparent"
            border.width: 3
            border.color: "white"
            visible: tile.selected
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

    // fokus klawiatury
    Rectangle {
        anchors.fill: parent
        anchors.margins: -4
        visible: tile.focused
        color: "transparent"
        border.color: "white"
        border.width: 2
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        preventStealing: true
        enabled: !tile.start.zoomedOut
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        drag.target: tile
        drag.threshold: 12
        drag.onActiveChanged: if (drag.active) tile.start.beginDrag(tile, tile.groupIndex, tile.tileIndex)
        onPressed: (ev) => {
            // -1..1 względem środka; blisko środka – bez przechylenia (samo wciśnięcie)
            var dx = (ev.x - width / 2) / (width / 2), dy = (ev.y - height / 2) / (height / 2)
            tile.tiltX = Math.abs(dx) > 0.25 ? dx : 0
            tile.tiltY = Math.abs(dy) > 0.25 ? dy : 0
        }
        onPositionChanged: if (drag.active) { tile.start.dragMoved(); tile.start.updateDrag() }
        onClicked: (ev) => {
            if (ev.button === Qt.RightButton || tile.start.selection || tile.start.customizing)
                tile.start.toggleSelection(tile.groupIndex, tile.tileIndex)
            else
                tile.start.activateTile(tile.tileData, tile)
        }
        onPressAndHold: tile.start.toggleSelection(tile.groupIndex, tile.tileIndex)
        onReleased: if (tile.start.dragItem === tile) tile.start.endDrag()
        onCanceled: if (tile.start.dragItem === tile) tile.start.cancelDrag()
    }

    // sterowanie odtwarzaczem na kafelku „Multimedia” (nad obszarem przeciągania; nie przy dostosowywaniu)
    Row {
        visible: tile.liveKind === "media" && Media.available && tile.tileData.size !== "small"
                 && !tile.start.customizing && !tile.start.selection
        anchors.right: parent.right; anchors.rightMargin: 6
        anchors.bottom: parent.bottom; anchors.bottomMargin: 6
        spacing: 2
        component MediaButton: Rectangle {
            id: mb
            property string icon
            signal clicked()
            width: 30; height: 30
            color: mbm.pressed ? Qt.rgba(1, 1, 1, 0.35) : mbm.containsMouse ? Qt.rgba(1, 1, 1, 0.2) : "transparent"
            Icon { anchors.centerIn: parent; name: mb.icon; size: 16; color: "white" }
            MouseArea { id: mbm; anchors.fill: parent; hoverEnabled: true; onClicked: mb.clicked() }
        }
        MediaButton { icon: "previous"; visible: Media.canPrevious; onClicked: Media.previous() }
        MediaButton { icon: Media.playing ? "pause" : "play"; onClicked: Media.playPause() }
        MediaButton { icon: "next"; visible: Media.canNext; onClicked: Media.next() }
    }
}
