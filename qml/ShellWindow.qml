import QtQuick
import QtQuick.Window
import QtWayland.Compositor
import Kafel.Core
import Kafel.Ui
import "layout.js" as L

// Okno powłoki: pulpit, okna klientów, pasek zadań, ekran Start, paski boczne.
Window {
    id: shell
    // w trybie KMS od razu rozmiar ekranu głównego: Qt wybiera ekran po środku okna, a okno większe od małego ekranu
    // głównego trafiało na sąsiedni, gdzie stoi już ExtraScreen (eglfs kończy wtedy program)
    // położenie też: Qt wybiera ekran okna po jego środku, a główny nie musi stać pierwszy z lewej
    x: Launcher.nested ? 0 : Displays.primaryGeometry.x
    y: Launcher.nested ? 0 : Displays.primaryGeometry.y
    width: Launcher.nested ? 1366 : Displays.primaryGeometry.width
    height: Launcher.nested ? 768 : Displays.primaryGeometry.height
    visible: true
    visibility: Launcher.nested ? Window.Windowed : Window.FullScreen
    title: "Kafel"
    objectName: "kafel-shell"             // Kms: okno, które ma stać na ekranie głównym
    color: "black"

    property var xdgShell
    property var screencast
    property WaylandCompositor compositor
    property WaylandOutput output

    // --- ekrany ---
    // Okno powłoki stoi na ekranie głównym. Każdy dodatkowy monitor ma okno ExtraScreen (Main.qml); okno programu
    // (WindowChrome) stoi na jednym z nich – chrome.host. Wspólne dla gospodarzy: screenName, isPrimary, workArea,
    // windowLayer, contentRoot, showSnapPreview(), zoneRect().
    readonly property bool isPrimary: true
    readonly property string screenName: Displays.primaryName
    readonly property real pixelRatio: Displays.scales[screenName] || Displays.pixelRatio      // skala tego ekranu
    readonly property alias contentRoot: root
    readonly property alias windowLayer: primaryLayer
    property var hosts: [shell]
    function addScreen(h) {
        if (!h || hosts.indexOf(h) >= 0) return
        hosts = hosts.concat([h])
    }
    // monitor znika: jego okna wracają na ekran główny (w tym samym trybie)
    function removeScreen(h) {
        windows.filter(w => w.host === h).forEach(w => moveToHost(w, shell))
        hosts = hosts.filter(x => x !== h)
    }
    // Inny ekran główny: powłoka i okno dodatkowego ekranu zamieniają się monitorami, a okna programów zostają tam,
    // gdzie były – zmieniają więc gospodarza (z tym samym położeniem)
    Connections {
        target: Displays
        function onSwapping(name) {
            var old = shell.windows.map(w => ({ w: w, host: w.host, g: w.normalGeometry }))
            Qt.callLater(() => shell.swapHosts(old, name))
        }
    }
    function swapHosts(old, name) {
        var h = hostNamed(name)
        if (!h) return
        var alive = old.filter(o => windows.indexOf(o.w) >= 0 && (o.host === shell || o.host === h))
        alive.filter(o => !o.w.parentChrome).forEach(o => moveToHost(o.w, o.host === shell ? h : shell))
        alive.forEach(o => { o.w.normalGeometry = o.g; o.w.relayout() })
    }
    function hostNamed(name) {
        for (var i = 0; i < hosts.length; ++i) if (hosts[i].screenName === name) return hosts[i]
        return null
    }
    // gospodarz pod punktem (współrzędne globalne); null = poza ekranami
    function hostAt(gx, gy) { var n = Displays.screenAt(gx, gy); return n ? hostNamed(n) : null }
    function pointerHost() { var p = ShellKeys.pointer; return hostAt(p.x, p.y) || shell }
    // Okno (z dialogami) na inny ekran: położenie względem obszaru roboczego zostaje proporcjonalnie, tryb
    // (maksymalizacja, przyciągnięcie, pełny ekran) – dostaje rozmiar nowego ekranu
    function moveToHost(chrome, target) {
        if (!chrome || !target) return
        var root = rootOf(chrome)
        var all = familyOf(root)
        all.forEach(w => { if (w.host !== target) w.transferTo(target, null) })
        if (activeWindow === root || all.indexOf(activeWindow) >= 0) activate(activeWindow)
    }
    // Super+Shift+←/→: aktywne okno na sąsiedni ekran
    function moveActiveToScreen(direction) {
        var w = activeWindow
        if (!w || w.minimized || startOpen || hosts.length < 2) return
        var n = Displays.neighbour(w.host.screenName, direction)
        var h = n ? hostNamed(n) : null
        if (h) moveToHost(w, h)
    }
    // --- tryb tabletu ---
    // Jedno okno na raz (zmaksymalizowane; o stałym rozmiarze – na środku), pozostałe na liście okien z boku
    // (przeciągnięcie od lewej krawędzi, przycisk na pasku zadań). Automatycznie po złożeniu laptopa 2 w 1.
    readonly property bool tabletMode: SystemConfig.tabletMode === "on" || (SystemConfig.tabletMode === "auto" && Osk.tabletMode)
    // okno główne, które teraz widać (aktywne – bez zminimalizowanych)
    readonly property var tabletFront: {
        var w = activeWindow
        return w && !w.minimized ? rootOf(w) : null
    }
    property bool windowListOpen: false
    function toggleTabletMode() { SystemConfig.setTabletMode(tabletMode ? "off" : "on") }
    onTabletModeChanged: {
        windowListOpen = false
        toast(tabletMode ? "Tryb tabletu" : "Tryb pulpitu",
              tabletMode ? "Programy na całym ekranie, jeden na raz. Lista okien: przeciągnij od lewej krawędzi."
                         : "Okna wracają na pulpit.")
    }
    // Brak widocznego okna w trybie tabletu: ekran Start (jak „ekran główny” telefonu)
    function tabletHomeIfEmpty() {
        if (!tabletMode || locked) return
        var w = activeWindow
        if (!w || w.minimized || w.host !== shell) startOpen = true
    }
    function openWindowList() {
        if (locked) return
        var w = tabletFront
        if (w) w.updateThumbnail()
        startOpen = false
        windowListOpen = true
    }
    // miniatura widocznego okna na listę (inne okna są ukryte – ich miniatury zostają z chwili, gdy były widoczne)
    Timer {
        interval: 2500; repeat: true
        running: shell.tabletMode && !shell.startOpen && !shell.locked && !shell.windowListOpen && shell.tabletFront !== null
        onTriggered: shell.tabletFront.updateThumbnail()
    }

    // Klawiatura dla pól powłoki (Start, Uruchom, blokada…) – okno powłoki musi być oknem z fokusem
    function takeKeyboard() { if (!shell.active) shell.requestActivate() }

    // Kursor okna powłoki (Qt::CursorShape; -1 = strzałka) ustawiany przez uchwyty zmiany rozmiaru itp.
    property int shellCursor: -1
    property var cursorOwner: null     // uchwyt, który ustawił shellCursor (zdejmuje go tylko on)
    // Uchwyt zdejmuje kursor przy wyjściu myszy. Gdy wyjście do niego nie dotrze (dotyk ustawia containsMouse bez
    // najechania, okno przesunięte albo powiększone spod kursora), zdejmuje go ruch wskaźnika poza uchwytem.
    function checkCursorOwner(tracker) {
        var h = cursorOwner
        if (!h || h.pressed) return
        var inside = false
        if (h.visible && h.enabled && tracker && h.Window.window === tracker.Window.window)
            inside = h.contains(h.mapFromItem(tracker, tracker.mouseX, tracker.mouseY))
        if (!inside) { cursorOwner = null; shellCursor = -1 }
    }
    onShellCursorChanged: scheduleCursor()
    // kształt kursora nazwany przez program pod wskaźnikiem (wp_cursor_shape_v1) – rysuje go Kafel z motywu
    property var cursorShape: null
    property var hints: null           // SurfaceHints: rodzaj treści okien
    property var foreign: null         // XdgForeign: rodzice okien z innych programów
    // rysik nad programem, który dostaje zdarzenia rysika (zwp_tablet_v2) – kursor tego programu
    property var tablet: null
    readonly property bool tabletFocused: !!tablet && tablet.focused
    // program pod kursorem (myszą albo rysikiem) – jego kursor zamiast kursora powłoki
    readonly property bool clientUnderCursor: compositor.defaultSeat.mouseFocus !== null || tabletFocused
    readonly property int clientShape: cursorShape && clientUnderCursor ? cursorShape.shape : -1
    // program pod kursorem ustawił własną powierzchnię kursora (także pustą – ukryty kursor)
    readonly property bool clientHasCursor: !!cursorShape && cursorShape.hasCursor
    onClientShapeChanged: scheduleCursor()
    // kształt widoczny teraz (uchwyty powłoki mają pierwszeństwo) – też dla udostępniania ekranu z kursorem
    readonly property int effectiveCursor: shellCursor >= 0 ? shellCursor : clientShape
    // Kursor ustawiamy po przeliczeniu wszystkich wiązań (Qt.callLater – raz na koniec obsługi zdarzenia): wywołane
    // od razu w onShellCursorChanged czytało jeszcze stare effectiveCursor i zostawiało poprzedni kształt (strzałki
    // zmiany rozmiaru po zejściu z krawędzi okna), a nic go potem nie poprawiało.
    function scheduleCursor() { Qt.callLater(applyCursor) }
    onEffectiveCursorChanged: { scheduleCursor(); pushPointer() }
    onClientCursorShownChanged: { scheduleCursor(); pushPointer() }
    function applyCursor() {
        ShellKeys.setCursor(clientCursorShown ? Qt.BlankCursor : effectiveCursor)
    }
    property bool clientCursorShown: false
    readonly property bool clientCursorHidden: clientCursorShown && !clientCursor.surface      // program schował kursor (film, gra)

    // --- stan ---
    property bool startOpen: false
    property var windows: []          // obiekty WindowChrome
    property var focusHistory: []     // ostatnio aktywne okna (najnowsze na końcu)
    property int topZ: 1
    property var settings: ({ accent: KTheme.accent + "", startBackground: 1, bootToDesktop: false,
                              wallpaper: "", startImage: "", avatar: "", usage: ({}), taskbarPins: [] })
    // obraz konta: wspólny dla systemu (Accounts); settings.avatar – wybrany tylko w Kaflu, gdy nie ma usługi kont
    readonly property string avatarSource: settings.avatar ? "file://" + settings.avatar : Accounts.me.icon
    Connections {
        target: Accounts
        function onIconChanged() { if (shell.settings.avatar) shell.setSetting("avatar", "") }
        function onFinished(op, ok, message) { if (!ok) shell.toast(op === "switch" ? "Nie udało się przełączyć użytkownika" : "Obraz konta", message) }
    }
    property var groups: []

    // obszar dla okien (nad paskiem zadań). Klawiatura ekranowa go nie zmniejsza – okna zachowują rozmiar, a ekran
    // przesuwa się nad klawiaturę (oskPan); panele powłoki mieszczą się w visibleArea (nad klawiaturą).
    readonly property rect workArea: Qt.rect(0, 0, width, height - KTheme.taskbarHeight)
    readonly property rect visibleArea: Qt.rect(0, 0, width, height - Math.max(KTheme.taskbarHeight, oskShown ? osk.height : 0))

    // --- klawiatura ekranowa ---
    // Sama: w trybie tabletu, gdy aktywne jest pole tekstowe programu albo powłoki; poza nim – gdy pole w programie
    // dotknięto palcem. Ręcznie: przycisk klawiatury w zasobniku.
    property bool oskShown: false
    property bool oskAuto: false          // pokazana sama – sama też zniknie
    readonly property real oskHeight: osk.height
    readonly property bool shellFieldFocused: !!activeFocusItem && activeFocusItem.cursorPosition !== undefined
                                              && activeFocusItem.insert !== undefined && activeFocusItem.visible
    function oskShow(auto) { if (!oskShown) oskAuto = auto; oskShown = true }
    function oskHide() { oskShown = false; oskAuto = false }

    // --- przesunięcie ekranu nad klawiaturę (jak w telefonie) ---
    // Okna jadą w górę tyle, by kursor pola tekstowego był nad klawiaturą (bez znanego kursora – o całą
    // klawiaturę). Uchwyt nad klawiaturą przesuwa obszar ręcznie: w dół – widać zakrytą górę, w górę – dół.
    // górna krawędź klawiatury razem z uchwytem przesuwania (30 px nad nią)
    readonly property real oskTop: oskShown ? height - osk.height - 30 : height
    readonly property real oskMaxPan: oskShown ? Math.max(0, workArea.y + workArea.height - oskTop) : 0
    property real oskPan: 0
    property bool oskPanManual: false      // przesunięte uchwytem – nie poprawiamy samo, dopóki klawiatura jest
    Behavior on oskPan { enabled: !oskHandle.dragging; NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
    function setOskPan(v) { oskPan = Math.max(0, Math.min(oskMaxPan, v)) }
    function oskFitPan() {
        if (!oskShown) { oskPan = 0; oskPanManual = false; return }
        if (oskPanManual || shellFieldFocused) return          // pola powłoki (Start, Uruchom) są wysoko
        var r = Qt.inputMethod.cursorRectangle
        // prostokąt wysłany przy innym rozmiarze okna jest nieaktualny (Qt w programie nie ponawia go po zmianie
        // rozmiaru, np. maksymalizacji w trybie tabletu) – wtedy ekran jedzie o całą klawiaturę
        var w = activeWindow
        var fresh = !!w && Math.abs(w.contentWidth - oskRectWin.width) < 1 && Math.abs(w.contentHeight - oskRectWin.height) < 1
        if (Osk.textFieldFocused && r.height > 0 && fresh) {
            // kursor w układzie okna powłoki – z bieżącym przesunięciem; wracamy do położenia bez przesunięcia
            var bottom = r.y + r.height + oskPan
            setOskPan(bottom + 24 - oskTop)
        } else {
            setOskPan(oskMaxPan)
        }
    }
    onOskShownChanged: { oskPanManual = false; oskFitLater.restart() }
    onOskMaxPanChanged: if (oskPan > oskMaxPan) oskPan = oskMaxPan
    Timer { id: oskFitLater; interval: 400; onTriggered: shell.oskFitPan() }     // po ułożeniu okna i wysokości klawiatury
    // Prostokąt kursora zmienia się też od naszego przesunięcia i od ruchu okna (maksymalizacja) – „od programu”
    // jest tylko zmiana położenia względem treści okna; wtedy zapamiętujemy rozmiar okna, przy którym przyszedł
    property real oskRectLocalY: -1
    property size oskRectWin: Qt.size(-1, -1)
    Connections {
        target: Qt.inputMethod
        function onCursorRectangleChanged() {
            var w = shell.activeWindow
            var origin = w && w.clientItem ? w.clientItem.mapToItem(null, 0, 0) : Qt.point(0, -shell.oskPan)
            var local = Qt.inputMethod.cursorRectangle.y - origin.y
            if (Math.abs(local - shell.oskRectLocalY) > 0.5) {
                shell.oskRectLocalY = local
                // razem z nowym rozmiarem okna program wysyła jeszcze położenie pola sprzed nowego układu (Qt ze
                // skalą ułamkową) – takiego nie bierzemy: ekran jedzie wtedy o całą klawiaturę
                var settled = Date.now() - shell.oskWinResizedAt > 150
                shell.oskRectWin = w && settled ? Qt.size(w.contentWidth, w.contentHeight) : Qt.size(-1, -1)
                if (shell.oskShown && !shell.oskPanManual) oskFitLater.restart()
            }
        }
    }
    property double oskWinResizedAt: 0
    Connections {
        target: shell.activeWindow
        function onContentHeightChanged() { shell.oskWinResizedAt = Date.now() }
        function onContentWidthChanged() { shell.oskWinResizedAt = Date.now() }
    }
    Connections {
        target: shell.activeWindow
        enabled: shell.oskShown && !shell.oskPanManual
        function onContentHeightChanged() { oskFitLater.restart() }
        function onContentWidthChanged() { oskFitLater.restart() }
    }
    function oskEvaluate() {
        const field = Osk.textFieldFocused || shellFieldFocused
        if (field && !oskShown && ((Osk.tabletMode) || (Osk.textFieldFocused && Osk.lastInputTouch)))
            oskShow(true)
        else if (!field && oskShown && oskAuto)
            oskHideLater.restart()
        if (field) oskHideLater.stop()
    }
    Timer { id: oskHideLater; interval: 300; onTriggered: if (!(Osk.textFieldFocused || shell.shellFieldFocused) && shell.oskAuto) shell.oskHide() }
    onShellFieldFocusedChanged: oskEvaluate()
    Connections {
        target: Osk
        function onTextFieldFocusedChanged() { shell.oskEvaluate() }
        function onTabletModeChanged() { if (!Osk.tabletMode && shell.oskAuto) shell.oskHide(); else shell.oskEvaluate() }
    }
    // Ekran Start w pełni zasłania pulpit – nie rysujemy tego, czego nie widać (tapeta, okna, pasek).
    // Klienci pod spodem nie dostają wtedy sygnałów klatek i sami ograniczają rysowanie.
    readonly property bool desktopCovered: locked || (startOpen && startScreen.opacity >= 1 && startScreen.scale <= 1)
    // pulpity wirtualne: każde okno należy do jednego; widoczne i aktywne są tylko okna bieżącego
    property int currentWorkspace: 0
    readonly property int workspaceCount: SystemConfig.workspaces
    // Kolor akcentu: ustawienia systemu (system.json) – ten sam dla powłoki, Ustawień, GTK, Qt i KDE.
    // Zmienia go panel Personalizuj albo aplikacja Ustawienia; powłoka tylko podąża.
    // tryb i akcent dla Kafel.Ui (KTheme bierze z nich kolory paneli)
    Binding { target: Style; property: "accent"; value: SystemConfig.accent }
    Binding { target: Style; property: "font"; value: SystemConfig.look.font || "Noto Sans" }
    Binding { target: KTheme; property: "iconTheme"; value: SystemConfig.iconTheme }
    Binding { target: Style; property: "dark"; value: SystemConfig.scheme === "dark" }
    function setAccent(color) {
        if (Qt.colorEqual(color, SystemConfig.accent)) return
        SystemConfig.setAccent(color)
        SystemConfig.applyAppearance()        // GTK/KDE/Qt w tle – pulpit się nie zacina
    }
    Connections {
        target: SystemConfig
        function onWorkspacesChanged() {
            // okna z usuniętych pulpitów trafiają na ostatni
            for (var i = 0; i < shell.windows.length; ++i)
                if (shell.windows[i].workspace >= shell.workspaceCount) shell.windows[i].workspace = shell.workspaceCount - 1
            if (shell.currentWorkspace >= shell.workspaceCount) shell.currentWorkspace = shell.workspaceCount - 1
        }
    }
    function lastOnWorkspace(h, ws) {
        for (var i = h.length - 1; i >= 0; --i)
            if (h[i].workspace === ws) return h[i]
        return null
    }
    function windowsOn(ws) { return windows.filter(w => w.workspace === ws) }
    readonly property var activeWindow: lastOnWorkspace(focusHistory, currentWorkspace)
    // aktywne okno na pełnym ekranie (film, gra): pasek zadań nie może go przykrywać
    readonly property bool fullscreenActive: !!activeWindow && activeWindow.fullscreen && !activeWindow.minimized && !startOpen
                                             && activeWindow.host === shell

    // --- trwałość ---
    function loadState() {
        var migrated = false
        var s = StartLayout.load()
        if (s.settings)
            settings = Object.assign({}, settings, s.settings)
        var g = s.groups && s.groups.length ? s.groups : L.defaultGroups(Apps.list(""))
        // odfiltruj aplikacje, których już nie ma
        for (var i = 0; i < g.length; ++i)
            g[i].tiles = g[i].tiles.filter(t => t.id.indexOf("live:") === 0 || Apps.contains(t.id))
        // jednorazowo: kafelek „Pulpit” także dla istniejących układów (użytkownik może go odpiąć)
        if (!settings.desktopTile) {
            var has = false
            for (var gi = 0; gi < g.length; ++gi)
                for (var ti = 0; ti < g[gi].tiles.length; ++ti)
                    if (g[gi].tiles[ti].id === "live:desktop") has = true
            if (!has && g.length) g[0].tiles.unshift({ id: "live:desktop", size: "wide" })
            settings = Object.assign({}, settings, { desktopTile: true })
            migrated = true
        }
        groups = g
        if (migrated) saveState()
        if (settings.taskbarPins)
            settings.taskbarPins = settings.taskbarPins.filter(id => Apps.contains(id))
    }
    function saveState() {
        StartLayout.save({ version: 1, settings: settings, groups: groups })
    }
    function setSetting(key, value) {
        var s = Object.assign({}, settings)
        s[key] = value
        settings = s
        saveState()
    }
    function setGroups(g) {
        groups = g
        saveState()
    }


    // --- pasek zadań: przypięte aplikacje + grupy okien ---
    property var taskOrder: []          // kolejność kluczy na pasku (przypięte i uruchomione)
    readonly property var taskItems: buildTaskItems(windows.filter(w => w.workspace === currentWorkspace && !w.parentChrome && w.mapped), settings.taskbarPins || [], taskOrder)
    function appKey(w) { return w.desktopId || ("app:" + w.appId) }
    function buildTaskItems(ws, pins, order) {
        var items = [], byKey = {}
        for (var i = 0; i < pins.length; ++i) {
            var a = Apps.get(pins[i])
            if (!a || !a.appId) continue
            var e = { key: pins[i], desktopId: pins[i], name: a.name, icon: a.icon, pinned: true, windows: [] }
            byKey[e.key] = e
            items.push(e)
        }
        for (var j = 0; j < ws.length; ++j) {
            var w = ws[j], k = appKey(w)
            if (!byKey[k]) {
                byKey[k] = { key: k, desktopId: w.desktopId, name: w.appName || w.title, icon: w.icon,
                             pinned: false, windows: [] }
                items.push(byKey[k])
            }
            byKey[k].windows.push(w)
        }
        if (order.length) {
            var pos = {}
            order.forEach((k2, n) => pos[k2] = n)
            items = items.map((e2, n) => ({ e: e2, n: n, p: pos[e2.key] === undefined ? 1e6 : pos[e2.key] }))
                         .sort((a, b) => a.p - b.p || a.n - b.n).map(x => x.e)
        }
        return items
    }
    function isTaskPinned(id) { return (settings.taskbarPins || []).indexOf(id) >= 0 }
    function pinToTaskbar(id) {
        if (!id || isTaskPinned(id)) return
        setSetting("taskbarPins", (settings.taskbarPins || []).concat([id]))
    }
    function unpinFromTaskbar(id) {
        setSetting("taskbarPins", (settings.taskbarPins || []).filter(x => x !== id))
    }
    // Przeniesienie przycisku na nową pozycję; kolejność przypiętych zapisuje się w ustawieniach.
    function reorderTask(key, toIndex) {
        var keys = taskItems.map(e => e.key), i = keys.indexOf(key)
        toIndex = Math.max(0, Math.min(keys.length - 1, toIndex))
        if (i < 0 || i === toIndex) return
        keys.splice(i, 1); keys.splice(toIndex, 0, key)
        taskOrder = keys
        var pins = keys.filter(k => isTaskPinned(k))
        if (pins.join() !== (settings.taskbarPins || []).join())
            setSetting("taskbarPins", pins)
    }
    function moveTask(key, delta) {
        reorderTask(key, taskItems.map(e => e.key).indexOf(key) + delta)
    }
    // Kliknięcie przycisku aplikacji: uruchom / aktywuj / zminimalizuj / przełącz między oknami grupy.
    function taskClick(entry) {
        startOpen = false
        var ws = entry.windows
        if (!ws.length) { launch(entry.desktopId); return }
        var act = ws.indexOf(activeWindow) >= 0 && !activeWindow.minimized
        if (!act) {
            // najpóźniej aktywne okno grupy
            for (var i = focusHistory.length - 1; i >= 0; --i)
                if (ws.indexOf(focusHistory[i]) >= 0) { activate(focusHistory[i]); return }
            activate(ws[ws.length - 1])
        } else if (ws.length === 1) {
            minimize(ws[0])
        } else {
            activate(ws[(ws.indexOf(activeWindow) + 1) % ws.length])
        }
    }
    function newInstance(entry) {
        if (entry.desktopId) launch(entry.desktopId)
    }
    function closeAll(entry) {
        entry.windows.slice().forEach(w => w.close())
    }
    // menu kontekstowe przycisku aplikacji
    property var taskMenuEntry: null
    property real taskMenuX: 0
    function showTaskMenu(entry, x) {
        taskMenuEntry = entry
        taskMenuX = x
    }
    function hideTaskMenu() { taskMenuEntry = null }
    // panele zasobnika (sieć / głośność / bateria)
    property string trayPanel: ""
    property real trayPanelX: 0
    function showTrayPanel(name, x) { hideTaskMenu(); SysStatus.refresh(); trayPanelX = x; trayPanel = name; if (name === "disks") Disks.refreshSpace(); if (name === "network") Network.start(); if (name === "notifications") unread = 0 }
    function hideTrayPanel() { trayPanel = "" }
    // menu ikony aplikacji (dbusmenu)
    property var trayMenuItems: []
    property int trayMenuRow: -1
    property real trayMenuX: 0
    Connections {
        target: TrayHost
        function onMenuReady(row, items) {
            shell.trayMenuRow = row
            shell.trayMenuItems = items
            shell.showTrayPanel("menu", shell.trayMenuX)
        }
    }

    // --- okna ---
    Component { id: chromeComponent; WindowChrome {} }
    // menu z grab: klawiatura dla menu, zamykanie kliknięciem obok (Qt tego nie robi)
    PopupGrab {
        id: popupGrab
        compositor: shell.compositor
        xdgShell: shell.xdgShell
        // po menu klawiatura wraca do okna tylko wtedy, gdy wciąż jest ono aktywne (nie odminimalizowujemy)
        onRepositionRequested: (popup, anchorRect, anchorEdges, gravityEdges, offset, size, flip, slide, resize, token) => {
            var item = shell.popupItems.find(p => p && p.popup === popup)
            var d = { anchorRect: anchorRect, anchorEdges: anchorEdges, gravityEdges: gravityEdges, offset: offset,
                      size: size, flip: flip, slide: slide, resize: resize }
            if (item) item.repositionWith(d, token)
            else { popupGrab.sendRepositioned(popup, token); popup.sendConfigure(Qt.rect(anchorRect.x, anchorRect.y, size.width, size.height)) }
        }
        onGrabEnded: (root) => {
            var w = shell.activeWindow
            if (w && !w.minimized && !shell.startOpen && w.xdgSurface && w.xdgSurface.surface === root) w.takeFocus()
        }
    }

    property var pendingIcons: []          // ikony od programów (xdg-toplevel-icon) sprzed powstania okna
    function addWindow(toplevel, xdgSurface) {
        // nowe okno na ekranie z kursorem, dialog – na ekranie rodzica
        var parent = toplevel.parentToplevel ? chromeFor(toplevel.parentToplevel) : null
        var host = parent ? parent.host : pointerHost()
        // właścicielem (rodzicem QObject) jest zawsze warstwa ekranu głównego – okno dodatkowego ekranu ginie
        // przy odłączeniu monitora, a okna programów mają przeżyć; na swój ekran trafiają zmianą rodzica wizualnego
        var chrome = chromeComponent.createObject(primaryLayer, {
            shell: shell, host: host, toplevel: toplevel, xdgSurface: xdgSurface, workspace: currentWorkspace
        })
        if (host !== shell) chrome.parent = host.windowLayer
        chrome.uid = "kafel-" + (++uidCounter)
        var pi = pendingIcons.findIndex(p => p.toplevel === toplevel)
        if (pi >= 0) { chrome.customIcon = pendingIcons[pi].icon; pendingIcons.splice(pi, 1) }
        windows = windows.concat([chrome])
        startOpen = false
        activate(chrome)
        splash.finish()
    }
    function chromeFor(toplevel) {
        for (var i = 0; i < windows.length; ++i)
            if (windows[i].toplevel === toplevel) return windows[i]
        return null
    }
    function childrenOf(chrome) { return windows.filter(w => w.parentChrome === chrome) }
    // okno z dialogami, także dialogami dialogów (każde raz, nawet gdyby programy podały sobie rodziców w kółko)
    function familyOf(chrome) {
        var all = [chrome]
        for (var i = 0; i < all.length; ++i) all = all.concat(childrenOf(all[i]).filter(w => all.indexOf(w) < 0))
        return all
    }
    // Okno dostało rodzica: przechodzi na jego pulpit i ekran, a tuż po pojawieniu się staje na jego środku
    function joinParent(chrome) {
        var p = chrome.parentChrome
        if (chrome.removed || windows.indexOf(chrome) < 0) return
        var wasActive = activeWindow === chrome       // przed zmianą pulpitu – aktywne jest zawsze okno z bieżącego
        chrome.workspace = p.workspace
        if (chrome.host !== p.host) chrome.transferTo(p.host, null)
        if (chrome.placed && chrome.mode === "normal" && !chrome.drag && Date.now() - chrome.placedAt < 2000) { chrome.placeNormal(); chrome.relayout() }
        if (wasActive) activate(chrome)
    }
    function rootOf(chrome) {
        var c = chrome
        for (var i = 0; c && c.parentChrome && i < 16; ++i) c = c.parentChrome
        return c
    }
    function removeWindow(chrome) {
        var wasActive = activeWindow === chrome
        windows = windows.filter(w => w !== chrome)
        focusHistory = focusHistory.filter(w => w !== chrome)
        if (wasActive) { focusNext(); tabletHomeIfEmpty() }
    }
    // Następne okno do aktywacji na bieżącym pulpicie – nigdy zminimalizowane (zamknięcie okna nie przywraca innych)
    function focusNext() {
        for (var i = focusHistory.length - 1; i >= 0; --i) {
            var w = focusHistory[i]
            if (w.workspace === currentWorkspace && !w.minimized) { activate(w); return }
        }
    }
    // Kolejność: przodkowie (okno główne), okno, jego dialogi nad nim
    function raise(chrome) {
        var chain = []
        for (var c = chrome.parentChrome, i = 0; c && i < 16; c = c.parentChrome, ++i) chain.unshift(c)
        chain.forEach(w => w.z = ++topZ)
        chrome.z = ++topZ
        familyOf(chrome).slice(1).forEach(w => w.z = ++topZ)
    }
    function activate(chrome) {
        if (!chrome)
            return
        windowListOpen = false
        if (tabletMode && tabletFront && tabletFront !== rootOf(chrome)) tabletFront.updateThumbnail()
        // okno z otwartym dialogiem modalnym: aktywny jest dialog
        for (var guard = 0; guard < 16; ++guard) {
            var m = childrenOf(chrome).filter(w => w.modal)
            if (!m.length) break
            chrome = m[m.length - 1]
        }
        if (chrome.workspace !== currentWorkspace)
            currentWorkspace = chrome.workspace
        for (var c = chrome; c; c = c.parentChrome) c.minimized = false
        childrenOf(chrome).forEach(w => w.minimized = false)
        raise(chrome)
        popupGrab.dismissUnlessClientOf(chrome.xdgSurface)
        if (!passwordOwnsKeyboard() && !pairingDialog.ownsKeyboard() && !locationDialog.ownsKeyboard() && !shortcutAsk.ownsKeyboard()) {      // klawiatura zostaje przy oknie hasła albo parowania
            // klawiatura trafia do okna Qt z fokusem: okno programu na innym ekranie – fokus na tamto okno powłoki
            if (chrome.host && !chrome.host.active) chrome.host.requestActivate()
            chrome.takeFocus()
        }
        focusHistory = focusHistory.filter(w => w !== chrome).concat([chrome])
    }
    // Minimalizacja dotyczy okna głównego razem z dialogami (jak w Windows)
    function minimize(chrome) {
        var root = rootOf(chrome)
        var all = familyOf(root)
        popupGrab.dismissAll()
        all.forEach(w => { w.updateThumbnail(); w.minimized = true })
        focusHistory = all.concat(focusHistory.filter(w => all.indexOf(w) < 0))
        focusNext()
        tabletHomeIfEmpty()
    }
    function showDesktop() {
        startOpen = false
        for (var i = 0; i < windows.length; ++i)
            if (windows[i].workspace === currentWorkspace) windows[i].minimized = true
    }
    // --- pulpity wirtualne ---
    function switchWorkspace(n) {
        n = Math.max(0, Math.min(workspaceCount - 1, n))
        if (n === currentWorkspace || locked) return
        startOpen = false
        hideTaskMenu(); hideTrayPanel(); hideWindowMenu()
        switcherFinish(false)
        popupGrab.dismissAll()
        // okno przeciągane w tej chwili jedzie z kursorem na nowy pulpit (razem z dialogami)
        var dragged = windows.find(w => w.interactiveMove)
        if (dragged) {
            familyOf(rootOf(dragged)).forEach(w => w.workspace = n)
        }
        currentWorkspace = n
        var w = activeWindow
        if (w && !w.minimized) activate(w)
    }
    function moveToWorkspace(chrome, n, follow) {
        if (!chrome) return
        n = Math.max(0, Math.min(workspaceCount - 1, n))
        chrome = rootOf(chrome)
        var all = familyOf(chrome)
        all.forEach(w => w.workspace = n)
        if (follow) {
            currentWorkspace = n
            activate(chrome)
        } else if (n !== currentWorkspace) {
            var w = activeWindow
            if (w && !w.minimized) activate(w)
        }
    }
    function switchToPrevious() {
        var visible = focusHistory.filter(w => w !== activeWindow && w.workspace === currentWorkspace)
        if (visible.length)
            activate(visible[visible.length - 1])
    }
    function toggleStart() {
        startOpen = !startOpen
    }
    onLockedChanged: if (locked) { popupGrab.dismissAll(); takeKeyboard() }
    function openSearch() {
        startScreen.openSearch()
    }
    // --- przyciąganie okien --- (ta sama logika co w oknach: WindowGeometry)
    function snapZoneAt(p) { return WindowGeometry.zoneAt(p, Qt.rect(0, 0, workArea.width, workArea.height)) }
    function zoneRect(zone) { return WindowGeometry.zoneRect(zone, Qt.rect(0, 0, workArea.width, workArea.height)) }
    property string snapPreviewZone: ""
    function showSnapPreview(zone) {
        if (zone === snapPreviewZone) return
        if (zone) snapPreview.rect = zoneRect(zone)
        snapPreviewZone = zone
    }
    // Super + strzałki
    function snapActive(dir) {
        var w = activeWindow
        if (!w || w.minimized || startOpen) return
        var s = w.maximized ? "max" : w.snap
        if (dir === "Left")
            s === "right" ? w.restore() : s === "tr" ? w.snapTo("tl") : s === "br" ? w.snapTo("bl") : w.snapTo("left")
        else if (dir === "Right")
            s === "left" ? w.restore() : s === "tl" ? w.snapTo("tr") : s === "bl" ? w.snapTo("br") : w.snapTo("right")
        else if (dir === "Up")
            s === "left" ? w.snapTo("tl") : s === "right" ? w.snapTo("tr") : s === "bl" ? w.snapTo("left")
                         : s === "br" ? w.snapTo("right") : w.snapTo("max")
        else if (dir === "Down")
            s === "max" ? w.restore() : s === "left" ? w.snapTo("bl") : s === "right" ? w.snapTo("br")
                        : s === "tl" ? w.snapTo("left") : s === "tr" ? w.snapTo("right") : minimize(w)
    }

    // --- przesuwanie i zmiana rozmiaru okien z dekoracją po stronie klienta ---
    // Klient (GTK, Firefox...) wysyła xdg_toplevel.move / resize po kliknięciu własnego paska lub krawędzi.
    // Wskaźnik „trzyma” wtedy klient, więc śledzimy go globalnie (ShellKeys); logika jest ta sama co dla
    // paska tytułu Kafla (WindowChrome.moveBegin/resizeBegin).
    // Prośbę przyjmujemy tylko przy wciśniętym przycisku (albo palcu na ekranie): spóźniona prośba po
    // puszczeniu przycisku przykleiłaby okno do kursora aż do następnego kliknięcia.
    property var pointerOp: null
    // pozycja wskaźnika (globalna, ShellKeys) w układzie warstwy okien ekranu danego okna
    function layerPoint(px, py, chrome) {
        var layer = chrome && chrome.host ? chrome.host.windowLayer : primaryLayer
        return layer.mapFromGlobal(px, py)
    }
    function takePointerOp(chrome) {
        if (pointerOp && pointerOp.chrome) pointerOp.chrome.cancelDrag()
        endPointerOp()
        if (!ShellKeys.pointerHeld() || locked || chrome.minimized) return false
        if (chrome.drag) chrome.cancelDrag()
        return true
    }
    function beginPointerMove(chrome) {
        if (chrome.tabletManaged) { activate(chrome); return }      // tryb tabletu: okna się nie przesuwa
        if (!takePointerOp(chrome)) return
        activate(chrome)
        var p = ShellKeys.pointer
        chrome.moveBegin(layerPoint(p.x, p.y, chrome), true)
        pointerOp = { kind: "move", chrome: chrome }
        ShellKeys.trackPointer = true
    }
    function beginPointerResize(chrome, edges) {
        if (!takePointerOp(chrome)) return
        activate(chrome)
        var p = ShellKeys.pointer
        chrome.resizeBegin(edges, layerPoint(p.x, p.y, chrome))
        if (!chrome.drag) return
        pointerOp = { kind: "resize", chrome: chrome }
        ShellKeys.trackPointer = true
    }
    function endPointerOp() {
        if (pointerOp && pointerOp.chrome) pointerOp.chrome.handoff = false
        pointerOp = null
        ShellKeys.trackPointer = false
    }
    Connections {
        target: ShellKeys
        enabled: shell.pointerOp !== null
        function onPointerMoved(px, py) {
            var op = shell.pointerOp
            if (!op || !op.chrome) return
            if (op.kind === "move" && op.chrome.followPointer(px, py)) return     // przeszło na inny ekran
            var p = shell.layerPoint(px, py, op.chrome)
            if (op.kind === "move") op.chrome.moveUpdate(p, false)
            else op.chrome.resizeUpdate(p)
        }
        function onPointerReleased(px, py) {
            var op = shell.pointerOp
            shell.endPointerOp()
            if (!op || !op.chrome) return
            if (op.kind === "move") op.chrome.moveEnd(shell.layerPoint(px, py, op.chrome))
            else op.chrome.resizeEnd()
        }
    }

    // --- stan okien dla testów (scripts/test-windows.sh; tylko z KAFEL_WM_STATE) ---
    function wmState() {
        // x, y – w oknie ekranu; gx, gy – globalnie (wszystkie ekrany)
        function rect(it) { var p = it.mapToItem(null, 0, 0), g = it.mapToGlobal(0, 0)
                            return { x: Math.round(p.x), y: Math.round(p.y), w: Math.round(it.width), h: Math.round(it.height), gx: Math.round(g.x), gy: Math.round(g.y) } }
        var ws = windows.map(w => ({ title: w.title, mode: w.mode, zone: w.zone, frame: rect(w), cw: Math.round(w.contentWidth),
                                     ch: Math.round(w.contentHeight), normal: { x: w.normalGeometry.x, y: w.normalGeometry.y,
                                     w: w.normalGeometry.width, h: w.normalGeometry.height }, minimized: w.minimized,
                                     workspace: w.workspace, active: w === activeWindow, visible: w.visible, z: w.z,
                                     parent: w.parentChrome ? w.parentChrome.title : "", modal: w.modal, content: w.contentType, tearing: !!hints && !!w.xdgSurface && hints.tearingOf(w.xdgSurface.surface), resizable: w.isResizable,
                                     decorated: w.decorated, attention: w.attention, icon: w.icon, bells: w.bellCount, alive: !!w.toplevel, screen: w.host ? w.host.screenName : "", dragging: w.drag !== null, mapped: w.mapped, min: w.toplevel ? [w.toplevel.minSize.width, w.toplevel.minSize.height] : [], max: w.toplevel ? [w.toplevel.maxSize.width, w.toplevel.maxSize.height] : [] }))
        var pops = popupItems.filter(p => p && p.visible).map(p => rect(p))
        return JSON.stringify({ screen: { w: width, h: height }, area: { w: workArea.width, h: workArea.height },
                                screens: hosts.map(h => ({ name: h.screenName, primary: h.isPrimary, w: h.width, h: h.height })),
                                taskbarVisible: taskbar.visible, fullscreenActive: fullscreenActive, grab: popupGrab.active,
                                taskItems: taskItems.length, workspace: currentWorkspace,
                                tablet: { on: tabletMode, front: tabletFront ? tabletFront.title : "", list: windowListOpen }, start: startOpen,
                                windowMenu: windowMenuChrome !== null, media: Media.available,
                                snapPreview: snapPreviewZone, picker: screenPicker.mode, record: { state: Recorder.state, seconds: Recorder.seconds, open: recordPanel.opened, count: recordPanel.count, kind: recordPanel.kind, options: recordPanel.options, rect: rect(recordPanel.card), available: Recorder.available }, idleInhibitors: idleInhibitors, locked: locked, runDialog: runDialog.opened, power: { menu: powerMenu.opened, current: powerMenu.current, items: powerMenu.actions.map(a => a.id), rect: rect(powerMenu.card), lid: PowerControl.lidClosed, docked: PowerControl.docked, hibernate: PowerControl.canHibernate, minutes: sleepMinutes, sleepApps: ScreenSaver.sleepApps },
                                battery: { level: batteryWatch.level, percent: SysStatus.batteryPercent, shown: batteryWatch.visible, left: batteryWatch.secondsLeft,
                                           rect: rect(batteryWatch) }, unread: unread, auth: { shown: authDialog.opened, asking: authDialog.asking, focused: authDialog.fieldFocused, action: PolkitAgent.actionId, program: PolkitAgent.program,
                                        users: PolkitAgent.users.length, error: PolkitAgent.error, rect: rect(authDialog.card) }, clock: taskbar.clockTexts, toasts: toastModel.count,
                                toastBottoms: Array.from({ length: toastList.count }, (_, i) => toastList.itemAt(i) ? Math.round(toastList.itemAt(i).mapToItem(null, 0, toastList.itemAt(i).height).y) : 0),
                                toastTexts: Array.from({ length: toastModel.count }, (_, i) => toastModel.get(i).summary + ": " + toastModel.get(i).body), noteButtons: Array.from({ length: toastList.count }, (_, i) => toastList.itemAt(i) ? toastList.itemAt(i).content.points() : []), notePictures: Array.from({ length: toastList.count }, (_, i) => toastList.itemAt(i) ? toastList.itemAt(i).content.pictureReady : false), notes: Array.from({ length: historyModel.count }, (_, i) => ({ summary: historyModel.get(i).summary, body: historyModel.get(i).body, live: historyModel.get(i).live })), noteList: trayFlyout.notePoints(), dnd: dnd, trayPanel: trayPanel, vpns: Network.vpns, osd: osdKind, audio: { items: Audio.items, sinks: Audio.sinks, streams: Audio.streams, cards: Audio.cards, sink: Audio.sink, source: Audio.source },
                                disks: Disks.drives, traySlots: taskbar.traySlots(), ejectAt: trayFlyout.ejectButtons(), diskPrompt: { shown: diskPrompt.opened, focused: diskPrompt.fieldFocused, error: diskPrompt.error, busy: diskPrompt.busy, rect: rect(diskPrompt.card) },
                                shortcutAsk: { shown: shortcutAsk.opened, app: GlobalShortcuts.app, combos: shortcutAsk.combos, errors: shortcutAsk.errors, active: shortcutAsk.active, fields: shortcutAsk.fields.map(rect), rect: rect(shortcutAsk.card) },
                                location: { shown: locationDialog.opened, app: LocationAgent.app, inUse: LocationAgent.inUse, rect: rect(locationDialog.card) }, privacyTip: taskbar.privacyText,
                                pairing: { shown: pairingDialog.opened, kind: BluetoothAgent.kind, device: BluetoothAgent.device, code: BluetoothAgent.code, entered: BluetoothAgent.entered, focused: pairingDialog.fieldFocused, rect: rect(pairingDialog.card) },
                                ending: { action: sessionEnd.action, shown: sessionEnd.visible, remaining: sessionEnd.remaining.length, rect: rect(sessionEnd) },
                                blanked: ScreenPower.blanked, pointerOp: pointerOp !== null, cursor: shellCursor, applied: ShellKeys.appliedCursor(), clientShape: clientShape, clientCursor: clientCursorShown, cursorPid: clientCursor.surface && clientCursor.surface.client ? clientCursor.surface.client.processId : 0, pointerFocus: compositor.defaultSeat.mouseFocus !== null, mouseInside: !!mouseTracker.mouseInside, shortcutsInhibited: ShellKeys.shortcutsInhibited, osk: { shown: shell.oskShown, auto: shell.oskAuto, pan: Math.round(shell.oskPan), maxPan: Math.round(shell.oskMaxPan), manual: shell.oskPanManual,
                                       cursor: [Math.round(Qt.inputMethod.cursorRectangle.y), Math.round(Qt.inputMethod.cursorRectangle.height)], tablet: Osk.tabletMode, textField: Osk.textFieldFocused, shellField: shell.shellFieldFocused, height: Math.round(osk.height) }, clipboard: { open: clipboardPanel.opened, texts: Clipboard.entries.map(e => e.kind === "image" ? "[obraz " + e.size + "]" : e.text) }, nightLight: { temperature: NightLight.temperature, wanted: NightLight.wanted, available: NightLight.available }, accent: KTheme.accent + "", startScale: startScreen.k, startSize: [Math.round(startScreen.width), Math.round(startScreen.height)], windows: ws, popups: pops })
    }
    Timer { interval: 150; repeat: true; running: Launcher.wmStateWanted(); onTriggered: Launcher.writeWmState(shell.wmState()) }

    // --- menu i podpowiedzi klientów (xdg_popup) ---
    function popupRepositioned(popup, token) { popupGrab.sendRepositioned(popup, token) }
    Component { id: popupComponent; PopupItem {} }
    property var popupItems: []
    function addPopup(popup, xdgSurface) {
        var parentItem = null
        for (var i = 0; i < windows.length && !parentItem; ++i)
            if (windows[i].xdgSurface === popup.parentXdgSurface) parentItem = windows[i].clientItem
        for (var j = 0; j < popupItems.length && !parentItem; ++j)
            if (popupItems[j] && popupItems[j].xdgSurface === popup.parentXdgSurface) parentItem = popupItems[j]
        if (!parentItem) {
            console.warn("kafel: menu bez znanego rodzica – odrzucone")
            popup.sendPopupDone()
            return
        }
        var item = popupComponent.createObject(parentItem, { shell: shell, popup: popup, xdgSurface: xdgSurface })
        popupItems = popupItems.filter(p => p).concat([item])
    }

    // --- Alt+Tab ---
    property var switcherList: []
    property int switcherIndex: 0
    function switcherStep(delta) {
        if (!switcher.visible) {
            var recent = focusHistory.filter(w => w.workspace === currentWorkspace && !w.parentChrome && w.mapped).reverse()
            var rest = windows.filter(w => w.workspace === currentWorkspace && !w.parentChrome && w.mapped && recent.indexOf(w) < 0)
            switcherList = recent.concat(rest)
            if (!switcherList.length) return
            switcherIndex = 0
            switcher.visible = true
        }
        var n = switcherList.length
        switcherIndex = ((switcherIndex + delta) % n + n) % n
    }
    function switcherFinish(apply) {
        if (!switcher.visible) return
        switcher.visible = false
        if (apply && switcherList[switcherIndex]) {
            startOpen = false
            activate(switcherList[switcherIndex])
        }
        switcherList = []
    }

    // Uruchomienie aplikacji; `fromItem` (kafelek/ikona) – skąd ma się rozwinąć animacja otwierania.
    function launch(id, fromItem) {
        var app = Apps.get(id)
        if (fromItem && app.appId)
            splash.play(fromItem, Apps.iconColor(app.icon || "") || KTheme.tileColor(id), app.icon || "")
        startOpen = false
        recordLaunch(id)
        Launcher.launch(id)
    }
    function recordLaunch(id) {
        var u = Object.assign({}, settings.usage || {})
        u[id] = (u[id] || 0) + 1
        setSetting("usage", u)
    }
    // Miniatury okien dla żywych kafelków aplikacji (robione, zanim Start zasłoni pulpit).
    function refreshThumbnails() {
        for (var i = 0; i < windows.length; ++i)
            windows[i].updateThumbnail()
    }
    // indeks plików do wyszukiwania: przy otwarciu Startu, jeśli starszy niż 5 minut (budowany w tle)
    onStartOpenChanged: if (startOpen) { popupGrab.dismissAll(); refreshThumbnails(); takeKeyboard(); Search.refreshFiles(300) }
    Timer { interval: 15000; running: true; onTriggered: Search.refreshFiles(0) }      // pierwszy indeks po starcie sesji

    // --- hasło administratora (AuthDialog) ---
    function authOpened() {
        popupGrab.dismissAll()
        startOpen = false
        closeOverlays()
        switcherFinish(false)
        runDialog.close(); clipboardPanel.close(); taskManager.close()
    }
    function adminPasswordShown() { return authDialog.ownsKeyboard() }
    function passwordOwnsKeyboard() { return authDialog.ownsKeyboard() || diskPrompt.ownsKeyboard() }
    function authClosed() {
        for (const d of [authDialog, diskPrompt, pairingDialog, locationDialog, shortcutAsk]) if (d.ownsKeyboard()) { d.focusField(); return }
        if (!locked && activeWindow && !activeWindow.minimized && !startOpen) activate(activeWindow)
    }
    readonly property bool passwordShown: authDialog.opened || diskPrompt.opened || pairingDialog.opened || locationDialog.opened || shortcutAsk.opened

    // --- blokada ekranu ---
    property bool locked: false
    property double lockedAt: 0
    function lock() {
        if (locked) return
        if (!Authenticator.available) {
            toast("Blokada ekranu niedostępna", "Brak PAM – nie można zweryfikować hasła, więc ekran nie zostanie zablokowany.")
            return
        }
        startOpen = false
        hideTaskMenu(); hideTrayPanel(); hideDesktopMenu(); hideWindowMenu()
        charms.close(); charms.pane = ""
        switcherFinish(false)
        runDialog.close(); powerMenu.close()
        clipboardPanel.close()
        oskHide()
        taskManager.close()
        locked = true
        lockedAt = Date.now()
        // żadne okno nie dostaje klawiszy, dopóki ekran jest zablokowany
        compositor.defaultSeat.keyboardFocus = null
    }
    function unlock() {
        if (!locked) return
        locked = false
        ShellKeys.resetIdle()
        if (activeWindow) activate(activeWindow)
    }
    // Historia schowka: wybrany wpis staje się schowkiem i trafia do okna aktywnego przed otwarciem (Ctrl+V;
    // terminale wklejają Ctrl+Shift+V)
    function pasteClipboard(id, target) {
        if (!Clipboard.activate(id) || !target || windows.indexOf(target) < 0) return
        activate(target)
        pasteTimer.target = target
        pasteTimer.restart()
    }
    Timer {
        id: pasteTimer
        property var target: null
        interval: 80           // okno dostaje fokus i ofertę schowka przed klawiszami
        onTriggered: {
            if (!target || shell.activeWindow !== target || shell.locked) return
            const terminal = /konsole|kitty|alacritty|foot|terminal|xterm|wezterm|ptyxis|tilix|terminator|console/i.test(target.appId)
            Clipboard.sendPasteKeys(terminal)
        }
    }
    // --- uśpienie i hibernacja ---
    // Hibernacja, której system nie umie (zmienione ustawienie, dysk wymiany wyjęty), staje się zwykłym uśpieniem.
    function sleepNow(kind, interactive) {
        powerMenu.close()
        if (kind === "hibernate" && PowerControl.canHibernate) Launcher.power("hibernate", interactive)
        else Launcher.power(SystemConfig.power.hibernateAfterSleep && PowerControl.canSuspendThenHibernate ? "suspend-then-hibernate" : "suspend", interactive)
    }
    Binding { target: ShellKeys; property: "powerKeys"; value: Launcher.session }
    Connections {
        target: ShellKeys
        function onPowerKey(name) {
            const what = name === "sleep" ? "suspend" : name === "hibernate" ? "hibernate" : SystemConfig.power.powerButton
            if (powerMenu.opened) { powerMenu.close(); return }
            // za blokadą programy nie zapytają o zapis – pyta ekran blokady, jak przy jego przycisku „Zamknij”
            if (what === "poweroff" && shell.locked) { lockScreen.raise(); lockScreen.power(what) }
            else if (what !== "nothing") shell.powerAction(what)
        }
    }
    // Pokrywa: działa tylko, gdy nie ma innego monitora – także gdy odłączono go już po zamknięciu. Po wybudzeniu
    // z wciąż zamkniętą pokrywą (komputer obudziło coś innego) usypia jeszcze raz.
    readonly property bool lidActs: PowerControl.lidClosed && !PowerControl.docked
    onLidActsChanged: {
        if (lidActs) { lidTimer.interval = 1000; lidTimer.restart(); return }
        lidTimer.stop()
        if (!PowerControl.lidClosed) { ShellKeys.resetIdle(); ScreenPower.unblank() }
    }
    Timer {
        id: lidTimer
        interval: 1000
        onTriggered: {
            // przełącznik, który nie zgłosił otwarcia: ktoś używa komputera
            if (!shell.lidActs || !ScreenPower.seatActive() || (interval > 1000 && ShellKeys.idleMs() < interval - 3000)) return
            const what = SystemConfig.power.lidAction
            if (what === "lock") { shell.lock(); ScreenPower.blank() }
            else if (what !== "nothing") shell.sleepNow(what, false)
        }
    }
    // Uśpienie po bezczynności: osobny czas na baterii. sleepFrom – od kiedy najwcześniej liczyć: koniec wstrzymania,
    // zmiana zasilania, poprzednia próba (nieudana nie powtarza się co chwilę).
    readonly property int sleepMinutes: SysStatus.discharging ? SystemConfig.power.sleepBattery : SystemConfig.power.sleepAc
    property double sleepFrom: 0
    onSleepMinutesChanged: sleepFrom = Date.now()
    Timer {
        interval: Math.min(5000, ShellKeys.minuteMs() / 4)
        running: shell.sleepMinutes > 0 && Launcher.session
        repeat: true
        onTriggered: {
            if (shell.idleInhibitors.length || ScreenSaver.sleepApps.length || Media.playing || !ScreenPower.seatActive()) shell.sleepFrom = Date.now()
            else if (Math.min(ShellKeys.idleMs(), Date.now() - shell.sleepFrom) >= shell.sleepMinutes * ShellKeys.minuteMs()) {
                shell.sleepFrom = Date.now()
                PowerControl.askIdleSleep()
            }
        }
    }
    Connections { target: PowerControl; function onIdleSleepAllowed() { console.info("kafel: uśpienie po bezczynności"); shell.sleepNow("suspend", false) } }
    // zasilanie i sesja z menu (Start, pasek boczny, pulpit)
    function powerAction(name) {
        if (name === "lock") lock()
        else if (name === "suspend" || name === "hibernate") sleepNow(name, true)
        else if (name === "switch") { lock(); if (locked) Accounts.greet() }        // bez blokady nie oddajemy ekranu
        else if (name === "ask") locked ? lockScreen.raise() : passwordShown ? null : powerMenu.open()
        else sessionEnd.begin(name, locked)      // najpierw okna: programy pytają o niezapisane zmiany
    }
    // Programy wstrzymujące automatyczną blokadę: zwp_idle_inhibitor_v1 działa tylko, gdy okno jest widoczne
    // (bieżący pulpit, nie zminimalizowane, nie pod ekranem Start); wstrzymania z D-Bus – zawsze, dopóki program żyje.
    // xdg-activation: okno programu na wierzch (ważny token) albo tylko prośba o uwagę
    // Rodzaj treści na pełnym ekranie każdego monitora – telewizor na HDMI dobiera do niego tryb obrazu. Z opóźnieniem,
    // bo niektóre przy zmianie na chwilę gasną, a okno często tylko przechodzi przez pełny ekran.
    function contentOn(h) {
        if (startOpen && h === shell) return 0
        var top = null
        for (var i = 0; i < windows.length; ++i) {
            var w = windows[i]
            if (w.host === h && w.visible && (!top || w.z > top.z)) top = w
        }
        return top && top.fullscreen ? top.contentType : 0
    }
    readonly property string screenContents: JSON.stringify(hosts.map(h => [h.screenName, contentOn(h)]))
    onScreenContentsChanged: contentTimer.restart()
    Timer {
        id: contentTimer
        interval: 1000
        onTriggered: if (shell.hints) JSON.parse(shell.screenContents).forEach(c => shell.hints.showContent(c[0], c[1]))
    }
    function windowForSurface(surface) {
        for (var i = 0; i < windows.length; ++i)
            if (windows[i].xdgSurface && windows[i].xdgSurface.surface === surface) return windows[i]
        return null
    }
    function activationRequested(surface) {
        var w = windowForSurface(surface)
        if (!w || locked) return
        startOpen = false
        activate(w)
    }
    // dzwonek programu: okno w tle prosi o uwagę, aktywne miga
    function bell(surface) {
        var w = surface ? windowForSurface(surface) : null
        if (!w && surface) w = windows.find(x => x.client && x.client === surface.client) || null
        if (!w) w = activeWindow
        if (!w) return
        if (w !== activeWindow && rootOf(w) !== rootOf(activeWindow || w)) rootOf(w).attention = true
        else w.bell()
    }
    function attentionRequested(surface) {
        var w = windowForSurface(surface)
        if (w && w !== activeWindow) rootOf(w).attention = true
    }
    function windowShowing(w) { return !!w && w.mapped && !w.minimized && w.workspace === currentWorkspace && !(startOpen && w.host === shell) }
    function inhibitingWindow(surface) {
        var same = null
        for (var i = 0; i < windows.length; ++i) {
            var w = windows[i]
            if (w.xdgSurface && w.xdgSurface.surface === surface) return w
            // podpowierzchnia (np. treść wideo w przeglądarce): okno tego samego programu
            if (!same && w.client && w.client === surface.client && windowShowing(w)) same = w
        }
        return same
    }
    readonly property var idleInhibitors: {
        var names = []
        var surfs = idleInhibit.surfaces
        for (var i = 0; i < surfs.length; ++i) {
            var w = inhibitingWindow(surfs[i])
            if (!windowShowing(w)) continue
            var n = w.appName || w.title
            if (names.indexOf(n) < 0) names.push(n)
        }
        ScreenSaver.apps.forEach(n => { if (names.indexOf(n) < 0) names.push(n) })
        if (Recorder.state !== "") names.push("Nagrywanie ekranu")
        return names
    }
    // automatyczna blokada po bezczynności
    Timer {
        interval: 5000
        running: SystemConfig.lockMinutes > 0 && !shell.locked
        repeat: true
        onTriggered: {
            // wstrzymanie liczy się jak aktywność: po jego końcu pełny czas do blokady od nowa
            if (shell.idleInhibitors.length) ShellKeys.resetIdle()
            else if (ShellKeys.idleMs() >= SystemConfig.lockMinutes * ShellKeys.minuteMs()) shell.lock()
        }
    }
    Binding { target: ScreenSaver; property: "locked"; value: shell.locked }
    // Wygaszanie ekranu: po czasie z Ustawień (programy wstrzymujące blokadę wstrzymują też wygaszenie), a na
    // ekranie blokady po minucie bez ruchu – licząc od zablokowania, nie od ostatniej aktywności przed nim.
    readonly property int blankAfterMs: (locked ? 1 : SystemConfig.blankMinutes) * ShellKeys.minuteMs()
    function blankIdleMs() { var i = ShellKeys.idleMs(); return locked ? Math.min(i, Date.now() - lockedAt) : i }
    Timer {
        interval: ScreenPower.blanked ? 250 : 2000
        running: true
        repeat: true
        onTriggered: {
            if (ScreenPower.blanked) {
                // tryb KMS budzi się sam (wejście); w oknie/testach – po każdej aktywności widzianej przez ShellKeys
                if (!ScreenPower.hardware && ShellKeys.idleMs() < 1000) ScreenPower.unblank()
                return
            }
            if (!shell.locked && (SystemConfig.blankMinutes === 0 || shell.idleInhibitors.length)) return
            if (shell.blankIdleMs() >= shell.blankAfterMs) ScreenPower.blank()
        }
    }
    Connections {
        target: SessionEvents
        function onLockRequested() { shell.lock() }
        // logind czeka z uśpieniem, aż ekran blokady będzie na ekranie (SessionEvents)
        function onAboutToSleep() {
            if (SystemConfig.lockOnSleep) shell.lock()
            SessionEvents.sleepReady(shell.locked)
        }
        // wybudzenie to aktywność: bez tego bezczynność sprzed snu uśpiłaby komputer od razu
        function onResumed() {
            ShellKeys.resetIdle()
            shell.sleepFrom = Date.now()
            if (shell.lidActs) { lidTimer.interval = 15000; lidTimer.restart() }
            else ScreenPower.unblank()
            PowerControl.refresh()
        }
    }
    Connections {
        target: Launcher
        function onPowerFailed(message) { shell.toast("Nie udało się wykonać polecenia zasilania", message) }
    }
    Connections {
        target: ScreenSaver
        function onLockRequested() { shell.lock() }
    }
    // --- centrum powiadomień: historia i tryb „nie przeszkadzać” ---
    ListModel { id: historyModel }
    readonly property alias notificationHistory: historyModel      // historia powiadomień (TrayFlyout)
    property int unread: 0
    readonly property bool dnd: SystemConfig.notifications.dnd === true
    function setDnd(on) { SystemConfig.setNotification("dnd", on) }
    // wpis dymka i listy: wszystkie pola (ListModel nie dodaje ról później), akcje jako JSON – nie trzyma list obiektów
    function note(fields) {
        var n = { nid: 0, app: "Kafel", icon: "", picture: "", summary: "", body: "", timeout: 6000, actions: "[]", hasDefault: false,
                  reply: false, replyHint: "", replyLabel: "", when: Date.now(), live: false }
        for (var k in fields) if (n[k] !== undefined) n[k] = k === "actions" ? JSON.stringify(fields[k] || []) : fields[k]
        return n
    }
    function findNote(model, nid) {
        for (var i = 0; i < model.count; ++i) if (model.get(i).nid === nid) return i
        return -1
    }
    function pushHistory(n) {
        var at = n.nid ? findNote(historyModel, n.nid) : -1
        if (at >= 0) historyModel.remove(at)            // nowa treść tego samego powiadomienia (np. postęp) – jeden wpis
        historyModel.insert(0, n)
        while (historyModel.count > 50) dropHistory(historyModel.count - 1)
        if (trayPanel !== "notifications" && at < 0) unread++
    }
    function dropHistory(i) { var n = historyModel.get(i), nid = n.nid, live = n.live; historyModel.remove(i); if (live) Notifications.dismiss(nid, 2) }
    function clearHistory() { while (historyModel.count) dropHistory(historyModel.count - 1); unread = 0 }
    function addToast(n) {
        var at = findNote(toastModel, n.nid)
        if (at >= 0) { toastModel.set(at, n); return }
        toastModel.append(n)
        while (toastModel.count > 5) toastModel.remove(0)      // starsze zostają na liście
    }

    // krótkie powiadomienie wewnętrzne (zrzut ekranu, błędy)
    // urgent: także przy „Nie przeszkadzaj” i dłużej (np. słaba bateria)
    // actions: [{ key, label }] – przyciski, handler(key) po kliknięciu (kliknięcie dymka = pierwszy); zwraca numer dymka
    function toast(summary, body, urgent, actions, handler) {
        pushHistory(note({ summary: summary, body: body || "" }))
        if (dnd && !urgent) return 0
        var nid = 900000 + (++toastSeq)
        if (handler) toastHandlers[nid] = handler
        addToast(note({ nid: nid, summary: summary, body: body || "", timeout: urgent ? 20000 : handler ? 12000 : 5000, actions: actions, hasDefault: !!handler, live: true }))
        return nid
    }
    property var toastHandlers: ({})
    function closeToast(nid) {
        var at = findNote(toastModel, nid)
        if (at >= 0) toastModel.remove(at)
        delete toastHandlers[nid]
    }
    // kliknięty dymek ("default") albo jego przycisk: dymki Kafla mają własną obsługę, pozostałe należą do programów.
    // Dymek programu znika po sygnale closed – powiadomienie „resident” zostaje.
    function invokeToast(nid, key, actions) {
        if (nid <= 900000) { Notifications.invoke(nid, key); return }
        var h = toastHandlers[nid]
        closeToast(nid)
        if (h) h(key === "default" && actions.length ? actions[0].key : key)
    }
    property int toastSeq: 0
    Connections {       // VPN włączany w panelu sieci
        target: Network
        function onFinished(ok, message) { shell.toast(ok ? "Sieć" : "Błąd sieci", message, !ok) }
        function onPasswordNeeded() { shell.openSettings("network") }
    }

    // --- gesty (ekran dotykowy, gładzik) ---
    // Przeciągnięcie od krawędzi: prawa = pasek boczny, lewa = poprzednia aplikacja, dół = Start / pasek poleceń,
    // góra = menu okna (krótko) albo zamknięcie okna (do połowy ekranu).
    // Trzy palce: góra = Start, dół = Pulpit, lewo/prawo = pulpit wirtualny. Cztery palce: lewo/prawo = poprzednia aplikacja.
    Connections {
        target: Gestures
        function onEdgeSwipe(edge) {
            if (shell.locked || !SystemConfig.gesturesTouch) return
            switch (edge) {
            case "right": charms.open(); break
            case "left":
                if (shell.tabletMode) shell.openWindowList()
                else { shell.startOpen = false; shell.switchToPrevious() }
                break
            case "bottom":
                if (shell.startOpen) startScreen.startBar = true
                else shell.startOpen = true
                break
            case "top":
                if (shell.activeWindow && !shell.startOpen && !shell.activeWindow.minimized)
                    shell.showWindowMenu(shell.activeWindow, Math.max(0, shell.width / 2 - 110), 0)
                break
            case "top-long":
                if (shell.activeWindow && !shell.startOpen) shell.activeWindow.close()
                break
            }
        }
        function onSwipe(fingers, dir, source) {
            if (shell.locked) return
            if (source === "touch" && !SystemConfig.gesturesTouch) return
            if (source === "touchpad" && !SystemConfig.gesturesTouchpad) return
            if (fingers === 3) {
                if (dir === "up") shell.startOpen = true
                else if (dir === "down") { if (shell.startOpen) shell.startOpen = false; else shell.showDesktop() }
                else if (dir === "left") shell.switchWorkspace(shell.currentWorkspace + (SystemConfig.gesturesInvert ? -1 : 1))
                else if (dir === "right") shell.switchWorkspace(shell.currentWorkspace - (SystemConfig.gesturesInvert ? -1 : 1))
            } else if (fingers >= 4) {
                if (dir === "left" || dir === "right") { shell.startOpen = false; shell.switchToPrevious() }
                else if (dir === "up") shell.openSearch()
            }
        }
        function onEdgeProgress(edge, inward, threshold, longThreshold) {
            if (shell.locked || !SystemConfig.gesturesTouch) return
            edgeHint.show(edge, inward, threshold, longThreshold)
        }
        function onEdgeEnded(fired) { edgeHint.hide() }
        function onPinch(scale, source) {
            if (shell.locked || !shell.startOpen) return
            if (source === "touchpad" && !SystemConfig.gesturesTouchpad) return
            startScreen.zoomedOut = scale < 1
        }
    }

    // symulacja gestów dotykowych (testy): KAFEL_SELFTEST="touch:edge-right@2000"
    function simTouch(kind) {
        var w = width, h = height, g = Gestures
        function seq(ids, from, to, steps) {
            for (var i = 0; i < ids.length; ++i) g.feedTouch(ids[i], from[i][0], from[i][1], 0)
            for (var s = 1; s <= steps; ++s)
                for (var j = 0; j < ids.length; ++j)
                    g.feedTouch(ids[j], from[j][0] + (to[j][0] - from[j][0]) * s / steps, from[j][1] + (to[j][1] - from[j][1]) * s / steps, 1)
            for (var k = 0; k < ids.length; ++k) g.feedTouch(ids[k], to[k][0], to[k][1], 2)
        }
        var c = [[w / 2 - 60, h / 2], [w / 2, h / 2], [w / 2 + 60, h / 2]]
        function moved(dx, dy) { return c.map(p => [p[0] + dx, p[1] + dy]) }
        switch (kind) {
        case "edge-right": seq([1], [[w - 3, h / 2]], [[w - 160, h / 2]], 8); break
        case "edge-left": seq([1], [[3, h / 2]], [[160, h / 2]], 8); break
        case "edge-bottom": seq([1], [[w / 2, h - 3]], [[w / 2, h - 160]], 8); break
        case "edge-top": seq([1], [[w / 2, 3]], [[w / 2, 140]], 8); break
        case "edge-top-long": seq([1], [[w / 2, 3]], [[w / 2, h * 0.6]], 12); break
        case "hold-left": g.feedTouch(1, 3, h / 2, 0); for (var a = 1; a <= 4; ++a) g.feedTouch(1, 3 + a * 18, h / 2, 1); break       // bez puszczenia (podgląd)
        case "hold-top": g.feedTouch(1, w / 2, 3, 0); for (var b = 1; b <= 10; ++b) g.feedTouch(1, w / 2, 3 + b * 28, 1); break
        case "hold-top-far": g.feedTouch(1, w / 2, 3, 0); for (var c2 = 1; c2 <= 14; ++c2) g.feedTouch(1, w / 2, 3 + c2 * 30, 1); break
        case "release": g.feedTouch(1, w / 2, h / 2, 2); break
        case "press-top": g.feedTouch(1, w / 2, 3, 0); break                                      // palec na górnej krawędzi…
        case "drag-down": for (var e = 1; e <= 10; ++e) g.feedTouch(1, w / 2, 3 + e * 25, 1); break     // …i w dół
        case "swipe3-up": seq([1, 2, 3], c, moved(0, -260), 8); break
        case "swipe3-down": seq([1, 2, 3], c, moved(0, 260), 8); break
        case "swipe3-left": seq([1, 2, 3], c, moved(-260, 0), 8); break
        case "swipe3-right": seq([1, 2, 3], c, moved(260, 0), 8); break
        }
    }

    // --- udostępnianie ekranu: zgoda, odmowy, wskaźnik ---
    property string consentExe: ""
    Connections {
        target: shell.screencast
        function onConsentRequested(exe) { shell.consentExe = exe || "portal"; consentDialog.open = true }
        function onCaptureDenied(exe) {
            shell.toast("Zablokowano przechwytywanie ekranu",
                        "Program „" + exe + "” próbował nagrać ekran. Zezwól w Ustawieniach → Udostępnianie ekranu.")
        }
    }
    readonly property bool screenSharing: (screencast ? screencast.capturing : false) || ScreenCastPortal.capturing
    readonly property string screenSharingBy: ScreenCastPortal.capturingBy

    // udostępnianie ekranu z kursorem w obrazie (cursor_mode=embedded): monitor, pozycja i kształt dla portalu
    property var castPointer: null               // { host, tracker } – gdzie mysz ruszyła się ostatnio
    function reportPointer(h, tracker) {
        if (!castPointer || castPointer.host !== h) castPointer = { host: h, tracker: tracker }
        pushPointer()
    }
    // okna powłoki zmieniły monitory, a mysz stoi: do jej następnego ruchu bez kursora w obrazie (byłby nie na tym ekranie)
    function recheckPointer() {
        if (!castPointer || castPointer.host === pointerHost()) return
        castPointer = null
        ScreenCastPortal.setPointer(null, -1, -1, effectiveCursor, false)
    }
    function pushPointer() {
        if (!ScreenCastPortal.capturing || !castPointer || hosts.indexOf(castPointer.host) < 0) return
        ScreenCastPortal.setPointer(castPointer.host, castPointer.tracker.mouseX, castPointer.tracker.mouseY, effectiveCursor, clientCursorShown)
    }

    // portal Kafla: wybór, co udostępnić (cały monitor albo jedno okno)
    readonly property bool sharePicking: shareDialog.open
    readonly property var shareTarget: shareDialog.selected
    Connections {
        target: Displays
        function onCountChanged() {              // koniec każdej zmiany układu, także zamiany głównego
            ScreenCastPortal.refreshScreens(shell.hosts)
            Qt.callLater(shell.recheckPointer)
            if (shareDialog.open && shareDialog.selected && shareDialog.selected.windowLayer && shell.hosts.indexOf(shareDialog.selected) < 0)
                shareDialog.selected = undefined
        }
    }
    Binding { target: ScreenCastPortal; property: "blocked"; value: shell.locked }
    Binding { target: GlobalShortcuts; property: "blocked"; value: shell.locked || shell.passwordShown }
    Binding { target: Recorder; property: "blocked"; value: shell.locked }
    Connections {
        target: ScreenCastPortal
        function onChooseRequested(app, screen, windows) {
            const auto = ScreenCastPortal.takeAutoChoice()     // tylko testy
            const autoHost = auto === "screen" ? shell : auto === "screen:extra" ? shell.hosts.find(h => !h.isPrimary) : auto.startsWith("screen:") ? shell.hostNamed(auto.slice(7)) : null
            if (autoHost && screen) { ScreenCastPortal.choose(autoHost); return }
            if (auto && windows) {
                const w = shell.windows.find(c => c.appId === auto)
                if (w) { ScreenCastPortal.choose(w); return }
            }
            shareDialog.app = app; shareDialog.allowScreen = screen; shareDialog.allowWindows = windows
            shareDialog.selected = screen ? shell : undefined
            shareDialog.open = true
        }
        function onChooseCancelled() { shareDialog.open = false }
        function onCapturingChanged() { shell.pushPointer() }
        function onScreenLost(name) { shell.toast("Udostępnianie zakończone", "Monitor " + name + " został odłączony.") }
    }

    // --- „program nie odpowiada” (xdg-shell ping/pong) ---
    property double pingLast: Date.now()
    function pingWindows() {
        if (!xdgShell) return
        var now = Date.now()
        var resumed = now - pingLast > 12000          // po uśpieniu komputera nie oznaczamy programów jako zawieszonych
        pingLast = now
        for (var i = 0; i < windows.length; ++i) {
            var w = windows[i]
            if (!w.client) continue
            if (resumed) { w.pingSerial = 0; continue }
            if (w.pingSerial !== 0) {
                if (now - w.pingSent > 6000 && !w.unresponsive) { w.unresponsive = true; w.hungDismissed = false }
                continue
            }
            w.pingSerial = xdgShell.ping(w.client)
            w.pingSent = now
        }
    }
    Connections {
        target: shell.xdgShell
        function onPong(serial) {
            for (var i = 0; i < shell.windows.length; ++i)
                if (shell.windows[i].pingSerial === serial) {
                    shell.windows[i].pingSerial = 0
                    shell.windows[i].unresponsive = false
                    shell.windows[i].hungDismissed = false
                }
        }
    }
    Timer { interval: 3000; running: shell.xdgShell !== null && shell.windows.length > 0; repeat: true; onTriggered: shell.pingWindows() }
    function firstHung() {
        for (var i = 0; i < windows.length; ++i)
            if (windows[i].unresponsive && !windows[i].hungDismissed) return windows[i]
        return null
    }
    readonly property var hungWindow: firstHung()

    // --- animacja przełączania pulpitu (okna wsuwają się z kierunku zmiany) ---
    property int lastWorkspace: 0
    onCurrentWorkspaceChanged: {
        var dir = currentWorkspace > lastWorkspace ? 1 : -1
        lastWorkspace = currentWorkspace
        wsSlide.dir = dir
        wsSlide.restart()
    }
    SequentialAnimation {
        id: wsSlide
        property int dir: 1
        ScriptAction { script: { wsShift.x = wsSlide.dir * 160; primaryLayer.opacity = 0.2 } }
        ParallelAnimation {
            NumberAnimation { target: wsShift; property: "x"; to: 0; duration: 220; easing.type: Easing.OutCubic }
            NumberAnimation { target: primaryLayer; property: "opacity"; to: 1; duration: 220 }
        }
    }

    // --- zrzut ekranu ---
    // Print (ekran z kursorem), Alt+Print (aktywne okno), Shift+Print (obszar) – plik w Obrazy/Zrzuty ekranu i schowek
    function screenshot(windowOnly) { Screenshots.captureToFile(windowOnly) }
    Connections {
        target: Screenshots
        function onSaved(path, ok) {
            if (ok) toast("Zapisano zrzut ekranu", path + " – także w schowku")
            else toast("Nie udało się zrobić zrzutu ekranu", path)
        }
        function onPickRequested(id, mode, source) { screenPicker.start(id, mode, source) }
    }
    // na czas zrzutu (src/screenshots.*): bez okien programu, który o niego prosi, i bez kursora programu
    property bool capturing: false
    function beginCapture(pid) {
        capturing = true
        if (pid > 0) windows.forEach(w => { if (w.pid === pid) w.captureHidden = true })
    }
    function endCapture() {
        capturing = false
        windows.forEach(w => w.captureHidden = false)
    }
    property int uidCounter: 0
    function windowByUid(uid) { return windows.find(w => w.uid === uid) || null }
    // okno pod punktem ekranu głównego (wybór okna do zrzutu)
    function windowAt(x, y) {
        var best = null
        for (var i = 0; i < windows.length; ++i) {
            var w = windows[i]
            if (!w.visible || w.host !== shell) continue
            var p = w.mapFromItem(null, x, y)
            if (p.x >= 0 && p.y >= 0 && p.x < w.width && p.y < w.height && (!best || w.z > best.z)) best = w
        }
        return best
    }

    // --- menu pulpitu (prawy przycisk na tapecie) ---
    property bool desktopMenuOpen: false
    property point desktopMenuPos: Qt.point(0, 0)
    function showDesktopMenu(x, y) { hideTaskMenu(); hideTrayPanel(); desktopMenuPos = Qt.point(x, y); desktopMenuOpen = true }
    function hideDesktopMenu() { desktopMenuOpen = false }

    // --- menu okna (prawy przycisk na pasku tytułu) ---
    property var windowMenuChrome: null
    property point windowMenuPos: Qt.point(0, 0)
    function showWindowMenu(chrome, x, y) {
        hideTaskMenu(); hideTrayPanel(); hideDesktopMenu()
        // menu w oknie ekranu, na którym stoi okno (x, y – współrzędne tamtego okna)
        windowMenu.parent = chrome.host ? chrome.host.contentRoot : root
        windowMenuChrome = chrome
        windowMenuPos = Qt.point(x, y)
    }
    function hideWindowMenu() { windowMenuChrome = null }

    // --- kalendarz (klik w zegar) ---
    property int calYear: new Date().getFullYear()
    property int calMonth: new Date().getMonth()
    function calShift(d) {
        var m = calMonth + d
        calYear += Math.floor(m / 12)
        calMonth = ((m % 12) + 12) % 12
    }
    function calCells(today) {
        var first = new Date(calYear, calMonth, 1)
        var offset = (first.getDay() + 7 - SystemConfig.clock.weekStart % 7) % 7      // pierwszy dzień tygodnia = 0
        var days = new Date(calYear, calMonth + 1, 0).getDate()
        var cells = []
        for (var i = 0; i < 42; ++i) {
            var d = i - offset + 1
            cells.push({ day: d >= 1 && d <= days ? d : 0,
                         today: d === today.getDate() && calMonth === today.getMonth() && calYear === today.getFullYear() })
        }
        return cells
    }

    // --- układ klawiatury (wskaźnik w zasobniku) ---
    property int layoutIndex: 0
    readonly property string layoutCode: SystemConfig.layoutCodes.length > 0
                                         ? SystemConfig.layoutCodes[layoutIndex % SystemConfig.layoutCodes.length].toUpperCase() : ""
    Binding { target: ShellKeys; property: "layoutToggle"; value: SystemConfig.layoutToggle }
    Binding { target: ShellKeys; property: "mediaKeys"; value: Media.available }
    // Esc zamyka nakładki powłoki (klawiatura zostaje przy programie, więc same jej nie dostają)
    Binding { target: ShellKeys; property: "escapeCloses"
              value: !shell.locked && (charms.opened || charms.pane !== "" || shell.trayPanel !== "" || shell.taskMenuEntry !== null
                                       || shell.desktopMenuOpen || shell.windowMenuChrome !== null || shell.windowListOpen
                                       || screenPicker.active || recordPanel.count > 0) }
    function closeOverlays() {
        charms.close(); charms.pane = ""
        hideTrayPanel(); hideTaskMenu(); hideDesktopMenu(); hideWindowMenu()
    }
    Connections {
        target: ShellKeys
        function onLayoutToggled() { shell.layoutIndex = (shell.layoutIndex + 1) % Math.max(1, SystemConfig.layoutCodes.length) }
    }
    Connections {
        target: SystemConfig
        function onKeyboardChanged() { shell.layoutIndex = 0 }
    }
    function openSettings(page) {
        startOpen = false
        Launcher.run("kafel-settings" + (page ? " --page " + page : ""))
    }

    // --- wskaźnik głośności / jasności (OSD) ---
    property string osdKind: ""
    // tryb zasilania zmieniony z zewnątrz (Fn+Q w laptopie, inny program): krótki wskaźnik na ekranie
    Connections {
        target: PowerProfiles
        function onSwitched(profile) { if (shell.trayPanel !== "battery") shell.showOsd("profile") }
        function onFailed(message) { shell.toast("Tryb zasilania", message) }
    }
    function showOsd(kind) {
        if (kind === "brightness" && !SysStatus.hasBrightness) return
        if ((kind === "volume" && !Audio.sink) || (kind === "mic" && !Audio.source)) return
        if (kind === "media" && !Media.available) return
        osdKind = kind
        osdHide.restart()
    }
    // --- powiadomienia ---
    Connections {
        target: Notifications
        function onNotified(n) {
            var entry = shell.note(n)
            entry.live = true
            shell.pushHistory(entry)
            if (n.banner) shell.addToast(entry)
        }
        function onClosed(id) {
            var at = shell.findNote(toastModel, id), old = shell.findNote(historyModel, id)
            if (at >= 0) toastModel.remove(at)
            if (old >= 0) historyModel.setProperty(old, "live", false)
        }
    }
    ListModel { id: toastModel }

    // --- skróty globalne ---
    function runCustom(id) {
        const c = Shortcuts.custom.find(x => x.id === id)
        if (!c) return
        if (c.kind === "app" ? !Apps.contains(c.target) : false) { toast("Skrót „" + c.name + "”", "Tego programu nie ma już w systemie."); return }
        if (c.kind === "app") launch(c.target)
        else if (!Launcher.run(c.target)) toast("Skrót „" + c.name + "”", "Nie udało się uruchomić polecenia: " + c.target)
    }
    Connections {
        target: ShellKeys
        function onSuperTapped() { if (Shortcuts.superStart && !shell.locked && !shell.passwordShown) shell.toggleStart() }
        function onTriggered(action) {
            if (shell.locked || (shell.passwordShown && action !== "lock")) return
            if (action.startsWith("custom:")) { shell.runCustom(action.slice(7)); return }
            switch (action) {
            case "start": shell.toggleStart(); break
            case "search": shell.openSearch(); break
            case "run": runDialog.open(); break
            case "charms": charms.open(); break
            case "settings": charms.openPane("settings"); break
            case "clipboard": clipboardPanel.opened ? clipboardPanel.close() : clipboardPanel.open(); break
            case "notifications": shell.trayPanel === "notifications" ? shell.hideTrayPanel() : shell.showTrayPanel("notifications", taskbar.traySlots().notifications || shell.width); break
            case "dnd": shell.setDnd(!shell.dnd); shell.showOsd("dnd"); break
            case "taskManager": taskManager.opened ? taskManager.close() : taskManager.open(); break
            case "lock": shell.lock(); break
            case "close": if (shell.activeWindow && !shell.startOpen) shell.activeWindow.close(); break
            case "previous": shell.switchToPrevious(); break
            case "desktop": shell.showDesktop(); break
            case "snapLeft": case "snapRight": case "snapUp": case "snapDown": shell.snapActive(action.slice(4)); break
            case "screenLeft": shell.moveActiveToScreen(-1); break
            case "screenRight": shell.moveActiveToScreen(1); break
            case "workspacePrevious": shell.switchWorkspace(shell.currentWorkspace - 1); break
            case "workspaceNext": shell.switchWorkspace(shell.currentWorkspace + 1); break
            case "movePrevious": shell.moveToWorkspace(shell.activeWindow, shell.currentWorkspace - 1, true); break
            case "moveNext": shell.moveToWorkspace(shell.activeWindow, shell.currentWorkspace + 1, true); break
            case "workspace1": case "workspace2": case "workspace3": case "workspace4": shell.switchWorkspace(parseInt(action.slice(-1)) - 1); break
            case "shotScreen": shell.screenshot(false); break
            case "shotWindow": shell.screenshot(true); break
            case "shotRegion": Screenshots.captureRegionToFile(); break
            case "record": recordPanel.toggle(); break
            }
        }
        function onShortcut(name) {
            if ((shell.locked || shell.passwordShown) && ["VolumeUp", "VolumeDown", "VolumeMute", "MicMute", "BrightnessUp", "BrightnessDown",
                                 "MediaPlayPause", "MediaNext", "MediaPrevious", "MediaStop"].indexOf(name) < 0)
                return
            switch (name) {
            case "AltTab": shell.switcherStep(1); break
            case "AltShiftTab": shell.switcherStep(-1); break
            case "AltRelease": shell.switcherFinish(true); break
            case "AltEscape": shell.switcherFinish(false); break
            case "Escape":
                if (screenPicker.active) { screenPicker.cancel(); break }
                if (recordPanel.count > 0) { recordPanel.cancel(); break }
                shell.windowListOpen = false; shell.closeOverlays(); break
            case "MediaPlayPause": Media.playPause(); shell.showOsd("media"); break
            case "MediaNext": Media.next(); shell.showOsd("media"); break
            case "MediaPrevious": Media.previous(); shell.showOsd("media"); break
            case "MediaStop": Media.stop(); shell.showOsd("media"); break
            case "VolumeUp": Audio.setVolume(Audio.sink, Audio.volume + 0.05); shell.showOsd("volume"); break
            case "VolumeDown": Audio.setVolume(Audio.sink, Audio.volume - 0.05); shell.showOsd("volume"); break
            case "VolumeMute": Audio.toggleMuted(Audio.sink); shell.showOsd("volume"); break
            case "MicMute": Audio.toggleMuted(Audio.source); shell.showOsd("mic"); break
            case "BrightnessUp": SysStatus.setBrightness(SysStatus.brightness + 0.1); shell.showOsd("brightness"); break
            case "BrightnessDown": SysStatus.setBrightness(SysStatus.brightness - 0.1); shell.showOsd("brightness"); break
            }
        }
    }

    // Do testów: KAFEL_SELFTEST="run:polecenie@ms;snap:tr@ms;max:@ms" – kroki wykonywane po zadanym czasie
    function selftestStep(step) {
        var i = step.indexOf(":"), kind = step.substring(0, i), arg = step.substring(i + 1)
        if (kind === "run") Launcher.run(arg)
        else if (kind === "snap" && activeWindow) activeWindow.snapTo(arg)
        else if (kind === "restore" && activeWindow) activeWindow.restore()
        else if (kind === "touch") simTouch(arg)
        else if (kind === "consent") { consentDialog.open = false; screencast.consent(arg === "allow") }
        else if (kind === "power") powerAction(arg)
        else if (kind === "auth") Authenticator.authenticate(arg)      // test PAM: jedna próba hasła
        else if (kind === "do") {      // lock | unlock | screenshot | run | calendar
            if (arg === "lock") lock()
            else if (arg === "unlock") unlock()
            else if (arg === "screenshot") screenshot(false)
            else if (arg === "run") runDialog.open()
        }
    }
    function startSelftest() {
        var s = Launcher.environment("KAFEL_SELFTEST")
        if (!s) return
        s.split(";").forEach(function (item) {
            var at = item.lastIndexOf("@")
            var t = Qt.createQmlObject('import QtQuick; Timer { property string step }', shell)
            t.step = item.substring(0, at); t.interval = parseInt(item.substring(at + 1))
            t.triggered.connect(function () { shell.selftestStep(t.step) })
            t.start()
        })
    }

    Component.onCompleted: {
        Screenshots.shell = shell                  // rdzeń zrzutów (src/screenshots.*)
        // testy na Xvfb z kilkoma monitorami: okno powłoki na ekranie głównym, nie na całym ekranie X
        if (Displays.count > 1 && Launcher.nested) Displays.place(shell, "")
        startSelftest()
        loadState()
        startOpen = !settings.bootToDesktop
    }

    // --- warstwy ---
    Item {
        id: root
        anchors.fill: parent
        readonly property var shellWindow: shell      // w ShareFrame „shell” to jego własna właściwość

        WaylandMouseTracker {
            id: mouseTracker
            anchors.fill: parent
            windowSystemCursorEnabled: true
            onMouseXChanged: { shell.reportPointer(shell, mouseTracker); shell.checkCursorOwner(mouseTracker) }
            onMouseYChanged: { shell.reportPointer(shell, mouseTracker); shell.checkCursorOwner(mouseTracker) }

            // Kursor ustawiony przez klienta (strzałki zmiany rozmiaru, kursor tekstowy, rączka...). Gdy wskaźnik jest
            // nad oknem klienta, rysujemy jego kursor i chowamy kursor okna powłoki; poza oknami działa kursor powłoki.
            ClientCursor {
                pixelRatio: shell.pixelRatio
                id: clientCursor
                z: 500000
                seat: shell.compositor.defaultSeat
                cursorShape: shell.cursorShape
                inputEventsEnabled: false
                x: mouseTracker.mouseX
                y: mouseTracker.mouseY
                // jak powierzchnie okien (WindowChrome.surfaceScale): kursor programu w rozmiarze powłoki
                transformOrigin: Item.TopLeft
                scale: shell.output && shell.output.scaleFactor > 0 ? shell.pixelRatio / shell.output.scaleFactor : 1
                // kursor należy do programu (jego powierzchnia albo żadna – ukryty); nie z „visible”: Qt chowa element
                // przy pustej powierzchni kursora, a wtedy pokazałaby się strzałka zamiast ukrytego kursora
                readonly property bool wanted: !!mouseTracker.mouseInside && shell.clientUnderCursor
                                               && shell.clientShape < 0 && shell.clientHasCursor && !shell.capturing
                visible: wanted
                onWantedChanged: shell.clientCursorShown = wanted
            }

            Wallpaper {
                anchors.fill: parent
                visible: !shell.desktopCovered
                image: shell.settings.wallpaper || ""
            }

            MouseArea {
                anchors.fill: parent
                visible: !shell.desktopCovered
                acceptedButtons: Qt.RightButton
                onClicked: (m) => shell.showDesktopMenu(m.x, m.y)
            }

            Item {
                id: primaryLayer
                transform: [ Translate { id: wsShift }, Translate { y: -shell.oskPan } ]
                visible: !shell.desktopCovered
                x: shell.workArea.x
                y: shell.workArea.y
                width: shell.workArea.width
                height: shell.workArea.height

                // podgląd przyciągnięcia
                Rectangle {
                    id: snapPreview
                    property rect rect
                    z: 99999
                    x: rect.x + 8; y: rect.y + 8
                    width: Math.max(0, rect.width - 16); height: Math.max(0, rect.height - 16)
                    color: Qt.rgba(1, 1, 1, 0.18)
                    border.color: Qt.rgba(1, 1, 1, 0.6)
                    border.width: 2
                    opacity: shell.snapPreviewZone ? 1 : 0
                    visible: opacity > 0
                    Behavior on opacity { NumberAnimation { duration: 120 } }
                    Behavior on x { enabled: snapPreview.visible; NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                    Behavior on y { enabled: snapPreview.visible; NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                    Behavior on width { enabled: snapPreview.visible; NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                    Behavior on height { enabled: snapPreview.visible; NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                }
            }

            // menu okna
            MenuList {
                id: windowMenu
                z: 100002
                visible: shell.windowMenuChrome !== null
                readonly property var c: shell.windowMenuChrome
                readonly property var entries: !c ? [] : [
                    { id: "restore", icon: "chevron-down", label: "Przywróć", on: c.maximized || c.snap !== "" },
                    { id: "max", icon: "chevron-up", label: "Maksymalizuj", on: !c.maximized },
                    { id: "min", icon: "minus", label: "Minimalizuj", on: true },
                    { id: "sep1", separator: true },
                    { id: "left", icon: "arrow-left", label: "Przyciągnij do lewej", on: true },
                    { id: "right", icon: "arrow-right", label: "Przyciągnij do prawej", on: true },
                    { id: "sep2", separator: true },
                    { id: "ws0", icon: "monitors", label: "Przenieś na pulpit 1", on: c.workspace !== 0 },
                    { id: "ws1", icon: "monitors", label: "Przenieś na pulpit 2", on: c.workspace !== 1 },
                    { id: "ws2", icon: "monitors", label: "Przenieś na pulpit 3", on: c.workspace !== 2 },
                    { id: "ws3", icon: "monitors", label: "Przenieś na pulpit 4", on: c.workspace !== 3 }
                ].concat(shell.hosts.length < 2 ? [] : [{ id: "sepS", separator: true }].concat(shell.hosts.filter(h => h !== c.host).map(h => ({
                    id: "scr:" + h.screenName, icon: "display", label: "Przenieś na ekran " + (h.isPrimary ? "główny" : h.screenName), on: true
                })))).concat([
                    { id: "sep3", separator: true },
                    { id: "close", label: "Zamknij", on: true, icon: "close", danger: true }
                ])
                function run(id) {
                    var w = c
                    shell.hideWindowMenu()
                    if (!w) return
                    switch (id) {
                    case "restore": w.restore(); break
                    case "max": w.snapTo("max"); break
                    case "min": shell.minimize(w); break
                    case "left": w.snapTo("left"); break
                    case "right": w.snapTo("right"); break
                    case "close": w.close(); break
                    default:
                        if (id.indexOf("ws") === 0) shell.moveToWorkspace(w, parseInt(id.slice(2)), false)
                        else if (id.indexOf("scr:") === 0) shell.moveToHost(w, shell.hostNamed(id.slice(4)))
                    }
                }
                width: 240
                x: Math.min(shell.windowMenuPos.x, parent.width - width)
                y: Math.min(shell.windowMenuPos.y, parent.height - (parent === root ? KTheme.taskbarHeight : 0) - height)
                items: windowMenu.entries.map(i => Object.assign({}, i, { enabled: i.on !== false }))
                onTriggered: (item) => run(item.id)
            }

            // menu pulpitu
            MenuList {
                id: desktopMenu
                z: 100002
                visible: shell.desktopMenuOpen
                readonly property var entries: [
                    { id: "start", icon: "themes", label: "Ekran Start" },
                    { id: "run", icon: "autostart", label: "Uruchom…" },
                    { id: "sep1", separator: true },
                    { id: "personalize", icon: "appearance", label: "Personalizuj" },
                    { id: "settings", icon: "about", label: "Ustawienia" },
                    { id: "shot", icon: "display", label: "Zrzut ekranu" },
                    { id: "record", icon: "screenshare", label: Recorder.state === "" ? "Nagraj ekran…" : "Zakończ nagrywanie" },
                    { id: "sep2", separator: true },
                    { id: "lock", icon: "lock", label: "Zablokuj ekran" }
                ]
                function run(id) {
                    shell.hideDesktopMenu()
                    switch (id) {
                    case "start": shell.startOpen = true; break
                    case "run": runDialog.open(); break
                    case "personalize": shell.openSettings("appearance"); break
                    case "settings": shell.openSettings(""); break
                    case "shot": Qt.callLater(() => shell.screenshot(false)); break
                    case "record": recordPanel.toggle(); break
                    case "lock": shell.lock(); break
                    }
                }
                width: 240
                x: Math.min(shell.desktopMenuPos.x, shell.width - width)
                y: Math.min(shell.desktopMenuPos.y, shell.height - KTheme.taskbarHeight - height)
                items: desktopMenu.entries
                onTriggered: (item) => run(item.id)
            }

            // zgoda na udostępnianie ekranu
            Dialog {
                id: consentDialog
                property bool open: false
                z: 276000
                visible: open && !shell.locked
                x: (parent.width - width) / 2
                y: parent.height * 0.28
                title: "Udostępnianie ekranu"
                text: "Program zażądał nagrywania lub udostępniania całego ekranu (np. OBS, przeglądarka, komunikator). Cokolwiek jest widoczne na ekranie – także powiadomienia i hasła – zobaczy odbiorca. Zezwolić?"
                buttons: [{ id: "allow", label: "Zezwól", kind: "accent" }, { id: "deny", label: "Odmów" }]
                onClicked: (id) => { consentDialog.open = false; shell.screencast.consent(id === "allow") }
                onRejected: { consentDialog.open = false; shell.screencast.consent(false) }
            }

            ShareFrame { host: shell; shell: root.shellWindow; z: 276000 }

            // portal Kafla: co udostępnić – cały monitor albo jedno okno
            Dialog {
                id: shareDialog
                property bool open: false
                property string app: ""
                property bool allowScreen: true
                property bool allowWindows: true
                property var selected: undefined          // okno powłoki = cały monitor, WindowChrome = okno, undefined = nic
                readonly property bool wholeScreen: shell.hosts.indexOf(selected) >= 0
                readonly property var candidates: shell.windows.filter(w => w.client && !w.minimized)
                z: 276001
                visible: open && !shell.locked
                width: Math.min(620, parent.width - 40)
                x: (parent.width - width) / 2
                y: Math.max(20, (parent.height - height) / 2 - 40)
                function finish(ok) {
                    open = false
                    if (ok) ScreenCastPortal.choose(selected)
                    else ScreenCastPortal.cancel()
                }
                title: "Udostępnianie ekranu"
                text: (app ? "„" + Apps.nameForAppId(app) + "”" : "Program") + " chce nagrywać lub transmitować obraz. Wybierz, co zobaczy odbiorca."
                buttons: [{ id: "share", label: "Udostępnij", kind: "accent", enabled: selected !== undefined }, { id: "cancel", label: "Anuluj" }]
                onClicked: (id) => finish(id === "share")
                onRejected: finish(false)

                component Choice: Rectangle {
                    id: choice
                    property var target                // okno powłoki (monitor) albo WindowChrome
                    property string label
                    property string iconName
                    property string vector             // ikona Kafel.Ui zamiast ikony programu
                    readonly property bool chosen: shareDialog.selected === target
                    width: parent ? parent.width : 300; height: 44
                    color: chosen ? Style.accent : cm.pressed ? Style.controlPressed : cm.containsMouse ? Style.controlHover : Style.control
                    Image { visible: choice.vector === ""; x: Style.s3; anchors.verticalCenter: parent.verticalCenter; width: 24; height: 24
                            sourceSize: Qt.size(24, 24); source: choice.vector === "" ? KTheme.icon(choice.iconName) : "" }
                    Icon { visible: choice.vector !== ""; x: Style.s3; anchors.verticalCenter: parent.verticalCenter; name: choice.vector; size: 24
                           color: choice.chosen ? Style.accentText : Style.text }
                    Label { x: Style.s3 + 24 + Style.s3; width: parent.width - x - Style.s3; anchors.verticalCenter: parent.verticalCenter
                            text: choice.label; wrapMode: Text.NoWrap; elide: Text.ElideRight; color: choice.chosen ? Style.accentText : Style.text }
                    MouseArea { id: cm; anchors.fill: parent; hoverEnabled: true
                                onClicked: shareDialog.selected = choice.target
                                onDoubleClicked: { shareDialog.selected = choice.target; shareDialog.finish(true) } }
                }
                Column {
                    visible: shareDialog.allowScreen
                    width: parent.width; spacing: Style.s1
                    Repeater {
                        model: shareDialog.open ? shell.hosts : []
                        delegate: Choice {
                            required property var modelData
                            target: modelData; vector: "display"
                            label: shell.hosts.length < 2 ? "Cały ekran"
                                   : (modelData.isPrimary ? "Ekran główny" : "Ekran") + " " + modelData.screenName + "  ·  "
                                     + Math.round(modelData.width * modelData.pixelRatio) + " × " + Math.round(modelData.height * modelData.pixelRatio)
                        }
                    }
                }
                Label { visible: shareDialog.allowWindows && shareDialog.candidates.length > 0; text: "Jedno okno"; secondary: true; topPadding: Style.s1 }
                Column {
                    visible: shareDialog.allowWindows
                    width: parent.width; spacing: Style.s1
                    Repeater {
                        model: shareDialog.open ? shareDialog.candidates : []
                        delegate: Choice { required property var modelData
                                           target: modelData; label: modelData.title
                                           iconName: modelData.icon || "application-x-executable" }
                    }
                }
                InfoBar {
                    visible: shareDialog.selected !== undefined
                    kind: shareDialog.wholeScreen ? "warning" : "info"
                    text: shareDialog.wholeScreen
                          ? (shell.hosts.length < 2 ? "Odbiorca zobaczy wszystko, co jest na ekranie – także powiadomienia i inne okna."
                                                     : "Odbiorca zobaczy wszystko, co jest na ekranie " + shareDialog.selected.screenName + ", ale nie na pozostałych.")
                          : "Odbiorca zobaczy tylko wybrane okno, nawet gdy zasłonią je inne."
                }
            }

            // okno „program nie odpowiada”
            Dialog {
                id: hungDialog
                z: 275000
                visible: shell.hungWindow !== null && !shell.locked
                readonly property var w: shell.hungWindow
                width: 440
                x: (parent.width - width) / 2
                y: parent.height * 0.3
                danger: true
                title: "Program nie odpowiada"
                text: w ? "„" + w.title + "” przestał reagować. Możesz poczekać albo zakończyć program (niezapisane dane zostaną utracone)." : ""
                buttons: [{ id: "kill", label: "Zakończ program", kind: "danger" }, { id: "wait", label: "Czekaj" }]
                onClicked: (id) => { var w = hungDialog.w; if (!w) return
                                     if (id === "kill") Launcher.killPid(w.pid); else w.hungDismissed = true }
            }

            AuthDialog {
                id: authDialog
                shell: shell
                z: 890500
            }

            DiskPrompt {
                id: diskPrompt
                shell: shell
                z: 890400
            }

            PairingDialog {
                id: pairingDialog
                shell: shell
                z: 890300
            }

            LocationDialog {
                id: locationDialog
                shell: shell
                z: 890200
            }

            ShortcutAsk {
                id: shortcutAsk
                shell: shell
                z: 890100
            }

            // słaba bateria: dymek, a przy prawie pustej odliczanie do uśpienia
            BatteryWatch {
                id: batteryWatch
                shell: shell
                z: 276500
            }

            // koniec sesji: programy, które jeszcze się nie zamknęły
            SessionEnd {
                id: sessionEnd
                shell: shell
                z: 274000
            }

            TaskManager {
                id: taskManager
                onOpenedChanged: if (opened) shell.takeKeyboard()
                shell: shell
                z: 272000
            }

            RecordPanel {
                id: recordPanel
                shell: shell
                z: 277400
            }

            PowerMenu {
                id: powerMenu
                onOpenedChanged: if (opened) shell.takeKeyboard()
                shell: shell
                z: 277500
            }

            RunDialog {
                id: runDialog
                onOpenedChanged: if (opened) shell.takeKeyboard()
                shell: shell
                z: 270000
            }

            // historia schowka (Super+V); klik obok zamyka
            MouseArea {
                anchors.fill: parent
                z: 270999
                visible: clipboardPanel.opened
                onClicked: clipboardPanel.close()
            }
            ClipboardPanel {
                id: clipboardPanel
                onOpenedChanged: if (opened) shell.takeKeyboard()
                shell: shell
                z: 271000
                onPaste: (id, target) => shell.pasteClipboard(id, target)
            }

            // tło zamykające menu paska zadań
            MouseArea {
                anchors.fill: parent
                z: 100001
                visible: shell.taskMenuEntry !== null || shell.trayPanel !== "" || shell.desktopMenuOpen || shell.windowMenuChrome !== null
                acceptedButtons: Qt.AllButtons
                onPressed: { shell.hideTaskMenu(); shell.hideTrayPanel(); shell.hideDesktopMenu(); shell.hideWindowMenu() }
            }
            // panel zasobnika (TrayFlyout) i menu programu z zasobnika (D-Bus menu)
            TrayFlyout {
                id: trayFlyout
                shell: shell
                z: 100002
            }
            MenuList {
                id: trayMenu
                z: 100002
                visible: shell.trayPanel === "menu"
                width: 280
                maxHeight: 420
                x: Math.max(0, Math.min(shell.width - width, shell.trayMenuX - width / 2))
                y: shell.height - KTheme.taskbarHeight - height - 2
                items: shell.trayPanel === "menu" ? shell.trayMenuItems.map(m => ({
                    id: m.id, label: m.label, separator: m.separator, header: m.header, depth: m.depth,
                    checked: m.checked ? true : undefined, enabled: m.enabled })) : []
                onTriggered: (item) => { TrayHost.menuEvent(shell.trayMenuRow, item.id); shell.hideTrayPanel() }
            }
            MenuList {
                id: taskMenu
                z: 100002
                visible: shell.taskMenuEntry !== null
                readonly property var entry: shell.taskMenuEntry
                readonly property var ws: entry ? entry.windows : []
                function buildItems() {
                    if (!entry) return []
                    var it = []
                    for (var i = 0; i < ws.length && i < 8; ++i)
                        it.push({ kind: "window", label: ws[i].title, win: ws[i] })
                    if (ws.length) it.push({ kind: "sep" })
                    if (entry.desktopId) {
                        it.push({ kind: "new", label: ws.length ? "Uruchom nową instancję" : "Uruchom" })
                        it.push({ kind: "pin", label: entry.pinned ? "Odepnij od paska zadań" : "Przypnij do paska zadań" })
                    }
                    var ti = shell.taskItems.map(x => x.key).indexOf(entry.key)
                    if (ti > 0) it.push({ kind: "left", label: "Przesuń w lewo" })
                    if (ti >= 0 && ti < shell.taskItems.length - 1) it.push({ kind: "right", label: "Przesuń w prawo" })
                    if (ws.length === 1) {
                        it.push({ kind: "min", label: ws[0].minimized ? "Przywróć" : "Minimalizuj" })
                        it.push({ kind: "max", label: ws[0].maximized ? "Przywróć rozmiar" : "Maksymalizuj" })
                    }
                    if (ws.length) {
                        if (it[it.length - 1].kind !== "sep") it.push({ kind: "sep" })
                        it.push({ kind: "close", label: ws.length > 1 ? "Zamknij wszystkie okna (" + ws.length + ")" : "Zamknij okno" })
                    }
                    return it
                }
                function run(item) {
                    var e = entry, w = item.win
                    shell.hideTaskMenu()
                    switch (item.kind) {
                    case "window": shell.startOpen = false; shell.activate(w); break
                    case "new": shell.newInstance(e); break
                    case "pin": e.pinned ? shell.unpinFromTaskbar(e.desktopId) : shell.pinToTaskbar(e.desktopId); break
                    case "left": shell.moveTask(e.key, -1); break
                    case "right": shell.moveTask(e.key, 1); break
                    case "min": e.windows[0].minimized ? shell.activate(e.windows[0]) : shell.minimize(e.windows[0]); break
                    case "max": shell.activate(e.windows[0]); e.windows[0].toggleMaximize(); break
                    case "close": shell.closeAll(e); break
                    }
                }
                width: 280
                x: Math.max(0, Math.min(shell.width - width, shell.taskMenuX - width / 2))
                y: shell.height - KTheme.taskbarHeight - height - 2
                items: buildItems().map(i => i.kind === "sep" ? { separator: true } : Object.assign({}, i, {
                    image: i.kind === "window" ? KTheme.icon(entry.icon || "application-x-executable") : undefined,
                    icon: ({ new: "plus", pin: "defaults", left: "arrow-left", right: "arrow-right", min: "minus", max: "display", close: "close" })[i.kind],
                    danger: i.kind === "close" }))
                onTriggered: (item) => run(item)
            }

            Taskbar {
                id: taskbar
                shell: shell
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: KTheme.taskbarHeight
                z: 100000
                visible: !shell.desktopCovered && !shell.fullscreenActive
            }

            // tryb tabletu: lista okien z boku (nad oknami, pod paskiem zadań)
            WindowList {
                shell: shell
                x: 0; y: 0
                width: parent.width
                height: shell.workArea.height
                z: 99000
            }

            StartScreen {
                id: startScreen
                shell: shell
                z: 200000
                // Własna skala ekranu Start (Ustawienia → Wyświetlacz), niezależna od reszty powłoki: ekran Start
                // ma rozmiar logiczny ekranu / k i jest powiększany o k – kafelki, tekst i wyszukiwanie razem.
                // Bezwzględna względem pikseli: 150 % to 150 % niezależnie od skali reszty (zmiana od razu).
                readonly property real k: SystemConfig.startScale > 0
                                          ? SystemConfig.startScale / Math.max(0.5, Displays.pixelRatio) : 1
                width: parent.width / k
                height: parent.height / k
                transform: Scale { xScale: startScreen.k; yScale: startScreen.k }
            }

            // Animacja otwierania: kafelek rozwija się na cały ekran w swoim kolorze, aż pojawi się okno.
            Rectangle {
                id: splash
                z: 250000
                visible: false
                property string icon
                function play(item, c, ic) {
                    var p = item.mapToItem(null, 0, 0)
                    hideAnim.stop()
                    x = p.x; y = p.y; width = item.width; height = item.height
                    color = c; icon = ic; opacity = 1; visible = true
                    growAnim.restart()
                    timeout.restart()
                }
                function finish() { if (visible) { timeout.stop(); hideAnim.restart() } }
                Image {
                    anchors.centerIn: parent
                    width: Math.min(128, parent.width * 0.5); height: width
                    sourceSize: Qt.size(128, 128)
                    source: splash.icon ? KTheme.icon(splash.icon) : ""
                }
                ParallelAnimation {
                    id: growAnim
                    NumberAnimation { target: splash; property: "x"; to: 0; duration: 260; easing.type: Easing.OutCubic }
                    NumberAnimation { target: splash; property: "y"; to: 0; duration: 260; easing.type: Easing.OutCubic }
                    NumberAnimation { target: splash; property: "width"; to: shell.width; duration: 260; easing.type: Easing.OutCubic }
                    NumberAnimation { target: splash; property: "height"; to: shell.height; duration: 260; easing.type: Easing.OutCubic }
                }
                SequentialAnimation {
                    id: hideAnim
                    PauseAnimation { duration: 120 }
                    NumberAnimation { target: splash; property: "opacity"; to: 0; duration: 220 }
                    ScriptAction { script: splash.visible = false }
                }
                // aplikacja nie otworzyła okna (np. działa w tle) – nie zasłaniamy ekranu w nieskończoność
                Timer { id: timeout; interval: 3000; onTriggered: splash.finish() }
                MouseArea { anchors.fill: parent; onClicked: splash.finish() }
            }

            // przełącznik okien Alt+Tab
            Rectangle {
                id: switcher
                visible: false
                z: 350000
                anchors.centerIn: parent
                readonly property int thumbW: 220
                readonly property int thumbH: 140
                width: Math.min(parent.width - 80, switcherRow.implicitWidth + 40)
                height: thumbH + 90
                color: KTheme.overlay
                border.color: KTheme.accent
                border.width: 2

                Flickable {
                    anchors.fill: parent
                    anchors.margins: 20
                    anchors.bottomMargin: 50
                    contentWidth: switcherRow.implicitWidth
                    clip: true
                    contentX: Math.max(0, Math.min(contentWidth - width, shell.switcherIndex * (switcher.thumbW + 12) - width / 2 + switcher.thumbW / 2))
                    Row {
                        id: switcherRow
                        spacing: 12
                        Repeater {
                            model: switcher.visible ? shell.switcherList : []
                            Rectangle {
                                id: thumb
                                required property var modelData
                                required property int index
                                width: switcher.thumbW
                                height: switcher.thumbH
                                color: index === shell.switcherIndex ? KTheme.hover : "transparent"
                                border.color: index === shell.switcherIndex ? KTheme.text : "transparent"
                                border.width: 2
                                // miniatura na żywo (tylko gdy przełącznik jest widoczny)
                                ShaderEffectSource {
                                    anchors.centerIn: parent
                                    readonly property real sc: Math.min((parent.width - 16) / Math.max(1, thumb.modelData.width),
                                                                        (parent.height - 16) / Math.max(1, thumb.modelData.height))
                                    width: thumb.modelData.width * sc
                                    height: thumb.modelData.height * sc
                                    sourceItem: thumb.modelData.minimized ? null : thumb.modelData
                                    visible: !thumb.modelData.minimized
                                    live: true
                                }
                                Image {
                                    anchors.centerIn: parent
                                    visible: thumb.modelData.minimized
                                    width: 64; height: 64
                                    sourceSize: Qt.size(64, 64)
                                    source: KTheme.icon(thumb.modelData.icon || "application-x-executable")
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: { shell.switcherIndex = thumb.index; shell.switcherFinish(true) }
                                }
                            }
                        }
                    }
                }
                Text {
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 16
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: parent.width - 40
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    text: shell.switcherList[shell.switcherIndex] ? shell.switcherList[shell.switcherIndex].title : ""
                    color: KTheme.text; font.family: KTheme.font; font.pixelSize: 15
                }
            }

            // podgląd przeciągnięcia od krawędzi (dotyk): pasek rośnie z krawędzi, na górze czerwienieje przy „zamknij”
            Rectangle {
                id: edgeHint
                z: 380000
                visible: false
                property string edge: ""
                property real size: 0
                property bool closing: false
                property string label: ""
                function show(e, inward, thr, longThr) {
                    edge = e
                    size = Math.min(inward, e === "top" ? shell.height * 0.5 : 140)
                    closing = e === "top" && inward >= longThr
                    label = e === "right" ? "Pasek boczny"
                          : e === "left" ? "Poprzednia aplikacja"
                          : e === "bottom" ? (shell.startOpen ? "Pasek poleceń" : "Start")
                          : closing ? "Puść, aby zamknąć okno" : "Menu okna  (niżej: zamknięcie)"
                    visible = true
                    fadeOut.stop(); opacity = Math.min(1, inward / thr)
                }
                function hide() { fadeOut.restart() }
                opacity: 0
                color: closing ? Qt.rgba(0.8, 0.1, 0.1, 0.75) : Qt.rgba(KTheme.accent.r, KTheme.accent.g, KTheme.accent.b, 0.8)
                x: edge === "right" ? parent.width - size : 0
                y: edge === "bottom" ? parent.height - size : 0
                width: (edge === "left" || edge === "right") ? size : parent.width
                height: (edge === "top" || edge === "bottom") ? size : parent.height
                NumberAnimation { id: fadeOut; target: edgeHint; property: "opacity"; to: 0; duration: 160
                                  onFinished: edgeHint.visible = false }
                Text {
                    anchors.centerIn: parent
                    visible: edgeHint.size > 50
                    text: edgeHint.label
                    color: "white"; font.family: KTheme.font; font.pixelSize: 16
                    rotation: (edgeHint.edge === "left" || edgeHint.edge === "right") ? -90 : 0
                    width: (edgeHint.edge === "left" || edgeHint.edge === "right") ? edgeHint.height : edgeHint.width
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                }
            }

            LockScreen {
                id: lockScreen
                shell: shell
                z: 900000
                anchors.fill: parent
            }

            // uchwyt nad klawiaturą: przesuwanie ekranu w górę i w dół (gdy klawiatura coś zakrywa)
            Rectangle {
                id: oskHandle
                z: 919000
                visible: shell.oskShown && shell.oskMaxPan > 0 && !shell.locked && !shell.startOpen
                width: parent.width; height: 30
                y: osk.y - height          // (wysokość wliczona w shell.oskTop)
                color: Qt.rgba(0.11, 0.11, 0.13, 0.92)
                property bool dragging: handleArea.pressed
                Rectangle { anchors.centerIn: parent; width: 56; height: 4; color: Qt.rgba(1, 1, 1, handleArea.containsMouse || handleArea.pressed ? 0.8 : 0.45) }
                Text {
                    anchors.left: parent.left; anchors.leftMargin: 14; anchors.verticalCenter: parent.verticalCenter
                    text: shell.oskPan > 0 ? "Przeciągnij w dół, aby zobaczyć górę ekranu" : "Przeciągnij w górę, aby zobaczyć dół ekranu"
                    color: Qt.rgba(1, 1, 1, 0.6); font.family: KTheme.font; font.pixelSize: 12
                }
                MouseArea {
                    id: handleArea
                    anchors.fill: parent
                    hoverEnabled: true
                    preventStealing: true
                    property real startY: 0
                    property real startPan: 0
                    onPressed: (m) => { startY = mapToItem(null, m.x, m.y).y; startPan = shell.oskPan; shell.oskPanManual = true }
                    onPositionChanged: (m) => { if (pressed) shell.setOskPan(startPan - (mapToItem(null, m.x, m.y).y - startY)) }
                    onWheel: (w) => { shell.oskPanManual = true; shell.setOskPan(shell.oskPan - w.angleDelta.y / 2) }
                }
            }

            // klawiatura ekranowa – nad ekranem blokady (hasło w trybie tabletu)
            OnScreenKeyboard {
                id: osk
                shell: shell
                z: 920000
                shown: shell.oskShown
                onHideRequested: shell.oskHide()
            }

            // wybór obszaru / okna / ekranu / koloru dla zrzutów – pod ekranem blokady
            ScreenPicker {
                id: screenPicker
                z: 890000
                shell: shell
            }

            // wygaszony ekran poza trybem KMS (Kafel w oknie, testy): czarna zasłona, pierwsze kliknięcie tylko budzi
            Rectangle {
                z: 950000
                anchors.fill: parent
                color: "black"
                visible: ScreenPower.blanked && !ScreenPower.hardware
                MouseArea { anchors.fill: parent; enabled: parent.visible; hoverEnabled: true; onPressed: ScreenPower.unblank() }
            }

            // dymki powiadomień (prawy górny róg)
            Column {
                z: 260000
                visible: shell.trayPanel !== "notifications"       // lista pokazuje to samo
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: 12
                spacing: 8
                Repeater {
                    id: toastList
                    model: toastModel
                    delegate: Rectangle {
                        id: toast
                        required property int nid
                        required property int timeout
                        required property double when
                        required property var model
                        readonly property alias content: body
                        width: 340
                        height: body.height
                        color: Style.surface
                        border.color: Style.accent
                        border.width: 2
                        NoteContent {
                            id: body
                            width: parent.width
                            host: shell
                            note: ({ app: toast.model.app, icon: toast.model.icon, picture: toast.model.picture, summary: toast.model.summary, body: toast.model.body,
                                     actions: toast.model.actions, replyHint: toast.model.replyHint, replyLabel: toast.model.replyLabel })
                            // bez akcji domyślnej kliknięcie tylko zamyka dymek
                            onInvoked: (key) => shell.invokeToast(toast.nid, key, body.buttons)
                            onReplied: (text) => Notifications.reply(toast.nid, text)
                            onCloseRequested: { const nid = toast.nid; if (nid > 900000) shell.closeToast(nid); else Notifications.dismiss(nid, 2) }
                        }
                        HoverHandler { id: hover; acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad }
                        onWhenChanged: if (life.running) life.restart()
                        Timer {     // 0: zostaje do kliknięcia (pilne); pod kursorem, w trakcie pisania i za blokadą czeka
                            id: life
                            interval: Math.max(1, toast.timeout)
                            running: toast.timeout > 0 && !hover.hovered && !body.replying && !shell.locked
                            onTriggered: { const nid = toast.nid; shell.closeToast(nid); if (nid <= 900000) Notifications.expired(nid) }
                        }
                    }
                }
            }

            // wskaźnik głośności / jasności
            Rectangle {
                id: osd
                z: 260001
                visible: opacity > 0
                opacity: shell.osdKind !== "" ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: 150 } }
                anchors.horizontalCenter: parent.horizontalCenter
                y: parent.height - KTheme.taskbarHeight - height - 60
                width: 260; height: 64
                color: KTheme.overlay
                border.color: KTheme.accent; border.width: 2
                readonly property bool profile: shell.osdKind === "profile"
                readonly property bool media: shell.osdKind === "media"
                readonly property int profileIndex: PowerProfiles.profiles.indexOf(PowerProfiles.active)
                readonly property real level: profile ? (profileIndex + 1) / Math.max(1, PowerProfiles.profiles.length)
                                              : shell.osdKind === "brightness" ? SysStatus.brightness : shell.osdKind === "dnd" ? (shell.dnd ? 1 : 0)
                                              : shell.osdKind === "mic" ? (Audio.micMuted ? 0 : (Audio.items[Audio.source] || {}).volume || 0)
                                              : Audio.muted ? 0 : Audio.volume
                // odtwarzacz: stan i tytuł zamiast paska
                Column {
                    visible: osd.media
                    x: 14; y: 9; width: parent.width - 28; spacing: 3
                    Text {
                        width: parent.width; elide: Text.ElideRight
                        text: (Media.playing ? "Odtwarzanie" : "Wstrzymano") + (Media.player ? " · " + Media.player : "")
                        color: KTheme.text; font.family: KTheme.font; font.pixelSize: 13
                    }
                    Text {
                        width: parent.width; elide: Text.ElideRight
                        text: Media.title ? (Media.artist ? Media.artist + " – " : "") + Media.title : ""
                        color: KTheme.text; opacity: 0.75; font.family: KTheme.font; font.pixelSize: 12
                    }
                }
                Text {
                    visible: !osd.media
                    x: 14; y: 8
                    text: osd.profile ? "Tryb zasilania" : shell.osdKind === "dnd" ? "Nie przeszkadzaj" : shell.osdKind === "brightness" ? "Jasność" : shell.osdKind === "mic" ? (Audio.micMuted ? "Mikrofon wyłączony" : "Mikrofon włączony") : Audio.muted ? "Głośność: wyciszona" : "Głośność"
                    color: KTheme.text; font.family: KTheme.font; font.pixelSize: 13
                }
                Text {
                    visible: !osd.media
                    anchors.right: parent.right; anchors.rightMargin: 14; y: 8
                    text: osd.profile ? PowerProfiles.label(PowerProfiles.active) : shell.osdKind === "dnd" ? (shell.dnd ? "włączone" : "wyłączone") : Math.round(osd.level * 100) + "%"
                    color: KTheme.text; font.family: KTheme.font; font.pixelSize: 13
                }
                Rectangle { visible: !osd.media; x: 14; y: 40; width: parent.width - 28; height: 6; color: KTheme.track }
                Rectangle { visible: !osd.media; x: 14; y: 40; width: (parent.width - 28) * osd.level; height: 6; color: KTheme.accent }
            }
            Timer { id: osdHide; interval: 1300; onTriggered: shell.osdKind = "" }

            Charms {
                id: charms
                shell: shell
                anchors.fill: parent
                z: 300000
            }

            // Gorące narożniki (lewe). Prawe narożniki obsługuje Charms.
            MouseArea {
                id: cornerBottomLeft
                width: 6; height: 6
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                z: 400000
                onClicked: shell.toggleStart()
            }
            MouseArea {
                id: cornerTopLeft
                width: 6; height: 6
                anchors.left: parent.left
                anchors.top: parent.top
                z: 400000
                onClicked: shell.switchToPrevious()
            }
        }
    }
}
