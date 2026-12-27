import QtQuick
import Kafel.Core
import Kafel.Ui

// Co robią skróty klawiszowe: działania z katalogu (Shortcuts), własne skróty, Alt+Tab, klawisze multimedialne.
Item {
    id: keys
    property var shell
    property var charms
    property var runDialog
    property var clipboardPanel
    property var taskbar
    property var taskManager
    property var recordPanel
    property var screenPicker
    property var narrator
    property var dialogs: []             // pytania powłoki, które nie zabierają programom klawiatury: Esc = odmowa

    function runCustom(id) {
        const c = Shortcuts.custom.find(x => x.id === id)
        if (!c) return
        if (c.kind === "app" ? !Apps.contains(c.target) : false) { shell.toast(qsTr("Skrót „%1”").arg(c.name), qsTr("Tego programu nie ma już w systemie.")); return }
        if (c.kind === "app") shell.launch(c.target)
        else if (!Launcher.run(c.target)) shell.toast(qsTr("Skrót „%1”").arg(c.name), qsTr("Nie udało się uruchomić polecenia: ") + c.target)
    }
    Connections {
        target: ShellKeys
        function onSuperTapped() { if (Shortcuts.superStart && !shell.locked && !shell.passwordShown) shell.toggleStart() }
        function onTriggered(action) {
            if (action === "zoomIn") { shell.magnifier.step(1); return }        // lupa także na ekranie blokady
            if (action === "zoomOut") { shell.magnifier.step(-1); return }
            if (action === "zoomOff") { shell.magnifier.off(); return }
            if (action === "screenReader") { SystemConfig.setAccessibility("screenReader", !SystemConfig.accessibility.screenReader); SystemConfig.applyAppearance(); return }
            if (action === "readStatus") { narrator.say(narrator.status()); return }
            if (shell.locked || (shell.passwordShown && action !== "lock")) return
            if (action.startsWith("custom:")) { runCustom(action.slice(7)); return }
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
            case "close": if (shell.activeWindow && !shell.activeWindow.minimized && !shell.startOpen) shell.activeWindow.close(); break      // nigdy schowanego okna
            case "windowMenu": shell.menuOfActive(); break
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
            case "pointerMode":
                if (KeyAssist.available) { KeyAssist.pointerMode = !KeyAssist.pointerMode; shell.showOsd("pointerMode") }
                break
            case "record": recordPanel.toggle(); break
            case "recordPause": Recorder.togglePause(); break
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
                const asked = keys.dialogs.find(d => d.visible)
                if (asked) { asked.rejected(); break }
                shell.closeOverlays(); break
            case "MenuUp": case "MenuDown": case "MenuHome": case "MenuEnd": case "MenuChoose": if (shell.openMenu) shell.openMenu.key(name.slice(4)); break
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
}
