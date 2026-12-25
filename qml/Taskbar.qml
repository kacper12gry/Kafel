import QtQuick
import Kafel.Core
import Kafel.Ui

// Pasek zadań pulpitu: przycisk Start, uruchomione okna, zegar, „pokaż pulpit”.
Rectangle {
    id: bar
    property var shell
    function traySlots() { return tray.slots() }                            // testy
    readonly property alias privacyText: tray.privacyText
    readonly property var clockTexts: [clock.timeText, clock.dateText]        // testy

    color: Style.highContrast ? "black" : Qt.rgba(KTheme.accentDark.r * 0.6, KTheme.accentDark.g * 0.6, KTheme.accentDark.b * 0.6, 0.92)

    Rectangle {
        anchors.top: parent.top
        width: parent.width
        height: 1
        color: Qt.rgba(1, 1, 1, Style.highContrast ? 1 : 0.12)
    }

    // przeciąganie przycisków: indeks przeciąganego, miejsce docelowe i przesunięcie myszy
    property int dragFrom: -1
    property int dragTo: -1
    property real dragDx: 0
    readonly property int taskW: 60

    Row {
        id: left
        height: parent.height

        // Przycisk Start
        Rectangle {
            id: startButton
            width: 48
            height: bar.height
            color: startArea.containsMouse || bar.shell.startOpen ? Qt.rgba(1, 1, 1, 0.15) : "transparent"
            KafelLogo {
                anchors.centerIn: parent
                width: 20; height: 20
                color: startArea.containsMouse ? KTheme.accentLight : "white"
                Behavior on color { ColorAnimation { duration: Style.ms(120) } }
            }
            MouseArea {
                id: startArea
                anchors.fill: parent
                hoverEnabled: true
                onClicked: bar.shell.toggleStart()
            }
        }

        // tryb tabletu: zamiast ikon programów – przycisk listy okien (z liczbą otwartych okien)
        Rectangle {
            id: listButton
            visible: bar.shell.tabletMode
            width: visible ? 56 : 0
            height: bar.height
            readonly property int count: bar.shell.windows.filter(w => w.mapped && !w.parentChrome && w.workspace === bar.shell.currentWorkspace).length
            color: listArea.containsMouse || bar.shell.windowListOpen ? Qt.rgba(1, 1, 1, 0.15) : "transparent"
            Repeater {          // stos kart
                model: 3
                Rectangle {
                    required property int index
                    x: listButton.width / 2 - 9 + index * 3; y: bar.height / 2 - 9 + index * 3
                    width: 14; height: 12
                    color: index === 2 ? "white" : "transparent"
                    border.color: "white"; border.width: 1
                    opacity: 0.5 + index * 0.25
                }
            }
            Text {
                visible: listButton.count > 0
                anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 4
                text: listButton.count; color: "white"; font.family: KTheme.font; font.pixelSize: 10
            }
            MouseArea {
                id: listArea
                anchors.fill: parent
                hoverEnabled: true
                onClicked: bar.shell.windowListOpen ? bar.shell.windowListOpen = false : bar.shell.openWindowList()
            }
        }

        Repeater {
            model: bar.shell.tabletMode ? [] : bar.shell.taskItems
            delegate: Rectangle {
                id: task
                required property var modelData
                required property int index
                readonly property bool dragged: bar.dragFrom === index
                // przesunięcie względem miejsca w Row: przeciągany podąża za myszą, reszta ustępuje miejsca
                readonly property real shiftX: dragged ? bar.dragDx
                    : (bar.dragFrom >= 0 && bar.dragFrom < bar.dragTo && index > bar.dragFrom && index <= bar.dragTo) ? -bar.taskW
                    : (bar.dragFrom > bar.dragTo && bar.dragFrom >= 0 && index >= bar.dragTo && index < bar.dragFrom) ? bar.taskW : 0
                z: dragged ? 10 : 0
                transform: Translate {
                    x: task.shiftX
                    Behavior on x { enabled: !task.dragged; NumberAnimation { duration: Style.ms(140); easing.type: Easing.OutCubic } }
                }
                opacity: dragged ? 0.85 : 1
                readonly property var ws: modelData.windows
                readonly property bool running: ws.length > 0
                readonly property bool isActive: ws.indexOf(bar.shell.activeWindow) >= 0 && !bar.shell.activeWindow.minimized
                readonly property bool allMinimized: ws.length > 0 && ws.every(w => w.minimized)
                readonly property var badge: bar.shell.badges[modelData.key] || null
                readonly property bool attention: ws.some(w => w.attention) || (badge !== null && badge.urgent)
                width: 60
                height: bar.height
                color: attention ? KTheme.accent
                       : taskArea.containsMouse ? Qt.rgba(1, 1, 1, isActive ? 0.25 : 0.14)
                                              : isActive ? Qt.rgba(1, 1, 1, 0.18) : "transparent"
                border.width: isActive ? 1 : 0
                border.color: Qt.rgba(1, 1, 1, 0.25)

                // postęp (pobieranie, odliczanie do zrzutu): przycisk wypełnia się od lewej
                Rectangle {
                    visible: task.badge !== null && task.badge.progress >= 0
                    anchors.fill: parent
                    anchors.margins: task.border.width
                    color: Qt.rgba(1, 1, 1, 0.12)
                    Rectangle {
                        height: parent.height
                        width: parent.visible ? parent.width * task.badge.progress : 0
                        color: Style.highContrast ? "white" : KTheme.accentLight
                        opacity: Style.highContrast ? 0.5 : 0.6
                        Behavior on width { NumberAnimation { duration: Style.ms(120) } }
                    }
                }
                Image {
                    anchors.centerIn: parent
                    width: 24; height: 24
                    sourceSize: Qt.size(24, 24)
                    source: KTheme.icon(task.modelData.icon || "application-x-executable")
                    opacity: task.running ? 1 : 0.85
                }
                CountBadge { anchors.right: parent.right; anchors.rightMargin: 6; y: 5; count: task.badge ? task.badge.count : 0 }
                // podkreślenie uruchomionej aplikacji (podwójne, gdy ma kilka okien)
                Rectangle {
                    visible: task.running
                    anchors.bottom: parent.bottom
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: parent.width - (task.ws.length > 1 ? 14 : 8)
                    height: 2
                    color: KTheme.accentLight
                    opacity: task.allMinimized ? 0.5 : 1
                }
                Rectangle {
                    visible: task.ws.length > 1
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 3
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: parent.width - 20
                    height: 2
                    color: KTheme.accentLight
                    opacity: 0.6
                }
                MouseArea {
                    id: taskArea
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                    property real pressX: 0
                    property bool moved: false
                    onPressed: (mouse) => {
                        moved = false
                        pressX = mapToItem(bar, mouse.x, 0).x
                    }
                    onPositionChanged: (mouse) => {
                        if (!pressed || !(pressedButtons & Qt.LeftButton)) return
                        var dx = mapToItem(bar, mouse.x, 0).x - pressX
                        if (!moved && Math.abs(dx) < 6) return
                        moved = true
                        var n = bar.shell.taskItems.length
                        bar.dragFrom = task.index
                        bar.dragDx = Math.max(-task.index * bar.taskW, Math.min((n - 1 - task.index) * bar.taskW, dx))
                        bar.dragTo = Math.max(0, Math.min(n - 1, task.index + Math.round(bar.dragDx / bar.taskW)))
                    }
                    onReleased: {
                        if (moved) {
                            var to = bar.dragTo, from = bar.dragFrom
                            bar.dragFrom = -1; bar.dragTo = -1; bar.dragDx = 0
                            if (from >= 0 && to !== from) bar.shell.reorderTask(task.modelData.key, to)
                        }
                    }
                    onCanceled: if (moved) { moved = false; bar.dragFrom = -1; bar.dragTo = -1; bar.dragDx = 0 }
                    // przytrzymanie palca = menu kontekstowe (odpowiednik prawego przycisku)
                    pressAndHoldInterval: 500
                    onPressAndHold: {
                        if (moved || containsPress === false) return
                        suppressNextClick = true
                        bar.shell.showTaskMenu(task.modelData, task.mapToItem(bar.shell.contentRoot, task.width / 2, 0).x)
                    }
                    property bool suppressNextClick: false
                    onClicked: (mouse) => {
                        if (suppressNextClick) { suppressNextClick = false; return }
                        if (moved) return
                        if (mouse.button === Qt.RightButton) {
                            bar.shell.showTaskMenu(task.modelData, task.mapToItem(bar.shell.contentRoot, task.width / 2, 0).x)
                        } else if (mouse.button === Qt.MiddleButton) {
                            bar.shell.newInstance(task.modelData)
                        } else {
                            bar.shell.taskClick(task.modelData)
                        }
                    }
                }
                // podpis dla nieuruchomionych (przypiętych) aplikacji
                ToolTipBox {
                    visible: taskArea.containsMouse && !task.running && bar.shell.taskMenuEntry === null && bar.dragFrom < 0
                    text: task.modelData.name
                }

                // podgląd okien aplikacji po chwili nad przyciskiem
                property bool previewShown: false
                Timer {
                    interval: 450
                    running: taskArea.containsMouse && task.running && bar.shell.taskMenuEntry === null
                             && bar.shell.trayPanel === "" && bar.dragFrom < 0
                    onTriggered: task.previewShown = true
                }
                Connections {
                    target: taskArea
                    function onContainsMouseChanged() { if (!taskArea.containsMouse) task.previewShown = false }
                }
                Rectangle {
                    id: preview
                    visible: task.previewShown && task.running && bar.shell.taskMenuEntry === null
                    readonly property real tw: 190
                    readonly property real th: 118
                    readonly property var shown: task.ws.slice(0, 4)
                    width: shown.length * (tw + 10) + 10 + (task.ws.length > 4 ? 40 : 0)
                    height: th + 52
                    y: -height - 6
                    readonly property real bx: task.mapToItem(bar, 0, 0).x
                    x: Math.max(-bx, Math.min(bar.width - bx - width, (task.width - width) / 2))
                    color: KTheme.overlay
                    border.color: KTheme.accent
                    border.width: 1
                    Row {
                        x: 10; y: 10; spacing: 10
                        Repeater {
                            model: preview.shown
                            Column {
                                id: pv
                                required property var modelData
                                width: preview.tw; spacing: 6
                                Rectangle {
                                    width: preview.tw; height: preview.th
                                    color: KTheme.surfaceAlt
                                    border.color: pv.modelData === bar.shell.activeWindow ? KTheme.accentInk : "transparent"
                                    ShaderEffectSource {
                                        anchors.centerIn: parent
                                        readonly property real sc: Math.min((preview.tw - 8) / Math.max(1, pv.modelData.width),
                                                                            (preview.th - 8) / Math.max(1, pv.modelData.height))
                                        width: pv.modelData.width * sc
                                        height: pv.modelData.height * sc
                                        sourceItem: pv.modelData.minimized || !preview.visible ? null : pv.modelData
                                        visible: !pv.modelData.minimized
                                        live: preview.visible
                                    }
                                    Image {
                                        anchors.centerIn: parent
                                        visible: pv.modelData.minimized
                                        width: 48; height: 48; sourceSize: Qt.size(48, 48)
                                        source: KTheme.icon(task.modelData.icon || "application-x-executable")
                                    }
                                }
                                Text {
                                    width: preview.tw; elide: Text.ElideRight; horizontalAlignment: Text.AlignHCenter
                                    textFormat: Text.PlainText
                                    text: pv.modelData.title; color: KTheme.text; font.family: KTheme.font; font.pixelSize: 12
                                }
                            }
                        }
                    }
                    Text {
                        visible: task.ws.length > 4
                        anchors.right: parent.right; anchors.rightMargin: 10; y: 10 + preview.th / 2
                        text: "+" + (task.ws.length - 4); color: KTheme.text; font.family: KTheme.font; font.pixelSize: 15
                    }
                }
            }
        }
    }

    // Zasobnik systemowy
    Tray {
        id: tray
        shell: bar.shell
        anchors.right: clock.left
    }

    // Zegar
    Item {
        id: clock
        anchors.right: showDesktop.left
        anchors.rightMargin: 6
        width: Math.max(80, clockText.implicitWidth + 14)
        height: parent.height
        readonly property string timeText: Qt.formatTime(now, SystemConfig.barTimeFormat)
        readonly property string dateText: Qt.locale().toString(now, SystemConfig.dateFormat)
        readonly property date now: taskbarClock.now
        MinuteClock { id: taskbarClock; seconds: SystemConfig.clock.seconds }
        Rectangle { anchors.fill: parent; color: clockArea.containsMouse || bar.shell.trayPanel === "calendar" ? Qt.rgba(1, 1, 1, 0.15) : "transparent"; z: -1 }
        MouseArea {
            id: clockArea
            anchors.fill: parent
            hoverEnabled: true
            onClicked: {
                if (bar.shell.trayPanel === "calendar") { bar.shell.hideTrayPanel(); return }
                var d = new Date(); bar.shell.calYear = d.getFullYear(); bar.shell.calMonth = d.getMonth()
                bar.shell.showTrayPanel("calendar", clock.mapToItem(bar.shell.contentRoot, clock.width / 2, 0).x)
            }
        }
        Column {
            id: clockText
            anchors.centerIn: parent
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: clock.timeText
                color: "white"; font.family: KTheme.font; font.pixelSize: 12
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: clock.dateText
                color: "white"; font.family: KTheme.font; font.pixelSize: 12
            }
        }
    }

    // Pokaż pulpit (wąski pasek przy prawej krawędzi)
    Rectangle {
        id: showDesktop
        anchors.right: parent.right
        width: 10
        height: parent.height
        color: sdArea.containsMouse ? Qt.rgba(1, 1, 1, 0.2) : "transparent"
        Rectangle { width: 1; height: parent.height; color: Qt.rgba(1, 1, 1, 0.25) }
        MouseArea { id: sdArea; anchors.fill: parent; hoverEnabled: true; onClicked: bar.shell.showDesktop() }
    }

    component ToolTipBox: Rectangle {
        property alias text: tipText.text
        y: -height - 6
        x: (parent.width - width) / 2
        width: Math.min(320, tipText.implicitWidth + 16)
        height: tipText.implicitHeight + 10
        color: KTheme.surface
        border.color: KTheme.outline
        Text {
            id: tipText
            anchors.centerIn: parent
            textFormat: Text.PlainText                 // nazwa programu, a dla okna bez wpisu w menu – jego tytuł
            width: parent.width - 16
            elide: Text.ElideRight
            font.family: KTheme.font
            font.pixelSize: 12
            color: KTheme.text
        }
    }
}
