import QtQuick
import Kafel.Ui
import KafelSettings.Core

// Nowa drukarka: wybrana ze znalezionych albo z adresu. Sterownik tylko tam, gdzie drukarka nie umie bez niego (IPP / AirPrint).
Modal {
    id: dlg
    property string picked              // adres znalezionej drukarki
    property bool named: false          // nazwa wpisana ręcznie – nie podpowiadaj
    property bool ownDriver: false
    property string driver
    readonly property var device: Printers.devices.find((d) => d.id === picked) || null
    readonly property string uri: device ? device.id : Printers.uriFor(address.text)
    readonly property bool needsDriver: device ? !device.driverless : /^(socket|lpd|smb|usb|hp|hpfax):/.test(uri)
    readonly property bool choosing: ownDriver || needsDriver
    readonly property bool waiting: Printers.busy === "add"
    title: qsTr("Dodaj drukarkę")
    okText: waiting ? qsTr("Dodawanie…") : qsTr("Dodaj")
    okEnabled: Printers.busy === "" && uri !== "" && title_.text.trim() !== "" && (!choosing || driver !== "")
    dialogWidth: 600

    function start() {
        picked = ""; named = false; ownDriver = false; driver = ""; address.text = ""; title_.text = ""; filter.text = ""
        open()
        Printers.findDevices(false)
        address.input.forceActiveFocus()
    }
    onAccepted: { if (!okEnabled) return; error = ""; Printers.add(uri, title_.text, choosing ? driver : "") }
    onChoosingChanged: if (choosing) { Printers.loadDrivers(); if (device && filter.text === "") filter.text = device.model }
    onDeviceChanged: if (device && needsDriver) filter.text = device.model
    Connections {
        target: Printers
        enabled: dlg.opened
        function onFinished(op, ok, message) { if (op !== "add") return; if (ok) dlg.close(); else dlg.error = message }
    }

    SelectList {
        width: parent.width; height: 170
        enabled: !dlg.waiting
        model: Printers.devices; current: dlg.picked
        emptyText: Printers.search === "running" ? qsTr("Szukanie drukarek…") : Printers.search === "denied" ? qsTr("Szukanie wymaga hasła administratora") : qsTr("Nie znaleziono drukarek")
        onSelected: (id) => { dlg.picked = id; address.text = ""; dlg.driver = ""; if (!dlg.named) title_.text = dlg.device.label }
    }
    Button {
        visible: Printers.search !== "running"; text: Printers.search === "denied" ? qsTr("Szukaj jako administrator") : qsTr("Szukaj ponownie"); icon: "search"
        enabled: !dlg.waiting; onClicked: { dlg.picked = ""; Printers.findDevices(Printers.search === "denied") }
    }
    FormRow {
        label: qsTr("Albo adres")
        TextField { id: address; width: parent.width; enabled: !dlg.waiting; placeholder: qsTr("np. 192.168.1.50 albo drukarka.local"); onAccepted: dlg.accepted()
                    onTextChanged: if (text !== "") { dlg.picked = ""; if (!dlg.named) title_.text = text.replace(/^[a-z]+:\/\//, "").replace(/[:\/].*$/, "") } }
    }
    FormRow { label: qsTr("Nazwa"); TextField { id: title_; width: parent.width; enabled: !dlg.waiting; placeholder: qsTr("np. Drukarka w biurze"); onKeyPressed: dlg.named = true; onAccepted: dlg.accepted() } }
    FormRow {
        label: qsTr("Sterownik")
        Dropdown { width: parent.width; enabled: !dlg.waiting && !dlg.needsDriver; current: dlg.choosing ? "list" : "auto"
                   model: [{ id: "auto", label: qsTr("Niepotrzebny (większość nowych drukarek)") }, { id: "list", label: qsTr("Z listy") }]; onSelected: (v) => dlg.ownDriver = v === "list" }
    }
    TextField { id: filter; visible: dlg.choosing; width: parent.width; enabled: !dlg.waiting; placeholder: qsTr("Szukaj modelu, np. LaserJet 1020") }
    SelectList {
        visible: dlg.choosing; width: parent.width; height: 150
        enabled: !dlg.waiting
        current: dlg.driver
        model: {
            if (!dlg.choosing) return []
            var words = filter.text.toLowerCase().split(/\s+/).filter((w) => w), out = []
            for (var d of Printers.drivers) {
                var l = d.label.toLowerCase()
                if (words.every((w) => l.indexOf(w) >= 0)) out.push(d)
                if (out.length === 200) break
            }
            return out
        }
        emptyText: Printers.drivers.length ? qsTr("Nic nie pasuje – wpisz krótszą nazwę modelu") : qsTr("Wczytywanie listy…")
        onSelected: (id) => dlg.driver = id
    }
}
