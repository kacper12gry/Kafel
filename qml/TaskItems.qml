import QtQuick
import Kafel.Core
import Kafel.Ui

// Pasek zadań: przypięte programy i grupy okien, ich kolejność, kliknięcie przycisku.
Item {
    id: tasks
    property var shell
    // --- pasek zadań: przypięte aplikacje + grupy okien ---
    property var taskOrder: []          // kolejność kluczy na pasku (przypięte i uruchomione)
    readonly property var taskItems: buildTaskItems(shell.windows.filter(w => w.workspace === shell.currentWorkspace && !w.parentChrome && w.mapped), shell.settings.taskbarPins || [], taskOrder)
    function appKey(w) { return w.desktopId || ("app:" + w.appId) }
    // Licznik, postęp i prośba o uwagę od programów (LauncherEntries): klucz przycisku → { app, count, progress, urgent }
    readonly property var badges: {
        Apps.count          // lista programów bywa wczytana później
        const out = {}
        const key = app => Apps.desktopIdForAppId(app) || ("app:" + app)
        LauncherEntries.entries.forEach(e => out[key(e.app)] = e)
        const running = {}      // długie operacje programów KDE: średni postęp
        JobViews.ids.forEach(id => { const j = JobViews.items[id], k = j ? key(j.app) : ""; if (j) running[k] = (running[k] || []).concat([j]) })
        for (const k in running) {
            const jobs = running[k], progress = jobs.reduce((sum, j) => sum + Math.max(0, j.progress), 0) / jobs.length
            out[k] = Object.assign({ app: jobs[0].app, count: 0, urgent: false }, out[k], { progress: progress })
        }
        return out
    }
    readonly property var activeBadge: shell.activeWindow && !shell.activeWindow.minimized && !shell.locked ? badges[appKey(shell.activeWindow)] || null : null
    onActiveBadgeChanged: if (activeBadge && activeBadge.urgent) Qt.callLater(LauncherEntries.seen, activeBadge.app)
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
    function isTaskPinned(id) { return (shell.settings.taskbarPins || []).indexOf(id) >= 0 }
    function pinToTaskbar(id) {
        if (!id || isTaskPinned(id)) return
        shell.setSetting("taskbarPins", (shell.settings.taskbarPins || []).concat([id]))
    }
    function unpinFromTaskbar(id) {
        shell.setSetting("taskbarPins", (shell.settings.taskbarPins || []).filter(x => x !== id))
    }
    // Przeniesienie przycisku na nową pozycję; kolejność przypiętych zapisuje się w ustawieniach.
    function reorderTask(key, toIndex) {
        var keys = taskItems.map(e => e.key), i = keys.indexOf(key)
        toIndex = Math.max(0, Math.min(keys.length - 1, toIndex))
        if (i < 0 || i === toIndex) return
        keys.splice(i, 1); keys.splice(toIndex, 0, key)
        taskOrder = keys
        var pins = keys.filter(k => isTaskPinned(k))
        if (pins.join() !== (shell.settings.taskbarPins || []).join())
            shell.setSetting("taskbarPins", pins)
    }
    function moveTask(key, delta) {
        reorderTask(key, taskItems.map(e => e.key).indexOf(key) + delta)
    }
    // Kliknięcie przycisku aplikacji: uruchom / aktywuj / zminimalizuj / przełącz między oknami grupy.
    function taskClick(entry) {
        shell.startOpen = false
        var ws = entry.windows
        if (!ws.length) { shell.launch(entry.desktopId); return }
        var act = ws.indexOf(shell.activeWindow) >= 0 && !shell.activeWindow.minimized
        if (!act) {
            // najpóźniej aktywne okno grupy
            for (var i = shell.focusHistory.length - 1; i >= 0; --i)
                if (ws.indexOf(shell.focusHistory[i]) >= 0) { shell.activate(shell.focusHistory[i]); return }
            shell.activate(ws[ws.length - 1])
        } else if (ws.length === 1) {
            shell.minimize(ws[0])
        } else {
            shell.activate(ws[(ws.indexOf(shell.activeWindow) + 1) % ws.length])
        }
    }
    function newInstance(entry) {
        if (entry.desktopId) shell.launch(entry.desktopId)
    }
    function closeAll(entry) {
        entry.windows.slice().forEach(w => w.close())
    }
}
