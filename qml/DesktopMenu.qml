import QtQuick
import Kafel.Core
import Kafel.Ui

// Menu pulpitu (prawy przycisk na tapecie).
MenuList {
    id: desktopMenu
    property var shell
    property var runDialog
    property var recordPanel
    z: 100002
    visible: shell.desktopMenuOpen
    readonly property var entries: [
        { id: "start", icon: "themes", label: qsTr("Ekran Start") },
        { id: "run", icon: "autostart", label: qsTr("Uruchom…") },
        { id: "sep1", separator: true },
        { id: "personalize", icon: "appearance", label: qsTr("Personalizuj") },
        { id: "settings", icon: "about", label: qsTr("Ustawienia") },
        { id: "shot", icon: "display", label: qsTr("Zrzut ekranu") },
        { id: "record", icon: "screenshare", label: Recorder.state === "" ? qsTr("Nagraj ekran…") : qsTr("Zakończ nagrywanie") },
        { id: "sep2", separator: true },
        { id: "lock", icon: "lock", label: qsTr("Zablokuj ekran") }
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
