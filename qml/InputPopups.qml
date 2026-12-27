import QtQuick
import QtWayland.Compositor
import Kafel.Core

// Okienko metody wprowadzania (lista znaków fcitx5 / IBus) przy kursorze tekstu, w oknie powłoki, w którym jest pole.
// Pod kursorem, a gdy tam nie ma miejsca – nad nim. Kliknięcie znaku nie zabiera fokusu polu.
Item {
    id: popups
    property var shell
    property var host: shell                // ShellWindow albo ExtraScreen
    readonly property bool here: InputMethods.active && InputMethods.window === Window.window && !!shell && !shell.locked
    property alias items: list
    // jak powierzchnie okien (WindowChrome.surfaceScale)
    readonly property real surfaceScale: host && host.output && host.output.scaleFactor > 0 ? host.pixelRatio / host.output.scaleFactor : 1
    anchors.fill: parent

    Repeater {
        id: list
        model: InputMethods.popups
        WaylandQuickItem {
            id: item
            required property var modelData
            readonly property rect at: popups.mapFromItem(null, InputMethods.cursor)
            readonly property bool below: at.y + at.height + 4 + height * scale <= popups.height
            surface: modelData
            focusOnClick: false
            transformOrigin: Item.TopLeft
            scale: popups.surfaceScale
            visible: popups.here && !!surface && surface.hasContent
            width: surface ? surface.destinationSize.width : 0
            height: surface ? surface.destinationSize.height : 0
            x: Math.round(Math.max(0, Math.min(at.x, popups.width - width * scale)))
            y: Math.round(below ? at.y + at.height + 4 : Math.max(0, at.y - 4 - height * scale))
            function tell() { if (visible && surface) InputMethods.placed(surface, mapToItem(null, 0, 0, width, height), scale) }
            onXChanged: tell()
            onYChanged: tell()
            onVisibleChanged: tell()
        }
    }
}
