import QtQuick
import Kafel.Core
import Kafel.Ui

// Menedżer zadań (Ctrl+Shift+Esc): programy z oknami (przełączanie, zamykanie, wymuszone zakończenie), wszystkie procesy
// i wykresy zużycia. Dane: Processes (src/processes.*), tylko przy otwartym oknie.
Rectangle {
    id: tm
    property var shell
    property bool opened: false
    property string tab: "programs"
    property var picked: null              // zaznaczony proces: { pid, start, name, command, own }
    property bool asked: false             // zaznaczony dostał już prośbę o zakończenie – następna jest wymuszona
    property string problem: ""
    readonly property alias tabs: tabs
    readonly property alias search: search
    readonly property alias processList: list
    readonly property alias endButton: endButton

    function open() { if (shell.locked) return; shell.startOpen = false; problem = ""; opened = true; forceActiveFocus() }
    function close() { opened = false; focus = false; search.text = ""; search.input.focus = false; pick(null) }
    function pick(p) { picked = p; asked = false; problem = "" }

    Binding { target: Processes; property: "active"; value: tm.opened }
    Binding { target: Processes; property: "filter"; value: search.text.trim() }
    Connections {
        target: Processes
        function onSampled() { if (tm.picked && !Processes.alive(tm.picked.pid, tm.picked.start)) tm.pick(null) }
    }

    visible: opened
    width: Math.min(860, parent.width - 80)
    height: Math.min(600, parent.height - 100)
    x: (parent.width - width) / 2
    y: Math.max(0, (parent.height - KTheme.taskbarHeight - height) / 2)
    color: Style.surface
    border.color: Style.lineStrong
    border.width: Style.border
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; hoverEnabled: true; onWheel: (w) => w.accepted = true; onPressed: tm.forceActiveFocus() }
    Rectangle { width: parent.width; height: 4; color: Style.accent }

    function memText(bytes) {
        if (!(bytes > 0)) return "–"
        return bytes >= 1073741824 ? Qt.locale().toString(bytes / 1073741824, "f", 1) + " GB" : Math.max(1, Math.round(bytes / 1048576)) + " MB"
    }
    function cpuText(part) { const p = part * 100; return (p >= 10 || p < 0.05 ? Math.round(p) : Qt.locale().toString(p, "f", 1)) + "%" }
    function rateText(b) {
        return b >= 1048576 ? Qt.locale().toString(b / 1048576, "f", 1) + " MB/s" : Math.round(b / 1024) + " kB/s"
    }

    Keys.onEscapePressed: tm.close()

    Item {
        id: header
        x: Style.s4; y: Style.s3 + 4; width: parent.width - 2 * Style.s4; height: Style.controlHeight
        Label { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Menedżer zadań"); level: "title" }
        Row {
            anchors.right: parent.right
            spacing: Style.s3
            Segmented {
                id: tabs
                model: [{ id: "programs", label: qsTr("Programy") }, { id: "processes", label: qsTr("Procesy") }, { id: "usage", label: qsTr("Wydajność") }]
                current: tm.tab
                onSelected: (id) => tm.tab = id
            }
            Button { icon: "close"; tip: qsTr("Zamknij"); kind: "subtle"; onClicked: tm.close() }
        }
    }
    Item {
        id: body
        x: Style.s4; y: 62; width: parent.width - 2 * Style.s4; height: parent.height - y - Style.s4

        // ---------- programy z oknami ----------
        ListView {
            id: programs
            anchors.fill: parent
            visible: tm.tab === "programs"
            clip: true
            spacing: 4
            boundsBehavior: Flickable.StopAtBounds
            model: tm.opened ? tm.shell.windows : []
            delegate: Rectangle {
                id: row
                required property var modelData
                readonly property var use: { Processes.totals; return Processes.usage(modelData.pid) }
                readonly property bool x11: { Processes.totals; return Launcher.isXWayland(modelData.pid) }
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
                    Label { width: parent.width; elide: Text.ElideRight; wrapMode: Text.NoWrap; textFormat: Text.PlainText; text: row.modelData.title
                            color: row.modelData.unresponsive ? Style.danger : Style.text }
                    Label { width: parent.width; elide: Text.ElideRight; wrapMode: Text.NoWrap; level: "caption"; secondary: true
                           text: (row.x11 ? "X11" : qsTr("procesor %1  ·  pamięć %2").arg(tm.cpuText(row.use.cpu)).arg(tm.memText(row.use.memory)))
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
            ScrollBar { flickable: programs }
            Label {
                visible: tm.shell.windows.length === 0
                anchors.centerIn: parent
                text: qsTr("Brak otwartych okien"); secondary: true
            }
        }

        // ---------- procesy ----------
        Item {
            id: processes
            anchors.fill: parent
            visible: tm.tab === "processes"
            readonly property int wPid: 76
            readonly property int wUser: 120
            readonly property int wCpu: 90
            readonly property int wMemory: 96
            TextField {
                id: search
                width: 280
                placeholder: qsTr("Szukaj procesu")
                onKeyPressed: (e) => { if (e.key === Qt.Key_Escape) { if (text !== "") text = ""; else tm.close(); e.accepted = true } }
            }
            Label { anchors.right: parent.right; y: 8; secondary: true; text: qsTr("Procesy: %1").arg(Processes.count) }

            component Head: Item {
                id: head
                property string key
                property string label
                property bool toRight: false
                height: 30
                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    x: head.toRight ? parent.width - width - 8 : 8
                    spacing: 4
                    Label { text: head.label; level: "caption"; wrapMode: Text.NoWrap; color: Processes.sortKey === head.key ? Style.accentInk : Style.subtext }
                    Icon { visible: Processes.sortKey === head.key; anchors.verticalCenter: parent.verticalCenter; name: Processes.descending ? "chevron-down" : "chevron-up"; size: 12; color: Style.accentInk }
                }
                MouseArea { anchors.fill: parent; onClicked: { Processes.sortBy(head.key); list.positionViewAtBeginning() } }
            }
            Row {
                id: heads
                y: search.height + Style.s2
                Head { key: "name"; label: qsTr("Nazwa"); width: processes.width - processes.wPid - processes.wUser - processes.wCpu - processes.wMemory - 12 }
                Head { key: "pid"; label: "PID"; width: processes.wPid; toRight: true }
                Head { key: "user"; label: qsTr("Użytkownik"); width: processes.wUser }
                Head { key: "cpu"; label: qsTr("Procesor"); width: processes.wCpu; toRight: true }
                Head { key: "memory"; label: qsTr("Pamięć"); width: processes.wMemory; toRight: true }
            }
            Rectangle { y: heads.y + heads.height; width: parent.width; height: 1; color: Style.lineStrong }
            ListView {
                id: list
                y: heads.y + heads.height + 1
                width: parent.width; height: parent.height - y - foot.height - Style.s3
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: Processes
                delegate: Rectangle {
                    id: proc
                    required property int pid
                    required property string name
                    required property string command
                    required property string user
                    required property double cpu
                    required property double memory
                    required property bool own
                    required property double start
                    readonly property bool chosen: !!tm.picked && tm.picked.pid === pid && tm.picked.start === start
                    width: ListView.view.width; height: 28
                    color: chosen ? Style.accentSoft : pma.containsMouse ? Style.surfaceHover : "transparent"
                    MouseArea { id: pma; anchors.fill: parent; hoverEnabled: true
                                onClicked: { tm.forceActiveFocus(); if (!proc.chosen) tm.pick({ pid: proc.pid, start: proc.start, name: proc.name, command: proc.command, own: proc.own }) } }
                    component Cell: Label { width: 0; anchors.verticalCenter: parent.verticalCenter; leftPadding: 8; rightPadding: 8; elide: Text.ElideRight; wrapMode: Text.NoWrap
                                            textFormat: Text.PlainText; font.pixelSize: 13 }
                    Row {
                        anchors.verticalCenter: parent.verticalCenter
                        height: 20
                        Cell { width: processes.width - processes.wPid - processes.wUser - processes.wCpu - processes.wMemory - 12; text: proc.name }
                        Cell { width: processes.wPid; text: proc.pid; secondary: true; horizontalAlignment: Text.AlignRight }
                        Cell { width: processes.wUser; text: proc.user; secondary: true }
                        Cell { width: processes.wCpu; text: tm.cpuText(proc.cpu); horizontalAlignment: Text.AlignRight; font.weight: proc.cpu >= 0.1 ? Font.DemiBold : Font.Normal }
                        Cell { width: processes.wMemory; text: tm.memText(proc.memory); horizontalAlignment: Text.AlignRight }
                    }
                }
                ScrollBar { flickable: list }
                Label { anchors.centerIn: parent; visible: list.count === 0 && search.text !== ""; secondary: true; text: qsTr("Nic nie pasuje") }
            }
            Item {
                id: foot
                anchors.bottom: parent.bottom
                width: parent.width; height: 44
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - endButton.width - Style.s3
                    Label {
                        width: parent.width; elide: Text.ElideRight; wrapMode: Text.NoWrap; textFormat: Text.PlainText
                        text: tm.picked ? tm.picked.name + "  ·  PID " + tm.picked.pid : qsTr("Wybierz proces, żeby zobaczyć jego polecenie albo go zakończyć.")
                        secondary: !tm.picked
                    }
                    Label {
                        width: parent.width; elide: Text.ElideMiddle; wrapMode: Text.NoWrap; textFormat: Text.PlainText; level: "caption"
                        visible: text !== ""
                        color: tm.problem !== "" || tm.asked ? Style.danger : Style.subtext
                        text: !tm.picked ? "" : tm.problem !== "" ? tm.problem
                              : tm.asked ? qsTr("Proces dostał prośbę o zakończenie. Wymuszenie kończy go od razu, bez zapisu danych.")
                              : tm.picked.own ? tm.picked.command : qsTr("Proces systemu albo innego użytkownika – nie da się go tu zakończyć.")
                    }
                }
                Button {
                    id: endButton
                    anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                    kind: "danger"
                    enabled: !!tm.picked && tm.picked.own
                    text: tm.asked ? qsTr("Wymuś zakończenie") : qsTr("Zakończ proces")
                    onClicked: {
                        if (!Processes.end(tm.picked.pid, tm.picked.start, tm.asked)) tm.problem = qsTr("Nie udało się zakończyć tego procesu.")
                        else tm.asked = true
                    }
                }
            }
        }

        // ---------- wydajność ----------
        Grid {
            id: graphs
            anchors.fill: parent
            visible: tm.tab === "usage"
            columns: 2
            spacing: Style.s5
            readonly property var now: Processes.totals
            readonly property var past: Processes.history
            readonly property real cellW: (width - spacing) / 2
            readonly property real cellH: (height - spacing) / 2
            function series(key) { return past[key] || [] }
            UsageGraph {
                width: graphs.cellW; height: graphs.cellH
                title: qsTr("Procesor"); value: tm.cpuText(graphs.now.cpu || 0)
                detail: qsTr("Procesy: %1  ·  wątki: %2").arg(graphs.now.processes || 0).arg(graphs.now.threads || 0)
                first: graphs.series("cpu")
            }
            UsageGraph {
                width: graphs.cellW; height: graphs.cellH
                title: qsTr("Pamięć"); value: tm.memText(graphs.now.memory)
                detail: qsTr("z %1").arg(tm.memText(graphs.now.memoryTotal)) + (graphs.now.swapTotal > 0 ? "  ·  " + qsTr("wymiana %1 z %2").arg(tm.memText(graphs.now.swap)).arg(tm.memText(graphs.now.swapTotal)) : "")
                first: graphs.series("memory")
            }
            UsageGraph {
                width: graphs.cellW; height: graphs.cellH
                title: qsTr("Dysk"); value: tm.rateText((graphs.now.diskRead || 0) + (graphs.now.diskWrite || 0))
                detail: qsTr("odczyt %1  ·  zapis %2 (linia przerywana)").arg(tm.rateText(graphs.now.diskRead || 0)).arg(tm.rateText(graphs.now.diskWrite || 0))
                first: graphs.series("diskRead"); second: graphs.series("diskWrite"); limit: 0; floor: 1048576
            }
            UsageGraph {
                width: graphs.cellW; height: graphs.cellH
                title: qsTr("Sieć"); value: tm.rateText((graphs.now.netDown || 0) + (graphs.now.netUp || 0))
                detail: qsTr("pobieranie %1  ·  wysyłanie %2 (linia przerywana)").arg(tm.rateText(graphs.now.netDown || 0)).arg(tm.rateText(graphs.now.netUp || 0))
                first: graphs.series("netDown"); second: graphs.series("netUp"); limit: 0; floor: 102400
            }
        }
    }
}
