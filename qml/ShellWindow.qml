import QtQuick
import QtQuick.Window
import QtWayland.Compositor
import Kafel.Core
import "layout.js" as L

// Okno powłoki: pulpit, okna klientów, pasek zadań, ekran Start, paski boczne.
Window {
    id: shell
    width: 1366
    height: 768
    visible: true
    visibility: Launcher.nested ? Window.Windowed : Window.FullScreen
    title: "Kafel"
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
        var all = [root]
        for (var i = 0; i < all.length; ++i) all = all.concat(childrenOf(all[i]))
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
    onShellCursorChanged: applyCursor()
    function applyCursor() {
        ShellKeys.setCursor(clientCursorShown ? Qt.BlankCursor : shellCursor)
    }
    property bool clientCursorShown: false

    // --- stan ---
    property bool startOpen: false
    property var windows: []          // obiekty WindowChrome
    property var focusHistory: []     // ostatnio aktywne okna (najnowsze na końcu)
    property int topZ: 1
    property var settings: ({ accent: KTheme.accent + "", startBackground: 1, bootToDesktop: false,
                              wallpaper: "", startImage: "", avatar: "", usage: ({}), taskbarPins: [] })
    readonly property string avatarPath: settings.avatar || SysInfo.avatar()
    property var groups: []

    // klawiatura ekranowa zakrywa pasek zadań; zmaksymalizowane okna mieszczą się nad nią
    readonly property rect workArea: Qt.rect(0, 0, width, height - Math.max(KTheme.taskbarHeight, oskShown ? osk.height : 0))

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
    Binding { target: KTheme; property: "accent"; value: SystemConfig.accent }
    Binding { target: KTheme; property: "iconTheme"; value: SystemConfig.iconTheme }
    Binding { target: KTheme; property: "dark"; value: SystemConfig.scheme === "dark" }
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
    function showTrayPanel(name, x) { hideTaskMenu(); SysStatus.refresh(); trayPanelX = x; trayPanel = name; if (name === "notifications") unread = 0 }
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
        // dialog dziedziczy pulpit rodzica
        if (chrome.parentChrome) chrome.workspace = chrome.parentChrome.workspace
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
        var stack = childrenOf(chrome)
        while (stack.length) {
            var ch = stack.shift()
            ch.z = ++topZ
            stack = stack.concat(childrenOf(ch))
        }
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
        // klawiatura trafia do okna Qt z fokusem: okno programu na innym ekranie – fokus na tamto okno powłoki
        if (chrome.host && !chrome.host.active) chrome.host.requestActivate()
        chrome.takeFocus()
        focusHistory = focusHistory.filter(w => w !== chrome).concat([chrome])
    }
    // Minimalizacja dotyczy okna głównego razem z dialogami (jak w Windows)
    function minimize(chrome) {
        var root = rootOf(chrome)
        var all = [root]
        for (var i = 0; i < all.length; ++i) all = all.concat(childrenOf(all[i]))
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
            var all = [rootOf(dragged)]
            for (var i = 0; i < all.length; ++i) all = all.concat(childrenOf(all[i]))
            all.forEach(w => w.workspace = n)
        }
        currentWorkspace = n
        var w = activeWindow
        if (w && !w.minimized) activate(w)
    }
    function moveToWorkspace(chrome, n, follow) {
        if (!chrome) return
        n = Math.max(0, Math.min(workspaceCount - 1, n))
        chrome = rootOf(chrome)
        var all = [chrome]
        for (var i = 0; i < all.length; ++i) all = all.concat(childrenOf(all[i]))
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
                                     parent: w.parentChrome ? w.parentChrome.title : "", modal: w.modal, resizable: w.isResizable,
                                     decorated: w.decorated, alive: !!w.toplevel, screen: w.host ? w.host.screenName : "", dragging: w.drag !== null, mapped: w.mapped, min: w.toplevel ? [w.toplevel.minSize.width, w.toplevel.minSize.height] : [], max: w.toplevel ? [w.toplevel.maxSize.width, w.toplevel.maxSize.height] : [] }))
        var pops = popupItems.filter(p => p && p.visible).map(p => rect(p))
        return JSON.stringify({ screen: { w: width, h: height }, area: { w: workArea.width, h: workArea.height },
                                screens: hosts.map(h => ({ name: h.screenName, primary: h.isPrimary, w: h.width, h: h.height })),
                                taskbarVisible: taskbar.visible, fullscreenActive: fullscreenActive, grab: popupGrab.active,
                                taskItems: taskItems.length, workspace: currentWorkspace,
                                tablet: { on: tabletMode, front: tabletFront ? tabletFront.title : "", list: windowListOpen }, start: startOpen,
                                windowMenu: windowMenuChrome !== null,
                                snapPreview: snapPreviewZone, idleInhibitors: idleInhibitors, locked: locked, blanked: ScreenPower.blanked, pointerOp: pointerOp !== null, cursor: shellCursor, osk: { shown: shell.oskShown, auto: shell.oskAuto, tablet: Osk.tabletMode, textField: Osk.textFieldFocused, shellField: shell.shellFieldFocused, height: Math.round(osk.height) }, clipboard: { open: clipboardPanel.opened, texts: Clipboard.entries.map(e => e.kind === "image" ? "[obraz " + e.size + "]" : e.text) }, nightLight: { temperature: NightLight.temperature, wanted: NightLight.wanted, available: NightLight.available }, accent: KTheme.accent + "", startScale: startScreen.k, startSize: [Math.round(startScreen.width), Math.round(startScreen.height)], windows: ws, popups: pops })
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
    onStartOpenChanged: if (startOpen) { popupGrab.dismissAll(); refreshThumbnails(); takeKeyboard() }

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
        runDialog.close()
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
    // zasilanie i sesja z menu (Start, pasek boczny, pulpit)
    function powerAction(name) {
        if (name === "lock") lock()
        else Launcher.power(name)
    }
    // Programy wstrzymujące automatyczną blokadę: zwp_idle_inhibitor_v1 działa tylko, gdy okno jest widoczne
    // (bieżący pulpit, nie zminimalizowane, nie pod ekranem Start); wstrzymania z D-Bus – zawsze, dopóki program żyje.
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
        function onAboutToSleep() { if (SystemConfig.lockOnSleep) shell.lock() }
    }
    Connections {
        target: ScreenSaver
        function onLockRequested() { shell.lock() }
    }
    // --- centrum powiadomień: historia i tryb „nie przeszkadzać” ---
    ListModel { id: historyModel }
    property int unread: 0
    property bool dnd: false
    function pushHistory(app, icon, summary, body) {
        historyModel.insert(0, { app: app, icon: icon, summary: summary, body: body, when: Date.now() })
        while (historyModel.count > 50) historyModel.remove(historyModel.count - 1)
        if (!(trayPanel === "notifications")) unread++
    }
    function clearHistory() { historyModel.clear(); unread = 0 }

    // krótkie powiadomienie wewnętrzne (zrzut ekranu, błędy)
    function toast(summary, body) {
        pushHistory("Kafel", "", summary, body || "")
        if (dnd) return
        toastModel.append({ nid: 900000 + (++toastSeq), app: "Kafel", icon: "", summary: summary, body: body || "", timeout: 5000, stamp: Date.now() })
        while (toastModel.count > 5) toastModel.remove(0)
    }
    property int toastSeq: 0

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

    // portal Kafla: wybór, co udostępnić (cały ekran albo jedno okno)
    Binding { target: ScreenCastPortal; property: "blocked"; value: shell.locked }
    Connections {
        target: ScreenCastPortal
        function onChooseRequested(app, screen, windows) {
            const auto = ScreenCastPortal.takeAutoChoice()     // tylko testy
            if (auto === "screen" && screen) { ScreenCastPortal.choose(null); return }
            if (auto && windows) {
                const w = shell.windows.find(c => c.appId === auto)
                if (w) { ScreenCastPortal.choose(w); return }
            }
            shareDialog.app = app; shareDialog.allowScreen = screen; shareDialog.allowWindows = windows
            shareDialog.selected = screen ? null : undefined
            shareDialog.open = true
        }
        function onChooseCancelled() { shareDialog.open = false }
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
    function screenshot(windowOnly) {
        // cały ekran = ekran z kursorem
        var target = (windowOnly && activeWindow && !activeWindow.minimized) ? activeWindow : pointerHost().contentItem
        target.grabToImage(function (result) {
            var path = Launcher.screenshotPath()
            if (result.saveToFile(path)) toast("Zapisano zrzut ekranu", path)
            else toast("Nie udało się zapisać zrzutu ekranu", path)
        })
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
    function calCells() {
        var first = new Date(calYear, calMonth, 1)
        var offset = (first.getDay() + 6) % 7          // poniedziałek = 0
        var days = new Date(calYear, calMonth + 1, 0).getDate()
        var today = new Date()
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
    // Esc zamyka nakładki powłoki (klawiatura zostaje przy programie, więc same jej nie dostają)
    Binding { target: ShellKeys; property: "escapeCloses"
              value: !shell.locked && (charms.opened || charms.pane !== "" || shell.trayPanel !== "" || shell.taskMenuEntry !== null
                                       || shell.desktopMenuOpen || shell.windowMenuChrome !== null || shell.windowListOpen) }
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
        if (kind === "volume" && !SysStatus.hasVolume) return
        osdKind = kind
        osdHide.restart()
    }
    // --- powiadomienia ---
    Connections {
        target: Notifications
        function onNotified(id, app, icon, summary, body, timeout) {
            shell.pushHistory(app, icon, summary, body)
            if (shell.dnd) return
            for (var i = 0; i < toastModel.count; ++i)
                if (toastModel.get(i).nid === id) {
                    toastModel.set(i, { nid: id, app: app, icon: icon, summary: summary, body: body, timeout: timeout, stamp: Date.now() })
                    return
                }
            toastModel.append({ nid: id, app: app, icon: icon, summary: summary, body: body, timeout: timeout, stamp: Date.now() })
            while (toastModel.count > 5) toastModel.remove(0)
        }
        function onCloseRequested(id) {
            for (var i = 0; i < toastModel.count; ++i)
                if (toastModel.get(i).nid === id) { toastModel.remove(i); return }
        }
    }
    ListModel { id: toastModel }

    // --- skróty globalne ---
    Connections {
        target: ShellKeys
        function onSuperTapped() { if (!shell.locked) shell.toggleStart() }
        function onShortcut(name) {
            if (shell.locked && ["VolumeUp", "VolumeDown", "VolumeMute", "BrightnessUp", "BrightnessDown"].indexOf(name) < 0)
                return
            switch (name) {
            case "L": shell.lock(); break
            case "R": case "Alt+F2": runDialog.open(); break
            case "V": clipboardPanel.opened ? clipboardPanel.close() : clipboardPanel.open(); break
            case "TaskManager": taskManager.opened ? taskManager.close() : taskManager.open(); break
            case "Ctrl+Left": case "Ctrl+Alt+Left": shell.switchWorkspace(shell.currentWorkspace - 1); break
            case "Ctrl+Right": case "Ctrl+Alt+Right": shell.switchWorkspace(shell.currentWorkspace + 1); break
            case "Ctrl+Alt+1": case "Ctrl+Alt+2": case "Ctrl+Alt+3": case "Ctrl+Alt+4":
                shell.switchWorkspace(parseInt(name.slice(-1)) - 1); break
            case "Ctrl+Shift+Left": shell.moveToWorkspace(shell.activeWindow, shell.currentWorkspace - 1, true); break
            case "Ctrl+Shift+Right": shell.moveToWorkspace(shell.activeWindow, shell.currentWorkspace + 1, true); break
            case "Print": shell.screenshot(false); break
            case "AltPrint": shell.screenshot(true); break
            case "D": shell.showDesktop(); break
            case "C": charms.open(); break
            case "Q": case "S": shell.openSearch(); break
            case "I": charms.openPane("settings"); break
            case "Tab": shell.switchToPrevious(); break
            case "Left": case "Right": case "Up": case "Down": shell.snapActive(name); break
            case "Shift+Left": shell.moveActiveToScreen(-1); break
            case "Shift+Right": shell.moveActiveToScreen(1); break
            case "AltTab": shell.switcherStep(1); break
            case "AltShiftTab": shell.switcherStep(-1); break
            case "AltRelease": shell.switcherFinish(true); break
            case "AltEscape": shell.switcherFinish(false); break
            case "Escape": shell.windowListOpen = false; shell.closeOverlays(); break
            case "VolumeUp": SysStatus.setVolume(SysStatus.volume + 0.05); shell.showOsd("volume"); break
            case "VolumeDown": SysStatus.setVolume(SysStatus.volume - 0.05); shell.showOsd("volume"); break
            case "VolumeMute": SysStatus.toggleMute(); shell.showOsd("volume"); break
            case "BrightnessUp": SysStatus.setBrightness(SysStatus.brightness + 0.1); shell.showOsd("brightness"); break
            case "BrightnessDown": SysStatus.setBrightness(SysStatus.brightness - 0.1); shell.showOsd("brightness"); break
            case "Alt+F4": if (shell.activeWindow && !shell.startOpen) shell.activeWindow.close(); break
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

        WaylandMouseTracker {
            id: mouseTracker
            anchors.fill: parent
            windowSystemCursorEnabled: true
            // udostępnianie ekranu z kursorem w obrazie (cursor_mode=embedded): pozycja i kształt dla portalu
            function pushPointer() {
                if (ScreenCastPortal.capturing)
                    ScreenCastPortal.setPointer(mouseX, mouseY, shell.shellCursor, shell.clientCursorShown)
            }
            onMouseXChanged: pushPointer()
            onMouseYChanged: pushPointer()
            Connections {
                target: shell
                function onShellCursorChanged() { mouseTracker.pushPointer() }
                function onClientCursorShownChanged() { mouseTracker.pushPointer() }
            }
            Connections {
                target: ScreenCastPortal
                function onCapturingChanged() { mouseTracker.pushPointer() }
            }

            // Kursor ustawiony przez klienta (strzałki zmiany rozmiaru, kursor tekstowy, rączka...). Gdy wskaźnik jest
            // nad oknem klienta, rysujemy jego kursor i chowamy kursor okna powłoki; poza oknami działa kursor powłoki.
            WaylandCursorItem {
                id: clientCursor
                z: 500000
                seat: shell.compositor.defaultSeat
                inputEventsEnabled: false
                x: mouseTracker.mouseX
                y: mouseTracker.mouseY
                visible: !!mouseTracker.mouseInside && shell.compositor.defaultSeat.mouseFocus !== null
                onVisibleChanged: { shell.clientCursorShown = visible; shell.applyCursor() }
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
                transform: Translate { id: wsShift }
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
            Rectangle {
                id: windowMenu
                z: 100002
                visible: shell.windowMenuChrome !== null
                readonly property var c: shell.windowMenuChrome
                readonly property var items: !c ? [] : [
                    { id: "restore", label: "Przywróć", on: c.maximized || c.snap !== "" },
                    { id: "max", label: "Maksymalizuj", on: !c.maximized },
                    { id: "min", label: "Minimalizuj", on: true },
                    { id: "sep1" },
                    { id: "left", label: "Przyciągnij do lewej", on: true },
                    { id: "right", label: "Przyciągnij do prawej", on: true },
                    { id: "sep2" },
                    { id: "ws0", label: "Przenieś na pulpit 1", on: c.workspace !== 0 },
                    { id: "ws1", label: "Przenieś na pulpit 2", on: c.workspace !== 1 },
                    { id: "ws2", label: "Przenieś na pulpit 3", on: c.workspace !== 2 },
                    { id: "ws3", label: "Przenieś na pulpit 4", on: c.workspace !== 3 }
                ].concat(shell.hosts.length < 2 ? [] : [{ id: "sepS" }].concat(shell.hosts.filter(h => h !== c.host).map(h => ({
                    id: "scr:" + h.screenName, label: "Przenieś na ekran " + (h.isPrimary ? "główny" : h.screenName), on: true
                })))).concat([
                    { id: "sep3" },
                    { id: "close", label: "Zamknij", on: true }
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
                width: 220
                height: wmCol.height + 8
                x: Math.min(shell.windowMenuPos.x, parent.width - width)
                y: Math.min(shell.windowMenuPos.y, parent.height - (parent === root ? KTheme.taskbarHeight : 0) - height)
                color: KTheme.surface; border.color: KTheme.outline
                Column {
                    id: wmCol
                    y: 4; width: parent.width
                    Repeater {
                        model: windowMenu.items
                        delegate: Item {
                            required property var modelData
                            width: wmCol.width
                            height: modelData.label ? 32 : 9
                            Rectangle { visible: !modelData.label; anchors.centerIn: parent; width: parent.width - 16; height: 1; color: KTheme.line }
                            Rectangle { visible: !!modelData.label; anchors.fill: parent; color: wma.containsMouse && modelData.on ? KTheme.hover : "transparent" }
                            Text { visible: !!modelData.label; x: 14; anchors.verticalCenter: parent.verticalCenter
                                   text: modelData.label || ""; font.family: KTheme.font; font.pixelSize: 14
                                   color: modelData.on === false ? KTheme.faint : (modelData.id === "close" ? KTheme.danger : KTheme.text) }
                            MouseArea { id: wma; anchors.fill: parent; hoverEnabled: true; enabled: !!modelData.label && modelData.on !== false
                                        onClicked: windowMenu.run(modelData.id) }
                        }
                    }
                }
            }

            // menu pulpitu
            Rectangle {
                id: desktopMenu
                z: 100002
                visible: shell.desktopMenuOpen
                readonly property var items: [
                    { id: "start", label: "Ekran Start" },
                    { id: "run", label: "Uruchom…" },
                    { id: "sep1" },
                    { id: "personalize", label: "Personalizuj" },
                    { id: "settings", label: "Ustawienia" },
                    { id: "shot", label: "Zrzut ekranu" },
                    { id: "sep2" },
                    { id: "lock", label: "Zablokuj ekran" }
                ]
                function run(id) {
                    shell.hideDesktopMenu()
                    switch (id) {
                    case "start": shell.startOpen = true; break
                    case "run": runDialog.open(); break
                    case "personalize": shell.openSettings("appearance"); break
                    case "settings": shell.openSettings(""); break
                    case "shot": Qt.callLater(() => shell.screenshot(false)); break
                    case "lock": shell.lock(); break
                    }
                }
                width: 230
                height: dmCol.height + 8
                x: Math.min(shell.desktopMenuPos.x, shell.width - width)
                y: Math.min(shell.desktopMenuPos.y, shell.height - KTheme.taskbarHeight - height)
                color: KTheme.surface; border.color: KTheme.outline
                Column {
                    id: dmCol
                    y: 4; width: parent.width
                    Repeater {
                        model: desktopMenu.items
                        delegate: Item {
                            required property var modelData
                            width: dmCol.width
                            height: modelData.label ? 32 : 9
                            Rectangle { visible: !modelData.label; anchors.centerIn: parent; width: parent.width - 16; height: 1; color: KTheme.line }
                            Rectangle { visible: !!modelData.label; anchors.fill: parent; color: dma.containsMouse ? KTheme.hover : "transparent" }
                            Text { visible: !!modelData.label; x: 14; anchors.verticalCenter: parent.verticalCenter
                                   text: modelData.label || ""; font.family: KTheme.font; font.pixelSize: 14; color: KTheme.text }
                            MouseArea { id: dma; anchors.fill: parent; enabled: !!modelData.label; hoverEnabled: true
                                        onClicked: desktopMenu.run(modelData.id) }
                        }
                    }
                }
            }

            // zgoda na udostępnianie ekranu
            Rectangle {
                id: consentDialog
                property bool open: false
                z: 276000
                visible: open && !shell.locked
                width: 460; height: ccol.implicitHeight + 36
                x: (parent.width - width) / 2
                y: parent.height * 0.28
                color: KTheme.surface
                border.color: KTheme.accent; border.width: 2
                Column {
                    id: ccol
                    x: 18; y: 16; width: parent.width - 36; spacing: 12
                    Text { text: "Udostępnianie ekranu"; color: KTheme.text; font.family: KTheme.font; font.pixelSize: 18; font.bold: true }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           text: "Program zażądał nagrywania lub udostępniania całego ekranu (np. OBS, przeglądarka, komunikator). Cokolwiek jest widoczne na ekranie – także powiadomienia i hasła – zobaczy odbiorca. Zezwolić?"
                           color: KTheme.subtext; font.family: KTheme.font; font.pixelSize: 14 }
                    Row {
                        spacing: 10
                        Rectangle {
                            width: 130; height: 34; color: ya.containsMouse ? Qt.lighter(KTheme.accent, 1.2) : KTheme.accent
                            Text { anchors.centerIn: parent; text: "Zezwól"; color: "white"; font.family: KTheme.font; font.pixelSize: 14 }
                            MouseArea { id: ya; anchors.fill: parent; hoverEnabled: true
                                        onClicked: { consentDialog.open = false; shell.screencast.consent(true) } }
                        }
                        Rectangle {
                            width: 110; height: 34; color: na.containsMouse ? KTheme.hover : KTheme.surfaceAlt
                            Text { anchors.centerIn: parent; text: "Odmów"; color: KTheme.text; font.family: KTheme.font; font.pixelSize: 14 }
                            MouseArea { id: na; anchors.fill: parent; hoverEnabled: true
                                        onClicked: { consentDialog.open = false; shell.screencast.consent(false) } }
                        }
                    }
                }
            }

            // portal Kafla: co udostępnić – cały ekran albo jedno okno
            Rectangle {
                id: shareDialog
                property bool open: false
                property string app: ""
                property bool allowScreen: true
                property bool allowWindows: true
                property var selected: undefined          // null = cały ekran, WindowChrome = okno, undefined = nic
                readonly property var candidates: shell.windows.filter(w => w.client && !w.minimized)
                z: 276001
                visible: open && !shell.locked
                width: Math.min(620, parent.width - 40); height: scol.implicitHeight + 36
                x: (parent.width - width) / 2
                y: Math.max(20, (parent.height - height) / 2 - 40)
                color: KTheme.surface
                border.color: KTheme.accent; border.width: 2
                function finish(ok) {
                    open = false
                    if (ok) ScreenCastPortal.choose(selected === null ? null : selected)
                    else ScreenCastPortal.cancel()
                }
                Keys.onEscapePressed: finish(false)
                Column {
                    id: scol
                    x: 18; y: 16; width: parent.width - 36; spacing: 12
                    Text { text: "Udostępnianie ekranu"; color: KTheme.text; font.family: KTheme.font; font.pixelSize: 18; font.bold: true }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           text: (shareDialog.app ? "„" + Apps.nameForAppId(shareDialog.app) + "”" : "Program")
                                 + " chce nagrywać lub transmitować obraz. Wybierz, co zobaczy odbiorca."
                           color: KTheme.subtext; font.family: KTheme.font; font.pixelSize: 14 }
                    component Choice: Rectangle {
                        id: choice
                        property var target                // null = ekran
                        property string label
                        property string iconName
                        readonly property bool chosen: shareDialog.selected === target
                        width: scol.width; height: 44
                        color: chosen ? KTheme.accent : (cm.containsMouse ? KTheme.hover : KTheme.surfaceAlt)
                        Image { x: 10; anchors.verticalCenter: parent.verticalCenter; width: 24; height: 24
                                sourceSize: Qt.size(24, 24); source: KTheme.icon(choice.iconName) }
                        Text { x: 46; width: parent.width - 56; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideRight
                               text: choice.label; color: choice.chosen ? "white" : KTheme.text
                               font.family: KTheme.font; font.pixelSize: 14 }
                        MouseArea { id: cm; anchors.fill: parent; hoverEnabled: true
                                    onClicked: shareDialog.selected = choice.target
                                    onDoubleClicked: { shareDialog.selected = choice.target; shareDialog.finish(true) } }
                    }
                    Choice { visible: shareDialog.allowScreen; target: null; label: "Cały ekran"; iconName: "video-display" }
                    Text { visible: shareDialog.allowWindows && shareDialog.candidates.length > 0; text: "Jedno okno"
                           color: KTheme.subtext; font.family: KTheme.font; font.pixelSize: 13 }
                    Column {
                        visible: shareDialog.allowWindows
                        width: scol.width; spacing: 4
                        Repeater {
                            model: shareDialog.open ? shareDialog.candidates : []
                            delegate: Choice { required property var modelData
                                               target: modelData; label: modelData.title
                                               iconName: modelData.icon || "application-x-executable" }
                        }
                    }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           text: shareDialog.selected === null
                                 ? "Odbiorca zobaczy wszystko, co jest na ekranie – także powiadomienia i inne okna."
                                 : "Odbiorca zobaczy tylko wybrane okno, nawet gdy zasłonią je inne."
                           visible: shareDialog.selected !== undefined
                           color: KTheme.subtext; font.family: KTheme.font; font.pixelSize: 13 }
                    Row {
                        spacing: 10
                        Rectangle {
                            readonly property bool can: shareDialog.selected !== undefined
                            width: 130; height: 34
                            color: !can ? KTheme.surfaceAlt : (sya.containsMouse ? Qt.lighter(KTheme.accent, 1.2) : KTheme.accent)
                            Text { anchors.centerIn: parent; text: "Udostępnij"; color: parent.can ? "white" : KTheme.subtext
                                   font.family: KTheme.font; font.pixelSize: 14 }
                            MouseArea { id: sya; anchors.fill: parent; hoverEnabled: true; enabled: parent.can
                                        onClicked: shareDialog.finish(true) }
                        }
                        Rectangle {
                            width: 110; height: 34; color: sna.containsMouse ? KTheme.hover : KTheme.surfaceAlt
                            Text { anchors.centerIn: parent; text: "Anuluj"; color: KTheme.text; font.family: KTheme.font; font.pixelSize: 14 }
                            MouseArea { id: sna; anchors.fill: parent; hoverEnabled: true; onClicked: shareDialog.finish(false) }
                        }
                    }
                }
            }

            // okno „program nie odpowiada”
            Rectangle {
                id: hungDialog
                z: 275000
                visible: shell.hungWindow !== null && !shell.locked
                readonly property var w: shell.hungWindow
                width: 440; height: hcol.implicitHeight + 36
                x: (parent.width - width) / 2
                y: parent.height * 0.3
                color: KTheme.surface
                border.color: KTheme.dangerFill; border.width: 2
                Column {
                    id: hcol
                    x: 18; y: 16; width: parent.width - 36; spacing: 12
                    Text { text: "Program nie odpowiada"; color: KTheme.text; font.family: KTheme.font; font.pixelSize: 18; font.bold: true }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           text: hungDialog.w ? "„" + hungDialog.w.title + "” przestał reagować. Możesz poczekać albo zakończyć program (niezapisane dane zostaną utracone)." : ""
                           color: KTheme.subtext; font.family: KTheme.font; font.pixelSize: 14 }
                    Row {
                        spacing: 10
                        Rectangle {
                            width: 150; height: 34; color: ka.containsMouse ? KTheme.dangerFillHover : KTheme.dangerFill
                            Text { anchors.centerIn: parent; text: "Zakończ program"; color: "white"; font.family: KTheme.font; font.pixelSize: 14 }
                            MouseArea { id: ka; anchors.fill: parent; hoverEnabled: true
                                        onClicked: { var w = hungDialog.w; if (w) Launcher.killPid(w.pid) } }
                        }
                        Rectangle {
                            width: 100; height: 34; color: wa.containsMouse ? KTheme.hover : KTheme.surfaceAlt
                            Text { anchors.centerIn: parent; text: "Czekaj"; color: KTheme.text; font.family: KTheme.font; font.pixelSize: 14 }
                            MouseArea { id: wa; anchors.fill: parent; hoverEnabled: true
                                        onClicked: { var w = hungDialog.w; if (w) w.hungDismissed = true } }
                        }
                    }
                }
            }

            TaskManager {
                id: taskManager
                onOpenedChanged: if (opened) shell.takeKeyboard()
                shell: shell
                z: 272000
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
            // panel zasobnika
            Rectangle {
                id: trayFlyout
                z: 100002
                visible: shell.trayPanel !== ""
                width: shell.trayPanel === "calendar" ? 262 : shell.trayPanel === "notifications" ? 360 : 260
                height: flyCol.implicitHeight + 24
                x: Math.max(0, Math.min(shell.width - width, shell.trayPanelX - width / 2))
                y: shell.height - KTheme.taskbarHeight - height - 2
                color: KTheme.surface
                border.color: KTheme.outline
                Column {
                    id: flyCol
                    x: 16; y: 12
                    width: parent.width - 32
                    spacing: 10
                    // pulpity wirtualne
                    Column {
                        visible: shell.trayPanel === "workspaces"
                        width: parent.width; spacing: 4
                        Text { text: "Pulpity"; font.family: KTheme.font; font.pixelSize: 16; font.bold: true; color: KTheme.text }
                        Repeater {
                            model: shell.workspaceCount
                            Rectangle {
                                required property int index
                                width: parent.width; height: 34
                                color: index === shell.currentWorkspace ? KTheme.accent : wsa.containsMouse ? KTheme.hover : KTheme.surfaceAlt
                                Text { x: 12; anchors.verticalCenter: parent.verticalCenter
                                       text: "Pulpit " + (index + 1); font.family: KTheme.font; font.pixelSize: 14
                                       color: index === shell.currentWorkspace ? "white" : KTheme.text }
                                Text { anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter
                                       text: {
                                           var n = shell.trayPanel === "workspaces" ? shell.windowsOn(index).length : 0
                                           return n === 0 ? "pusty" : n + (n === 1 ? " okno" : n < 5 ? " okna" : " okien")
                                       }
                                       font.family: KTheme.font; font.pixelSize: 12
                                       color: index === shell.currentWorkspace ? Qt.rgba(1, 1, 1, 0.8) : KTheme.subtext }
                                MouseArea { id: wsa; anchors.fill: parent; hoverEnabled: true
                                            onClicked: { shell.hideTrayPanel(); shell.switchWorkspace(index) } }
                            }
                        }
                        Text { width: parent.width; wrapMode: Text.Wrap; font.family: KTheme.font; font.pixelSize: 11; color: KTheme.faint
                               text: "Ctrl+Alt+←/→ przełącza, Ctrl+Shift+←/→ przenosi okno (Super+Ctrl+←/→ też)." }
                    }
                    // centrum powiadomień
                    Column {
                        visible: shell.trayPanel === "notifications"
                        width: parent.width; spacing: 8
                        Row {
                            width: parent.width; height: 30; spacing: 10
                            Text { anchors.verticalCenter: parent.verticalCenter; text: "Powiadomienia"; font.family: KTheme.font; font.pixelSize: 16; font.bold: true; color: KTheme.text }
                            Item { width: parent.width - 330; height: 1 }
                            Text { anchors.verticalCenter: parent.verticalCenter; text: "Nie przeszkadzaj"; font.family: KTheme.font; font.pixelSize: 12; color: KTheme.subtext }
                            Rectangle {
                                anchors.verticalCenter: parent.verticalCenter
                                width: 38; height: 20; color: shell.dnd ? KTheme.accent : KTheme.track
                                Rectangle { y: 3; height: 14; width: 14; x: shell.dnd ? 21 : 3; color: "white"; Behavior on x { NumberAnimation { duration: 100 } } }
                                MouseArea { anchors.fill: parent; onClicked: shell.dnd = !shell.dnd }
                            }
                        }
                        ListView {
                            width: parent.width
                            height: Math.min(contentHeight, 360)
                            clip: true
                            spacing: 6
                            model: historyModel
                            delegate: Rectangle {
                                required property string app
                                required property string icon
                                required property string summary
                                required property string body
                                required property double when
                                width: ListView.view.width
                                height: Math.max(52, nc.implicitHeight + 14)
                                color: KTheme.surfaceAlt
                                Image { x: 8; y: 8; width: 32; height: 32; sourceSize: Qt.size(32, 32); visible: icon !== ""
                                        source: icon !== "" ? KTheme.icon(icon) : "" }
                                Column {
                                    id: nc
                                    x: icon !== "" ? 50 : 10; y: 7; width: parent.width - x - 10; spacing: 2
                                    Row { width: parent.width
                                        Text { width: parent.width - 60; elide: Text.ElideRight; text: summary; font.family: KTheme.font; font.pixelSize: 13; font.bold: true; color: KTheme.text }
                                        Text { text: Qt.formatTime(new Date(when), "HH:mm"); font.family: KTheme.font; font.pixelSize: 11; color: KTheme.faint } }
                                    Text { width: parent.width; visible: body !== ""; text: body; textFormat: Text.StyledText; wrapMode: Text.Wrap; maximumLineCount: 3
                                           elide: Text.ElideRight; font.family: KTheme.font; font.pixelSize: 12; color: KTheme.subtext }
                                    Text { text: app; font.family: KTheme.font; font.pixelSize: 11; color: KTheme.faint; visible: app !== "" }
                                }
                            }
                        }
                        Text { visible: historyModel.count === 0; text: "Brak powiadomień"; font.family: KTheme.font; font.pixelSize: 14; color: KTheme.subtext }
                        Rectangle {
                            visible: historyModel.count > 0
                            width: parent.width; height: 30; color: cl.containsMouse ? KTheme.hover : KTheme.surfaceAlt
                            Text { anchors.centerIn: parent; text: "Wyczyść wszystko"; font.family: KTheme.font; font.pixelSize: 13; color: KTheme.text }
                            MouseArea { id: cl; anchors.fill: parent; hoverEnabled: true; onClicked: shell.clearHistory() }
                        }
                    }
                    // kalendarz
                    Column {
                        visible: shell.trayPanel === "calendar"
                        width: parent.width; spacing: 6
                        Row {
                            width: parent.width; height: 30
                            Rectangle { width: 30; height: 30; color: pm.containsMouse ? KTheme.hover : "transparent"
                                Text { anchors.centerIn: parent; text: "‹"; font.pixelSize: 20; color: KTheme.text }
                                MouseArea { id: pm; anchors.fill: parent; hoverEnabled: true; onClicked: shell.calShift(-1) } }
                            Text { width: parent.width - 60; height: 30; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                                   text: Qt.locale("pl_PL").monthName(shell.calMonth) + " " + shell.calYear
                                   font.family: KTheme.font; font.pixelSize: 16; font.bold: true; color: KTheme.text }
                            Rectangle { width: 30; height: 30; color: nm2.containsMouse ? KTheme.hover : "transparent"
                                Text { anchors.centerIn: parent; text: "›"; font.pixelSize: 20; color: KTheme.text }
                                MouseArea { id: nm2; anchors.fill: parent; hoverEnabled: true; onClicked: shell.calShift(1) } }
                        }
                        Grid {
                            columns: 7; spacing: 0
                            Repeater { model: ["Pn", "Wt", "Śr", "Cz", "Pt", "So", "Nd"]
                                Text { required property string modelData; width: 32; height: 24; horizontalAlignment: Text.AlignHCenter
                                       text: modelData; font.family: KTheme.font; font.pixelSize: 12; color: KTheme.faint } }
                            Repeater {
                                model: shell.trayPanel === "calendar" ? shell.calCells() : []
                                Rectangle {
                                    required property var modelData
                                    width: 32; height: 30
                                    color: modelData.today ? KTheme.accent : "transparent"
                                    Text { anchors.centerIn: parent; text: modelData.day > 0 ? modelData.day : ""
                                           font.family: KTheme.font; font.pixelSize: 13
                                           color: modelData.today ? "white" : KTheme.text }
                                }
                            }
                        }
                        Text { width: parent.width; horizontalAlignment: Text.AlignHCenter
                               text: Qt.locale("pl_PL").toString(new Date(), "dddd, d MMMM yyyy"); font.family: KTheme.font; font.pixelSize: 13; color: KTheme.subtext }
                    }
                    // sieć
                    Column {
                        visible: shell.trayPanel === "network"
                        width: parent.width; spacing: 4
                        Text { text: "Sieć"; font.family: KTheme.font; font.pixelSize: 16; font.bold: true; color: KTheme.text }
                        Text {
                            width: parent.width; elide: Text.ElideRight
                            text: SysStatus.networkKind === "none" ? "Brak połączenia"
                                  : (SysStatus.networkKind === "wifi" ? "Wi-Fi: " : "Kabel: ") + SysStatus.networkName
                            font.family: KTheme.font; font.pixelSize: 14; color: KTheme.subtext
                        }
                        Item { width: 1; height: 4 }
                        Rectangle {
                            width: parent.width; height: 30; color: nm.containsMouse ? KTheme.hover : KTheme.surfaceAlt
                            Text { anchors.centerIn: parent; text: "Ustawienia sieci"; font.family: KTheme.font; font.pixelSize: 13; color: KTheme.text }
                            MouseArea {
                                id: nm; anchors.fill: parent; hoverEnabled: true
                                onClicked: { shell.hideTrayPanel(); shell.openSettings("network") }
                            }
                        }
                    }
                    // głośność
                    Column {
                        visible: shell.trayPanel === "volume"
                        width: parent.width; spacing: 8
                        Text { text: "Głośność: " + (SysStatus.muted ? "wyciszona" : Math.round(SysStatus.volume * 100) + "%"); font.family: KTheme.font; font.pixelSize: 16; font.bold: true; color: KTheme.text }
                        Item {
                            id: slider
                            width: parent.width; height: 24
                            Rectangle { y: 10; width: parent.width; height: 4; color: KTheme.track }
                            Rectangle { y: 10; width: parent.width * SysStatus.volume; height: 4; color: SysStatus.muted ? KTheme.faint : KTheme.accent }
                            Rectangle { x: parent.width * SysStatus.volume - 5; y: 2; width: 10; height: 20; color: KTheme.thumb }
                            MouseArea {
                                anchors.fill: parent
                                function setFrom(m) { SysStatus.setVolume(m.x / width) }
                                onPressed: (m) => setFrom(m)
                                onPositionChanged: (m) => { if (pressed) setFrom(m) }
                                onWheel: (w) => SysStatus.setVolume(SysStatus.volume + (w.angleDelta.y > 0 ? 0.05 : -0.05))
                            }
                        }
                        Rectangle {
                            width: parent.width; height: 30; color: mu.containsMouse ? KTheme.hover : KTheme.surfaceAlt
                            Text { anchors.centerIn: parent; text: SysStatus.muted ? "Włącz dźwięk" : "Wycisz"; font.family: KTheme.font; font.pixelSize: 13; color: KTheme.text }
                            MouseArea { id: mu; anchors.fill: parent; hoverEnabled: true; onClicked: SysStatus.toggleMute() }
                        }
                    }
                    // menu ikony aplikacji
                    ListView {
                        visible: shell.trayPanel === "menu"
                        width: parent.width
                        height: Math.min(contentHeight, 420)
                        clip: true
                        model: shell.trayPanel === "menu" ? shell.trayMenuItems : []
                        delegate: Item {
                            id: tmi
                            required property var modelData
                            width: ListView.view.width
                            height: modelData.separator ? 9 : 30
                            Rectangle {
                                visible: tmi.modelData.separator
                                anchors.centerIn: parent
                                width: parent.width; height: 1; color: KTheme.line
                            }
                            Rectangle {
                                visible: !tmi.modelData.separator
                                anchors.fill: parent
                                color: tmm.containsMouse && !tmi.modelData.header ? KTheme.hover : "transparent"
                            }
                            Text {
                                visible: !tmi.modelData.separator
                                x: 4 + tmi.modelData.depth * 14
                                width: parent.width - x - 4
                                anchors.verticalCenter: parent.verticalCenter
                                elide: Text.ElideRight
                                text: (tmi.modelData.checked ? "✓ " : "") + (tmi.modelData.label || "")
                                font.family: KTheme.font; font.pixelSize: 14
                                font.bold: tmi.modelData.header
                                color: tmi.modelData.enabled === false ? KTheme.faint : KTheme.text
                            }
                            MouseArea {
                                id: tmm
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: !tmi.modelData.separator && !tmi.modelData.header && tmi.modelData.enabled !== false
                                onClicked: { TrayHost.menuEvent(shell.trayMenuRow, tmi.modelData.id); shell.hideTrayPanel() }
                            }
                        }
                    }
                    // jasność ekranu i światło nocne
                    Column {
                        visible: shell.trayPanel === "brightness"
                        width: parent.width; spacing: 8
                        Text { visible: SysStatus.hasBrightness; text: "Jasność: " + Math.round(SysStatus.brightness * 100) + "%"; font.family: KTheme.font; font.pixelSize: 16; font.bold: true; color: KTheme.text }
                        Item {
                            visible: SysStatus.hasBrightness
                            width: parent.width; height: 24
                            Rectangle { y: 10; width: parent.width; height: 4; color: KTheme.track }
                            Rectangle { y: 10; width: parent.width * SysStatus.brightness; height: 4; color: KTheme.accent }
                            Rectangle { x: parent.width * SysStatus.brightness - 5; y: 2; width: 10; height: 20; color: KTheme.thumb }
                            MouseArea {
                                anchors.fill: parent
                                onPressed: (m) => SysStatus.setBrightness(m.x / width)
                                onPositionChanged: (m) => { if (pressed) SysStatus.setBrightness(m.x / width) }
                                onWheel: (w) => SysStatus.setBrightness(SysStatus.brightness + (w.angleDelta.y > 0 ? 0.05 : -0.05))
                            }
                        }
                        Item { visible: SysStatus.hasBrightness && NightLight.available; width: 1; height: 4 }
                        Rectangle {
                            id: nightBtn
                            visible: NightLight.available
                            width: parent.width; height: 40
                            color: NightLight.wanted ? KTheme.accent : nla.containsMouse ? KTheme.hover : KTheme.surfaceAlt
                            // księżyc
                            Canvas {
                                id: moon
                                x: 12; anchors.verticalCenter: parent.verticalCenter
                                width: 16; height: 16
                                property color ink: NightLight.wanted ? "white" : KTheme.text
                                onInkChanged: requestPaint()
                                onPaint: {
                                    var c = getContext("2d"); c.reset()
                                    c.fillStyle = ink
                                    c.beginPath(); c.arc(8, 8, 7, 0, 2 * Math.PI); c.fill()
                                    c.globalCompositeOperation = "destination-out"
                                    c.beginPath(); c.arc(12, 5, 6, 0, 2 * Math.PI); c.fill()
                                }
                            }
                            Column {
                                anchors.left: moon.right; anchors.leftMargin: 10; anchors.verticalCenter: parent.verticalCenter
                                Text { text: "Światło nocne"; font.family: KTheme.font; font.pixelSize: 13
                                       color: NightLight.wanted ? "white" : KTheme.text }
                                Text {
                                    text: SystemConfig.nightMode === "schedule" ? "Harmonogram " + SystemConfig.nightFrom + "–" + SystemConfig.nightTo
                                          : SystemConfig.nightMode === "always" ? "Zawsze" : "Bez harmonogramu"
                                    font.family: KTheme.font; font.pixelSize: 11
                                    color: NightLight.wanted ? Qt.rgba(1, 1, 1, 0.8) : KTheme.subtext
                                }
                            }
                            Text { anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter
                                   text: NightLight.wanted ? "Wł." : "Wył."; font.family: KTheme.font; font.pixelSize: 13
                                   color: NightLight.wanted ? "white" : KTheme.subtext }
                            MouseArea { id: nla; anchors.fill: parent; hoverEnabled: true; onClicked: NightLight.toggle() }
                        }
                        Rectangle {
                            visible: NightLight.available
                            width: parent.width; height: 30; color: nls.containsMouse ? KTheme.hover : KTheme.surfaceAlt
                            Text { anchors.centerIn: parent; text: "Ustawienia wyświetlacza"; font.family: KTheme.font; font.pixelSize: 13; color: KTheme.text }
                            MouseArea { id: nls; anchors.fill: parent; hoverEnabled: true; onClicked: { shell.hideTrayPanel(); shell.openSettings("display") } }
                        }
                    }
                    // układ klawiatury
                    Column {
                        visible: shell.trayPanel === "layout"
                        width: parent.width; spacing: 4
                        Text { text: "Układ klawiatury: " + shell.layoutCode; font.family: KTheme.font; font.pixelSize: 16; font.bold: true; color: KTheme.text }
                        Text { text: "Przełączanie: " + ({ alt_shift: "Alt+Shift", ctrl_shift: "Ctrl+Shift", win_space: "Super+Spacja", caps: "Caps Lock" }[SystemConfig.layoutToggle] || "–")
                               font.family: KTheme.font; font.pixelSize: 14; color: KTheme.subtext }
                        Item { width: 1; height: 4 }
                        Rectangle {
                            width: parent.width; height: 30; color: ks.containsMouse ? KTheme.hover : KTheme.surfaceAlt
                            Text { anchors.centerIn: parent; text: "Ustawienia klawiatury"; font.family: KTheme.font; font.pixelSize: 13; color: KTheme.text }
                            MouseArea { id: ks; anchors.fill: parent; hoverEnabled: true; onClicked: { shell.hideTrayPanel(); shell.openSettings("keyboard") } }
                        }
                    }
                    // bateria
                    Column {
                        visible: shell.trayPanel === "battery"
                        width: parent.width; spacing: 4
                        Text { visible: SysStatus.hasBattery; text: "Bateria: " + SysStatus.batteryPercent + "%"; font.family: KTheme.font; font.pixelSize: 16; font.bold: true; color: KTheme.text }
                        Text { visible: SysStatus.hasBattery; text: SysStatus.charging ? "Ładowanie / zasilanie sieciowe" : "Na baterii"; font.family: KTheme.font; font.pixelSize: 14; color: KTheme.subtext }
                        // tryb zasilania (power-profiles-daemon / tuned-ppd)
                        Item { visible: SysStatus.hasBattery && PowerProfiles.available; width: 1; height: 8 }
                        Text { visible: PowerProfiles.available; text: "Tryb zasilania"; font.family: KTheme.font; font.pixelSize: 16; font.bold: true; color: KTheme.text }
                        Repeater {
                            model: PowerProfiles.available ? PowerProfiles.profiles : []
                            Rectangle {
                                id: pp
                                required property string modelData
                                readonly property bool cur: PowerProfiles.active === modelData
                                width: parent.width; height: 34
                                color: cur ? KTheme.accent : ppa.containsMouse ? KTheme.hover : KTheme.surfaceAlt
                                opacity: PowerProfiles.busy && !cur ? 0.6 : 1
                                Text { x: 12; anchors.verticalCenter: parent.verticalCenter; text: PowerProfiles.label(pp.modelData)
                                       font.family: KTheme.font; font.pixelSize: 13; color: pp.cur ? "white" : KTheme.text }
                                MouseArea { id: ppa; anchors.fill: parent; hoverEnabled: true; enabled: !PowerProfiles.busy
                                            onClicked: PowerProfiles.setActive(pp.modelData) }
                            }
                        }
                        Text { visible: PowerProfiles.available; width: parent.width; wrapMode: Text.WordWrap
                               text: PowerProfiles.degraded ? PowerProfiles.degradedText(PowerProfiles.degraded) : PowerProfiles.description(PowerProfiles.active)
                               font.family: KTheme.font; font.pixelSize: 12; color: PowerProfiles.degraded ? KTheme.danger : KTheme.subtext }
                        // programy, które wstrzymują automatyczną blokadę ekranu (np. odtwarzane wideo)
                        Item { visible: inhibitText.visible; width: 1; height: 8 }
                        Text { id: inhibitText; visible: SystemConfig.lockMinutes > 0 && shell.idleInhibitors.length > 0
                               width: parent.width; wrapMode: Text.WordWrap
                               text: "Automatyczna blokada wstrzymana: " + shell.idleInhibitors.join(", ")
                               font.family: KTheme.font; font.pixelSize: 12; color: KTheme.subtext }
                    }
                }
            }
            Rectangle {
                id: taskMenu
                z: 100002
                visible: shell.taskMenuEntry !== null
                readonly property var entry: shell.taskMenuEntry
                readonly property var ws: entry ? entry.windows : []
                readonly property var items: buildItems()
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
                width: 260
                height: menuCol.height + 8
                x: Math.max(0, Math.min(shell.width - width, shell.taskMenuX - width / 2))
                y: shell.height - KTheme.taskbarHeight - height - 2
                color: KTheme.surface
                border.color: KTheme.outline
                Column {
                    id: menuCol
                    y: 4
                    width: parent.width
                    Repeater {
                        model: taskMenu.items
                        delegate: Item {
                            id: mi
                            required property var modelData
                            readonly property bool sep: modelData.kind === "sep"
                            width: menuCol.width
                            height: sep ? 9 : 32
                            Rectangle {
                                visible: mi.sep
                                anchors.centerIn: parent
                                width: parent.width - 16; height: 1; color: KTheme.line
                            }
                            Rectangle {
                                visible: !mi.sep
                                anchors.fill: parent
                                color: miArea.containsMouse ? KTheme.hover : "transparent"
                            }
                            Image {
                                visible: mi.modelData.kind === "window"
                                x: 10; anchors.verticalCenter: parent.verticalCenter
                                width: 16; height: 16
                                sourceSize: Qt.size(16, 16)
                                source: mi.modelData.kind === "window" ? KTheme.icon(taskMenu.entry.icon || "application-x-executable") : ""
                            }
                            Text {
                                visible: !mi.sep
                                x: mi.modelData.kind === "window" ? 34 : 14
                                width: parent.width - x - 10
                                anchors.verticalCenter: parent.verticalCenter
                                elide: Text.ElideRight
                                text: mi.modelData.label || ""
                                font.family: KTheme.font; font.pixelSize: 14
                                font.bold: mi.modelData.kind === "window" && mi.modelData.win === shell.activeWindow
                                color: KTheme.text
                            }
                            MouseArea {
                                id: miArea
                                anchors.fill: parent
                                enabled: !mi.sep
                                hoverEnabled: true
                                onClicked: taskMenu.run(mi.modelData)
                            }
                        }
                    }
                }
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
                                          ? SystemConfig.startScale / Math.max(0.5, Screen.devicePixelRatio) : 1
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

            // klawiatura ekranowa – nad ekranem blokady (hasło w trybie tabletu)
            OnScreenKeyboard {
                id: osk
                shell: shell
                z: 920000
                shown: shell.oskShown
                onHideRequested: shell.oskHide()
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
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: 12
                spacing: 8
                Repeater {
                    model: toastModel
                    delegate: Rectangle {
                        id: toast
                        required property int index
                        required property int nid
                        required property string app
                        required property string icon
                        required property string summary
                        required property string body
                        required property int timeout
                        required property double stamp
                        width: 340
                        height: Math.max(64, toastCol.implicitHeight + 20)
                        color: KTheme.overlay
                        border.color: KTheme.accent
                        border.width: 2
                        Image {
                            x: 12; y: 12; width: 40; height: 40
                            sourceSize: Qt.size(40, 40)
                            visible: toast.icon !== ""
                            source: toast.icon !== "" ? KTheme.icon(toast.icon) : ""
                        }
                        Column {
                            id: toastCol
                            x: toast.icon !== "" ? 64 : 14
                            y: 10
                            width: parent.width - x - 12
                            spacing: 3
                            Text { width: parent.width; elide: Text.ElideRight; text: toast.summary; color: KTheme.text
                                   font.family: KTheme.font; font.pixelSize: 15; font.bold: true }
                            Text { width: parent.width; visible: text !== ""; text: toast.body; color: KTheme.subtext
                                   textFormat: Text.StyledText; wrapMode: Text.Wrap; maximumLineCount: 4; elide: Text.ElideRight
                                   font.family: KTheme.font; font.pixelSize: 13 }
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: { Notifications.dismiss(toast.nid, 2); toastModel.remove(toast.index) }
                        }
                        Timer {
                            // timeout < 0: domyślnie 6 s; 0: dłużej (nie ma obsługi „stałych” dymków)
                            interval: toast.timeout > 0 ? toast.timeout : toast.timeout === 0 ? 15000 : 6000
                            running: true
                            onTriggered: { Notifications.dismiss(toast.nid, 1); toastModel.remove(toast.index) }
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
                readonly property int profileIndex: PowerProfiles.profiles.indexOf(PowerProfiles.active)
                readonly property real level: profile ? (profileIndex + 1) / Math.max(1, PowerProfiles.profiles.length)
                                              : shell.osdKind === "brightness" ? SysStatus.brightness
                                              : SysStatus.muted ? 0 : SysStatus.volume
                Text {
                    x: 14; y: 8
                    text: osd.profile ? "Tryb zasilania" : shell.osdKind === "brightness" ? "Jasność" : SysStatus.muted ? "Głośność: wyciszona" : "Głośność"
                    color: KTheme.text; font.family: KTheme.font; font.pixelSize: 13
                }
                Text {
                    anchors.right: parent.right; anchors.rightMargin: 14; y: 8
                    text: osd.profile ? PowerProfiles.label(PowerProfiles.active) : Math.round(osd.level * 100) + "%"
                    color: KTheme.text; font.family: KTheme.font; font.pixelSize: 13
                }
                Rectangle { x: 14; y: 40; width: parent.width - 28; height: 6; color: KTheme.track }
                Rectangle { x: 14; y: 40; width: (parent.width - 28) * osd.level; height: 6; color: KTheme.accent }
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
