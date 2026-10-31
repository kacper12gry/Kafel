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
            model: bar.shell.windows
            delegate: Rectangle {
                id: task
                required property var modelData
                readonly property bool isActive: modelData === bar.shell.activeWindow && !modelData.minimized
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
                }
                // podkreślenie uruchomionej aplikacji
                Rectangle {
                    anchors.bottom: parent.bottom
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: parent.width - 8
                    height: 2
                    color: KTheme.accentLight
                    opacity: task.modelData.minimized ? 0.5 : 1
                }
                MouseArea {
                    id: taskArea
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                    onClicked: (mouse) => {
                        if (mouse.button === Qt.MiddleButton) { task.modelData.close(); return }
                        bar.shell.startOpen = false
                        if (task.isActive) bar.shell.minimize(task.modelData)
                        else bar.shell.activate(task.modelData)
                    }
                }
                ToolTipBox {
                    visible: taskArea.containsMouse
                    text: task.modelData.title
                }
            }
        }
    }

    // Zegar
    Item {
        id: clock
        anchors.right: showDesktop.left
        anchors.rightMargin: 6
        width: 80
        height: parent.height
        property date now: new Date()
        Timer { interval: 1000; running: true; repeat: true; onTriggered: clock.now = new Date() }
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
