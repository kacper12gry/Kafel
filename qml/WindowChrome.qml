import QtQuick
import Kafel.Ui
import QtWayland.Compositor
import QtWayland.Compositor.XdgShell
import Kafel.Core

// Okno klienta: stan okna, dekoracja po stronie serwera (pasek tytułu, ramka) i interakcje.
//
// Jedynym źródłem decyzji o oknie jest ten plik (+ obliczenia w WindowGeometry). Powierzchnia klienta to zwykły
// WaylandQuickItem – bez ShellSurfaceItem, którego wbudowana integracja Qt sama przesuwała okna i wysyłała
// własne rozmiary przy maksymalizacji/pełnym ekranie (dwa menedżery okien naraz).
//
// Stan: mode = normal | maximized | tiled | fullscreen (+ zone dla tiled), minimized i workspace osobno.
// normalGeometry to położenie ramki i rozmiar treści w trybie normalnym – zapamiętane niezależnie od innych
// trybów, więc powrót z maksymalizacji, przyciągnięcia i pełnego ekranu (także zagnieżdżonych) zawsze trafia.
// Położenie ramki zawsze wynika z trybu i faktycznego (zatwierdzonego przez klienta) rozmiaru – relayout().
Item {
    id: chrome

    property var shell
    // ekran, na którym stoi okno: ShellWindow (główny) albo ExtraScreen – rodzicem okna jest jego windowLayer
    property var host: shell
    property XdgToplevel toplevel
    property XdgSurface xdgSurface

    // ---------- stan ----------
    property string mode: "normal"
    property string zone: ""
    property string fsReturnMode: "normal"       // tryb, do którego wraca pełny ekran
    property string fsReturnZone: ""
    property rect normalGeometry: Qt.rect(0, 0, 0, 0)    // x,y ramki + rozmiar treści; width 0 = nieznany
    property bool minimized: false
    property bool awaitingRestore: false         // nowe okno w trakcie przywracania sesji – jeszcze bez fokusu
    property int restoreOrder: -1                // przywrócone po zalogowaniu: miejsce w kolejności okien
    property int workspace: 0
    property bool placed: false
    property double placedAt: 0          // automatyczne wyśrodkowanie, póki okno rośnie zaraz po zmapowaniu (X11)
    // { kind: "move" | "resize", ... } – zawsze nowy obiekt (przypisanie tego samego obiektu nie odświeża powiązań)
    property var drag: null
    readonly property bool interactiveMove: drag !== null && drag.kind === "move" && !drag.pending
    readonly property bool resizing: drag !== null && drag.kind === "resize"
    // okno rusza się za palcem – gest od krawędzi ekranu (np. w dół od górnej) nie może zadziałać przy okazji
    onInteractiveMoveChanged: if (interactiveMove) Gestures.cancelEdge()
    onResizingChanged: if (resizing) Gestures.cancelEdge()

    // oczekiwany rozmiar po naszej konfiguracji – do czasu jego zatwierdzenia nie traktujemy zmian rozmiaru
    // jako „rozmiaru normalnego” (np. okno wraca z maksymalizacji i jeszcze ma duży bufor)
    property size awaiting: Qt.size(-1, -1)
    property double awaitingSince: 0

    // zgodność z resztą powłoki
    readonly property bool maximized: mode === "maximized"
    readonly property bool fullscreen: mode === "fullscreen"
    readonly property string snap: mode === "tiled" ? zone : ""
    readonly property bool active: toplevel ? toplevel.activated : false

    // dialogi: okno rodzica w powłoce – z tego samego programu (xdg_toplevel.set_parent) albo z innego (xdg_foreign: portale)
    readonly property var parentChrome: {
        if (toplevel && toplevel.parentToplevel) return shell.chromeFor(toplevel.parentToplevel)
        var f = shell ? shell.foreign : null
        var s = f && f.revision > 0 && xdgSurface ? f.parentOf(xdgSurface.surface) : null
        return s ? shell.windowForSurface(s) : null
    }
    // wp_content_type: 1 = zdjęcie, 2 = film, 3 = gra
    readonly property int contentType: shell && shell.hints && shell.hints.revision > 0 && xdgSurface ? shell.hints.contentOf(xdgSurface.surface) : 0
    // program podaje rodzica dopiero po utworzeniu okna
    onParentChromeChanged: if (parentChrome) shell.joinParent(chrome)
    readonly property bool modal: toplevel && toplevel.modal !== undefined ? toplevel.modal : false
    readonly property bool isResizable: toplevel ? WindowGeometry.resizable(toplevel.minSize, toplevel.maxSize) : true

    // „nie odpowiada”: ping xdg-shell bez pong przez kilkanaście sekund (ustawia ShellWindow.pingWindows)
    property bool unresponsive: false
    // program prosi o uwagę (xdg-activation bez ważnego tokenu): przycisk na pasku zadań wyróżniony do aktywacji
    property bool attention: false
    // dzwonek (xdg-system-bell) w aktywnym oknie: krótki błysk w kolorze akcentu
    property int bellCount: 0
    function bell() { bellCount++; bellFlash.restart() }
    onActiveChanged: if (active) attention = false
    property bool hungDismissed: false
    property int pingSerial: 0
    property double pingSent: 0
    readonly property var client: (xdgSurface && xdgSurface.surface) ? xdgSurface.surface.client : null
    readonly property real pid: client ? client.processId : 0

    readonly property string title: toplevel && toplevel.title ? toplevel.title : appName
    readonly property string appId: toplevel ? toplevel.appId : ""
    readonly property string appName: Apps.nameForAppId(appId)
    // ikona podana przez program (xdg-toplevel-icon) ma pierwszeństwo – programy bez pliku .desktop
    property string customIcon: ""
    readonly property string icon: customIcon || Apps.iconForAppId(appId)
    readonly property string desktopId: Apps.desktopIdForAppId(appId)
    property url thumbnail      // miniatura dla żywego kafelka aplikacji i listy okien
    // Adres „itemgrabber:” działa tylko, dopóki ktoś trzyma obraz – lista okien i kafelek tworzą swoje obrazki dużo później
    Image { visible: false; source: chrome.thumbnail }
    function updateThumbnail() {
        if (minimized || width < 20 || height < 20)
            return
        var sc = Math.min(1, 320 / width)
        grabToImage(r => chrome.thumbnail = r.url, Qt.size(Math.round(width * sc), Math.round(height * sc)))
    }

    // ---------- dekoracja i rozmiary ----------
    readonly property bool decorated: toplevel && toplevel.decorationMode === XdgToplevel.ServerSideDecoration && !fullscreen
    function borderFor(m) { return decorated && m !== "maximized" && m !== "fullscreen" ? KTheme.borderWidth : 0 }
    function titleFor(m) { return decorated && m !== "fullscreen" ? KTheme.titleBarHeight : 0 }
    readonly property int border: borderFor(mode)
    readonly property int titleHeight: titleFor(mode)
    readonly property int grabHeight: decorated ? KTheme.titleBarHeight : 32     // ile od góry „łapie” okno

    // Okna z własną dekoracją (GTK) rysują wokół siebie cień: powierzchnia jest większa od „geometrii okna”
    // (xdg_surface.set_window_geometry). Rozmiary i położenie liczymy po geometrii – cień wystaje poza ramkę.
    readonly property rect geo: xdgSurface ? xdgSurface.windowGeometry : Qt.rect(0, 0, 0, 0)
    readonly property bool hasGeo: !decorated && geo.width > 0 && geo.height > 0
    readonly property real contentWidth: hasGeo ? geo.width : surfaceItem.width * surfaceScale
    readonly property real contentHeight: hasGeo ? geo.height : surfaceItem.height * surfaceScale
    // Qt rysuje powierzchnię w skali (skala wl_output / devicePixelRatio) – przy skali Kafla 125 % to 2/1,25 = 1,6,
    // więc program byłby w praktyce w 200 % i wychodził poza ramkę. Odwrotna skala: jednostka powierzchni = jednostka
    // powłoki (bufor w skali ułamkowej – wp_fractional_scale_v1 – trafia wtedy 1:1 w piksele ekranu).
    readonly property real surfaceScale: host && host.output && host.output.scaleFactor > 0
                                         ? host.pixelRatio / host.output.scaleFactor : 1
    width: contentWidth + 2 * border
    height: contentHeight + titleHeight + border

    // obszar roboczy w układzie warstwy okien (okna są jej dziećmi)
    readonly property rect area: Qt.rect(0, 0, host.workArea.width, host.workArea.height)
    readonly property size minContent: Qt.size(160, 80)

    // zmapowane = ma zawartość; okno bez bufora (jeszcze albo już) nie jest widoczne ani na pasku zadań
    readonly property bool mapped: !!surfaceItem.surface && surfaceItem.surface.hasContent
    // przeciągane okno zostaje widoczne przy zmianie pulpitu (powłoka przenosi je na nowy pulpit)
    // Tryb tabletu: na ekranie głównym widać tylko aktywne okno (z dialogami), reszta czeka na liście z boku
    // captureHidden: okno programu, który prosi o zrzut (Spectacle) – na zrzucie go nie ma (jak w KWin)
    property bool captureHidden: false
    property string uid: ""              // identyfikator dla zrzutów (windowId / CaptureWindow)
    visible: !captureHidden && mapped && !minimized && (workspace === shell.currentWorkspace || interactiveMove)
             && (!shell.tabletMode || host !== shell || shell.rootOf(chrome) === shell.tabletFront)
    z: 1
    // okno znika w trakcie przeciągania (minimalizacja, ekran Start, blokada, odmapowanie): koniec przeciągania
    onVisibleChanged: if (!visible && drag) cancelDrag()

    // Okno, którego nie widać (zminimalizowane, inny pulpit, tryb tabletu, blokada), nie rysuje w tle (RestingWindows). Odtwarzacze (MPRIS) rysują dalej;
    // z piaskownicy pid należy do pośrednika szyny, stąd też porównanie nazw.
    readonly property bool player: Media.players.some(p => p.pid === pid || (p.entry !== "" && p.entry.toLowerCase() === appId.toLowerCase()))
    readonly property bool resting: mapped && placed && !visible && !captureHidden && !player
    onRestingChanged: if (surfaceItem.surface) RestingWindows.set(surfaceItem.surface, resting)

    // Koniec okna: program niszczy rolę xdg_toplevel/xdg_surface (np. ukrywa dialog albo chowa się do
    // zasobnika – powierzchnia zostaje) albo całą powierzchnię. Każde z tych zdarzeń usuwa okno z powłoki.
    property bool removed: false
    function gone() {
        if (removed) return
        removed = true
        cancelDrag()
        shell.removeWindow(chrome)
        chrome.destroy()
    }
    onToplevelChanged: if (!toplevel && placed !== undefined) gone()
    onXdgSurfaceChanged: if (!xdgSurface) gone()

    function takeFocus() { if (!shell.locked) surfaceItem.takeFocus() }       // za blokadą klawiatura należy do ekranu hasła
    // Okno zminimalizowane albo na innym pulpicie nie może dalej dostawać tego, co się pisze
    readonly property bool present: !minimized && (workspace === shell.currentWorkspace || interactiveMove)
    onPresentChanged: if (!present) releaseFocus()
    function releaseFocus() {
        if (surfaceItem.activeFocus) (host || shell).contentRoot.forceActiveFocus()
        if (xdgSurface && xdgSurface.surface && shell.seatFocus.surface === xdgSurface.surface) shell.seatFocus.clear()
    }
    function close() { toplevel.sendClose() }

    // ---------- konfiguracja klienta ----------
    // Docelowy rozmiar treści dla trybu (w trybie normalnym: zapamiętany; 0×0 = klient wybiera sam)
    function targetSize(m, z) {
        var dw = 2 * borderFor(m), dh = titleFor(m) + borderFor(m)
        if (m === "maximized") return Qt.size(area.width - dw, area.height - dh)
        if (m === "fullscreen") return Qt.size(host.width, host.height)
        if (m === "tiled") {
            var r = WindowGeometry.zoneRect(z, area)
            return Qt.size(r.width - dw, r.height - dh)
        }
        return Qt.size(normalGeometry.width, normalGeometry.height)
    }
    function configure() {
        if (!toplevel) return
        var s = targetSize(mode, zone)
        if (mode !== "fullscreen" && s.width > 0)
            s = WindowGeometry.clampToClient(s, toplevel.minSize, toplevel.maxSize)
        reassertLeft = mode === "fullscreen" ? 0 : 1
        if (mode === "maximized") toplevel.sendMaximized(s)
        else if (mode === "fullscreen") toplevel.sendFullscreen(s)
        else toplevel.sendUnmaximized(s.width > 0 ? s : Qt.size(0, 0))
        awaiting = s.width > 0 ? s : Qt.size(-1, -1)
        awaitingSince = Date.now()
    }
    // Program zatwierdził po zmianie trybu inny rozmiar niż wysłany – jedno ponowienie tej samej konfiguracji.
    // Np. GTK 3 przy wyjściu z maksymalizacji liczy rozmiar z marginesami cieni poprzedniego stanu i rośnie
    // o cienie; drugą konfigurację (już w trybie normalnym) przyjmuje poprawnie.
    property int reassertLeft: 0
    function sizeMismatch() {
        return awaiting.width >= 0 && (Math.abs(contentWidth - awaiting.width) > 2 || Math.abs(contentHeight - awaiting.height) > 2)
    }

    // ---------- położenie ----------
    function relayout() {
        if (!placed || width <= 0) return
        var d = drag
        if (d && d.kind === "move" && !d.pending) return        // pozycję ustawia przesuwanie
        var f = Qt.size(width, height), p
        if (d && d.kind === "resize") p = WindowGeometry.anchoredPosition(d.startFrame, f, d.edges)
        else if (mode === "maximized") p = Qt.point(0, 0)
        else if (mode === "fullscreen") p = Qt.point(-host.workArea.x, -host.workArea.y)
        else if (mode === "tiled") p = WindowGeometry.tiledPosition(zone, f, area)
        else p = Qt.point(normalGeometry.x, normalGeometry.y)
        x = Math.round(p.x)
        y = Math.round(p.y)
    }
    function occupiedRects() {
        var r = []
        var ws = shell.windowsOn(workspace)
        for (var i = 0; i < ws.length; ++i)
            if (ws[i] !== chrome && ws[i].host === host && ws[i].placed && !ws[i].minimized) r.push(Qt.rect(ws[i].x, ws[i].y, ws[i].width, ws[i].height))
        return r
    }
    function placeNormal() {
        var pc = parentChrome
        var parentRect = pc && pc.placed ? Qt.rect(pc.x, pc.y, pc.width, pc.height) : Qt.rect(0, 0, 0, 0)
        var fw = contentWidth + 2 * borderFor("normal"), fh = contentHeight + titleFor("normal") + borderFor("normal")
        var p = WindowGeometry.placeNew(Qt.size(fw, fh), area, occupiedRects(), parentRect)
        normalGeometry = Qt.rect(p.x, p.y, contentWidth, contentHeight)
    }
    // Nowe okno większe niż obszar roboczy (np. wybór pliku GTK na małym ekranie): dół z przyciskami byłby pod paskiem zadań
    function fitToArea() {
        var bw = 2 * borderFor("normal"), bh = titleFor("normal") + borderFor("normal")
        if (!isResizable || (contentWidth + bw <= area.width && contentHeight + bh <= area.height)) return
        var s = WindowGeometry.clampToClient(Qt.size(Math.min(contentWidth, area.width - bw), Math.min(contentHeight, area.height - bh)),
                                             toplevel.minSize, toplevel.maxSize)
        var p = WindowGeometry.placeNew(Qt.size(s.width + bw, s.height + bh), area, [], Qt.rect(normalGeometry.x, normalGeometry.y, contentWidth + bw, contentHeight + bh))
        normalGeometry = Qt.rect(p.x, p.y, s.width, s.height)
        configure()
    }
    // Pierwsza zawartość okna: gdy to okno z poprzedniej sesji, wraca na swój ekran, pulpit, miejsce i do swojego trybu
    function appear() {
        var rec = shell.restorer.take(chrome), waited = awaitingRestore
        awaitingRestore = false
        if (!rec) {
            if (waited) { shell.startOpen = false; shell.activate(chrome) }
            return false
        }
        var target = shell.hostNamed(rec.screen)
        if (target && target !== host) transferTo(target, false)
        workspace = Math.max(0, Math.min(shell.workspaceCount - 1, rec.workspace))
        var sized = isResizable && rec.w > 0 && rec.h > 0
        normalGeometry = Qt.rect(rec.x, rec.y, sized ? Math.min(rec.w, area.width - 2 * borderFor("normal")) : contentWidth,
                                 sized ? Math.min(rec.h, area.height - titleFor("normal") - borderFor("normal")) : contentHeight)
        keepNormalOnScreen()
        placedAt = 0                 // bez wyśrodkowania, gdy rozmiar się jeszcze zmieni
        if (rec.mode === mode && mode !== "tiled") { if (mode === "normal" && sized) configure() }
        else applyMode(rec.mode, rec.zone)
        minimized = rec.minimized
        shell.restorer.arrange(chrome, rec)
        return true
    }
    // Rozmiar ramki się zmienił (klient zatwierdził nowy bufor/geometrię)
    function frameSizeChanged() {
        if (surfaceItem.width <= 1 || surfaceItem.height <= 1) return
        if (placed && !resizing && reassertLeft > 0 && sizeMismatch() && Date.now() - awaitingSince < 1500
                && toplevel && toplevel.maximized === (mode === "maximized")) {
            var keep = awaiting
            reassertLeft = 0
            configure()
            reassertLeft = 0
            awaiting = keep
        }
        if (awaiting.width >= 0 && ((Math.abs(contentWidth - awaiting.width) < 1 && Math.abs(contentHeight - awaiting.height) < 1)
                                    || Date.now() - awaitingSince > 1000))
            awaiting = Qt.size(-1, -1)
        if (!placed) {
            placed = true
            placedAt = Date.now()
            if (!appear() && mode === "normal") { placeNormal(); fitToArea() }
            console.info("kafel: okno zmapowane:", appId || title)
            if (tabletManaged) Qt.callLater(applyTablet)
        } else if (mode === "normal" && !resizing && awaiting.width < 0 && toplevel && !toplevel.maximized && !toplevel.fullscreen) {
            // (w trakcie przesuwania tylko zapamiętujemy rozmiar – położenie ustali koniec przesuwania)
            if (!drag && (normalGeometry.width <= 0 || (placedAt > 0 && Date.now() - placedAt < 2000 && !parentChrome)))
                placeNormal()        // pierwszy rozmiar normalny albo okno X11 rośnie zaraz po zmapowaniu
            else
                normalGeometry = Qt.rect(normalGeometry.x, normalGeometry.y, contentWidth, contentHeight)
        }
        if (drag && drag.kind === "resize" && drag.ending) finishResize()
        relayout()
    }
    // po przeliczeniu wszystkich powiązań (szerokość i wysokość zmieniają się osobno) – raz na zmianę
    // Przy zmianie rozmiaru lewą/górną krawędzią położenie poprawiamy od razu – inaczej przez klatkę okno ma
    // już nowy rozmiar w starym miejscu i przeciwna krawędź drga.
    onWidthChanged: { if (resizing) relayout(); else if (interactiveMove) keepGrabUnderPointer(); Qt.callLater(frameSizeChanged) }
    // Przesuwane okno zmieniło szerokość (program zatwierdził rozmiar po odklejeniu albo sam się zmienił):
    // kursor zostaje w tym samym miejscu paska – proporcjonalnie po odklejeniu, inaczej przynajmniej na oknie.
    function keepGrabUnderPointer() {
        var d = drag
        if (!d || !d.last || width <= 0) return
        var ox = d.ratio >= 0 ? Math.round(d.ratio * width) : Math.min(d.off.x, width - 8)
        if (ox === d.off.x) return
        d.off = Qt.point(ox, d.off.y)
        x = Math.round(d.last.x - ox)
    }
    onHeightChanged: { if (resizing) relayout(); Qt.callLater(frameSizeChanged) }
    // okna z własną dekoracją ustawiają geometrię przed pierwszym buforem – ramka się wtedy nie zmienia,
    // ale pojawienie się bufora (rozmiar powierzchni) też musi rozmieścić okno
    Connections {
        target: surfaceItem
        function onWidthChanged() { Qt.callLater(chrome.frameSizeChanged) }
        function onHeightChanged() { Qt.callLater(chrome.frameSizeChanged) }
    }
    Connections {
        target: chrome.host
        // zmiana obszaru roboczego (rozdzielczość, pasek zadań): okna dopasowują się, normalne wracają na ekran
        // (później: w tej chwili „area” może mieć jeszcze poprzedni rozmiar)
        function onWorkAreaChanged() { Qt.callLater(chrome.fitArea) }
    }
    function fitArea() {
        if (!placed || !host) return
        if (mode === "normal") {
            fitNormalSize()
            keepNormalOnScreen()
        } else configure()
        relayout()
    }
    // Ekran obrócony albo mniejsza rozdzielczość: okno większe od ekranu maleje do niego, a gdy miejsce wraca,
    // odzyskuje poprzedni rozmiar (i położenie, jeśli nikt go nie przesunął). Własna zmiana rozmiaru to kasuje.
    property rect roomy: Qt.rect(0, 0, 0, 0)             // sprzed zmniejszenia; width 0 = nie zmniejszone
    property point shrunkAt: Qt.point(0, 0)
    function fitNormalSize() {
        if (!isResizable || drag || !toplevel || normalGeometry.width <= 0 || area.width <= 0 || area.height <= 0) return
        var g = normalGeometry, base = roomy.width > 0 ? roomy : g
        var w = Math.min(base.width, area.width - 2 * borderFor("normal"))
        var h = Math.min(base.height, area.height - titleFor("normal") - borderFor("normal"))
        if (w === g.width && h === g.height) return
        var unmoved = roomy.width > 0 && g.x === shrunkAt.x && g.y === shrunkAt.y
        var at = unmoved ? roomy : g
        var q = WindowGeometry.keepOnScreen(Qt.point(at.x, at.y), Qt.size(w, h), area, grabHeight)
        // zmniejszone okno w całości na ekranie
        var x = Math.round(Math.max(0, Math.min(q.x, area.width - w - 2 * borderFor("normal"))))
        var y = Math.round(Math.max(0, Math.min(q.y, area.height - h - titleFor("normal") - borderFor("normal"))))
        var full = w === base.width && h === base.height
        if (full && unmoved) { x = roomy.x; y = roomy.y }
        roomy = full ? Qt.rect(0, 0, 0, 0) : Qt.rect(unmoved || roomy.width <= 0 ? base.x : x, unmoved || roomy.width <= 0 ? base.y : y, base.width, base.height)
        shrunkAt = Qt.point(x, y)
        normalGeometry = Qt.rect(x, y, w, h)
        configure()
    }
    function keepNormalOnScreen() {
        var fw = normalGeometry.width + 2 * borderFor("normal"), fh = normalGeometry.height + titleFor("normal") + borderFor("normal")
        var q = WindowGeometry.keepOnScreen(Qt.point(normalGeometry.x, normalGeometry.y), Qt.size(fw, fh), area, grabHeight)
        normalGeometry = Qt.rect(Math.round(q.x), Math.round(q.y), normalGeometry.width, normalGeometry.height)
    }

    // ---------- tryb tabletu ----------
    // Okno główne programu na ekranie głównym: zmaksymalizowane (pełny ekran programu zostaje); okno o stałym
    // rozmiarze – na środku. Po wyjściu z trybu tabletu wraca tryb sprzed niego.
    readonly property bool tabletManaged: !!shell && shell.tabletMode && host === shell && !parentChrome
    property string tabletPrevMode: ""
    property string tabletPrevZone: ""
    onTabletManagedChanged: Qt.callLater(applyTablet)
    onIsResizableChanged: Qt.callLater(applyTablet)
    function applyTablet() {
        if (!placed || !toplevel) return
        if (tabletManaged) {
            if (!isResizable) {
                if (mode === "normal") {
                    var fw = contentWidth + 2 * borderFor("normal"), fh = contentHeight + titleFor("normal") + borderFor("normal")
                    normalGeometry = Qt.rect(Math.max(0, Math.round((area.width - fw) / 2)), Math.max(0, Math.round((area.height - fh) / 2)),
                                             normalGeometry.width > 0 ? normalGeometry.width : contentWidth,
                                             normalGeometry.height > 0 ? normalGeometry.height : contentHeight)
                    relayout()
                }
            } else if (mode !== "maximized" && mode !== "fullscreen") {
                tabletPrevMode = mode
                tabletPrevZone = zone
                setMode("maximized")
            }
        } else if (tabletPrevMode !== "") {
            var m = tabletPrevMode, z = tabletPrevZone
            tabletPrevMode = ""
            if (mode === "maximized") setMode(m, z)
        }
    }

    // ---------- przejścia między trybami ----------
    // Zmiana trybu z zewnątrz (klawisze, program, menu) przerywa przeciąganie – inaczej okno zmaksymalizowane
    // dalej jechałoby za kursorem, a koniec przeciągania nadpisałby jego położenie.
    function setMode(m, zn) {
        if (drag) cancelDrag()
        applyMode(m, zn)
    }
    function applyMode(m, zn) {
        if (!toplevel) return
        if (m === "tiled" && zn === "max") m = "maximized"
        // tryb tabletu: okno o zmiennym rozmiarze zostaje zmaksymalizowane (albo na pełnym ekranie)
        if (tabletManaged && isResizable && (m === "normal" || m === "tiled")) {
            m = "maximized"
            if (mode === "maximized") { configure(); return }     // program prosił o zmianę – potwierdzamy stan
        }
        if (m === mode && (m !== "tiled" || zn === zone)) return
        if ((m === "maximized" || m === "tiled") && !isResizable) return     // stały rozmiar okna
        if (m === "fullscreen") { fsReturnMode = mode; fsReturnZone = zone }
        mode = m
        zone = m === "tiled" ? zn : ""
        if (m === "normal" && normalGeometry.width > 0) keepNormalOnScreen()
        configure()
        relayout()
    }
    function maximize() { setMode("maximized") }
    function snapTo(zn) { setMode("tiled", zn) }                  // "left", "right", "tl"…, "max"
    function toggleMaximize() { setMode(mode === "maximized" ? "normal" : "maximized") }
    function restore() {
        if (mode === "fullscreen") setMode(fsReturnMode === "fullscreen" ? "normal" : fsReturnMode, fsReturnZone)
        else setMode("normal")
    }
    function setFullscreen(on) {
        if (on) setMode("fullscreen")
        else if (mode === "fullscreen") setMode(fsReturnMode, fsReturnZone)
    }

    // ---------- przesuwanie (pasek Kafla albo xdg_toplevel.move okien z własną dekoracją) ----------
    // p – pozycja wskaźnika w układzie warstwy okien. pending: czekamy na próg ruchu (kliknięcie ≠ przeciąganie).
    // immediate (xdg_toplevel.move – program sam odmierzył próg): okno w trybie normalnym rusza od razu;
    // zmaksymalizowane/przyciągnięte odkleja się dopiero po faktycznym ruchu (samo kliknięcie paska nic nie zmienia)
    function moveBegin(p, immediate) {
        if (tabletManaged) return          // tryb tabletu: okna stoją w miejscu
        drag = { kind: "move", pending: true, press: p, off: Qt.point(p.x - x, p.y - y) }
        if (immediate && mode === "normal") moveUpdate(p, true)
    }
    function moveUpdate(p, force) {
        var d = drag
        if (!d || d.kind !== "move") return
        if (d.pending) {
            if (!force && Math.abs(p.x - d.press.x) + Math.abs(p.y - d.press.y) < 6) return
            if (mode === "fullscreen") return
            var off = d.off, ratio = -1
            if (mode !== "normal") {
                // zmaksymalizowane/przyciągnięte okno „odkleja się”: wraca do rozmiaru normalnego pod kursorem.
                // Rozmiar normalny bywa nieznany (program wystartował zmaksymalizowany) albo program wybierze inny –
                // zapamiętujemy więc miejsce chwytu na pasku i poprawiamy przesunięcie, gdy przyjdzie prawdziwy rozmiar.
                var nw = (normalGeometry.width > 0 ? normalGeometry.width : contentWidth) + 2 * borderFor("normal")
                off = WindowGeometry.unsnapOffset(d.press, Qt.rect(x, y, width, height), nw, grabHeight)
                ratio = width > 0 ? Math.max(0, Math.min(1, (d.press.x - x) / width)) : 0.5
            }
            d = { kind: "move", pending: false, press: d.press, off: off, ratio: ratio, last: p }
            drag = d
            if (mode !== "normal") applyMode("normal")
            placedAt = 0
        }
        d.last = p
        x = Math.round(p.x - d.off.x)
        y = Math.round(Math.max(0, p.y - d.off.y))
        host.showSnapPreview(isResizable ? WindowGeometry.zoneAt(p, area) : "")
    }
    function moveEnd(p) {
        var d = drag
        if (!d || d.kind !== "move") return
        drag = null
        host.showSnapPreview("")
        if (handoff) shell.endPointerOp()
        if (d.pending) return
        var zn = isResizable ? WindowGeometry.zoneAt(p, area) : ""
        if (zn) { applyMode("tiled", zn); return }
        storeMovedPosition()
        relayout()
    }
    function storeMovedPosition() {
        normalGeometry = Qt.rect(x, y, normalGeometry.width > 0 ? normalGeometry.width : contentWidth,
                                 normalGeometry.height > 0 ? normalGeometry.height : contentHeight)
        keepNormalOnScreen()
    }

    // Przerwanie przeciągania (okno znika, zmiana trybu, utrata wskaźnika): bez przyciągania do strefy –
    // okno zostaje tam, gdzie jest; zmiana rozmiaru kończy się ostatnim wysłanym rozmiarem.
    function cancelDrag() {
        var d = drag
        if (!d) return
        drag = null
        host.showSnapPreview("")
        if (shell.pointerOp && shell.pointerOp.chrome === chrome) shell.endPointerOp()
        if (d.kind === "move") {
            if (!d.pending && mode === "normal") storeMovedPosition()
        } else {
            resizeThrottle.stop()
            resizeSettle.stop()
            if (!d.ending && toplevel) {
                sendPendingResize()
                toplevel.sendUnmaximized(lastResize)
            }
            normalGeometry = Qt.rect(x, y, lastResize.width, lastResize.height)
            keepNormalOnScreen()
        }
        relayout()
    }

    // ---------- inny ekran ----------
    // Okno przechodzi na ekran target (rodzicem zostaje jego warstwa okien). W trakcie przeciągania (dragging)
    // zostaje w tym samym miejscu względem kursora; inaczej położenie w obszarze roboczym – proporcjonalnie,
    // a maksymalizacja, przyciągnięcie i pełny ekran dostają rozmiar nowego ekranu.
    function layerOrigin(h) { return h.windowLayer.mapToGlobal(0, 0) }
    function transferTo(target, dragging) {
        if (!target || target === host) return
        var oldArea = area
        var o = layerOrigin(host), n = layerOrigin(target)
        var dx = o.x - n.x, dy = o.y - n.y
        host.showSnapPreview("")
        host = target
        parent = target.windowLayer
        if (dragging && drag) {
            var d = drag
            d.press = Qt.point(d.press.x + dx, d.press.y + dy)
            if (d.last) d.last = Qt.point(d.last.x + dx, d.last.y + dy)
            x += dx
            y += dy
            if (normalGeometry.width > 0) normalGeometry = Qt.rect(normalGeometry.x + dx, normalGeometry.y + dy, normalGeometry.width, normalGeometry.height)
            return
        }
        if (normalGeometry.width > 0) {
            var fw = normalGeometry.width + 2 * borderFor("normal"), fh = normalGeometry.height + titleFor("normal") + borderFor("normal")
            var fx = oldArea.width > fw ? normalGeometry.x / (oldArea.width - fw) : 0
            var fy = oldArea.height > fh ? normalGeometry.y / (oldArea.height - fh) : 0
            normalGeometry = Qt.rect(Math.round(Math.max(0, fx) * Math.max(0, area.width - fw)),
                                     Math.round(Math.max(0, fy) * Math.max(0, area.height - fh)), normalGeometry.width, normalGeometry.height)
            keepNormalOnScreen()
        }
        if (mode !== "normal") configure()
        relayout()
    }
    // Przesuwanie: kursor wszedł na inny ekran – okno idzie za nim. Przeciąganie paskiem Kafla przejmuje wtedy
    // śledzenie wskaźnika powłoki (MouseArea zostaje w oknie poprzedniego ekranu i traci przytrzymanie).
    property bool handoff: false
    function followPointer(gx, gy) {
        var d = drag
        if (!d || d.kind !== "move" || d.pending || shell.hosts.length < 2) return false
        var target = shell.hostAt(gx, gy)
        if (!target || target === host) return false
        var viaShell = shell.pointerOp && shell.pointerOp.chrome === chrome
        if (!viaShell) {
            handoff = true
            shell.pointerOp = { kind: "move", chrome: chrome }
            ShellKeys.trackPointer = true
        }
        transferTo(target, true)
        shell.activate(chrome)
        moveUpdate(target.windowLayer.mapFromGlobal(gx, gy), false)
        return true
    }

    // ---------- zmiana rozmiaru (uchwyty Kafla albo xdg_toplevel.resize) ----------
    // edges: 1 lewo, 2 prawo, 4 góra, 8 dół. Żądania rozmiaru najwyżej raz na klatkę; przeciwna krawędź stoi.
    property size pendingResize: Qt.size(-1, -1)
    property size lastResize: Qt.size(-1, -1)
    function resizeBegin(edges, p) {
        if (!isResizable || mode === "fullscreen" || mode === "maximized" || edges === 0) return
        if (mode === "tiled") {          // przyciągnięte okno: dalej jako normalne o obecnym rozmiarze
            normalGeometry = Qt.rect(x, y, contentWidth, contentHeight)
            mode = "normal"; zone = ""
        }
        placedAt = 0
        drag = { kind: "resize", edges: edges, start: p, startContent: Qt.size(contentWidth, contentHeight),
                 startFrame: Qt.rect(x, y, width, height), ending: false }
        lastResize = Qt.size(contentWidth, contentHeight)
    }
    function resizeUpdate(p) {
        var d = drag
        if (!d || d.kind !== "resize" || d.ending) return
        var maxH = area.height - titleHeight - border
        if (d.edges & 4)       // górna krawędź nie wychodzi nad obszar roboczy (pasek tytułu musi zostać osiągalny)
            maxH = Math.min(maxH, d.startFrame.y + d.startFrame.height - titleHeight - border)
        var limit = Qt.size(area.width - 2 * border, maxH)
        pendingResize = WindowGeometry.resizeTarget(d.startContent, Qt.point(p.x - d.start.x, p.y - d.start.y), d.edges,
                                                    toplevel.minSize, toplevel.maxSize, minContent, limit)
        if (!resizeThrottle.running) { sendPendingResize(); resizeThrottle.start() }
    }
    function sendPendingResize() {
        if (pendingResize.width < 0 || !toplevel) return
        if (pendingResize.width !== lastResize.width || pendingResize.height !== lastResize.height)
            toplevel.sendResizing(pendingResize)
        lastResize = pendingResize
        pendingResize = Qt.size(-1, -1)
    }
    Timer { id: resizeThrottle; interval: 16; onTriggered: chrome.sendPendingResize() }
    function resizeEnd() {
        var d = drag
        if (!d || d.kind !== "resize") return
        resizeThrottle.stop()
        sendPendingResize()
        roomy = Qt.rect(0, 0, 0, 0)
        // koniec stanu „resizing”: ostatni rozmiar jako zwykła konfiguracja; kotwica działa do jego zatwierdzenia
        normalGeometry = Qt.rect(x, y, lastResize.width, lastResize.height)
        toplevel.sendUnmaximized(lastResize)
        drag = Object.assign({}, d, { ending: true })
        if (Math.abs(contentWidth - lastResize.width) < 1 && Math.abs(contentHeight - lastResize.height) < 1) finishResize()
        else resizeSettle.restart()
    }
    function finishResize() {
        if (!drag || drag.kind !== "resize") return
        resizeSettle.stop()
        relayout()
        drag = null
        normalGeometry = Qt.rect(x, y, contentWidth, contentHeight)
        keepNormalOnScreen()
        relayout()
    }
    Timer { id: resizeSettle; interval: 600; onTriggered: chrome.finishResize() }

    // ---------- żądania klienta ----------
    Connections {
        target: chrome.toplevel
        function onActivatedChanged() {
            // spóźnione potwierdzenie (klawiatura jest już gdzie indziej) nie wraca do tego okna
            if (chrome.toplevel.activated && chrome.shell.activeWindow !== chrome
                && (!chrome.shell.seatFocus.surface || chrome.shell.seatFocus.surface === (chrome.xdgSurface && chrome.xdgSurface.surface)))
                chrome.shell.activate(chrome)
        }
        function onSetMaximized() { chrome.maximize() }
        function onUnsetMaximized() { if (chrome.mode === "maximized") chrome.setMode("normal") }
        function onSetFullscreen(output) { chrome.setFullscreen(true) }
        function onUnsetFullscreen() { chrome.setFullscreen(false) }
        function onSetMinimized() { chrome.shell.minimize(chrome) }
        function onStartMove(seat) { chrome.shell.beginPointerMove(chrome) }
        function onStartResize(seat, edges) {
            // Qt::Edge: góra 1, lewo 2, prawo 4, dół 8  ->  nasze: lewo 1, prawo 2, góra 4, dół 8
            var e = (edges & 2 ? 1 : 0) | (edges & 4 ? 2 : 0) | (edges & 1 ? 4 : 0) | (edges & 8 ? 8 : 0)
            chrome.shell.beginPointerResize(chrome, e)
        }
        function onAppIdChanged() { if (chrome.shell) chrome.shell.windows = chrome.shell.windows.slice() }
        // zmiana min/max rozmiaru klienta: okno w trybie, którego już nie może mieć, wraca do normalnego
        function onMinSizeChanged() { if (!chrome.isResizable && (chrome.mode === "maximized" || chrome.mode === "tiled")) chrome.setMode("normal") }
        function onMaxSizeChanged() { if (!chrome.isResizable && (chrome.mode === "maximized" || chrome.mode === "tiled")) chrome.setMode("normal") }
    }

    Rectangle {
        id: bellOverlay
        anchors.fill: parent
        z: 10000
        color: KTheme.accent
        opacity: 0
        visible: opacity > 0
        SequentialAnimation {
            id: bellFlash
            NumberAnimation { target: bellOverlay; property: "opacity"; to: 0.35; duration: 60 }
            NumberAnimation { target: bellOverlay; property: "opacity"; to: 0; duration: 240 }
        }
    }

    // ---------- ramka + pasek tytułu ----------
    Rectangle {
        id: frame
        anchors.fill: parent
        visible: chrome.decorated
        // nieaktywne okno: stonowany pasek zgodny z trybem (w jasnym jasny z ciemnym tytułem)
        readonly property color inactiveBar: Style.highContrast ? Style.bg : KTheme.dark ? "#3b3b40" : "#e9e9ed"
        readonly property color inactiveInk: Style.highContrast ? Style.text : KTheme.dark ? "#b4b4bc" : "#6a6a73"
        color: chrome.active ? KTheme.accent : inactiveBar
        border.width: chrome.border
        border.color: Style.highContrast ? Style.text : chrome.active ? KTheme.accentLight : (KTheme.dark ? "#55555c" : "#c4c4cc")
        Behavior on color { ColorAnimation { duration: Style.ms(150) } }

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
                source: chrome.icon ? KTheme.icon(chrome.icon) : ""
                visible: chrome.icon !== ""
            }

            MouseArea {
                id: moveArea
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                function layerPos(mouse) { return mapToItem(chrome.parent, mouse.x, mouse.y) }
                onPressed: (mouse) => {
                    chrome.shell.activate(chrome)
                    if (mouse.button === Qt.RightButton) {
                        var sp = mapToItem((chrome.host || chrome.shell).contentRoot, mouse.x, mouse.y)
                        chrome.shell.showWindowMenu(chrome, sp.x, sp.y)
                        return
                    }
                    if (mouse.button === Qt.LeftButton) chrome.moveBegin(layerPos(mouse), false)
                }
                onPositionChanged: (mouse) => {
                    if (!(mouse.buttons & Qt.LeftButton) || chrome.handoff) return
                    var g = mapToGlobal(mouse.x, mouse.y)
                    if (!chrome.followPointer(g.x, g.y)) chrome.moveUpdate(layerPos(mouse), false)
                }
                onReleased: (mouse) => { if (mouse.button === Qt.LeftButton && !chrome.handoff) chrome.moveEnd(layerPos(mouse)) }
                onCanceled: if (!chrome.handoff) chrome.cancelDrag()
                onDoubleClicked: (mouse) => { if (mouse.button === Qt.LeftButton && chrome.isResizable) chrome.toggleMaximize() }
                onClicked: (mouse) => { if (mouse.button === Qt.MiddleButton) chrome.shell.minimize(chrome) }
            }

            Text {
                anchors.centerIn: parent
                width: parent.width - 2 * captionButtons.width - 40
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                textFormat: Text.PlainText
                text: chrome.title + (chrome.unresponsive ? "  (" + qsTr("nie odpowiada") + ")" : "")
                color: chrome.unresponsive ? (chrome.active || KTheme.dark ? "#ffb3a8" : KTheme.danger) : chrome.active ? "white" : frame.inactiveInk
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
                        // na akcencie (aktywne okno) i pod myszą białe, na pasku nieaktywnego okna w kolorze tytułu
                        property color ink: chrome.active || capArea.containsMouse ? "white" : frame.inactiveInk
                        onGChanged: requestPaint()
                        onInkChanged: requestPaint()
                        onPaint: {
                            var c = getContext("2d")
                            c.reset()
                            c.strokeStyle = ink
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

                Caption { glyph: "min"; visible: !chrome.parentChrome; onActivated: chrome.shell.minimize(chrome) }
                Caption { glyph: chrome.maximized || chrome.snap ? "restore" : "max"; visible: chrome.isResizable && !chrome.tabletManaged
                          onActivated: chrome.maximized || chrome.snap ? chrome.restore() : chrome.maximize() }
                Caption { glyph: "close"; hoverColor: "#e81123"; onActivated: chrome.close() }
            }
        }
    }

    // ---------- powierzchnia klienta ----------
    WaylandQuickItem {
        id: surfaceItem
        // dla menu (PopupItem): rodzic potrzebuje swojej powierzchni xdg
        readonly property var xdgSurface: chrome.xdgSurface
        x: chrome.border - (chrome.hasGeo ? chrome.geo.x : 0)
        y: chrome.titleHeight - (chrome.hasGeo ? chrome.geo.y : 0)
        surface: chrome.xdgSurface ? chrome.xdgSurface.surface : null
        // wyjście ekranu okna: wywołania frame po klatce tamtego ekranu, wl_surface.enter (skala ekranu)
        output: chrome.host ? chrome.host.output : null
        transformOrigin: Item.TopLeft
        scale: chrome.surfaceScale
        // bufor dokładnie w pikselach ekranu (skala ułamkowa programu): bez wygładzania, ostro także wtedy, gdy okno
        // stoi w ułamku piksela (523 × 1,25 = 653,75); bufory skalowane – wygładzane
        smooth: !(surface && surface.destinationSize.width > 0
                  && Math.abs(surface.bufferSize.width / surface.destinationSize.width - (chrome.host ? chrome.host.pixelRatio : 1)) < 0.01)
        focusOnClick: true
        onSurfaceDestroyed: chrome.gone()
    }
    readonly property alias clientItem: surfaceItem      // powierzchnia klienta (rodzic dla menu)

    // ---------- uchwyty zmiany rozmiaru (8 kierunków) ----------
    component ResizeHandle: MouseArea {
        id: handle
        property int edges
        enabled: chrome.isResizable && !chrome.maximized && !chrome.fullscreen
        hoverEnabled: true
        readonly property int shape: (edges === 5 || edges === 10) ? Qt.SizeFDiagCursor
                                   : (edges === 6 || edges === 9) ? Qt.SizeBDiagCursor
                                   : (edges & 3) ? Qt.SizeHorCursor : Qt.SizeVerCursor
        // MouseArea.cursorShape nie działa w oknie kompozytora – kursor ustawia powłoka. Kształt trzymamy przez
        // całe przeciąganie (mysz wyprzedza krawędź, zanim program się powiększy) i zdejmujemy tylko własny.
        function updateCursor() {
            if ((containsMouse || pressed) && enabled) {
                chrome.shell.shellCursor = shape
                chrome.shell.cursorOwner = handle
            } else if (chrome.shell.cursorOwner === handle) {
                chrome.shell.cursorOwner = null
                chrome.shell.shellCursor = -1
            }
        }
        onContainsMouseChanged: updateCursor()
        onEnabledChanged: updateCursor()
        function layerPos(mouse) { return mapToItem(chrome.parent, mouse.x, mouse.y) }
        onPressed: (mouse) => { chrome.shell.activate(chrome); chrome.resizeBegin(edges, layerPos(mouse)) }
        onPositionChanged: (mouse) => { if (pressed) chrome.resizeUpdate(layerPos(mouse)) }
        onReleased: chrome.resizeEnd()
        onCanceled: chrome.resizeEnd()
        onPressedChanged: updateCursor()
        Component.onDestruction: if (chrome.shell && chrome.shell.cursorOwner === handle) { chrome.shell.cursorOwner = null; chrome.shell.shellCursor = -1 }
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
