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

    // „nie odpowiada”: ping xdg-shell bez pong w ciągu kilku sekund (ustawia ShellWindow.pingWindows)
    property bool unresponsive: false
    property bool hungDismissed: false
    property int pingSerial: 0
    property double pingSent: 0
    readonly property var client: (xdgSurface && xdgSurface.surface) ? xdgSurface.surface.client : null
    readonly property real pid: client ? client.processId : 0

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
    readonly property string desktopId: Apps.desktopIdForAppId(appId)
    // miniatura dla żywego kafelka aplikacji
    property url thumbnail
    function updateThumbnail() {
        if (minimized || width < 20 || height < 20)
            return
        var sc = Math.min(1, 320 / width)
        grabToImage(r => chrome.thumbnail = r.url, Qt.size(Math.round(width * sc), Math.round(height * sc)))
    }

    readonly property int border: decorated && !maximized ? KTheme.borderWidth : 0
    readonly property int titleHeight: decorated ? KTheme.titleBarHeight : 0

    // geometria sprzed maksymalizacji / przyciągnięcia (pozycja ramki, rozmiar treści)
    property rect restoreGeometry: Qt.rect(0, 0, 0, 0)
    // przyciągnięcie: "" | left | right | tl | tr | bl | br
    property string snap: ""
    property bool interactiveMove: false
    property bool placed: false

    property int workspace: 0
    visible: !minimized && workspace === shell.currentWorkspace
    // Okna z własną dekoracją (GTK) rysują wokół siebie cień: powierzchnia jest większa od „geometrii okna”
    // (xdg_surface.set_window_geometry). Rozmiary i położenie liczymy po geometrii – cień wystaje poza ramkę.
    readonly property rect geo: xdgSurface ? xdgSurface.windowGeometry : Qt.rect(0, 0, 0, 0)
    readonly property bool hasGeo: !decorated && geo.width > 0 && geo.height > 0
    readonly property real contentWidth: hasGeo ? geo.width : surfaceItem.width
    readonly property real contentHeight: hasGeo ? geo.height : surfaceItem.height
    width: contentWidth + 2 * border
    height: contentHeight + titleHeight + border

    function takeFocus() { surfaceItem.takeFocus() }

    // rozmiar ramki <-> rozmiar treści klienta
    function contentSize(w, h) { return Qt.size(Math.max(1, w - 2 * border), Math.max(1, h - titleHeight - border)) }
    function rememberGeometry() {
        if (!snap && !maximized)
            restoreGeometry = Qt.rect(x, y, contentWidth, contentHeight)
    }
    // Przyciągnięcie do połowy/ćwiartki obszaru roboczego albo maksymalizacja ("max").
    function snapTo(zone) {
        if (zone === "max") {
            if (!maximized) toggleMaximize()
            return
        }
        rememberGeometry()
        var a = shell.workArea
        var hw = Math.round(a.width / 2), hh = Math.round(a.height / 2)
        var r = zone === "left" ? Qt.rect(0, 0, hw, a.height)
              : zone === "right" ? Qt.rect(a.width - hw, 0, hw, a.height)
              : zone === "tl" ? Qt.rect(0, 0, hw, hh)
              : zone === "tr" ? Qt.rect(a.width - hw, 0, hw, hh)
              : zone === "bl" ? Qt.rect(0, a.height - hh, hw, hh)
              : Qt.rect(a.width - hw, a.height - hh, hw, hh)
        snap = zone
        toplevel.sendUnmaximized(contentSize(r.width, r.height))
        applySnapPosition()
    }
    // Okno przyciągnięte do prawej/dolnej krawędzi zostaje do niej „przyklejone”, także gdy klient nie chce
    // się zmniejszyć do strefy (minimalny rozmiar) – wtedy wystaje w stronę środka, nie poza ekran.
    function applySnapPosition() {
        if (!snap) return
        var a = shell.workArea
        var right = snap === "right" || snap === "tr" || snap === "br"
        var bottom = snap === "bl" || snap === "br"
        var px = right ? Math.max(0, a.width - width) : 0
        var py = bottom ? Math.max(0, a.height - height) : 0
        snapPosition = Qt.point(px, py)
        if (!interactiveMove && resizeEdges === 0) { x = px; y = py }
    }
    property point snapPosition
    // Powrót do rozmiaru sprzed przyciągnięcia/maksymalizacji (pozycję ustawia wywołujący albo restoreGeometry).
    function restoreSize() {
        snap = ""
        toplevel.sendUnmaximized(Qt.size(restoreGeometry.width, restoreGeometry.height))
    }
    function restore() {
        if (maximized) { toggleMaximize(); return }
        if (snap) {
            restoreSize()
            x = restoreGeometry.x
            y = restoreGeometry.y
        }
    }
    // pierwsze ułożenie okna: środek obszaru roboczego, kolejne okna kaskadowo
    onWidthChanged: { placeInitially(); if (snap) applySnapPosition() }
    // Programy X11 (xwayland-satellite) najpierw pokazują małą powierzchnię i dopiero potem zmieniają rozmiar –
    // przez krótką chwilę po zmapowaniu wyśrodkowujemy okno ponownie, dopóki użytkownik go nie ruszy.
    property double placedAt: 0
    function placeInitially() {
        if (surfaceItem.width <= 1 || surfaceItem.height <= 1 || maximized || fullscreen)
            return
        if (placed) {
            if (placedAt > 0 && Date.now() - placedAt < 2000 && !interactiveMove && resizeEdges === 0 && !snap)
                centerWindow()
            return
        }
        placed = true
        placedAt = Date.now()
        console.info("kafel: okno zmapowane:", appId || title)
        centerWindow()
    }
    function centerWindow() {
        var n = shell.windows.indexOf(chrome)
        var off = (Math.max(0, n) % 6) * 26
        // wiązania width/height ramki mogą być jeszcze nieprzeliczone – liczymy z rozmiaru powierzchni
        var fw = contentWidth + 2 * border, fh = contentHeight + titleHeight + border
        x = Math.max(0, Math.round((shell.workArea.width - fw) / 2) + off - 65)
        y = Math.max(0, Math.round((shell.workArea.height - fh) / 2) + off - 65)
    }
    function close() { toplevel.sendClose() }
    // app_id potrafi dojść po utworzeniu okna – odśwież grupowanie na pasku zadań
    onAppIdChanged: if (shell) shell.windows = shell.windows.slice()

    // Pozycję przy (de)maksymalizacji i pełnym ekranie ustawia ShellSurfaceItem (moveItem)
    // na podstawie WaylandOutput.availableGeometry – tu wysyłamy tylko rozmiar.
    function toggleMaximize() {
        if (maximized) {
            toplevel.sendUnmaximized(Qt.size(restoreGeometry.width, restoreGeometry.height))
        } else {
            rememberGeometry()
            snap = ""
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
            if (chrome.toplevel.maximized || chrome.interactiveMove)
                return
            if (chrome.snap)        // z maksymalizacji prosto do przyciągnięcia
                Qt.callLater(() => { chrome.x = chrome.snapPosition.x; chrome.y = chrome.snapPosition.y })
            else if (chrome.restoreGeometry.width > 0)
                Qt.callLater(() => { chrome.x = chrome.restoreGeometry.x; chrome.y = chrome.restoreGeometry.y })
        }
        function onFullscreenChanged() {
            if (!chrome.toplevel.fullscreen && chrome.restoreGeometry.width > 0)
                Qt.callLater(() => { chrome.x = chrome.restoreGeometry.x; chrome.y = chrome.restoreGeometry.y })
        }
        // Okna z własną dekoracją (GTK, Firefox...) same proszą o przesunięcie / zmianę rozmiaru
        function onStartMove(seat) { if (!chrome.decorated) chrome.shell.beginClientMove(chrome) }
        function onStartResize(seat, edges) { if (!chrome.decorated) chrome.shell.beginClientResize(chrome, edges) }
        function onSetMaximized() { if (!chrome.maximized) chrome.toggleMaximize() }
        function onUnsetMaximized() { if (chrome.maximized) chrome.toggleMaximize() }
        function onSetMinimized() { chrome.shell.minimize(chrome) }
        function onSetFullscreen(output) {
            chrome.restoreGeometry = Qt.rect(chrome.x, chrome.y, chrome.contentWidth, chrome.contentHeight)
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

            // Przesuwanie z przyciąganiem do krawędzi; przyciągnięte/zmaksymalizowane okno „odkleja się”.
            MouseArea {
                id: moveArea
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                property point pressScene
                property point pressPos
                property bool moving: false
                onPressed: (mouse) => {
                    chrome.shell.activate(chrome)
                    if (mouse.button === Qt.RightButton) {
                        var sp = mapToItem(null, mouse.x, mouse.y)
                        chrome.shell.showWindowMenu(chrome, sp.x, sp.y)
                        return
                    }
                    pressScene = mapToItem(chrome.parent, mouse.x, mouse.y)
                    pressPos = Qt.point(chrome.x, chrome.y)
                    moving = false
                }
                onPositionChanged: (mouse) => {
                    if (!(mouse.buttons & Qt.LeftButton))
                        return
                    var p = mapToItem(chrome.parent, mouse.x, mouse.y)
                    if (!moving) {
                        if (Math.abs(p.x - pressScene.x) + Math.abs(p.y - pressScene.y) < 6)
                            return
                        moving = true
                        chrome.interactiveMove = true
                        chrome.placedAt = 0
                        if (chrome.maximized || chrome.snap) {
                            // okno wraca do poprzedniego rozmiaru, kursor zostaje w tym samym miejscu paska
                            var ratio = mouse.x / width
                            var newW = chrome.restoreGeometry.width + 2 * KTheme.borderWidth
                            if (chrome.maximized) chrome.toggleMaximize(); else chrome.restoreSize()
                            pressPos = Qt.point(p.x - ratio * newW, Math.max(0, p.y - KTheme.titleBarHeight / 2))
                            pressScene = p
                        }
                    }
                    chrome.x = pressPos.x + p.x - pressScene.x
                    chrome.y = Math.max(0, pressPos.y + p.y - pressScene.y)
                    chrome.shell.showSnapPreview(chrome.shell.snapZoneAt(p))
                }
                onReleased: (mouse) => {
                    if (!moving)
                        return
                    var zone = chrome.shell.snapZoneAt(mapToItem(chrome.parent, mouse.x, mouse.y))
                    chrome.shell.showSnapPreview("")
                    moving = false
                    chrome.interactiveMove = false
                    if (zone) chrome.snapTo(zone)
                }
                onDoubleClicked: chrome.toggleMaximize()
                onClicked: (mouse) => { if (mouse.button === Qt.MiddleButton) chrome.shell.minimize(chrome) }
            }

            Text {
                anchors.centerIn: parent
                width: parent.width - 2 * captionButtons.width - 40
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                text: chrome.title + (chrome.unresponsive ? "  (nie odpowiada)" : "")
                color: chrome.unresponsive ? "#ffb3a8" : chrome.active ? "white" : "#bbbbbb"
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
        x: chrome.border - (chrome.hasGeo ? chrome.geo.x : 0)
        y: chrome.titleHeight - (chrome.hasGeo ? chrome.geo.y : 0)
        shellSurface: chrome.xdgSurface
        moveItem: chrome
        autoCreatePopupItems: true
        onSurfaceDestroyed: {
            chrome.shell.removeWindow(chrome)
            chrome.destroy()
        }
    }

    // Uchwyty zmiany rozmiaru (8 kierunków) – tylko dla okien z naszą dekoracją.
    // Przy lewej/górnej krawędzi przeciwległy brzeg zostaje w miejscu (poprawiane po odpowiedzi klienta).
    property int resizeEdges: 0          // 1 lewo, 2 prawo, 4 góra, 8 dół
    property real anchorRight
    property real anchorBottom
    onHeightChanged: {
        placeInitially()
        if (snap) applySnapPosition()
        if (resizeEdges & 4) y = anchorBottom - height
    }
    Connections {
        target: chrome
        function onWidthChanged() { if (chrome.resizeEdges & 1) chrome.x = chrome.anchorRight - chrome.width }
    }

    component ResizeHandle: MouseArea {
        property int edges
        property real startW
        property real startH
        property point startPos
        enabled: !chrome.maximized && !chrome.fullscreen
        hoverEnabled: true
        readonly property int shape: (edges === 5 || edges === 10) ? Qt.SizeFDiagCursor
                                   : (edges === 6 || edges === 9) ? Qt.SizeBDiagCursor
                                   : (edges & 3) ? Qt.SizeHorCursor : Qt.SizeVerCursor
        // MouseArea.cursorShape nie działa w oknie kompozytora – kursor ustawia powłoka
        onContainsMouseChanged: chrome.shell.shellCursor = containsMouse && enabled ? shape : -1
        onEnabledChanged: if (!enabled && containsMouse) chrome.shell.shellCursor = -1
        onPressed: (mouse) => {
            startW = chrome.contentWidth
            startH = chrome.contentHeight
            startPos = mapToItem(chrome.parent, mouse.x, mouse.y)
            chrome.anchorRight = chrome.x + chrome.width
            chrome.anchorBottom = chrome.y + chrome.height
            chrome.resizeEdges = edges
            chrome.placedAt = 0
            chrome.snap = ""
            chrome.shell.activate(chrome)
        }
        onPositionChanged: (mouse) => {
            if (!pressed) return
            var p = mapToItem(chrome.parent, mouse.x, mouse.y)
            var dx = p.x - startPos.x, dy = p.y - startPos.y
            var w = startW + ((edges & 2) ? dx : (edges & 1) ? -dx : 0)
            var h = startH + ((edges & 8) ? dy : (edges & 4) ? -dy : 0)
            chrome.toplevel.sendResizing(Qt.size(Math.max(160, w), Math.max(80, h)))
        }
        onReleased: {
            chrome.toplevel.sendUnmaximized(Qt.size(chrome.contentWidth, chrome.contentHeight))
            Qt.callLater(() => chrome.resizeEdges = 0)
        }
    }
    // Okna z naszą ramką: uchwyty na krawędzi (4 px na zewnątrz i w środku). Okna z własną dekoracją (CSD)
    // mają uchwyty tylko tuż poza powierzchnią – sama powierzchnia należy do klienta (GTK rysuje własne).
    readonly property int hOut: decorated ? 4 : 6
    readonly property int hIn: decorated ? 4 : 0
    ResizeHandle { edges: 1;  x: -chrome.hOut; y: 8; width: chrome.hOut + chrome.hIn; height: parent.height - 16 }
    ResizeHandle { edges: 2;  x: parent.width - chrome.hIn; y: 8; width: chrome.hOut + chrome.hIn; height: parent.height - 16 }
    ResizeHandle { edges: 4;  x: 8; y: -chrome.hOut; width: parent.width - 16; height: chrome.hOut + (chrome.decorated ? 2 : 0) }
    ResizeHandle { edges: 8;  x: 8; y: parent.height - chrome.hIn; width: parent.width - 16; height: chrome.hOut + chrome.hIn }
    readonly property int hCorner: decorated ? 8 : 0     // ile narożnika wchodzi do wnętrza okna
    ResizeHandle { edges: 5;  x: -chrome.hOut; y: -chrome.hOut; width: chrome.hOut + chrome.hCorner; height: chrome.hOut + chrome.hCorner }
    ResizeHandle { edges: 6;  x: parent.width - chrome.hCorner; y: -chrome.hOut; width: chrome.hOut + chrome.hCorner; height: chrome.hOut + chrome.hCorner }
    ResizeHandle { edges: 9;  x: -chrome.hOut; y: parent.height - chrome.hCorner; width: chrome.hOut + chrome.hCorner; height: chrome.hOut + chrome.hCorner }
    ResizeHandle { edges: 10; x: parent.width - chrome.hCorner; y: parent.height - chrome.hCorner; width: chrome.hOut + chrome.hCorner; height: chrome.hOut + chrome.hCorner }
}
