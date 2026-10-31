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
    property var settings: ({ accent: KTheme.accent + "", startBackground: 1, bootToDesktop: false,
                              wallpaper: "", startImage: "", avatar: "", usage: ({}) })
    readonly property string avatarPath: settings.avatar || SysInfo.avatar()
    property var groups: []

    readonly property rect workArea: Qt.rect(0, 0, width, height - KTheme.taskbarHeight)
    // Ekran Start w pełni zasłania pulpit – nie rysujemy tego, czego nie widać (tapeta, okna, pasek).
    // Klienci pod spodem nie dostają wtedy sygnałów klatek i sami ograniczają rysowanie.
    readonly property bool desktopCovered: startOpen && startScreen.opacity >= 1 && startScreen.scale <= 1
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
        splash.finish()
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
        chrome.updateThumbnail()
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
    // --- przyciąganie okien ---
    // Strefa pod kursorem (współrzędne obszaru roboczego): krawędzie boczne = połowy,
    // narożniki = ćwiartki, górna krawędź = maksymalizacja.
    function snapZoneAt(p) {
        var a = workArea, edge = 3, corner = 80
        if (p.x <= edge)
            return p.y < corner ? "tl" : p.y > a.height - corner ? "bl" : "left"
        if (p.x >= a.width - 1 - edge)
            return p.y < corner ? "tr" : p.y > a.height - corner ? "br" : "right"
        if (p.y <= edge)
            return p.x < corner ? "tl" : p.x > a.width - corner ? "tr" : "max"
        return ""
    }
    function zoneRect(zone) {
        var a = workArea, hw = a.width / 2, hh = a.height / 2
        switch (zone) {
        case "left": return Qt.rect(0, 0, hw, a.height)
        case "right": return Qt.rect(hw, 0, hw, a.height)
        case "tl": return Qt.rect(0, 0, hw, hh)
        case "tr": return Qt.rect(hw, 0, hw, hh)
        case "bl": return Qt.rect(0, hh, hw, hh)
        case "br": return Qt.rect(hw, hh, hw, hh)
        case "max": return Qt.rect(0, 0, a.width, a.height)
        }
        return Qt.rect(0, 0, 0, 0)
    }
    property string snapPreviewZone: ""
    function showSnapPreview(zone) {
        if (zone === snapPreviewZone) return
        if (zone) snapPreview.rect = zoneRect(zone)
        snapPreviewZone = zone
    }
    // Super + strzałki
    function snapActive(dir) {
        var w = activeWindow
        if (!w || w.minimized || startOpen) return
        var s = w.maximized ? "max" : w.snap
        if (dir === "Left")
            s === "right" ? w.restore() : s === "tr" ? w.snapTo("tl") : s === "br" ? w.snapTo("bl") : w.snapTo("left")
        else if (dir === "Right")
            s === "left" ? w.restore() : s === "tl" ? w.snapTo("tr") : s === "bl" ? w.snapTo("br") : w.snapTo("right")
        else if (dir === "Up")
            s === "left" ? w.snapTo("tl") : s === "right" ? w.snapTo("tr") : s === "bl" ? w.snapTo("left")
                         : s === "br" ? w.snapTo("right") : w.snapTo("max")
        else if (dir === "Down")
            s === "max" ? w.restore() : s === "left" ? w.snapTo("bl") : s === "right" ? w.snapTo("br")
                        : s === "tl" ? w.snapTo("left") : s === "tr" ? w.snapTo("right") : minimize(w)
    }

    // --- Alt+Tab ---
    property var switcherList: []
    property int switcherIndex: 0
    function switcherStep(delta) {
        if (!switcher.visible) {
            var recent = focusHistory.slice().reverse()
            var rest = windows.filter(w => recent.indexOf(w) < 0)
            switcherList = recent.concat(rest)
            if (!switcherList.length) return
            switcherIndex = 0
            switcher.visible = true
        }
        var n = switcherList.length
        switcherIndex = ((switcherIndex + delta) % n + n) % n
    }
    function switcherFinish(apply) {
        if (!switcher.visible) return
        switcher.visible = false
        if (apply && switcherList[switcherIndex]) {
            startOpen = false
            activate(switcherList[switcherIndex])
        }
        switcherList = []
    }

    // Uruchomienie aplikacji; `fromItem` (kafelek/ikona) – skąd ma się rozwinąć animacja otwierania.
    function launch(id, fromItem) {
        var app = Apps.get(id)
        if (fromItem && app.appId)
            splash.play(fromItem, Apps.iconColor(app.icon || "") || KTheme.tileColor(id), app.icon || "")
        startOpen = false
        recordLaunch(id)
        Launcher.launch(id)
    }
    function recordLaunch(id) {
        var u = Object.assign({}, settings.usage || {})
        u[id] = (u[id] || 0) + 1
        setSetting("usage", u)
    }
    // Miniatury okien dla żywych kafelków aplikacji (robione, zanim Start zasłoni pulpit).
    function refreshThumbnails() {
        for (var i = 0; i < windows.length; ++i)
            windows[i].updateThumbnail()
    }
    onStartOpenChanged: if (startOpen) refreshThumbnails()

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
            case "Left": case "Right": case "Up": case "Down": shell.snapActive(name); break
            case "AltTab": shell.switcherStep(1); break
            case "AltShiftTab": shell.switcherStep(-1); break
            case "AltRelease": shell.switcherFinish(true); break
            case "AltEscape": shell.switcherFinish(false); break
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
                visible: !shell.desktopCovered
                image: shell.settings.wallpaper || ""
            }

            Item {
                id: windowLayer
                visible: !shell.desktopCovered
                x: shell.workArea.x
                y: shell.workArea.y
                width: shell.workArea.width
                height: shell.workArea.height

                // podgląd przyciągnięcia
                Rectangle {
                    id: snapPreview
                    property rect rect
                    z: 99999
                    x: rect.x + 8; y: rect.y + 8
                    width: Math.max(0, rect.width - 16); height: Math.max(0, rect.height - 16)
                    color: Qt.rgba(1, 1, 1, 0.18)
                    border.color: Qt.rgba(1, 1, 1, 0.6)
                    border.width: 2
                    opacity: shell.snapPreviewZone ? 1 : 0
                    visible: opacity > 0
                    Behavior on opacity { NumberAnimation { duration: 120 } }
                    Behavior on x { enabled: snapPreview.visible; NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                    Behavior on y { enabled: snapPreview.visible; NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                    Behavior on width { enabled: snapPreview.visible; NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                    Behavior on height { enabled: snapPreview.visible; NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                }
            }

            Taskbar {
                id: taskbar
                shell: shell
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: KTheme.taskbarHeight
                z: 100000
                visible: !shell.desktopCovered
            }

            StartScreen {
                id: startScreen
                shell: shell
                anchors.fill: parent
                z: 200000
            }

            // Animacja otwierania: kafelek rozwija się na cały ekran w swoim kolorze, aż pojawi się okno.
            Rectangle {
                id: splash
                z: 250000
                visible: false
                property string icon
                function play(item, c, ic) {
                    var p = item.mapToItem(null, 0, 0)
                    hideAnim.stop()
                    x = p.x; y = p.y; width = item.width; height = item.height
                    color = c; icon = ic; opacity = 1; visible = true
                    growAnim.restart()
                    timeout.restart()
                }
                function finish() { if (visible) { timeout.stop(); hideAnim.restart() } }
                Image {
                    anchors.centerIn: parent
                    width: Math.min(128, parent.width * 0.5); height: width
                    sourceSize: Qt.size(128, 128)
                    source: splash.icon ? "image://icon/" + splash.icon : ""
                }
                ParallelAnimation {
                    id: growAnim
                    NumberAnimation { target: splash; property: "x"; to: 0; duration: 260; easing.type: Easing.OutCubic }
                    NumberAnimation { target: splash; property: "y"; to: 0; duration: 260; easing.type: Easing.OutCubic }
                    NumberAnimation { target: splash; property: "width"; to: shell.width; duration: 260; easing.type: Easing.OutCubic }
                    NumberAnimation { target: splash; property: "height"; to: shell.height; duration: 260; easing.type: Easing.OutCubic }
                }
                SequentialAnimation {
                    id: hideAnim
                    PauseAnimation { duration: 120 }
                    NumberAnimation { target: splash; property: "opacity"; to: 0; duration: 220 }
                    ScriptAction { script: splash.visible = false }
                }
                // aplikacja nie otworzyła okna (np. działa w tle) – nie zasłaniamy ekranu w nieskończoność
                Timer { id: timeout; interval: 3000; onTriggered: splash.finish() }
                MouseArea { anchors.fill: parent; onClicked: splash.finish() }
            }

            // przełącznik okien Alt+Tab
            Rectangle {
                id: switcher
                visible: false
                z: 350000
                anchors.centerIn: parent
                readonly property int thumbW: 220
                readonly property int thumbH: 140
                width: Math.min(parent.width - 80, switcherRow.implicitWidth + 40)
                height: thumbH + 90
                color: Qt.rgba(0.08, 0.08, 0.08, 0.92)
                border.color: KTheme.accent
                border.width: 2

                Flickable {
                    anchors.fill: parent
                    anchors.margins: 20
                    anchors.bottomMargin: 50
                    contentWidth: switcherRow.implicitWidth
                    clip: true
                    contentX: Math.max(0, Math.min(contentWidth - width, shell.switcherIndex * (switcher.thumbW + 12) - width / 2 + switcher.thumbW / 2))
                    Row {
                        id: switcherRow
                        spacing: 12
                        Repeater {
                            model: switcher.visible ? shell.switcherList : []
                            Rectangle {
                                id: thumb
                                required property var modelData
                                required property int index
                                width: switcher.thumbW
                                height: switcher.thumbH
                                color: index === shell.switcherIndex ? Qt.rgba(1, 1, 1, 0.18) : "transparent"
                                border.color: index === shell.switcherIndex ? "white" : "transparent"
                                border.width: 2
                                // miniatura na żywo (tylko gdy przełącznik jest widoczny)
                                ShaderEffectSource {
                                    anchors.centerIn: parent
                                    readonly property real sc: Math.min((parent.width - 16) / Math.max(1, thumb.modelData.width),
                                                                        (parent.height - 16) / Math.max(1, thumb.modelData.height))
                                    width: thumb.modelData.width * sc
                                    height: thumb.modelData.height * sc
                                    sourceItem: thumb.modelData.minimized ? null : thumb.modelData
                                    visible: !thumb.modelData.minimized
                                    live: true
                                }
                                Image {
                                    anchors.centerIn: parent
                                    visible: thumb.modelData.minimized
                                    width: 64; height: 64
                                    sourceSize: Qt.size(64, 64)
                                    source: "image://icon/" + (thumb.modelData.icon || "application-x-executable")
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: { shell.switcherIndex = thumb.index; shell.switcherFinish(true) }
                                }
                            }
                        }
                    }
                }
                Text {
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 16
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: parent.width - 40
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    text: shell.switcherList[shell.switcherIndex] ? shell.switcherList[shell.switcherIndex].title : ""
                    color: "white"; font.family: KTheme.font; font.pixelSize: 15
                }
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
