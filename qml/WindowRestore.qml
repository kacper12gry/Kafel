import QtQuick
import Kafel.Core

// Przywracanie okien po zalogowaniu (Ustawienia → Autostart). W trakcie sesji zapisujemy otwarte programy i układ ich
// okien; po zalogowaniu Kafel uruchamia te programy i ustawia ich nowe okna tak, jak stały. Otwarte pliki i karty
// odtwarza sam program, jeśli to potrafi.
//
// Uruchamiamy tylko programy z menu, raz na każdy dawny proces: program, który miał kilka okien w jednym procesie
// (przeglądarka), otwiera je sam albo zostaje z jednym.
//
// Tak samo wracają okna po awarii Kafla w trakcie sesji (Recovery, kafel-guard) – bez względu na to ustawienie. Programy, które
// przeżyły (Qt), łączą się same i poznajemy je po procesie; te, które padły razem z Kaflem, uruchamiamy od nowa.
QtObject {
    id: restore
    property var shell
    readonly property bool on: SystemConfig.restoreWindows && Launcher.session && Launcher.environment("KAFEL_SAFE_POWER") !== "1"

    // ---------- zapis ----------
    // Trwa koniec sesji: okna znikają jedno po drugim, a zapisany ma zostać układ sprzed ich zamykania
    property bool held: false
    property bool settling: false        // zaraz po przywróceniu: bez zapisu (patrz SessionStore::take)
    readonly property bool watching: on || Recovery.guarded
    readonly property var top: shell.windows.filter(w => w.placed && !w.parentChrome && !w.removed)
    readonly property var known: top.filter(w => w.desktopId !== "")
    // zmiana czegokolwiek z zapisu poza tytułem (terminal potrafi zmieniać tytuł co chwilę)
    readonly property string layout: watching ? JSON.stringify([shell.currentWorkspace, top.map(w => describe(w))]) : ""
    onLayoutChanged: {
        if (on) saveTimer.restart()
        if (Recovery.guarded && begun && !crashTimer.running) crashTimer.start()
    }
    onOnChanged: if (!on) { saveTimer.stop(); SessionStore.clear() } else saveTimer.restart()
    onSettlingChanged: if (!settling) saveTimer.restart()

    // Bez mostka obrazu z KDE: w Kaflu to tylko puste okno (patrz Autostart::entries)
    function restorable(app) { return !!app && Apps.contains(app) && app.indexOf("xwaylandvideobridge") < 0 }
    function describe(w) {
        var m = w.mode, z = w.zone, g = w.normalGeometry
        if (m === "fullscreen") { m = w.fsReturnMode; z = w.fsReturnZone }
        if (w.tabletPrevMode !== "" && m === "maximized") { m = w.tabletPrevMode; z = w.tabletPrevZone }
        return { app: w.desktopId, mode: m === "fullscreen" ? "normal" : m, zone: m === "tiled" ? z : "", minimized: w.minimized,
                 workspace: w.workspace, screen: w.host ? w.host.screenName : "", resizable: w.isResizable, order: w.z, pid: w.pid,
                 x: g.x, y: g.y, w: g.width, h: g.height }
    }
    function records(windows) {
        var seen = ({})
        // sam skrót tytułu: rozróżnia okna jednego programu, a nazwy stron i dokumentów nie zostają na dysku
        var list = windows.map(w => Object.assign(describe(w), { title: Qt.md5(w.title) })).sort((a, b) => a.order - b.order)
        list.forEach(r => { var k = r.app + "\n" + r.pid; r.launch = !seen[k]; seen[k] = true })
        return pending.map(r => Object.assign({}, r)).concat(list)       // także programy, które jeszcze nie zdążyły się otworzyć
    }
    function save() {
        saveTimer.stop()
        if (!on) return
        var list = records(known).filter(r => r.app !== "").slice(-40)
        list.forEach((r, i) => { r.order = i; delete r.pid; delete r.start })
        if (list.length) SessionStore.save({ version: 1, workspace: shell.currentWorkspace, windows: list })
        else SessionStore.clear()
    }
    // stan na wypadek awarii: także okna programów spoza menu – mogą ją przeżyć
    function saveForCrash() {
        var list = records(top).slice(-60)
        list.forEach((r, i) => { r.order = i; if (!r.start) r.start = Recovery.startTime(r.pid) })
        Recovery.update({ workspace: shell.currentWorkspace, windows: list })
    }
    property Timer crashTimer: Timer { interval: 500; onTriggered: restore.saveForCrash() }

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

    property bool begun: false           // wcześniej zapis na wypadek awarii trzyma jeszcze okna sprzed niej
    function begin() {
        if (Recovery.active) recover()
        else beginSession()
        begun = true
        if (Recovery.guarded) crashTimer.restart()
    }
    // Po awarii Kafla: czekamy na okna programów, które działają dalej, a te, które padły, uruchamiamy
    function recover() {
        var s = JSON.parse(JSON.stringify(Recovery.saved().layout || {}))
        var all = s.windows || []
        all.forEach(r => r.queued = false)
        shell.currentWorkspace = Math.max(0, Math.min(shell.workspaceCount - 1, Number(s.workspace) || 0))
        pending = all.filter(r => Recovery.alive(r.pid, r.start) || (Recovery.relaunch && restorable(r.app)))
        console.info("kafel: po awarii: okna", all.length, "programy, które działają dalej:", all.filter(r => r.launch && Recovery.alive(r.pid, r.start)).length)
        if (pending.length) {
            settling = true; settleTimer.start(); giveUp.start(); checksLeft = 15; deadCheck.start()
            shell.startOpen = false
        }
        shell.toast(qsTr("Kafel uruchomił się ponownie po awarii"),
                    Recovery.relaunch ? qsTr("Otwarte programy wracają na swoje miejsca. W tych, które trzeba było uruchomić od nowa, niezapisane zmiany mogły przepaść.")
                                      : qsTr("Awaria powtórzyła się zaraz po poprzedniej, więc zamknięte programy nie zostały uruchomione ponownie."), true)
    }
    // Program bez Qt kończy się dopiero, gdy zauważy zerwane połączenie (a np. przeglądarka jeszcze sprząta) – sprawdzamy przez
    // kilkanaście sekund. Działa, a okna nie otwiera: nie uruchamiamy drugiego.
    property int checksLeft: 0
    property Timer deadCheck: Timer {
        interval: 1000; repeat: true
        onTriggered: {
            var gone = restore.pending.filter(r => !r.queued && !Recovery.alive(r.pid, r.start))
            restore.pending = restore.pending.filter(r => gone.indexOf(r) < 0)
            if (Recovery.relaunch) {
                gone.forEach(r => { r.queued = true; r.pid = 0; r.start = 0 })
                gone = gone.filter(r => restore.restorable(r.app))
                restore.pending = restore.pending.concat(gone)
                restore.queue = restore.queue.concat(gone.filter(r => r.launch && !Launcher.autostarted(r.app)).map(r => r.app))
                if (restore.queue.length && !restore.launchTimer.running) restore.next()
            }
            if (--restore.checksLeft <= 0 || !restore.pending.some(r => !r.queued)) stop()
        }
    }
    function beginSession() {
        if (!on) return
        var s = SessionStore.take()
        var list = (s.windows || []).filter(r => r && restorable(r.app)).slice(0, 40)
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
        if (!Launcher.launch(app, false)) pending = pending.filter(r => r.app !== app || r.pid)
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
        // najpierw program, który przeżył awarię (ten sam proces), potem uruchomiony od nowa
        var fit = pending.filter(r => r.pid && r.pid === chrome.pid && r.resizable === chrome.isResizable)
        if (!fit.length) fit = pending.filter(r => !r.pid && r.app !== "" && r.app === chrome.desktopId && r.resizable === chrome.isResizable)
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
