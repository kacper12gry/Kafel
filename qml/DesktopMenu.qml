import QtQuick
import Kafel.Core
import Kafel.Ui

// Menu pulpitu (prawy przycisk na tapecie albo na pliku – wtedy pozycje podaje Kafel-Pliki: DesktopFiles).
MenuList {
    id: desktopMenu
    property var shell
    property var runDialog
    property var recordPanel
    z: 100002
    visible: shell.desktopMenuOpen
    readonly property var files: shell.desktopMenuFiles
    readonly property var fileEntries: !files ? [] : files.items.map(i => ({ id: i.n, file: true, label: i.label, icon: i.icon, image: i.app ? KTheme.icon(i.app) : "",
                                                separator: i.separator, header: i.header, enabled: i.enabled, danger: i.danger, checked: i.checked || undefined }))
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
    y: Math.max(0, Math.min(shell.desktopMenuPos.y, shell.height - KTheme.taskbarHeight - height))
    maxHeight: shell.workArea.height - 20
    items: !files ? entries : files.empty ? fileEntries.concat([{ id: "sep0", separator: true }], entries) : fileEntries
    onTriggered: (item) => { if (item.file) { shell.hideDesktopMenu(); DesktopFiles.send({ pick: item.id }) } else run(item.id) }
}
