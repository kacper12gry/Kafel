import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Bluetooth"
    description: qsTr("Słuchawki, głośniki, klawiatury i inne urządzenia bezprzewodowe.")
    property string status: ""
    property bool statusOk: true

    Component.onCompleted: Bluetooth.start()
    onVisibleChanged: if (!visible) Bluetooth.stopScan()
    Component.onDestruction: Bluetooth.stopScan()
    Connections {
        target: Bluetooth
        function onFinished(ok, message) { page.statusOk = ok; page.status = message }
    }

    Section {
        SettingRow {
            icon: "bluetooth"
            title: "Bluetooth"
            description: !Bluetooth.known ? qsTr("Sprawdzanie…") : !Bluetooth.available ? qsTr("Brak adaptera Bluetooth") : Bluetooth.powered ? qsTr("Włączony")
                         : Bluetooth.blocked ? qsTr("Zablokowany (tryb samolotowy) – włączenie zdejmie blokadę") : qsTr("Wyłączony")
            Switch { visible: Bluetooth.available; checked: Bluetooth.powered; onToggled: (v) => { page.status = ""; Bluetooth.setPowered(v) } }
        }
        SettingRow {
            visible: Bluetooth.powered
            title: qsTr("Widoczny dla innych urządzeń")
            description: Bluetooth.discoverable ? qsTr("Telefon lub inny komputer znajdzie go teraz jako „%1”. Wyłączy się samo po kilku minutach.").arg(Bluetooth.name)
                                                : qsTr("Włącz, aby sparować ten komputer z telefonu lub innego komputera.")
            Switch { checked: Bluetooth.discoverable; onToggled: (v) => Bluetooth.setDiscoverable(v) }
        }
    }
    InfoBar { visible: page.status !== ""; kind: page.statusOk ? "success" : "error"; text: page.status }

    Section {
        title: qsTr("Urządzenia")
        visible: Bluetooth.powered
        SettingRow {
            title: Bluetooth.scanning ? qsTr("Szukanie urządzeń…") : qsTr("Dodaj urządzenie")
            description: qsTr("Urządzenie musi być w trybie parowania – zwykle trzeba przytrzymać jego przycisk Bluetooth.")
            Button { text: Bluetooth.scanning ? qsTr("Zatrzymaj") : qsTr("Szukaj"); icon: Bluetooth.scanning ? "close" : "search"
                     enabled: !Bluetooth.busy; onClicked: { page.status = ""; Bluetooth.scanning ? Bluetooth.stopScan() : Bluetooth.scan() } }
        }
        Repeater {
            model: Bluetooth.devices
            SettingRow {
                id: dev
                required property var modelData
                readonly property bool pairing: Bluetooth.pairing === modelData.id
                title: modelData.name
                description: pairing ? qsTr("Parowanie…") : modelData.detail
                selected: modelData.connected
                icon: modelData.icon
                Button { visible: dev.pairing; text: qsTr("Przerwij"); onClicked: Bluetooth.cancelPairing() }
                Button {
                    visible: !dev.modelData.connected && !dev.pairing
                    text: dev.modelData.paired ? qsTr("Połącz") : qsTr("Sparuj")
                    kind: "accent"; enabled: !Bluetooth.busy
                    onClicked: { page.status = ""; dev.modelData.paired ? Bluetooth.connectDevice(dev.modelData.id) : Bluetooth.pair(dev.modelData.id) }
                }
                Button { visible: dev.modelData.connected && !dev.pairing; text: qsTr("Rozłącz"); enabled: !Bluetooth.busy
                         onClicked: { page.status = ""; Bluetooth.disconnectDevice(dev.modelData.id) } }
                Button { visible: dev.modelData.paired && !dev.pairing; icon: "delete"; tip: qsTr("Usuń"); kind: "subtle"; enabled: !Bluetooth.busy
                         onClicked: { page.status = ""; Bluetooth.remove(dev.modelData.id) } }
            }
        }
    }
}
