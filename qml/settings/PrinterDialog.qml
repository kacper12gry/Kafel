import QtQuick
import Kafel.Ui
import KafelSettings.Core

// Jedna drukarka: stan, tusz, kolejka i działania.
Modal {
    id: dlg
    property string name
    property bool confirming: false     // drugie kliknięcie „Usuń”
    readonly property var printer: Printers.printers.find((p) => p.id === name) || null
    readonly property var queue: Printers.jobs.filter((j) => j.printer === name)
    readonly property bool idle: Printers.busy === ""
    property string note
    title: printer ? printer.title : ""
    okText: ""; cancelText: qsTr("Zamknij")
    dialogWidth: 600
    extraButtons: printer && !printer.automatic ? [{ id: "remove", label: confirming ? qsTr("Na pewno usuń") : qsTr("Usuń drukarkę"), kind: confirming ? "danger" : "standard", enabled: idle }] : []

    function show(id) { name = id; note = ""; confirming = false; open() }
    onPrinterChanged: if (!printer && opened) close()                   // usunięta
    onExtra: { if (confirming) Printers.remove(name); else confirming = true }
    Connections {
        target: Printers
        enabled: dlg.opened
        function onFinished(op, ok, message) { dlg.confirming = false; dlg.error = ok ? "" : message; dlg.note = ok ? message : "" }
    }

    Label { width: parent.width; text: dlg.printer ? [dlg.printer.detail, dlg.printer.model, dlg.printer.location].filter((s) => s).join("\n") : ""; secondary: true }
    Repeater {
        model: dlg.printer ? dlg.printer.supplies : []
        FormRow {
            required property var modelData
            label: modelData.name
            Item {
                width: parent.width; height: Style.controlHeight
                Rectangle {
                    y: 13; width: parent.width - 60; height: 8; color: Style.line
                    Rectangle { width: parent.width * modelData.level / 100; height: 8; color: /^#[0-9A-Fa-f]{6}$/.test(modelData.color) ? modelData.color : Style.accent
                                border.width: 1; border.color: Style.lineStrong }
                }
                Label { anchors.right: parent.right; height: parent.height; verticalAlignment: Text.AlignVCenter; text: modelData.level + "%" }
            }
        }
    }
    Row {
        spacing: Style.s2
        Button { text: qsTr("Drukuj stronę testową"); enabled: dlg.idle; onClicked: { dlg.error = ""; Printers.printTestPage(dlg.name) } }
        Button { text: dlg.printer && dlg.printer.paused ? qsTr("Wznów") : qsTr("Wstrzymaj"); kind: dlg.printer && dlg.printer.paused ? "accent" : "standard"; enabled: dlg.idle
                 onClicked: { dlg.error = ""; Printers.setPaused(dlg.name, !dlg.printer.paused) } }
        Button { visible: !!dlg.printer && !dlg.printer.isDefault; text: qsTr("Ustaw jako domyślną"); enabled: dlg.idle; onClicked: { dlg.error = ""; Printers.setDefault(dlg.name) } }
    }
    InfoBar { visible: dlg.note !== ""; kind: "success"; text: dlg.note }
    Label { text: qsTr("Kolejka"); level: "subtitle"; topPadding: Style.s2 }
    Label { visible: dlg.queue.length === 0; text: qsTr("Nic nie czeka na wydruk."); secondary: true }
    Column {
        width: parent.width
        Repeater {
            model: dlg.queue
            SettingRow {
                id: job
                required property var modelData
                title: modelData.title; description: modelData.detail
                Button { text: qsTr("Anuluj"); onClicked: { dlg.error = ""; Printers.cancelJob(job.modelData.id) } }
            }
        }
    }
}
