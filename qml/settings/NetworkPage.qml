import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Sieć"
    description: "Sieci Wi-Fi w zasięgu. Sieć z hasłem: stuknij ją, wpisz hasło i połącz."
    property var networks: []
    property string selected: ""
    property string status: ""
    property bool statusOk: true
    property bool busy: false

    Component.onCompleted: Backend.refreshNetwork()
    Timer { interval: 8000; running: page.visible && !page.busy; repeat: true; onTriggered: Backend.refreshNetwork() }
    Connections {
        target: Backend
        function onWifiScanned(list) { page.networks = list }
        function onOperationFinished(what, ok, message) {
            if (what !== "wifi") return
            page.busy = false
            page.statusOk = ok
            page.status = ok ? "Połączono." : "Nie udało się połączyć" + (message ? ": " + message : "")
            if (ok) page.selected = ""
            Backend.refreshNetwork()
        }
    }
    function secured(n) { return n.security && n.security !== "--" }

    Section {
        SettingRow {
            icon: "network"
            title: "Wi-Fi"
            description: !Backend.wifiKnown ? "Sprawdzanie…" : !Backend.wifiAvailable ? "Brak karty Wi-Fi"
                       : Backend.activeSsid ? "Połączono z " + Backend.activeSsid : Backend.wifiEnabled ? "Nie połączono" : "Wyłączone"
            Button { visible: Backend.activeSsid !== ""; text: "Rozłącz"; onClicked: Backend.disconnectWifi() }
            Switch { visible: Backend.wifiAvailable; checked: Backend.wifiEnabled; onToggled: (v) => Backend.setWifiEnabled(v); anchors.verticalCenter: parent.verticalCenter }
        }
        SettingRow {
            visible: Backend.hasNetworkEditor()
            icon: "external"
            title: "Zaawansowane"
            description: "Edytor połączeń: VPN, kable, adresy IP."
            clickable: true; chevron: true
            onClicked: Backend.openNetworkEditor()
        }
    }
    InfoBar { visible: page.status !== ""; kind: page.statusOk ? "success" : "error"; text: page.status }

    Section {
        title: "Dostępne sieci"
        visible: Backend.wifiAvailable && Backend.wifiEnabled
        Repeater {
            model: page.networks
            SettingRow {
                id: net
                required property var modelData
                icon: "network"
                iconColor: modelData.signal >= 60 ? Style.accentInk : modelData.signal >= 30 ? Style.text : Style.subtext
                title: modelData.ssid
                description: (modelData.active ? "Połączono  ·  " : "") + (page.secured(modelData) ? "zabezpieczona" : "otwarta") + "  ·  sygnał " + modelData.signal + "%"
                selected: modelData.active
                clickable: !modelData.active
                onClicked: {
                    if (!page.secured(modelData)) { page.busy = true; page.status = ""; Backend.connectWifi(modelData.ssid, "") }
                    else page.selected = page.selected === modelData.ssid ? "" : modelData.ssid
                }
                Icon { visible: page.secured(net.modelData); name: "lock"; size: 16; color: Style.subtext; anchors.verticalCenter: parent.verticalCenter }
                below: [
                    Row {
                        visible: page.selected === net.modelData.ssid
                        spacing: Style.s2
                        bottomPadding: Style.s1
                        TextField { id: pass; width: 320; password: true; placeholder: "Hasło do sieci"; onAccepted: go.clicked() }
                        Button { id: go; text: "Połącz"; kind: "accent"; enabled: !page.busy && pass.text !== ""
                                 onClicked: { page.busy = true; page.status = ""; Backend.connectWifi(net.modelData.ssid, pass.text) } }
                    }
                ]
            }
        }
        SettingRow { visible: Backend.wifiKnown && page.networks.length === 0; icon: "search"; iconColor: Style.subtext; title: "Szukanie sieci…" }
    }
}
