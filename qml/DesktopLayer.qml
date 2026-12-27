import QtQuick
import QtWayland.Compositor
import QtWayland.Compositor.XdgShell
import Kafel.Core

// Okno z plikami pulpitu (src/desktopfiles.*) na tapecie, pod wszystkimi oknami i na każdym pulpicie. Nie jest zwykłym oknem:
// nie ma go w shell.windows, więc ani na pasku zadań, ani pod Alt+Tab, ani w zapisie okien.
WaylandQuickItem {
    id: layer
    property var shell
    property var toplevel: null
    property var xdgSurface: null
    readonly property bool shown: visible && !!surface && surface.hasContent
    readonly property bool covered: shell.windows.some(w => w.visible && w.host === shell)

    // pierwsze okno procesu pulpitu
    function take(newToplevel, newSurface) {
        const client = newSurface.surface ? newSurface.surface.client : null
        if (toplevel || !client || !DesktopFiles.owns(client.processId)) return false
        toplevel = newToplevel
        xdgSurface = newSurface
        configure()
        return true
    }
    function configure() { if (toplevel && width0 > 0) toplevel.sendMaximized(Qt.size(width0, height0)) }
    readonly property real width0: shell.workArea.width
    readonly property real height0: shell.workArea.height
    onWidth0Changed: configure()
    onHeight0Changed: configure()
    onToplevelChanged: if (!toplevel) xdgSurface = null
    onSurfaceDestroyed: { toplevel = null; xdgSurface = null; shell.desktopFocused = false }

    surface: xdgSurface ? xdgSurface.surface : null
    output: shell.output
    visible: !shell.desktopCovered
    z: DesktopFiles.front ? 1 : 0           // pytanie (zajęta nazwa, nowy katalog) nie może czekać pod oknami
    x: shell.workArea.x
    y: shell.workArea.y - shell.oskPan
    transformOrigin: Item.TopLeft
    scale: shell.output && shell.output.scaleFactor > 0 ? shell.pixelRatio / shell.output.scaleFactor : 1      // jak WindowChrome.surfaceScale
    smooth: !(surface && surface.destinationSize.width > 0 && Math.abs(surface.bufferSize.width / surface.destinationSize.width - shell.pixelRatio) < 0.01)
    focusOnClick: true

    onCoveredChanged: DesktopFiles.send({ covered: covered })
    Connections {
        target: layer.shell.seatFocus
        function onSurfaceChanged() {
            const s = layer.shell.seatFocus.surface
            if (s && s === layer.surface) layer.shell.desktopFocused = true
        }
    }
    Connections {
        target: DesktopFiles
        function onMenuWanted(menu) { layer.shell.showDesktopMenu(layer.x + menu.x, layer.y + menu.y, menu) }
        function onFrontChanged() {
            DesktopFiles.send({ covered: layer.covered })
            if (DesktopFiles.front && !layer.shell.startOpen) layer.takeFocusIfFree()
        }
    }
    function takeFocusIfFree() {
        if (!surface || shell.locked || shell.passwordOwnsKeyboard()) return
        if (!shell.active) shell.requestActivate()
        takeFocus()
    }
}
