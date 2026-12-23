import QtQuick
import Kafel.Core
import Kafel.Ui

// Menu przycisku programu na pasku zadań.
MenuList {
    id: taskMenu
    property var shell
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
            it.push({ kind: "new", label: ws.length ? qsTr("Uruchom nową instancję") : qsTr("Uruchom") })
            it.push({ kind: "pin", label: entry.pinned ? qsTr("Odepnij od paska zadań") : qsTr("Przypnij do paska zadań") })
        }
        var ti = shell.taskItems.map(x => x.key).indexOf(entry.key)
        if (ti > 0) it.push({ kind: "left", label: qsTr("Przesuń w lewo") })
        if (ti >= 0 && ti < shell.taskItems.length - 1) it.push({ kind: "right", label: qsTr("Przesuń w prawo") })
        if (ws.length === 1) {
            it.push({ kind: "min", label: ws[0].minimized ? qsTr("Przywróć") : qsTr("Minimalizuj") })
            it.push({ kind: "max", label: ws[0].maximized ? qsTr("Przywróć rozmiar") : qsTr("Maksymalizuj") })
        }
        if (ws.length) {
            if (it[it.length - 1].kind !== "sep") it.push({ kind: "sep" })
            it.push({ kind: "close", label: ws.length > 1 ? qsTr("Zamknij wszystkie okna (%1)").arg(ws.length) : qsTr("Zamknij okno") })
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
