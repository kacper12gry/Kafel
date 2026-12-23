import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: qsTr("Drukarki")
    description: qsTr("Drukarki sieciowe programy zwykle znajdują same. Dodaj tu te, których nie widać w oknie drukowania.")
    property string status: ""
    property bool statusOk: true

    Component.onCompleted: Printers.active = Qt.binding(() => page.visible)
    Component.onDestruction: Printers.active = false
    Connections {
        target: Printers
        function onFinished(op, ok, message) {
            if ((details.opened && !(op === "remove" && ok)) || (op === "add" && !ok)) return         // komunikat pokazuje okno
            page.statusOk = ok; page.status = message
        }
    }
    AddPrinterDialog { id: adding }
    PrinterDialog { id: details }

    InfoBar {
        visible: Printers.state === "missing"; kind: "warning"; title: qsTr("Brak usługi druku (CUPS)")
        text: qsTr("Instalacja: ") + Printers.command
    }
    InfoBar {
        visible: Printers.state === "stopped"; kind: "warning"; title: qsTr("Usługa druku nie działa")
        text: qsTr("Po uruchomieniu będzie włączać się razem z komputerem.")
        Button { text: qsTr("Uruchom"); enabled: Printers.busy === ""; onClicked: { page.status = ""; Printers.startService() } }
    }
    InfoBar { visible: page.status !== ""; kind: page.statusOk ? "success" : "error"; text: page.status }

    Section {
        visible: Printers.state === "ready"
        Repeater {
            model: Printers.printers
            SettingRow {
                id: row
                required property var modelData
                readonly property int waiting: Printers.jobs.filter((j) => j.printer === modelData.id).length
                icon: "printer"; title: modelData.title
                description: modelData.detail + (waiting ? " · " + qsTr("w kolejce: %1").arg(waiting) : "")
                iconColor: modelData.problem ? Style.warning : Style.accentInk
                clickable: true; chevron: true
                onClicked: { page.status = ""; details.show(modelData.id) }
                Badge { visible: row.modelData.isDefault; text: qsTr("Domyślna"); anchors.verticalCenter: parent.verticalCenter }
            }
        }
        SettingRow {
            icon: "plus"; title: qsTr("Dodaj drukarkę")
            description: Printers.printers.length ? "" : qsTr("Nie ma jeszcze żadnej drukarki.")
            clickable: true; chevron: true
            onClicked: { page.status = ""; adding.start() }
        }
    }
}
