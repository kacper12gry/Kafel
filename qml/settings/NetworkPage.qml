import QtQuick
import Kafel.Ui
import KafelSettings.Core

Page {
    id: page
    title: "Sieć"
    description: "Wi-Fi, kabel, adresy IP i VPN."
    property string status: ""
    property bool statusOk: true

    Component.onCompleted: { Network.start(); Network.scan() }
    Timer { interval: 15000; running: page.visible && Network.busy === ""; repeat: true; onTriggered: Network.scan() }
    Connections {
        target: Network
        function onFinished(ok, message) { page.statusOk = ok; page.status = message }
        function onPasswordNeeded(busy) {
            const net = Network.networks.find((n) => n.key === busy)
            const message = page.status
            if (net) wifiDialog.start(net, message)
            else if (busy === "hidden") wifiDialog.start(null, message)
            else if (Network.details(busy).login) connectionDialog.start(busy, message)
        }
    }
    function securityText(s) {
        return s === "eap" ? "firmowa (802.1X)" : s === "psk" || s === "sae" ? "zabezpieczona" : s === "wep" ? "słabo zabezpieczona (WEP)" : s === "owe" ? "szyfrowana, bez hasła" : "otwarta"
    }
    function openNetwork(n) {
        page.status = ""
        if (n.saved) Network.activate(n.saved)
        else if (n.security === "open" || n.security === "owe") { const e = Network.connectWifi({ key: n.key }); if (e) { page.statusOk = false; page.status = e } }
        else wifiDialog.start(n)
    }
    FilePicker { id: files }
    WifiDialog { id: wifiDialog; picker: files }
    ConnectionDialog { id: connectionDialog }

    InfoBar { visible: page.status !== ""; kind: page.statusOk ? "success" : "error"; text: page.status }
    InfoBar { visible: Network.known && !Network.available; kind: "error"; text: "Usługa NetworkManager nie działa, więc Kafel nie może zarządzać siecią. Instalacja: " + Backend.installCommand(["nmcli"]) }

    Section {
        visible: Network.available
        SettingRow {
            icon: "network"
            title: "Wi-Fi"
            description: !Network.wifiAvailable ? "Brak karty Wi-Fi" : Network.wifiBlocked ? "Wyłączone przełącznikiem w komputerze"
                       : !Network.wifiEnabled ? "Wyłączone" : Network.ssid ? "Połączono z „" + Network.ssid + "”" : "Nie połączono"
            Switch { visible: Network.wifiAvailable; enabled: !Network.wifiBlocked; checked: Network.wifiEnabled; onToggled: (v) => Network.setWifiEnabled(v); anchors.verticalCenter: parent.verticalCenter }
        }
        Repeater {
            model: Network.wired
            SettingRow {
                required property var modelData
                icon: "display"
                title: "Kabel (" + modelData.device + ")"
                description: modelData.active ? "Połączono" : modelData.connecting ? "Łączenie…" : modelData.cable ? "Rozłączono" : "Kabel odłączony"
                Button { visible: modelData.id !== "" && (modelData.active || modelData.cable) && !modelData.connecting; text: modelData.active ? "Rozłącz" : "Połącz"
                         onClicked: { page.status = ""; modelData.active ? Network.deactivate(modelData.id) : Network.activate(modelData.id) } }
                Button { visible: modelData.id !== ""; icon: "edit"; onClicked: connectionDialog.start(modelData.id) }
            }
        }
    }

    Section {
        title: "Sieci Wi-Fi"
        visible: Network.wifiAvailable && Network.wifiEnabled
        Repeater {
            model: Network.networks
            SettingRow {
                required property var modelData
                icon: modelData.security === "open" || modelData.security === "owe" ? "network" : "lock"
                iconColor: modelData.signal >= 60 ? Style.accentInk : modelData.signal >= 30 ? Style.text : Style.subtext
                title: modelData.ssid
                description: (modelData.active ? "Połączono" : modelData.connecting || Network.busy === modelData.key ? "Łączenie…" : modelData.saved ? "Zapisana" : "Nowa")
                             + "  ·  " + page.securityText(modelData.security) + "  ·  sygnał " + modelData.signal + "%"
                selected: modelData.active
                clickable: !modelData.active && Network.busy === ""
                onClicked: page.openNetwork(modelData)
                Button { visible: modelData.active; text: "Rozłącz"; onClicked: Network.deactivate(modelData.saved) }
                Button { visible: Network.busy === modelData.key; text: "Anuluj"; onClicked: Network.cancel() }
                Button { visible: modelData.saved !== ""; icon: "edit"; onClicked: connectionDialog.start(modelData.saved) }
            }
        }
        SettingRow { visible: Network.networks.length === 0; icon: "search"; iconColor: Style.subtext; title: "Szukanie sieci…" }
        SettingRow {
            icon: "plus"; title: "Sieć ukryta"; description: Network.busy === "hidden" ? "Łączenie…" : "Sieć, która nie rozgłasza nazwy"
            clickable: Network.busy === ""; chevron: Network.busy === ""
            onClicked: { page.status = ""; wifiDialog.start(null) }
            Button { visible: Network.busy === "hidden"; text: "Anuluj"; onClicked: Network.cancel() }
        }
    }

    Section {
        title: "VPN"
        description: "Pliki WireGuard (.conf) i OpenVPN (.ovpn) – daje je administrator albo dostawca VPN."
        visible: Network.available
        Repeater {
            model: Network.vpns
            SettingRow {
                required property var modelData
                icon: "lock"
                title: modelData.name
                description: modelData.type + "  ·  " + (modelData.active ? "Połączono" : modelData.connecting ? "Łączenie…" : "Rozłączono")
                selected: modelData.active
                Button { icon: "edit"; onClicked: connectionDialog.start(modelData.id) }
                Switch { checked: modelData.active || modelData.connecting; enabled: Network.busy === "" || modelData.connecting; anchors.verticalCenter: parent.verticalCenter
                         onToggled: (v) => { page.status = ""; if (v) Network.activate(modelData.id); else if (Network.busy === modelData.id) Network.cancel(); else Network.deactivate(modelData.id) } }
            }
        }
        SettingRow {
            icon: "plus"; title: "Dodaj VPN z pliku"; clickable: true; chevron: true
            onClicked: { page.status = ""; files.pick("Plik VPN", ["conf", "ovpn"], (p) => { const e = Network.importVpn(p); if (e) { page.statusOk = false; page.status = e } }) }
        }
    }

    Section {
        title: "Zapisane sieci poza zasięgiem"
        visible: Network.remembered.length > 0
        Repeater {
            model: Network.remembered
            SettingRow {
                required property var modelData
                icon: "network"; iconColor: Style.subtext
                title: modelData.name
                Button { icon: "edit"; onClicked: connectionDialog.start(modelData.id) }
            }
        }
    }
}
