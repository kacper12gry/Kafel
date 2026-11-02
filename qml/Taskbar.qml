import QtQuick
import Kafel.Core

// Pasek zadań pulpitu: przycisk Start, uruchomione okna, zegar, „pokaż pulpit”.
Rectangle {
    id: bar
    property var shell

    color: Qt.rgba(KTheme.accentDark.r * 0.6, KTheme.accentDark.g * 0.6, KTheme.accentDark.b * 0.6, 0.92)

    Rectangle {
        anchors.top: parent.top
        width: parent.width
        height: 1
        color: Qt.rgba(1, 1, 1, 0.12)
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
                Behavior on color { ColorAnimation { duration: 120 } }
            }
            MouseArea {
                id: startArea
                anchors.fill: parent
                hoverEnabled: true
                onClicked: bar.shell.toggleStart()
            }
        }

        Repeater {
            model: bar.shell.taskItems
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
                    Behavior on x { enabled: !task.dragged; NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                }
                opacity: dragged ? 0.85 : 1
                readonly property var ws: modelData.windows
                readonly property bool running: ws.length > 0
                readonly property bool isActive: ws.indexOf(bar.shell.activeWindow) >= 0 && !bar.shell.activeWindow.minimized
                readonly property bool allMinimized: ws.length > 0 && ws.every(w => w.minimized)
                width: 60
                height: bar.height
                color: taskArea.containsMouse ? Qt.rgba(1, 1, 1, isActive ? 0.25 : 0.14)
                                              : isActive ? Qt.rgba(1, 1, 1, 0.18) : "transparent"
                border.width: isActive ? 1 : 0
                border.color: Qt.rgba(1, 1, 1, 0.25)

                Image {
                    anchors.centerIn: parent
                    width: 24; height: 24
                    sourceSize: Qt.size(24, 24)
                    source: "image://icon/" + (task.modelData.icon || "application-x-executable")
                    opacity: task.running ? 1 : 0.85
                }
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
                    onClicked: (mouse) => {
                        if (moved) return
                        if (mouse.button === Qt.RightButton) {
                            bar.shell.showTaskMenu(task.modelData, task.mapToItem(null, task.width / 2, 0).x)
                        } else if (mouse.button === Qt.MiddleButton) {
                            bar.shell.newInstance(task.modelData)
                        } else {
                            bar.shell.taskClick(task.modelData)
                        }
                    }
                }
                ToolTipBox {
                    visible: taskArea.containsMouse && bar.shell.taskMenuEntry === null && bar.dragFrom < 0
                    text: task.running ? (task.ws.length > 1 ? task.modelData.name + " (" + task.ws.length + " okna)"
                                                              : task.ws[0].title)
                                       : task.modelData.name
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
        width: 80
        height: parent.height
        readonly property date now: taskbarClock.now
        MinuteClock { id: taskbarClock }
        Column {
            anchors.centerIn: parent
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: Qt.formatTime(clock.now, "HH:mm")
                color: "white"; font.family: KTheme.font; font.pixelSize: 12
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: Qt.formatDate(clock.now, "dd.MM.yyyy")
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
        color: "#f2f2f2"
        border.color: "#999"
        Text {
            id: tipText
            anchors.centerIn: parent
            width: parent.width - 16
            elide: Text.ElideRight
            font.family: KTheme.font
            font.pixelSize: 12
            color: "#222"
        }
    }
}
