import QtQuick
import QtQuick.Window
import QtWayland.Compositor
import Kafel.Core
import "layout.js" as L

// Okno powłoki: pulpit, okna klientów, pasek zadań, ekran Start, paski boczne.
Window {
    id: shell
    width: 1366
    height: 768
    visible: true
    visibility: Launcher.nested ? Window.Windowed : Window.FullScreen
    title: "Kafel"
    color: "black"

    property WaylandCompositor compositor
    property WaylandOutput output

    // --- stan ---
    property bool startOpen: false
    property var windows: []          // obiekty WindowChrome
    property var focusHistory: []     // ostatnio aktywne okna (najnowsze na końcu)
    property int topZ: 1
    property var settings: ({ accent: KTheme.accent + "", startBackground: 1, bootToDesktop: false })
    property var groups: []

    readonly property rect workArea: Qt.rect(0, 0, width, height - KTheme.taskbarHeight)
    readonly property var activeWindow: focusHistory.length ? focusHistory[focusHistory.length - 1] : null

    // --- trwałość ---
    function loadState() {
        var s = StartLayout.load()
        if (s.settings)
            settings = Object.assign({}, settings, s.settings)
        KTheme.accent = settings.accent
        var g = s.groups && s.groups.length ? s.groups : L.defaultGroups(Apps.list(""))
        // odfiltruj aplikacje, których już nie ma
        for (var i = 0; i < g.length; ++i)
            g[i].tiles = g[i].tiles.filter(t => t.id.indexOf("live:") === 0 || Apps.contains(t.id))
        groups = g
    }
    function saveState() {
        StartLayout.save({ version: 1, settings: settings, groups: groups })
    }
    function setSetting(key, value) {
        var s = Object.assign({}, settings)
        s[key] = value
        settings = s
        if (key === "accent")
            KTheme.accent = value
        saveState()
    }
    function setGroups(g) {
        groups = g
        saveState()
    }

    // --- okna ---
    Component { id: chromeComponent; WindowChrome {} }

    function addWindow(toplevel, xdgSurface) {
        var n = windows.length
        var chrome = chromeComponent.createObject(windowLayer, {
            shell: shell, toplevel: toplevel, xdgSurface: xdgSurface,
            x: 80 + (n % 8) * 32, y: 40 + (n % 8) * 28
        })
        windows = windows.concat([chrome])
        startOpen = false
        activate(chrome)
    }
    function removeWindow(chrome) {
        windows = windows.filter(w => w !== chrome)
        focusHistory = focusHistory.filter(w => w !== chrome)
        if (activeWindow)
            activate(activeWindow)
    }
    function activate(chrome) {
        if (!chrome)
            return
        chrome.minimized = false
        chrome.z = ++topZ
        chrome.takeFocus()
        focusHistory = focusHistory.filter(w => w !== chrome).concat([chrome])
    }
    function minimize(chrome) {
        chrome.minimized = true
        focusHistory = [chrome].concat(focusHistory.filter(w => w !== chrome))
        var next = focusHistory.filter(w => !w.minimized)
        if (next.length)
            activate(next[next.length - 1])
    }
    function showDesktop() {
        startOpen = false
        for (var i = 0; i < windows.length; ++i)
            windows[i].minimized = true
    }
    function switchToPrevious() {
        var visible = focusHistory.filter(w => w !== activeWindow)
        if (visible.length)
            activate(visible[visible.length - 1])
    }
    function toggleStart() {
        startOpen = !startOpen
    }
    function openSearch() {
        startScreen.openSearch()
    }
    function launch(id) {
        startOpen = false
        Launcher.launch(id)
    }

    // --- skróty globalne ---
    Connections {
        target: ShellKeys
        function onSuperTapped() { shell.toggleStart() }
        function onShortcut(name) {
            switch (name) {
            case "D": shell.showDesktop(); break
            case "C": charms.open(); break
            case "Q": case "S": shell.openSearch(); break
            case "I": charms.openPane("settings"); break
            case "Tab": shell.switchToPrevious(); break
            case "Alt+F4": if (shell.activeWindow && !shell.startOpen) shell.activeWindow.close(); break
            }
        }
    }

    Component.onCompleted: {
        loadState()
        startOpen = !settings.bootToDesktop
    }

    // --- warstwy ---
    Item {
        id: root
        anchors.fill: parent

        WaylandMouseTracker {
            id: mouseTracker
            anchors.fill: parent
            windowSystemCursorEnabled: true

            Wallpaper {
                anchors.fill: parent
            }

            Item {
                id: windowLayer
                x: shell.workArea.x
                y: shell.workArea.y
                width: shell.workArea.width
                height: shell.workArea.height
            }

            Taskbar {
                id: taskbar
                shell: shell
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: KTheme.taskbarHeight
                z: 100000
            }

            StartScreen {
                id: startScreen
                shell: shell
                anchors.fill: parent
                z: 200000
            }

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
