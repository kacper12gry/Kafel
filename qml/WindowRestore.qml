import QtQuick
import Kafel.Core

// Przywracanie okien po zalogowaniu (Ustawienia → Autostart). W trakcie sesji zapisujemy otwarte programy i układ ich
// okien; po zalogowaniu Kafel uruchamia te programy i ustawia ich nowe okna tak, jak stały. Otwarte pliki i karty
// odtwarza sam program, jeśli to potrafi.
//
// Uruchamiamy tylko programy z menu, raz na każdy dawny proces: program, który miał kilka okien w jednym procesie
// (przeglądarka), otwiera je sam albo zostaje z jednym.
QtObject {
    id: restore
    property var shell
    readonly property bool on: SystemConfig.restoreWindows && Launcher.session && Launcher.environment("KAFEL_SAFE_POWER") !== "1"

    // ---------- zapis ----------
    // Trwa koniec sesji: okna znikają jedno po drugim, a zapisany ma zostać układ sprzed ich zamykania
    property bool held: false
    property bool settling: false        // zaraz po przywróceniu: bez zapisu (patrz SessionStore::take)
    readonly property var top: shell.windows.filter(w => w.placed && !w.parentChrome && !w.removed && w.desktopId !== "")
    // zmiana czegokolwiek z zapisu poza tytułem (terminal potrafi zmieniać tytuł co chwilę)
    readonly property string layout: on ? JSON.stringify([shell.currentWorkspace, top.map(w => describe(w))]) : ""
    onLayoutChanged: if (on) saveTimer.restart()
    onOnChanged: if (!on) { saveTimer.stop(); SessionStore.clear() } else saveTimer.restart()
    onSettlingChanged: if (!settling) saveTimer.restart()

    function describe(w) {
        var m = w.mode, z = w.zone, g = w.normalGeometry
        if (m === "fullscreen") { m = w.fsReturnMode; z = w.fsReturnZone }
        if (w.tabletPrevMode !== "" && m === "maximized") { m = w.tabletPrevMode; z = w.tabletPrevZone }
        return { app: w.desktopId, mode: m === "fullscreen" ? "normal" : m, zone: m === "tiled" ? z : "", minimized: w.minimized,
                 workspace: w.workspace, screen: w.host ? w.host.screenName : "", resizable: w.isResizable, order: w.z, pid: w.pid,
                 x: g.x, y: g.y, w: g.width, h: g.height }
    }
    function save() {
        saveTimer.stop()
        if (!on) return
        var seen = ({})
        // sam skrót tytułu: rozróżnia okna jednego programu, a nazwy stron i dokumentów nie zostają na dysku
        var list = top.map(w => Object.assign(describe(w), { title: Qt.md5(w.title) })).sort((a, b) => a.order - b.order)
        list.forEach(r => { var k = r.app + "\n" + r.pid; r.launch = !seen[k]; seen[k] = true; delete r.pid })
        list = pending.concat(list).slice(-40)       // programy, które jeszcze nie zdążyły się otworzyć
        list.forEach((r, i) => r.order = i)
        if (list.length) SessionStore.save({ version: 1, workspace: shell.currentWorkspace, windows: list })
        else SessionStore.clear()
    }
    // początek końca sesji: układ sprzed zamykania okien, potem bez zapisu
    function hold() { if (!held) { save(); held = true } }
    function release() { if (held) { held = false; saveTimer.restart() } }

    property Timer saveTimer: Timer { interval: 2000; onTriggered: if (!restore.held && !restore.settling) restore.save() }
    property Connections shutdown: Connections {
        target: SessionStore
        function onShutdownStarting(active) { if (active) restore.hold(); else restore.release() }
    }
    property Connections power: Connections {
        target: Launcher
        function onPowerFailed(message) { restore.release() }
    }

    // ---------- przywracanie ----------
    property var pending: []             // zapisane okna, na które jeszcze czekamy
    property var queue: []               // programy do uruchomienia
    readonly property bool waiting: pending.length > 0
    property var lastTop: null           // okno, które na wierzch dało samo przywracanie

    function begin() {
        if (!on) return
        var s = SessionStore.take()
        var list = (s.windows || []).filter(r => r && r.app && Apps.contains(r.app)).slice(0, 40)
        if (!list.length) return
        settling = true
        settleTimer.start()
        pending = list
        queue = list.filter(r => r.launch && !Launcher.autostarted(r.app)).map(r => r.app)
        console.info("kafel: przywracanie okien:", list.length, "programów do uruchomienia:", queue.length)
        shell.startOpen = false
        shell.currentWorkspace = Math.max(0, Math.min(shell.workspaceCount - 1, Number(s.workspace) || 0))
        giveUp.start()
        next()
    }
    function next() {
        if (!queue.length) return
        var app = queue[0]
        queue = queue.slice(1)
        if (!Launcher.launch(app, false)) pending = pending.filter(r => r.app !== app)
        if (queue.length) launchTimer.start()
    }
    // po kolei, żeby start wielu programów naraz nie zatkał dysku i procesora
    property Timer launchTimer: Timer { interval: 250; onTriggered: restore.next() }
    property Timer settleTimer: Timer { interval: 20000; onTriggered: restore.settling = false }
    property Timer giveUp: Timer { interval: 90000; onTriggered: { restore.pending = []; restore.lastTop = null } }

    // Zapis pasujący do nowego okna albo null. Okno o stałym rozmiarze pasuje tylko do takiego samego – inaczej obrazek
    // powitalny (GIMP, LibreOffice) zabrałby miejsce okna głównego.
    function take(chrome) {
        if (!waiting || chrome.parentChrome) return null
        var fit = pending.filter(r => r.app === chrome.desktopId && r.resizable === chrome.isResizable)
        if (!fit.length) return null
        var title = Qt.md5(chrome.title)
        var rec = fit.find(r => r.title === title) || fit[0]
        pending = pending.filter(r => r !== rec)
        return rec
    }
    // Kolejność okien jak przed wylogowaniem. Gdy użytkownik zajął się już czymś innym, jego okno zostaje na wierzchu.
    function arrange(chrome, rec) {
        chrome.restoreOrder = rec.order
        var cur = shell.lastOnWorkspace(shell.focusHistory.filter(w => w !== chrome && !w.minimized && !w.awaitingRestore), shell.currentWorkspace)
        if (rec.minimized || (cur && cur !== lastTop)) return
        var list = shell.windows.filter(w => w.restoreOrder >= 0 && !w.minimized).sort((a, b) => a.restoreOrder - b.restoreOrder)
        list.forEach(w => shell.raise(w))
        shell.focusHistory = shell.focusHistory.filter(w => list.indexOf(w) < 0).concat(list)
        lastTop = shell.lastOnWorkspace(list, shell.currentWorkspace)
        if (lastTop && !shell.startOpen && !shell.locked) shell.activate(lastTop)
    }
}
