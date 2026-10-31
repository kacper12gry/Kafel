import QtQuick
import QtWayland.Compositor
import QtWayland.Compositor.XdgShell
import Kafel.Core

// Okno klienta z dekoracją po stronie serwera: płaski pasek tytułu, przyciski, ramka, zmiana rozmiaru.
Item {
    id: chrome

    property var shell
    property XdgToplevel toplevel
    property XdgSurface xdgSurface

    property bool minimized: false
    readonly property bool maximized: toplevel ? toplevel.maximized : false
    readonly property bool fullscreen: toplevel ? toplevel.fullscreen : false
    readonly property bool active: toplevel ? toplevel.activated : false
    readonly property bool decorated: toplevel && toplevel.decorationMode === XdgToplevel.ServerSideDecoration
                                      && !fullscreen
    readonly property string title: toplevel && toplevel.title ? toplevel.title : appName
    readonly property string appId: toplevel ? toplevel.appId : ""
    readonly property string appName: Apps.nameForAppId(appId)
    readonly property string icon: Apps.iconForAppId(appId)

    readonly property int border: decorated && !maximized ? KTheme.borderWidth : 0
    readonly property int titleHeight: decorated ? KTheme.titleBarHeight : 0

    // geometria sprzed maksymalizacji
    property rect restoreGeometry: Qt.rect(0, 0, 0, 0)

    visible: !minimized
    width: surfaceItem.width + 2 * border
    height: surfaceItem.height + titleHeight + border

    function takeFocus() { surfaceItem.takeFocus() }
    function close() { toplevel.sendClose() }

    // Pozycję przy (de)maksymalizacji i pełnym ekranie ustawia ShellSurfaceItem (moveItem)
    // na podstawie WaylandOutput.availableGeometry – tu wysyłamy tylko rozmiar.
    function toggleMaximize() {
        if (maximized) {
            toplevel.sendUnmaximized(Qt.size(restoreGeometry.width, restoreGeometry.height))
        } else {
            restoreGeometry = Qt.rect(x, y, surfaceItem.width, surfaceItem.height)
            toplevel.sendMaximized(Qt.size(shell.workArea.width, shell.workArea.height - (decorated ? KTheme.titleBarHeight : 0)))
        }
    }
    Connections {
        target: chrome.toplevel
        function onActivatedChanged() {
            if (chrome.toplevel.activated && chrome.shell.activeWindow !== chrome)
                chrome.shell.activate(chrome)
        }
        // ShellSurfaceItem po demaksymalizacji ustawia własną (zerową) pozycję – przywracamy naszą
        function onMaximizedChanged() {
            if (!chrome.toplevel.maximized && chrome.restoreGeometry.width > 0)
                Qt.callLater(() => { chrome.x = chrome.restoreGeometry.x; chrome.y = chrome.restoreGeometry.y })
        }
        function onFullscreenChanged() {
            if (!chrome.toplevel.fullscreen && chrome.restoreGeometry.width > 0)
                Qt.callLater(() => { chrome.x = chrome.restoreGeometry.x; chrome.y = chrome.restoreGeometry.y })
        }
        function onSetMaximized() { if (!chrome.maximized) chrome.toggleMaximize() }
        function onUnsetMaximized() { if (chrome.maximized) chrome.toggleMaximize() }
        function onSetMinimized() { chrome.shell.minimize(chrome) }
        function onSetFullscreen(output) {
            chrome.restoreGeometry = Qt.rect(chrome.x, chrome.y, surfaceItem.width, surfaceItem.height)
            chrome.z = 150000
            chrome.toplevel.sendFullscreen(Qt.size(chrome.shell.width, chrome.shell.height))
        }
        function onUnsetFullscreen() {
            chrome.z = ++chrome.shell.topZ
            chrome.toplevel.sendUnmaximized(Qt.size(chrome.restoreGeometry.width, chrome.restoreGeometry.height))
        }
    }

    // Ramka + pasek tytułu
    Rectangle {
        id: frame
        anchors.fill: parent
        visible: chrome.decorated
        color: chrome.active ? KTheme.accent : "#3b3b3b"
        border.width: chrome.border
        border.color: chrome.active ? KTheme.accentLight : "#555555"
        Behavior on color { ColorAnimation { duration: 150 } }

        Item {
            id: titleBar
            x: chrome.border
            y: 0
            width: parent.width - 2 * chrome.border
            height: chrome.titleHeight

            Image {
                id: titleIcon
                x: 8
                anchors.verticalCenter: parent.verticalCenter
                width: 16; height: 16
                sourceSize: Qt.size(16, 16)
                source: chrome.icon ? "image://icon/" + chrome.icon : ""
                visible: chrome.icon !== ""
            }

            MouseArea {
                anchors.fill: parent
                drag.target: chrome.maximized ? null : chrome
                drag.threshold: 2
                acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                onPressed: chrome.shell.activate(chrome)
                onDoubleClicked: chrome.toggleMaximize()
                onClicked: (mouse) => { if (mouse.button === Qt.MiddleButton) chrome.shell.minimize(chrome) }
            }

            Text {
                anchors.centerIn: parent
                width: parent.width - 2 * captionButtons.width - 40
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                text: chrome.title
                color: chrome.active ? "white" : "#bbbbbb"
                font.family: KTheme.font
                font.pixelSize: 13
            }

            Row {
                id: captionButtons
                anchors.right: parent.right
                anchors.top: parent.top
                height: parent.height

                component Caption: Rectangle {
                    id: cap
                    property string glyph
                    property color hoverColor: Qt.lighter(KTheme.accent, 1.3)
                    signal activated()
                    width: 46
                    height: parent.height
                    color: capArea.pressed ? Qt.darker(hoverColor, 1.2) : capArea.containsMouse ? hoverColor : "transparent"
                    Canvas {
                        anchors.centerIn: parent
                        width: 10; height: 10
                        property string g: cap.glyph
                        onGChanged: requestPaint()
                        onPaint: {
                            var c = getContext("2d")
                            c.reset()
                            c.strokeStyle = "white"
                            c.lineWidth = 1
                            c.beginPath()
                            if (g === "min") { c.moveTo(0, 9.5); c.lineTo(10, 9.5) }
                            else if (g === "max") { c.rect(0.5, 0.5, 9, 9) }
                            else if (g === "restore") { c.rect(0.5, 2.5, 7, 7); c.moveTo(2.5, 2.5); c.lineTo(2.5, 0.5); c.lineTo(9.5, 0.5); c.lineTo(9.5, 7.5); c.lineTo(7.5, 7.5) }
                            else if (g === "close") { c.moveTo(0, 0); c.lineTo(10, 10); c.moveTo(10, 0); c.lineTo(0, 10) }
                            c.stroke()
                        }
                    }
                    MouseArea {
                        id: capArea
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: cap.activated()
                    }
                }

                Caption { glyph: "min"; onActivated: chrome.shell.minimize(chrome) }
                Caption { glyph: chrome.maximized ? "restore" : "max"; onActivated: chrome.toggleMaximize() }
                Caption { glyph: "close"; hoverColor: "#e81123"; onActivated: chrome.close() }
            }
        }
    }

    ShellSurfaceItem {
        id: surfaceItem
        x: chrome.border
        y: chrome.titleHeight
        shellSurface: chrome.xdgSurface
        moveItem: chrome
        autoCreatePopupItems: true
        onSurfaceDestroyed: {
            chrome.shell.removeWindow(chrome)
            chrome.destroy()
        }
    }

    // Uchwyty zmiany rozmiaru (prawa krawędź, dolna, róg) – tylko dla okien z naszą dekoracją.
    component ResizeHandle: MouseArea {
        property bool horizontal
        property bool vertical
        property real startW
        property real startH
        property point startPos
        enabled: chrome.decorated && !chrome.maximized
        cursorShape: horizontal && vertical ? Qt.SizeFDiagCursor : horizontal ? Qt.SizeHorCursor : Qt.SizeVerCursor
        onPressed: (mouse) => {
            startW = surfaceItem.width
            startH = surfaceItem.height
            startPos = mapToItem(chrome.parent, mouse.x, mouse.y)
            chrome.shell.activate(chrome)
        }
        onPositionChanged: (mouse) => {
            var p = mapToItem(chrome.parent, mouse.x, mouse.y)
            var w = horizontal ? Math.max(160, startW + p.x - startPos.x) : startW
            var h = vertical ? Math.max(100, startH + p.y - startPos.y) : startH
            chrome.toplevel.sendResizing(Qt.size(w, h))
        }
        onReleased: chrome.toplevel.sendUnmaximized(Qt.size(surfaceItem.width, surfaceItem.height))
    }
    ResizeHandle { horizontal: true; x: parent.width - 4; y: chrome.titleHeight; width: 8; height: parent.height - chrome.titleHeight - 8 }
    ResizeHandle { vertical: true; x: 0; y: parent.height - 4; width: parent.width - 8; height: 8 }
    ResizeHandle { horizontal: true; vertical: true; x: parent.width - 8; y: parent.height - 8; width: 12; height: 12 }
}
