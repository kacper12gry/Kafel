import QtQuick
import Kafel.Ui
import KafelSettings.Core

Page {
    id: page
    title: qsTr("Sieć")
    description: qsTr("Wi-Fi, kabel, adresy IP i VPN.")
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
        return s === "eap" ? qsTr("firmowa (802.1X)") : s === "psk" || s === "sae" ? qsTr("zabezpieczona") : s === "wep" ? qsTr("słabo zabezpieczona (WEP)") : s === "owe" ? qsTr("szyfrowana, bez hasła") : qsTr("otwarta")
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
    InfoBar { visible: Network.known && !Network.available; kind: "error"; text: qsTr("Usługa NetworkManager nie działa, więc Kafel nie może zarządzać siecią. Instalacja: ") + Backend.installCommand(["nmcli"]) }

    Section {
        visible: Network.available
        SettingRow {
            icon: "network"
            title: "Wi-Fi"
            description: !Network.wifiAvailable ? qsTr("Brak karty Wi-Fi") : Network.wifiBlocked ? qsTr("Wyłączone przełącznikiem w komputerze")
                       : !Network.wifiEnabled ? qsTr("Wyłączone") : Network.ssid ? qsTr("Połączono z „%1”").arg(Network.ssid) : qsTr("Nie połączono")
            Switch { visible: Network.wifiAvailable; enabled: !Network.wifiBlocked; checked: Network.wifiEnabled; onToggled: (v) => Network.setWifiEnabled(v); anchors.verticalCenter: parent.verticalCenter }
        }
        Repeater {
            model: Network.wired
            SettingRow {
                required property var modelData
                icon: "display"
                title: qsTr("Kabel (%1)").arg(modelData.device)
                description: modelData.active ? qsTr("Połączono") : modelData.connecting ? qsTr("Łączenie…") : modelData.cable ? qsTr("Rozłączono") : qsTr("Kabel odłączony")
                Button { visible: modelData.id !== "" && (modelData.active || modelData.cable) && !modelData.connecting; text: modelData.active ? qsTr("Rozłącz") : qsTr("Połącz")
                         onClicked: { page.status = ""; modelData.active ? Network.deactivate(modelData.id) : Network.activate(modelData.id) } }
                Button { visible: modelData.id !== ""; icon: "edit"; tip: qsTr("Zmień ustawienia połączenia"); onClicked: connectionDialog.start(modelData.id) }
            }
        }
    }

    Section {
        title: qsTr("Sieci Wi-Fi")
        visible: Network.wifiAvailable && Network.wifiEnabled
        Repeater {
            model: Network.networks
            SettingRow {
                required property var modelData
                icon: modelData.security === "open" || modelData.security === "owe" ? "network" : "lock"
                iconColor: modelData.signal >= 60 ? Style.accentInk : modelData.signal >= 30 ? Style.text : Style.subtext
                title: modelData.ssid
                description: (modelData.active ? qsTr("Połączono") : modelData.connecting || Network.busy === modelData.key ? qsTr("Łączenie…") : modelData.saved ? qsTr("Zapisana") : qsTr("Nowa"))
                             + "  ·  " + page.securityText(modelData.security) + "  ·  " + qsTr("sygnał %1%").arg(modelData.signal)
                selected: modelData.active
                clickable: !modelData.active && Network.busy === ""
                onClicked: page.openNetwork(modelData)
                Button { visible: modelData.active; text: qsTr("Rozłącz"); onClicked: Network.deactivate(modelData.saved) }
                Button { visible: Network.busy === modelData.key; text: qsTr("Anuluj"); onClicked: Network.cancel() }
                Button { visible: modelData.saved !== ""; icon: "edit"; tip: qsTr("Zmień ustawienia połączenia"); onClicked: connectionDialog.start(modelData.saved) }
            }
        }
        SettingRow { visible: Network.networks.length === 0; icon: "search"; iconColor: Style.subtext; title: qsTr("Szukanie sieci…") }
        SettingRow {
            icon: "plus"; title: qsTr("Sieć ukryta"); description: Network.busy === "hidden" ? qsTr("Łączenie…") : qsTr("Sieć, która nie rozgłasza nazwy")
            clickable: Network.busy === ""; chevron: Network.busy === ""
            onClicked: { page.status = ""; wifiDialog.start(null) }
            Button { visible: Network.busy === "hidden"; text: qsTr("Anuluj"); onClicked: Network.cancel() }
        }
    }

    Section {
        title: "VPN"
        description: qsTr("Pliki WireGuard (.conf) i OpenVPN (.ovpn) – daje je administrator albo dostawca VPN.")
        visible: Network.available
        Repeater {
            model: Network.vpns
            SettingRow {
                required property var modelData
                icon: "lock"
                title: modelData.name
                description: modelData.type + "  ·  " + (modelData.active ? qsTr("Połączono") : modelData.connecting ? qsTr("Łączenie…") : qsTr("Rozłączono"))
                selected: modelData.active
                Button { icon: "edit"; tip: qsTr("Zmień ustawienia połączenia"); onClicked: connectionDialog.start(modelData.id) }
                Switch { checked: modelData.active || modelData.connecting; enabled: Network.busy === "" || modelData.connecting; anchors.verticalCenter: parent.verticalCenter
                         onToggled: (v) => { page.status = ""; if (v) Network.activate(modelData.id); else if (Network.busy === modelData.id) Network.cancel(); else Network.deactivate(modelData.id) } }
            }
        }
        SettingRow {
            icon: "plus"; title: qsTr("Dodaj VPN z pliku"); clickable: true; chevron: true
            onClicked: { page.status = ""; files.pick(qsTr("Plik VPN"), ["conf", "ovpn"], (p) => { const e = Network.importVpn(p); if (e) { page.statusOk = false; page.status = e } }) }
        }
    }

    Section {
        title: qsTr("Zapisane sieci poza zasięgiem")
        visible: Network.remembered.length > 0
        Repeater {
            model: Network.remembered
            SettingRow {
                required property var modelData
                icon: "network"; iconColor: Style.subtext
                title: modelData.name
                Button { icon: "edit"; tip: qsTr("Zmień ustawienia połączenia"); onClicked: connectionDialog.start(modelData.id) }
            }
        }
    }
}
