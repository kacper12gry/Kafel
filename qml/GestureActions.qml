import QtQuick
import Kafel.Core
import Kafel.Ui

// Co robią gesty dotyku i gładzika (rozpoznaje je Gestures).
Item {
    id: gestures
    property var shell
    property var charms
    property var startScreen
    property var edgeHint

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
                if (shell.activeWindow && !shell.startOpen && !shell.activeWindow.minimized) shell.activeWindow.close()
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
}
