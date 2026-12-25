import QtQuick
import Kafel.Core
import Kafel.Ui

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
    color: Style.surface
    border.color: Style.lineStrong
    border.width: Style.border
    Rectangle { width: parent.width; height: 4; color: Style.accent }

    Timer { interval: 2000; running: tm.opened; repeat: true; onTriggered: tm.tick++ }

    function memText(pid, t) {
        var b = Launcher.processMemory(pid)
        return b > 0 ? (b / 1048576).toFixed(0) + " MB" : "–"
    }

    Keys.onEscapePressed: tm.close()
    focus: opened

    Item {
        x: Style.s4; y: Style.s3 + 4; width: parent.width - 2 * Style.s4; height: Style.controlHeight
        Label { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Menedżer zadań"); level: "title" }
        Button { anchors.right: parent.right; icon: "close"; kind: "subtle"; onClicked: tm.close() }
    }

    ListView {
        x: 16; y: 56; width: parent.width - 32; height: parent.height - 72
        clip: true
        spacing: 4
        model: tm.opened ? tm.shell.windows : []
        delegate: Rectangle {
            id: row
            required property var modelData
            readonly property bool x11: { tm.tick; return Launcher.isXWayland(modelData.pid) }
            readonly property int x11Count: x11 ? tm.shell.windows.filter(w => w.pid === modelData.pid).length : 0
            width: ListView.view.width; height: 52
            color: rma.containsMouse ? Style.surfaceHover : Style.control
            MouseArea { id: rma; anchors.fill: parent; hoverEnabled: true; onDoubleClicked: { tm.close(); tm.shell.activate(row.modelData) } }
            Image {
                x: 10; anchors.verticalCenter: parent.verticalCenter; width: 28; height: 28; sourceSize: Qt.size(28, 28)
                source: KTheme.icon(row.modelData.icon || "application-x-executable")
            }
            Column {
                x: 50; width: parent.width - 50 - actions.width - 20; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                Label { width: parent.width; elide: Text.ElideRight; wrapMode: Text.NoWrap; text: row.modelData.title
                        color: row.modelData.unresponsive ? Style.danger : Style.text }
                Label { width: parent.width; elide: Text.ElideRight; wrapMode: Text.NoWrap; level: "caption"; secondary: true
                       text: (row.x11 ? "X11" : "PID " + row.modelData.pid + "  ·  " + tm.memText(row.modelData.pid, tm.tick))
                             + "  ·  " + qsTr("pulpit %1").arg(row.modelData.workspace + 1)
                             + (row.modelData.unresponsive ? "  ·  " + qsTr("nie odpowiada") : "")
                     }
            }
            Row {
                id: actions
                anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter; spacing: 6
                Button { text: qsTr("Przełącz"); onClicked: { tm.close(); tm.shell.activate(row.modelData) } }
                Button { text: qsTr("Zamknij"); onClicked: row.modelData.close() }
                // programy X11 mają wspólny proces – kończą się wszystkie naraz
                Button { text: row.x11Count > 1 ? qsTr("Zakończ wszystkie X11 (%1)").arg(row.x11Count) : qsTr("Zakończ"); kind: "danger"
                         onClicked: Launcher.killPid(row.modelData.pid) }
            }
        }
    }
    Label {
        visible: tm.shell.windows.length === 0
        anchors.centerIn: parent
        text: qsTr("Brak otwartych okien"); secondary: true
    }
}
