import QtQuick
import Kafel.Ui

// Podgląd okna (Alt+Tab, pasek zadań) wpisany w podany obszar. Okno na tym samym ekranie jest pokazywane na żywo.
// ShaderEffectSource nie umie wziąć elementu z innego okna Qt, a każdy ekran jest osobnym oknem – okno z innego
// ekranu pokazuje jego miniatura, odświeżana, dopóki podgląd widać. Zminimalizowane: ikona programu.
Item {
    id: preview
    property var win: null               // WindowChrome
    property int iconSize: 64
    property string icon: win ? win.icon : ""
    property bool live: true

    readonly property bool minimized: !win || win.minimized
    readonly property bool sameScreen: !!win && !!win.Window.window && win.Window.window === preview.Window.window

    ShaderEffectSource {
        anchors.centerIn: parent
        readonly property real sc: preview.win ? Math.min(preview.width / Math.max(1, preview.win.width),
                                                          preview.height / Math.max(1, preview.win.height)) : 0
        width: preview.win ? preview.win.width * sc : 0
        height: preview.win ? preview.win.height * sc : 0
        sourceItem: preview.live && preview.sameScreen && !preview.minimized ? preview.win : null
        visible: preview.sameScreen && !preview.minimized
        live: preview.live
    }
    Image {
        id: still
        anchors.fill: parent
        fillMode: Image.PreserveAspectFit
        visible: !preview.sameScreen && !preview.minimized
        source: visible ? preview.win.thumbnail : ""
    }
    Timer {
        interval: 1000
        repeat: true
        triggeredOnStart: true
        running: preview.live && !!preview.win && !preview.sameScreen && !preview.minimized
        onTriggered: preview.win.updateThumbnail()
    }
    Image {
        anchors.centerIn: parent
        visible: preview.minimized
        width: preview.iconSize; height: preview.iconSize
        sourceSize: Qt.size(preview.iconSize, preview.iconSize)
        source: KTheme.icon(preview.icon || "application-x-executable")
    }
}
