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
    // Okna z panelu laptopa zgaszonego przez zamkniętą pokrywę wracają na niego po jej otwarciu
    property var panelWindows: []
    Connections {
        target: Displays
        function onPanelLeaving(name) { shell.panelWindows = shell.windows.filter(w => w.host && w.host.screenName === name) }
        function onPanelBack(name) { panelReturn.panel = name; panelReturn.restart() }
    }
    Timer {
        id: panelReturn
        property string panel
        interval: 300        // po zamianie gospodarzy (swapHosts) i powstaniu okna drugiego ekranu
        onTriggered: {
            const h = shell.hostNamed(panel), back = shell.panelWindows
            shell.panelWindows = []
            if (h) back.filter(w => shell.windows.indexOf(w) >= 0 && !w.parentChrome && w.host !== h).forEach(w => shell.moveToHost(w, h))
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
        var w = frontWindow
        return w && !w.minimized ? rootOf(w) : null
    }
    property bool windowListOpen: false
    function toggleTabletMode() { SystemConfig.setTabletMode(tabletMode ? "off" : "on") }
    onTabletModeChanged: {
        windowListOpen = false
        toast(tabletMode ? qsTr("Tryb tabletu") : qsTr("Tryb pulpitu"),
              tabletMode ? qsTr("Programy na całym ekranie, jeden na raz. Lista okien: przeciągnij od lewej krawędzi.")
                         : qsTr("Okna wracają na pulpit."))
    }
    // Brak widocznego okna w trybie tabletu: ekran Start (jak „ekran główny” telefonu)
    function tabletHomeIfEmpty() {
        if (!tabletMode || locked) return
        var w = frontWindow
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
    // Zamknięty Start, okno Uruchom, schowek, menu zasilania…: gdy nic w powłoce nie trzyma klawiatury, wraca ona do
    // aktywnego okna (inaczej wygląda ono na aktywne, a pisanie zaczyna działać dopiero po kliknięciu).
    function returnKeyboard() {
        var w = activeWindow
        if (locked || startOpen || popupGrab.active || passwordShown || (!desktopFocused && (!w || w.minimized))) return
        var idle = !activeFocusItem || activeFocusItem === contentItem
        for (var i = activeFocusItem; i && !idle; i = i.parent) idle = i === startScreen
        if (!idle) return
        // powłoka straciła klawiaturę, bo kliknięto na innym ekranie: nie odbieramy jej temu, co kliknięto
        const other = shell.active ? null : hosts.find(h => h !== shell && h.active)
        if (other && (desktopFocused || w.host !== other)) return
        if (desktopFocused) { desktopLayer.takeFocusIfFree(); return }
        if (w.host && !w.host.active) w.host.requestActivate()
        w.takeFocus()
    }
    onActiveFocusItemChanged: Qt.callLater(returnKeyboard)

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
        ShellKeys.setCursor(clientCursorShown || InputCapture.active ? Qt.BlankCursor : effectiveCursor)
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
    readonly property string avatarSource: settings.avatar ? KTheme.fileUrl(settings.avatar) : Accounts.me.icon
    Connections {
        target: Accounts
        function onIconChanged() { if (shell.settings.avatar) shell.setSetting("avatar", "") }
        function onFinished(op, ok, message) { if (!ok) shell.toast(op === "switch" ? qsTr("Nie udało się przełączyć użytkownika") : qsTr("Obraz konta"), message) }
    }
    property var groups: []

    // obszar dla okien (nad paskiem zadań). Klawiatura ekranowa go nie zmniejsza – okna zachowują rozmiar, a ekran
    // przesuwa się nad klawiaturę (oskPan); panele powłoki mieszczą się w visibleArea (nad klawiaturą).
    readonly property rect workArea: Qt.rect(0, 0, width, height - KTheme.taskbarHeight)
    readonly property rect visibleArea: Qt.rect(0, 0, width, height - Math.max(KTheme.taskbarHeight, oskShown ? osk.height : 0))

    // --- klawiatura ekranowa (OskControl) ---
    OskControl { id: oskControl; shell: shell; osk: osk; oskHandle: oskHandle }
    readonly property alias oskShown: oskControl.oskShown
    readonly property alias oskHeight: oskControl.oskHeight
    readonly property alias oskTop: oskControl.oskTop
    readonly property alias oskPan: oskControl.oskPan
    readonly property alias shellFieldFocused: oskControl.shellFieldFocused
    function oskShow(auto) { oskControl.oskShow(auto) }
    function oskHide() { oskControl.oskHide() }

    // Ekran Start w pełni zasłania pulpit – nie rysujemy tego, czego nie widać (tapeta, okna, pasek).
    // Klienci pod spodem nie dostają wtedy sygnałów klatek i sami ograniczają rysowanie.
    readonly property bool desktopCovered: locked || (startOpen && startScreen.opacity >= 1 && startScreen.scale <= 1)
    // pulpity wirtualne: każde okno należy do jednego; widoczne i aktywne są tylko okna bieżącego
    property int currentWorkspace: 0
    property point lensOrigin             // środek lupy (Magnifier)
    readonly property alias magnifier: magnifier
    Magnifier { id: magnifier; shell: shell }
    readonly property int workspaceCount: SystemConfig.workspaces
    // Kolor akcentu: ustawienia systemu (system.json) – ten sam dla powłoki, Ustawień, GTK, Qt i KDE.
    // Zmienia go panel Personalizuj albo aplikacja Ustawienia; powłoka tylko podąża.
    // tryb i akcent dla Kafel.Ui (KTheme bierze z nich kolory paneli)
    Binding { target: Style; property: "accent"; value: SystemConfig.accent }
    Binding { target: Style; property: "font"; value: SystemConfig.look.font || "Noto Sans" }
    Binding { target: KTheme; property: "iconTheme"; value: SystemConfig.iconTheme }
    Binding { target: Style; property: "dark"; value: SystemConfig.scheme === "dark" }
    Binding { target: Style; property: "highContrast"; value: SystemConfig.accessibility.contrast }
    Binding { target: Style; property: "reduceMotion"; value: SystemConfig.accessibility.reduceMotion }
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
    readonly property var frontWindow: lastOnWorkspace(focusHistory, currentWorkspace)
    // kliknięty pulpit (pliki, DesktopLayer): klawiatura jest przy nim, żadne okno nie jest aktywne
    property bool desktopFocused: false
    onDesktopFocusedChanged: if (desktopFocused) popupGrab.dismissAll()
    readonly property var activeWindow: desktopFocused ? null : frontWindow
    readonly property alias desktopLayer: desktopLayer
    // aktywne okno na pełnym ekranie (film, gra): pasek zadań nie może go przykrywać
    readonly property bool fullscreenActive: !!frontWindow && frontWindow.fullscreen && !frontWindow.minimized && !startOpen
                                             && frontWindow.host === shell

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

    // --- pasek zadań (TaskItems) ---
    TaskItems { id: tasks; shell: shell }
    readonly property alias taskItems: tasks.taskItems
    readonly property alias badges: tasks.badges
    function isTaskPinned(id) { return tasks.isTaskPinned(id) }
    function pinToTaskbar(id) { tasks.pinToTaskbar(id) }
    function unpinFromTaskbar(id) { tasks.unpinFromTaskbar(id) }
    function reorderTask(key, toIndex) { tasks.reorderTask(key, toIndex) }
    function moveTask(key, delta) { tasks.moveTask(key, delta) }
    function taskClick(entry) { tasks.taskClick(entry) }
    function newInstance(entry) { tasks.newInstance(entry) }
    function closeAll(entry) { tasks.closeAll(entry) }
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

    // --- przywracanie okien po zalogowaniu ---
    readonly property alias restorer: windowRestore
    WindowRestore { id: windowRestore; shell: shell }
    BackgroundApps { shell: shell }
    Jobs { id: jobs; shell: shell }
    readonly property alias jobProgress: jobs.progress      // -1 = żaden program nie zgłasza długiej operacji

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
        splash.finish()
        // trwa przywracanie: czyje to okno, wiadomo dopiero przy pierwszej zawartości (WindowChrome.appear)
        if (windowRestore.waiting && !parent) {
            chrome.awaitingRestore = true
            focusHistory = [chrome].concat(focusHistory)
            return
        }
        startOpen = false
        activate(chrome)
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
        if (taskMenuEntry && taskMenuEntry.windows.indexOf(chrome) >= 0) hideTaskMenu()      // menu wskazuje okna, których już nie ma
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
    property bool activating: false
    function activate(chrome) {
        if (!chrome)
            return
        windowListOpen = false
        desktopFocused = false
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
        // klawiatura zostaje przy oknie hasła albo parowania; za blokadą okno dostanie ją dopiero po odblokowaniu
        if (!locked && !passwordOwnsKeyboard() && !pairingDialog.ownsKeyboard() && !locationDialog.ownsKeyboard() && !shortcutAsk.ownsKeyboard()) {
            // klawiatura trafia do okna Qt z fokusem: okno programu na innym ekranie – fokus na tamto okno powłoki
            if (chrome.host && !chrome.host.active) chrome.host.requestActivate()
            activating = true
            chrome.takeFocus()
            activating = false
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
        popupGrab.dismissAll()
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
        var w = frontWindow             // na pulpicie bez okien klawiatura zostaje przy plikach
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
    onLockedChanged: if (locked) { KeyAssist.pointerMode = false; popupGrab.dismissAll(); takeKeyboard() }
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

    // --- czytnik ekranu ---
    Narrator {
        id: narrator
        shell: shell; switcher: switcher; startScreen: startScreen; powerMenu: powerMenu; runDialog: runDialog; clipboardPanel: clipboardPanel
        lockScreen: lockScreen; taskManager: taskManager; charms: charms; trayFlyout: trayFlyout; osd: osd; notes: notes; authDialog: authDialog; diskPrompt: diskPrompt
        dialogs: [authDialog.card, diskPrompt.card, pairingDialog.card, locationDialog.card, shortcutAsk.card, recordPanel.card, consentDialog, shareDialog, hungDialog, sessionEnd]
    }
    Binding { target: ScreenReader; property: "secret"; value: shell.locked || shell.passwordShown }

    // --- stan dla testów ---
    WmState {
        shell: shell; authDialog: authDialog; batteryWatch: batteryWatch; clientCursor: clientCursor; clipboardPanel: clipboardPanel; consentDialog: consentDialog; diskPrompt: diskPrompt; locationDialog: locationDialog
        mouseTracker: mouseTracker; osk: osk; pairingDialog: pairingDialog; popupGrab: popupGrab; powerMenu: powerMenu; recordPanel: recordPanel; runDialog: runDialog
        screenPicker: screenPicker; sessionEnd: sessionEnd; shortcutAsk: shortcutAsk; startScreen: startScreen; taskbar: taskbar; trayFlyout: trayFlyout
        notes: notes; lockScreen: lockScreen; taskManager: taskManager; oskControl: oskControl; inputPopups: inputPopups; idleControl: idleControl
    }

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
        if (!Launcher.launch(id)) splash.finish()       // powód pokaże powiadomienie (Launcher.launchFailed)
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
    onStartOpenChanged: if (startOpen) { popupGrab.dismissAll(); windowListOpen = false; refreshThumbnails(); takeKeyboard(); Search.refreshFiles(300) } else Qt.callLater(returnKeyboard)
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
        else if (desktopFocused && !locked && !startOpen) desktopLayer.takeFocusIfFree()
    }
    readonly property bool passwordShown: authDialog.opened || diskPrompt.opened || pairingDialog.opened || locationDialog.opened || shortcutAsk.opened

    // --- blokada ekranu ---
    property bool locked: false
    property double lockedAt: 0
    function lock() {
        if (locked) return
        if (!Authenticator.available) {
            toast(qsTr("Blokada ekranu niedostępna"), qsTr("Brak PAM – nie można zweryfikować hasła, więc ekran nie zostanie zablokowany."))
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
        screenPicker.cancel(); windowListOpen = false
        locked = true
        lockedAt = Date.now()
        // żadne okno nie dostaje klawiszy, dopóki ekran jest zablokowany
        seatFocus.clear()
    }
    // Ostatnia zapora: skądkolwiek okno dostałoby klawiaturę za blokadą (nowe okno, menu, zamknięcie innego), od razu ją
    // traci – inaczej hasło z ekranu blokady trafiłoby do programu. Fokus w powłoce trzyma LockScreen.holdKeyboard().
    readonly property alias seatFocus: seatFocus
    SeatFocus {
        id: seatFocus
        compositor: shell.compositor
        onSurfaceChanged: {
            if (!surface) return
            if (shell.locked) {
                console.warn("kafel: okno za blokadą próbowało przejąć klawiaturę")
                clear()
                return
            }
            // Kliknięte okno jest aktywne od razu. Potwierdzenie programu (toplevel.activated) przychodzi później,
            // a do tego czasu za aktywne uchodziło poprzednie i powłoka oddawała mu klawiaturę.
            if (shell.activating) return
            const w = shell.windows.find(x => x.xdgSurface && x.xdgSurface.surface === surface)
            if (w && w !== shell.activeWindow) shell.activate(w)
        }
    }
    function unlock() {
        if (!locked) return
        locked = false
        ShellKeys.resetIdle()
        if (activeWindow && !activeWindow.minimized) activate(activeWindow)      // zminimalizowane zostaje zminimalizowane
        else if (desktopFocused) desktopLayer.takeFocusIfFree()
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
    // --- uśpienie, blokada i wygaszanie po bezczynności (IdleControl) ---
    IdleControl { id: idleControl; shell: shell; powerMenu: powerMenu; lockScreen: lockScreen }
    function sleepNow(kind, interactive) { idleControl.sleepNow(kind, interactive) }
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
        if (Recorder.state !== "") names.push(qsTr("Nagrywanie ekranu"))
        return names
    }

    // --- powiadomienia (Notes) ---
    readonly property alias notificationHistory: notes.notificationHistory
    property alias unread: notes.unread
    readonly property alias noteCenter: notes
    readonly property alias dnd: notes.dnd
    function setDnd(on) { notes.setDnd(on) }
    function dropHistory(i) { notes.dropHistory(i) }
    function clearHistory() { notes.clearHistory() }
    function toast(summary, body, urgent, actions, handler) { return notes.toast(summary, body, urgent, actions, handler) }
    function closeToast(nid) { notes.closeToast(nid) }
    Connections {       // VPN włączany w panelu sieci
        target: Network
        function onFinished(ok, message) { shell.toast(ok ? qsTr("Sieć") : qsTr("Błąd sieci"), message, !ok) }
        function onPasswordNeeded() { shell.openSettings("network") }
    }

    Connections {
        target: UpdateWatch
        function onAvailable(packages, security, apps) {
            const parts = []
            if (packages) parts.push(qsTr("%n pakiet", "", packages) + (security ? " (" + qsTr("poprawki bezpieczeństwa: ") + security + ")" : ""))
            if (apps) parts.push(qsTr("programy z Flatpaka: ") + apps)
            shell.toast(qsTr("Są aktualizacje"), parts.join(", "), false, [{ key: "show", label: qsTr("Pokaż") }], () => shell.openSettings("updates"))
        }
    }

    GestureActions { shell: shell; charms: charms; startScreen: startScreen; edgeHint: edgeHint }

    // --- udostępnianie ekranu: zgoda, odmowy, wskaźnik ---
    property string consentExe: ""
    Connections {
        target: shell.screencast
        function onConsentRequested(exe) { shell.consentExe = exe; consentDialog.open = true }
        function onCaptureDenied(exe) {
            shell.toast(qsTr("Zablokowano przechwytywanie ekranu"),
                        qsTr("Program „%1” próbował nagrać ekran. Zezwól w Ustawieniach → Udostępnianie ekranu.").arg(exe))
        }
    }
    readonly property bool screenSharing: (screencast ? screencast.capturing : false) || ScreenCastPortal.capturing
    readonly property string screenSharingBy: [screencast ? screencast.capturingBy : "", ScreenCastPortal.capturingBy].filter(n => n !== "").join(", ")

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
    readonly property bool shareControl: shareDialog.control
    readonly property var shareCard: shareDialog
    readonly property var shareTarget: shareDialog.selected
    Binding { target: GlobalShortcuts; property: "blocked"; value: shell.locked || shell.passwordShown }
    Binding { target: Recorder; property: "blocked"; value: shell.locked }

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
                if (now - w.pingSent > 12000 && !w.unresponsive) { w.unresponsive = true; w.hungDismissed = false }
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
        // przeciągane okno stoi pod kursorem: przesunięta na chwilę warstwa odrzuciłaby je w bok
        if (windows.some(w => w.interactiveMove)) return
        wsSlide.dir = dir
        wsSlide.restart()
    }
    SequentialAnimation {
        id: wsSlide
        property int dir: 1
        ScriptAction { script: { wsShift.x = wsSlide.dir * 160; primaryLayer.opacity = 0.2 } }
        ParallelAnimation {
            NumberAnimation { target: wsShift; property: "x"; to: 0; duration: Style.ms(220); easing.type: Easing.OutCubic }
            NumberAnimation { target: primaryLayer; property: "opacity"; to: 1; duration: Style.ms(220) }
        }
    }

    // --- zrzut ekranu ---
    // Print (ekran z kursorem), Alt+Print (aktywne okno), Shift+Print (obszar) – plik w Obrazy/Zrzuty ekranu i schowek
    function screenshot(windowOnly) { Screenshots.captureToFile(windowOnly) }
    Connections {
        target: Screenshots
        function onSaved(path, ok) {
            if (ok) toast(qsTr("Zapisano zrzut ekranu"), qsTr("%1 – także w schowku").arg(path))
            else toast(qsTr("Nie udało się zrobić zrzutu ekranu"), path)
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
    property var desktopMenuFiles: null        // menu plików (DesktopFiles.menuWanted); null = tapeta bez plików
    function showDesktopMenu(x, y, files) { hideTaskMenu(); hideTrayPanel(); hideWindowMenu(); desktopMenuFiles = files || null; desktopMenuPos = Qt.point(x, y); desktopMenuOpen = true }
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
    function menuOfActive() {                  // z klawiatury: w rogu okna, od razu z pierwszą pozycją
        const w = activeWindow
        if (windowMenuChrome) { hideWindowMenu(); return }
        if (!w || w.minimized || startOpen || fullscreenActive) return
        const p = w.mapToItem((w.host || shell).contentRoot, 0, w.grabHeight)
        showWindowMenu(w, Math.max(0, p.x), Math.max(0, p.y))
        windowMenu.key("Down")
    }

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
    // Esc zamyka nakładki powłoki (klawiatura zostaje przy programie, więc same jej nie dostają); okno hasła obsługuje go samo
    Binding { target: ShellKeys; property: "escapeCloses"
              value: !shell.locked && !shell.passwordShown && (charms.opened || charms.pane !== "" || shell.trayPanel !== "" || shell.taskMenuEntry !== null
                                       || shell.desktopMenuOpen || shell.windowMenuChrome !== null || shell.windowListOpen
                                       || screenPicker.active || recordPanel.count > 0
                                       || shareDialog.visible || consentDialog.visible || hungDialog.visible) }
    readonly property var openMenu: locked || passwordShown ? null : [windowMenu, desktopMenu, trayMenu, taskMenu].find(m => m.visible) || null
    Binding { target: ShellKeys; property: "menuOpen"; value: shell.openMenu !== null }
    function closeOverlays() {
        charms.close(); charms.pane = ""; windowListOpen = false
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
        function onFailed(message) { shell.toast(qsTr("Tryb zasilania"), message) }
    }
    Connections {
        target: InputMethods
        function onFailed(label) { shell.toast(qsTr("Metoda wprowadzania nie działa"), qsTr("%1 kończy się zaraz po uruchomieniu.").arg(label), true) }
    }
    function showOsd(kind) {
        if (kind === "brightness" && !SysStatus.hasBrightness) return
        if ((kind === "volume" && !Audio.sink) || (kind === "mic" && !Audio.source)) return
        if (kind === "media" && !Media.available) return
        osdKind = kind
        osdHide.restart()
    }

    ShortcutActions { shell: shell; charms: charms; runDialog: runDialog; clipboardPanel: clipboardPanel; taskbar: taskbar; taskManager: taskManager; recordPanel: recordPanel; screenPicker: screenPicker; narrator: narrator
                      dialogs: [shareDialog, consentDialog, hungDialog] }

    SelfTest { id: selfTest; shell: shell; consentDialog: consentDialog; runDialog: runDialog }

    Component.onCompleted: {
        Screenshots.shell = shell                  // rdzeń zrzutów (src/screenshots.*)
        // testy na Xvfb z kilkoma monitorami: okno powłoki na ekranie głównym, nie na całym ekranie X
        if (Displays.count > 1 && Launcher.nested) Displays.place(shell, "")
        selfTest.startSelftest()
        loadState()
        startOpen = !settings.bootToDesktop
        // Kafel padł przy zablokowanym ekranie: wraca zablokowany, zanim pokaże pierwszą klatkę. Bez PAM nie da się – koniec sesji.
        if (Recovery.active && Recovery.wasLocked) { lock(); if (!locked) Launcher.power("logout") }
    }

    // --- warstwy ---
    Item {
        id: root
        anchors.fill: parent
        readonly property var shellWindow: shell      // w ShareFrame „shell” to jego własna właściwość
        transform: Scale { origin.x: shell.lensOrigin.x; origin.y: shell.lensOrigin.y; xScale: magnifier.level; yScale: magnifier.level }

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
                visible: wanted && !InputCapture.active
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

            DesktopLayer { id: desktopLayer; shell: shell }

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
                    Behavior on opacity { NumberAnimation { duration: Style.ms(120) } }
                    Behavior on x { enabled: snapPreview.visible; NumberAnimation { duration: Style.ms(140); easing.type: Easing.OutCubic } }
                    Behavior on y { enabled: snapPreview.visible; NumberAnimation { duration: Style.ms(140); easing.type: Easing.OutCubic } }
                    Behavior on width { enabled: snapPreview.visible; NumberAnimation { duration: Style.ms(140); easing.type: Easing.OutCubic } }
                    Behavior on height { enabled: snapPreview.visible; NumberAnimation { duration: Style.ms(140); easing.type: Easing.OutCubic } }
                }
            }

            WindowMenu { id: windowMenu; shell: shell; home: root }

            DesktopMenu { id: desktopMenu; shell: shell; runDialog: runDialog; recordPanel: recordPanel }

            // zgoda na udostępnianie ekranu
            Dialog {
                id: consentDialog
                property bool open: false
                z: 276000
                visible: open && !shell.locked
                x: (parent.width - width) / 2
                y: parent.height * 0.28
                title: qsTr("Udostępnianie ekranu")
                text: qsTr("Program „%1” chce nagrywać lub udostępniać cały ekran. Cokolwiek jest na nim widoczne – także powiadomienia i hasła – zobaczy odbiorca. Zezwolić?").arg(shell.consentExe)
                buttons: [{ id: "allow", label: qsTr("Zezwól"), kind: "accent" }, { id: "deny", label: qsTr("Odmów") }]
                onClicked: (id) => { consentDialog.open = false; shell.screencast.consent(id === "allow") }
                onRejected: { consentDialog.open = false; shell.screencast.consent(false) }
            }

            ShareFrame { host: shell; shell: root.shellWindow; z: 276000 }

            ShareDialog { id: shareDialog; shell: shell }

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
                title: qsTr("Program nie odpowiada")
                text: w ? qsTr("„%1” przestał reagować. Możesz poczekać albo zakończyć program (niezapisane dane zostaną utracone).").arg(w.title) : ""
                buttons: [{ id: "kill", label: qsTr("Zakończ program"), kind: "danger" }, { id: "wait", label: qsTr("Czekaj") }]
                onClicked: (id) => { var w = hungDialog.w; if (!w) return
                                     if (id === "kill") Launcher.killPid(w.pid); else w.hungDismissed = true }
                onRejected: if (w) w.hungDismissed = true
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
            TaskMenu { id: taskMenu; shell: shell }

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

            LaunchSplash { id: splash; shell: shell }

            WindowSwitcher { id: switcher; shell: shell }

            EdgeHint { id: edgeHint; shell: shell }

            LockScreen {
                id: lockScreen
                shell: shell
                z: 900000
                anchors.fill: parent
            }

            OskHandle { id: oskHandle; shell: shell; osk: osk; control: oskControl }

            // klawiatura ekranowa – nad ekranem blokady (hasło w trybie tabletu)
            OnScreenKeyboard {
                id: osk
                shell: shell
                z: 920000
                shown: shell.oskShown
                onHideRequested: shell.oskHide()
            }

            InputPopups { id: inputPopups; shell: shell; z: 880000 }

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

            Notes { id: notes; shell: shell; z: 260000 }

            Osd { id: osd; shell: shell }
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
