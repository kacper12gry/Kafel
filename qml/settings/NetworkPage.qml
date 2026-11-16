import QtQuick
import QtQuick.Controls.Basic
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Sieć"
    property var networks: []
    property string selected: ""
    property string status: ""
    property bool busy: false

    Component.onCompleted: Backend.refreshNetwork()
    Timer { interval: 8000; running: page.visible && !page.busy; repeat: true; onTriggered: Backend.refreshNetwork() }
    Connections {
        target: Backend
        function onWifiScanned(list) { page.networks = list }
        function onOperationFinished(what, ok, message) {
            if (what !== "wifi") return
            page.busy = false
            page.status = ok ? "Połączono." : "Nie udało się połączyć" + (message ? ": " + message : "")
            if (ok) page.selected = ""
            Backend.refreshNetwork()
        }
    }

    Row {
        spacing: 16
        Text { anchors.verticalCenter: parent.verticalCenter; text: "Wi-Fi"; color: Theme.text; font.family: Theme.font; font.pixelSize: 18 }
        SSwitch { anchors.verticalCenter: parent.verticalCenter; checked: Backend.wifiEnabled; visible: Backend.wifiAvailable
                  onToggled: (v) => Backend.setWifiEnabled(v) }
        Text { anchors.verticalCenter: parent.verticalCenter
               text: !Backend.wifiKnown ? "Sprawdzanie…" : !Backend.wifiAvailable ? "brak karty Wi-Fi" : Backend.activeSsid ? "połączono z " + Backend.activeSsid : Backend.wifiEnabled ? "niepołączono" : "wyłączone"
               color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14 }
        SButton { visible: Backend.activeSsid !== ""; text: "Rozłącz"; onClicked: Backend.disconnectWifi() }
    }
    Text { visible: page.status !== ""; width: parent.width; wrapMode: Text.WordWrap; text: page.status
           color: Theme.accent; font.family: Theme.font; font.pixelSize: 14 }

    Column {
        visible: Backend.wifiAvailable && Backend.wifiEnabled
        width: parent.width; spacing: 1
        Repeater {
            model: page.networks
            Column {
                id: net
                required property var modelData
                width: parent.width
                Rectangle {
                    width: parent.width; height: 46
                    color: ma.containsMouse ? Theme.hover : Theme.panel; border.color: Theme.line
                    Text { x: 16; anchors.verticalCenter: parent.verticalCenter; text: (net.modelData.active ? "✓ " : "") + net.modelData.ssid
                           color: Theme.text; font.family: Theme.font; font.pixelSize: 15; font.bold: net.modelData.active }
                    Text { anchors.right: parent.right; anchors.rightMargin: 16; anchors.verticalCenter: parent.verticalCenter
                           text: (net.modelData.security && net.modelData.security !== "--" ? "🔒 " : "") + net.modelData.signal + "%"
                           color: Theme.subtext; font.family: Theme.font; font.pixelSize: 13 }
                    MouseArea {
                        id: ma; anchors.fill: parent; hoverEnabled: true
                        onClicked: {
                            if (net.modelData.active) return
                            if (!net.modelData.security || net.modelData.security === "--") { page.busy = true; page.status = "Łączenie…"; Backend.connectWifi(net.modelData.ssid, "") }
                            else page.selected = page.selected === net.modelData.ssid ? "" : net.modelData.ssid
                        }
                    }
                }
                Rectangle {
                    visible: page.selected === net.modelData.ssid
                    width: parent.width; height: visible ? 62 : 0
                    color: Theme.panel; border.color: Theme.line
                    TextField {
                        id: pass
                        x: 12; y: 12; width: parent.width - 140; height: 38
                        echoMode: TextInput.Password
                        placeholderText: "Hasło do sieci"
                        color: Theme.text; placeholderTextColor: Theme.subtext
                        font.family: Theme.font; font.pixelSize: 14
                        background: Rectangle { color: Theme.bg; border.color: Theme.line }
                        onAccepted: go.clicked()
                    }
                    SButton {
                        id: go
                        x: parent.width - 116; y: 14; text: "Połącz"; primary: true; enabled: !page.busy
                        onClicked: { page.busy = true; page.status = "Łączenie…"; Backend.connectWifi(net.modelData.ssid, pass.text) }
                    }
                }
            }
        }
    }
    Text { visible: Backend.wifiKnown && Backend.wifiAvailable && Backend.wifiEnabled && page.networks.length === 0; text: "Szukanie sieci…"
           color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14 }

    SButton { visible: Backend.hasNetworkEditor(); text: "Zaawansowane (edytor połączeń)"; onClicked: Backend.openNetworkEditor() }
}
