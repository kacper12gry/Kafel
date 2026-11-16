import QtQuick
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Bluetooth"
    property var devices: []
    property bool scanning: false
    property string status: ""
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
            page.status = ok ? "Gotowe." : "Operacja nie powiodła się" + (message ? ": " + message : "")
        }
    }

    Row {
        spacing: 16
        Text { anchors.verticalCenter: parent.verticalCenter; text: "Bluetooth"; color: Theme.text; font.family: Theme.font; font.pixelSize: 18 }
        SSwitch { anchors.verticalCenter: parent.verticalCenter; visible: Backend.btAvailable; checked: Backend.btPowered
                  onToggled: (v) => Backend.setBtPowered(v) }
        Text { anchors.verticalCenter: parent.verticalCenter
               text: !Backend.btKnown ? "Sprawdzanie…" : !Backend.btAvailable ? "brak adaptera Bluetooth" : Backend.btPowered ? "włączony" : "wyłączony"
               color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14 }
        SButton { visible: Backend.btAvailable && Backend.btPowered; text: page.scanning ? "Szukanie… (8 s)" : "Szukaj urządzeń"
                  enabled: !page.scanning; onClicked: Backend.btScan() }
    }
    Text { visible: page.status !== ""; width: parent.width; wrapMode: Text.WordWrap; text: page.status
           color: Theme.accent; font.family: Theme.font; font.pixelSize: 14 }

    Column {
        visible: Backend.btPowered
        width: parent.width; spacing: 1
        Repeater {
            model: page.devices
            Rectangle {
                id: dev
                required property var modelData
                width: parent.width; height: 56
                color: Theme.panel; border.color: Theme.line
                Column {
                    x: 16; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                    Text { text: dev.modelData.name; color: Theme.text; font.family: Theme.font; font.pixelSize: 15 }
                    Text { text: dev.modelData.connected ? "połączone" : dev.modelData.paired ? "sparowane" : dev.modelData.trusted ? "zaufane" : "dostępne"
                           color: dev.modelData.connected ? Theme.accent : Theme.subtext; font.family: Theme.font; font.pixelSize: 12 }
                }
                Row {
                    anchors.right: parent.right; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter; spacing: 6
                    SButton {
                        visible: !dev.modelData.connected
                        text: dev.modelData.paired || dev.modelData.trusted ? "Połącz" : "Sparuj"
                        primary: true; enabled: !page.busy
                        onClicked: { page.busy = true; page.status = "Łączenie…"
                                     Backend.btAction(dev.modelData.paired || dev.modelData.trusted ? "connect" : "pair", dev.modelData.mac) }
                    }
                    SButton { visible: dev.modelData.connected; text: "Rozłącz"; enabled: !page.busy
                              onClicked: { page.busy = true; Backend.btAction("disconnect", dev.modelData.mac) } }
                    SButton { visible: dev.modelData.paired; text: "Usuń"; enabled: !page.busy
                              onClicked: { page.busy = true; Backend.btAction("remove", dev.modelData.mac) } }
                }
            }
        }
    }
    Text { visible: Backend.btPowered && page.devices.length === 0; text: "Brak znanych urządzeń. Użyj „Szukaj urządzeń”."
           color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14 }
    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Urządzenia wymagające potwierdzenia kodu PIN mogą wymagać agenta parowania (np. bluedevil albo bluetoothctl w terminalu)."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 13
    }
}
