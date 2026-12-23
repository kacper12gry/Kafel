import QtQuick
import Kafel.Core
import Kafel.Ui

// Menu okna (prawy przycisk na pasku tytułu).
MenuList {
    id: windowMenu
    property var shell
    property Item home                     // warstwa okna powłoki (na dodatkowym monitorze menu ma innego rodzica)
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
    y: Math.min(shell.windowMenuPos.y, parent.height - (parent === home ? KTheme.taskbarHeight : 0) - height)
    items: windowMenu.entries.map(i => Object.assign({}, i, { enabled: i.on !== false }))
    onTriggered: (item) => run(item.id)
}
