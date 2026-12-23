import QtQuick
import QtWayland.Compositor
import QtWayland.Compositor.XdgShell
import Kafel.Core

// Menu / podpowiedź klienta (xdg_popup). Element jest dzieckiem powierzchni rodzica (okna albo menu nadrzędnego),
// więc przesuwa się razem z nim. Położenie liczy WindowGeometry.popupGeometry wg reguł xdg_positioner – menu przy
// krawędzi ekranu odbija się / przesuwa / zmniejsza (Qt stawia je bez ograniczeń, mogły wychodzić poza ekran).
WaylandQuickItem {
    id: pop

    property var shell
    property XdgPopup popup
    property XdgSurface xdgSurface          // powierzchnia tego menu (dla menu zagnieżdżonych)
    readonly property var parentSurfaceItem: parent

    surface: xdgSurface ? xdgSurface.surface : null
    focusOnClick: false                      // klawiaturę dla menu daje PopupGrab (tylko menu z grab)
    z: 1000

    readonly property rect ownGeo: xdgSurface ? xdgSurface.windowGeometry : Qt.rect(0, 0, 0, 0)
    function parentGeo() {
        var ps = parentSurfaceItem && parentSurfaceItem.xdgSurface ? parentSurfaceItem.xdgSurface.windowGeometry : null
        return ps && ps.width > 0 ? ps : Qt.rect(0, 0, 0, 0)
    }

    // Obszar, w którym menu musi się zmieścić (w układzie geometrii okna rodzica): obszar roboczy – pasek zadań
    // leży nad warstwą okien i przykryłby menu; przy oknie na pełnym ekranie pasek jest schowany – cały ekran
    function bounds() {
        var pg = parentGeo()
        // ekran okna, do którego należy menu (okno programu – WindowChrome – ma swojego gospodarza)
        var host = shell
        for (var it = parent; it; it = it.parent) if (it.host !== undefined && it.toplevel !== undefined) { host = it.host || shell; break }
        var a = host === shell && shell.fullscreenActive ? Qt.rect(0, 0, shell.width, shell.height) : host === shell ? shell.visibleArea : host.workArea
        var tl = parentSurfaceItem.mapToSurface(parentSurfaceItem.mapFromItem(host.contentRoot, a.x, a.y))
        var br = parentSurfaceItem.mapToSurface(parentSurfaceItem.mapFromItem(host.contentRoot, a.x + a.width, a.y + a.height))
        return Qt.rect(Math.round(tl.x - pg.x), Math.round(tl.y - pg.y), Math.round(br.x - tl.x), Math.round(br.y - tl.y))
    }

    property rect placed: Qt.rect(0, 0, 0, 0)
    // dane pozycjonera: z utworzenia menu albo z ostatniego xdg_popup.reposition
    property var pos: null
    function reposition() {
        if (!popup || !parentSurfaceItem || !shell) return
        var d = pos || { anchorRect: popup.anchorRect, anchorEdges: popup.anchorEdges, gravityEdges: popup.gravityEdges,
                         offset: popup.offset, size: popup.positionerSize, flip: popup.flipConstraints,
                         slide: popup.slideConstraints, resize: popup.resizeConstraints }
        var r = WindowGeometry.popupGeometry(d.anchorRect, d.anchorEdges, d.gravityEdges, d.offset, d.size,
                                             d.flip, d.slide, d.resize, bounds())
        var c = popup.configuredGeometry
        if (pos || r.x !== c.x || r.y !== c.y || r.width !== c.width || r.height !== c.height)
            popup.sendConfigure(r)
        placed = r
        place()
    }
    // xdg_popup.reposition: repositioned(token), potem nowa konfiguracja (kolejność wg protokołu)
    function repositionWith(d, token) {
        pos = d
        shell.popupRepositioned(popup, token)
        reposition()
    }
    // pozycja elementu: geometria okna rodzica + położenie menu − margines własnej geometrii (cień menu GTK)
    function place() {
        var pg = parentGeo()
        var sp = Qt.point(pg.x + placed.x - ownGeo.x, pg.y + placed.y - ownGeo.y)
        var ip = parentSurfaceItem.mapFromSurface(sp)
        x = Math.round(ip.x)
        y = Math.round(ip.y)
    }
    onOwnGeoChanged: place()
    // Menu ukryte (odpięta zawartość) albo zniszczona xdg_surface – element znika; Qt nie obsługuje
    // xdg_popup.destroy, więc nie czekamy na zniszczenie obiektu menu
    property bool hadContent: false
    visible: !!surface && surface.hasContent
    Connections {
        target: pop.surface
        function onHasContentChanged() {
            if (pop.surface.hasContent) pop.hadContent = true
            else if (pop.hadContent) pop.destroy()
        }
    }
    onXdgSurfaceChanged: if (!xdgSurface && hadContent) destroy()
    Component.onCompleted: reposition()
    onSurfaceDestroyed: destroy()
}
