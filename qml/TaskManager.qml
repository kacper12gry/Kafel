import QtQuick
import Kafel.Core

// Menedżer zadań (Ctrl+Shift+Esc): okna wszystkich pulpitów, pamięć programu, przełączanie, zamykanie i wymuszone zakończenie.
Rectangle {
    id: tm
    property var shell
    property bool opened: false
    property int tick: 0

    function open() { if (shell.locked) return; shell.startOpen = false; opened = true; tick++ }
    function close() { opened = false }

    visible: opened
    width: Math.min(760, parent.width - 80)
    height: Math.min(520, parent.height - 140)
    x: (parent.width - width) / 2
    y: (parent.height - KTheme.taskbarHeight - height) / 2
    color: Qt.rgba(0.11, 0.11, 0.12, 0.97)
    border.color: KTheme.accent
    border.width: 2

    Timer { interval: 2000; running: tm.opened; repeat: true; onTriggered: tm.tick++ }

    function memText(pid, t) {
        var b = Launcher.processMemory(pid)
        return b > 0 ? (b / 1048576).toFixed(0) + " MB" : "–"
    }

    Keys.onEscapePressed: tm.close()
    focus: opened

    Row {
        x: 16; y: 12; width: parent.width - 32; height: 32
        Text { width: parent.width - 40; anchors.verticalCenter: parent.verticalCenter
               text: "Menedżer zadań"; color: "white"; font.family: KTheme.font; font.pixelSize: 18; font.bold: true }
        Rectangle {
            width: 32; height: 32; color: xa.containsMouse ? "#c0392b" : "transparent"
            Text { anchors.centerIn: parent; text: "✕"; color: "white"; font.pixelSize: 16 }
            MouseArea { id: xa; anchors.fill: parent; hoverEnabled: true; onClicked: tm.close() }
        }
    }

    ListView {
        x: 16; y: 56; width: parent.width - 32; height: parent.height - 72
        clip: true
        spacing: 4
        model: tm.opened ? tm.shell.windows : []
        delegate: Rectangle {
            id: row
            required property var modelData
            width: ListView.view.width; height: 48
            color: Qt.rgba(1, 1, 1, 0.07)
            Image {
                x: 10; anchors.verticalCenter: parent.verticalCenter; width: 28; height: 28; sourceSize: Qt.size(28, 28)
                source: "image://icon/" + (row.modelData.icon || "application-x-executable")
            }
            Column {
                x: 50; width: parent.width - 50 - 270; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                Text { width: parent.width; elide: Text.ElideRight; text: row.modelData.title
                       color: row.modelData.unresponsive ? "#ff8a80" : "white"; font.family: KTheme.font; font.pixelSize: 14 }
                Text { width: parent.width; elide: Text.ElideRight
                       text: "PID " + row.modelData.pid + "  ·  " + tm.memText(row.modelData.pid, tm.tick)
                             + "  ·  pulpit " + (row.modelData.workspace + 1)
                             + (row.modelData.unresponsive ? "  ·  nie odpowiada" : "")
                       color: Qt.rgba(1, 1, 1, 0.55); font.family: KTheme.font; font.pixelSize: 11 }
            }
            Row {
                anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter; spacing: 6
                component Btn: Rectangle {
                    property string text
                    property color base: Qt.rgba(1, 1, 1, 0.12)
                    signal clicked()
                    width: bt.implicitWidth + 20; height: 30
                    color: ba.containsMouse ? Qt.lighter(base, 1.4) : base
                    Text { id: bt; anchors.centerIn: parent; text: parent.text; color: "white"; font.family: KTheme.font; font.pixelSize: 12 }
                    MouseArea { id: ba; anchors.fill: parent; hoverEnabled: true; onClicked: parent.clicked() }
                }
                Btn { text: "Przełącz"; onClicked: { tm.close(); tm.shell.activate(row.modelData) } }
                Btn { text: "Zamknij"; onClicked: row.modelData.close() }
                Btn { text: "Zakończ"; base: "#a93226"; onClicked: Launcher.killPid(row.modelData.pid) }
            }
        }
    }
    Text {
        visible: tm.shell.windows.length === 0
        anchors.centerIn: parent
        text: "Brak otwartych okien"; color: Qt.rgba(1, 1, 1, 0.6); font.family: KTheme.font; font.pixelSize: 15
    }
}
