import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Bluetooth"
    description: "Słuchawki, głośniki, klawiatury i inne urządzenia bezprzewodowe."
    property var devices: []
    property bool scanning: false
    property string status: ""
    property bool statusOk: true
    property bool busy: false

    Component.onCompleted: Backend.refreshBluetooth()
    Timer { interval: 10000; running: page.visible && !page.scanning && !page.busy; repeat: true; onTriggered: Backend.refreshBluetooth() }
    Connections {
        target: Backend
        function onBtDevices(list) { page.devices = list }
        function onBtScanning(on) { page.scanning = on }
        function onOperationFinished(what, ok, message) {
            if (what !== "bluetooth") return
            page.busy = false
            page.statusOk = ok
            page.status = ok ? "Gotowe." : "Operacja nie powiodła się" + (message ? ": " + message : "")
        }
    }

    Section {
        SettingRow {
            icon: "bluetooth"
            title: "Bluetooth"
            description: !Backend.btKnown ? "Sprawdzanie…" : !Backend.btAvailable ? "Brak adaptera Bluetooth" : Backend.btPowered ? "Włączony" : "Wyłączony"
            Button { visible: Backend.btAvailable && Backend.btPowered; text: page.scanning ? "Szukanie… (8 s)" : "Szukaj urządzeń"
                     icon: "search"; enabled: !page.scanning; onClicked: Backend.btScan() }
            Switch { visible: Backend.btAvailable; checked: Backend.btPowered; onToggled: (v) => Backend.setBtPowered(v); anchors.verticalCenter: parent.verticalCenter }
        }
    }
    InfoBar { visible: page.status !== ""; kind: page.statusOk ? "success" : "error"; text: page.status }

    Section {
        title: "Urządzenia"
        visible: Backend.btPowered
        Repeater {
            model: page.devices
            SettingRow {
                id: dev
                required property var modelData
                title: modelData.name
                description: modelData.connected ? "Połączone" : modelData.paired ? "Sparowane" : modelData.trusted ? "Zaufane" : "Dostępne"
                selected: modelData.connected
                icon: "bluetooth"
                Button {
                    visible: !dev.modelData.connected
                    text: dev.modelData.paired || dev.modelData.trusted ? "Połącz" : "Sparuj"
                    kind: "accent"; enabled: !page.busy
                    onClicked: { page.busy = true; page.status = ""
                                 Backend.btAction(dev.modelData.paired || dev.modelData.trusted ? "connect" : "pair", dev.modelData.mac) }
                }
                Button { visible: dev.modelData.connected; text: "Rozłącz"; enabled: !page.busy
                         onClicked: { page.busy = true; Backend.btAction("disconnect", dev.modelData.mac) } }
                Button { visible: dev.modelData.paired; icon: "delete"; kind: "subtle"; enabled: !page.busy
                         onClicked: { page.busy = true; Backend.btAction("remove", dev.modelData.mac) } }
            }
        }
        SettingRow { visible: page.devices.length === 0; title: "Brak znanych urządzeń"; description: "Użyj „Szukaj urządzeń” – urządzenie musi być w trybie parowania." }
    }
    Label { width: parent.width; secondary: true; level: "caption"
            text: "Urządzenia wymagające potwierdzenia kodu PIN mogą wymagać agenta parowania (np. bluedevil albo bluetoothctl w terminalu)." }
}
