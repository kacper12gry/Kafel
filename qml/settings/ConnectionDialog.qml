import QtQuick
import Kafel.Ui
import KafelSettings.Core

// Ustawienia zapisanego połączenia: bieżące adresy, łączenie samo, IPv4 i IPv6, logowanie do VPN, usuwanie.
Modal {
    id: dlg
    property string connection
    property var info: ({})
    property bool sure: false
    property bool retry: false          // otwarte, bo zabrakło hasła – po zapisie łączy
    okText: retry ? "Połącz" : "Zapisz"
    readonly property bool plugin: info.type === "vpn"
    title: info.name || ""
    extraButtons: [{ id: "forget", label: sure ? "Na pewno usunąć?" : plugin || info.type === "wireguard" ? "Usuń VPN" : info.type === "802-11-wireless" ? "Zapomnij sieć" : "Usuń profil", kind: sure ? "danger" : "standard" }]
    onExtra: { if (sure) { Network.forget(connection); close() } else sure = true }
    onAccepted: {
        const f = { connect: retry, autoconnect: auto.checked, ipv4: v4.form(), ipv6: v6.form() }
        if (plugin) f.everything = everything.checked
        if (info.login) { f.user = user.text; f.password = pass.text }
        error = Network.save(connection, f)
        if (!error) close()
    }
    onClosed: pass.text = ""
    function start(id, message) {
        info = Network.details(id)
        if (!info.type) return
        connection = id; sure = false; retry = !!message; pass.text = ""
        auto.checked = info.autoconnect; user.text = info.user
        everything.checked = info.everything
        v4.load(info.ipv4); v6.load(info.ipv6)
        open()
        error = message || ""
        if (info.login) (user.text ? pass : user).input.forceActiveFocus()
    }

    component Ip: Column {
        id: ip
        property bool v6: false
        property string method: "auto"
        width: parent.width; spacing: Style.s2
        function load(f) { method = f.method; addresses.text = f.addresses; gateway.text = f.gateway; dns.text = f.dns }
        function form() { return { method: method, addresses: addresses.text, gateway: gateway.text, dns: dns.text } }
        readonly property var choices: [{ id: "auto", label: "Automatycznie (DHCP)" }, { id: "manual", label: "Ręcznie" }, { id: "disabled", label: "Wyłączony" }]
        FormRow {
            label: ip.v6 ? "Adres IPv6" : "Adres IPv4"
            Dropdown { width: parent.width; current: ip.method; onSelected: (v) => ip.method = v
                       model: ip.choices.some((c) => c.id === ip.method) ? ip.choices : ip.choices.concat([{ id: ip.method, label: "Inny (" + ip.method + ")" }]) }
        }
        FormRow { visible: ip.method === "manual"; label: "Adres i maska"; TextField { id: addresses; width: parent.width; placeholder: ip.v6 ? "fd00::5/64" : "192.168.1.5/24"; onAccepted: dlg.accepted() } }
        FormRow { visible: ip.method === "manual"; label: "Brama"; TextField { id: gateway; width: parent.width; placeholder: ip.v6 ? "fd00::1" : "192.168.1.1"; onAccepted: dlg.accepted() } }
        FormRow { visible: ip.method === "manual" || ip.method === "auto"; label: "Serwery DNS"
                  TextField { id: dns; width: parent.width; placeholder: ip.method === "auto" ? "z sieci" : ip.v6 ? "2606:4700:4700::1111" : "1.1.1.1, 9.9.9.9"; onAccepted: dlg.accepted() } }
    }

    Label { width: parent.width; visible: text !== ""; secondary: true; textFormat: Text.PlainText
            text: [dlg.info.ip ? "Adres: " + dlg.info.ip : "", dlg.info.gateway ? "Brama: " + dlg.info.gateway : "", dlg.info.dns ? "DNS: " + dlg.info.dns : "",
                   dlg.info.mac ? "Adres sprzętowy: " + dlg.info.mac : ""].filter((l) => l !== "").join("\n") }
    FormRow { visible: !dlg.plugin; label: "Łącz automatycznie"; Item { width: parent.width; height: Style.controlHeight
              Switch { id: auto; anchors.verticalCenter: parent.verticalCenter; onToggled: (v) => checked = v } } }
    FormRow { visible: dlg.info.login === true; label: "Nazwa użytkownika"; TextField { id: user; width: parent.width; onAccepted: dlg.accepted() } }
    FormRow { visible: dlg.info.login === true; label: "Hasło"; TextField { id: pass; width: parent.width; password: true; placeholder: "puste = bez zmian"; onAccepted: dlg.accepted() } }
    FormRow { visible: dlg.plugin; label: "Cały ruch przez VPN"; Item { width: parent.width; height: Style.controlHeight
              Switch { id: everything; anchors.verticalCenter: parent.verticalCenter; onToggled: (v) => checked = v } } }
    Ip { id: v4; visible: !dlg.plugin }
    Ip { id: v6; v6: true; visible: !dlg.plugin }
}
