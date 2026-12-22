import QtQuick
import Kafel.Ui
import KafelSettings.Core

// Logowanie do Wi-Fi: hasło, sieć firmowa (802.1X) albo ukryta. net – wpis z Network.networks, null = sieć ukryta.
Modal {
    id: dlg
    property var net: null
    property var picker
    readonly property string sec: net ? net.security : hiddenSec.current
    readonly property bool eap: sec === "eap"
    readonly property bool certificate: eap && method.current === "tls"
    title: net ? "Połącz z „" + net.ssid + "”" : "Sieć ukryta"
    okText: "Połącz"
    onAccepted: {
        const f = { security: sec, password: pass.text, eap: { method: method.current, inner: inner.current, identity: user.text, anonymous: anonymous.text,
                    check: check.current, domain: domain.text, ca: ca.file, cert: cert.file } }
        if (net) f.key = net.key
        else { f.ssid = ssid.text; f.hidden = true }
        error = Network.connectWifi(f)
        if (!error) close()
    }
    onClosed: pass.text = ""
    // ponowna próba (złe hasło) zostawia wpisane dane oprócz hasła
    function start(network, message) {
        if (!network || !net || network.key !== net.key) { ssid.text = ""; user.text = ""; anonymous.text = ""; domain.text = ""; ca.file = ""; cert.file = "" }
        net = network; pass.text = ""; reveal.checked = false
        open()
        error = message || ""
        if (!net) ssid.input.forceActiveFocus()
        else if (eap) user.input.forceActiveFocus()
        else pass.input.forceActiveFocus()
    }
    component FileButton: Item {
        id: fb
        property string file
        property string prompt
        property var suffixes
        width: parent.width; height: Style.controlHeight
        Button { id: choose; text: "Wybierz…"; onClicked: dlg.picker.pick(fb.prompt, fb.suffixes, (p) => fb.file = p) }
        Label { x: choose.width + Style.s3; width: parent.width - x; height: parent.height; verticalAlignment: Text.AlignVCenter; elide: Text.ElideMiddle
                wrapMode: Text.NoWrap; textFormat: Text.PlainText; secondary: true; text: fb.file ? fb.file.replace(/.*\//, "") : "nie wybrano" }
    }

    FormRow { visible: !dlg.net; label: "Nazwa sieci"; TextField { id: ssid; width: parent.width; onAccepted: dlg.accepted() } }
    FormRow {
        visible: !dlg.net; label: "Zabezpieczenia"
        Dropdown { id: hiddenSec; width: parent.width; current: "psk"; onSelected: (v) => current = v
                   model: [{ id: "psk", label: "Hasło (WPA2 lub WPA3)" }, { id: "sae", label: "Hasło (tylko WPA3)" }, { id: "eap", label: "Firmowe (802.1X)" }, { id: "open", label: "Brak" }] }
    }
    FormRow {
        visible: dlg.eap; label: "Logowanie"
        Dropdown { id: method; width: parent.width; current: "peap"; onSelected: (v) => current = v
                   model: [{ id: "peap", label: "PEAP (najczęstsze, eduroam)" }, { id: "ttls", label: "TTLS" }, { id: "tls", label: "Certyfikat użytkownika (TLS)" }] }
    }
    FormRow {
        visible: dlg.eap && method.current === "ttls"; label: "Sprawdzanie hasła"
        Dropdown { id: inner; width: parent.width; current: "pap"; onSelected: (v) => current = v; model: [{ id: "pap", label: "PAP" }, { id: "mschapv2", label: "MSCHAPv2" }] }
    }
    FormRow { visible: dlg.eap; label: "Nazwa użytkownika"; TextField { id: user; width: parent.width; placeholder: "np. jan@firma.pl"; onAccepted: dlg.accepted() } }
    FormRow { visible: dlg.certificate; label: "Twój certyfikat"; FileButton { id: cert; prompt: "Certyfikat użytkownika"; suffixes: ["p12", "pfx"] } }
    FormRow {
        visible: dlg.sec !== "open" && dlg.sec !== "owe"; label: dlg.certificate ? "Hasło certyfikatu" : "Hasło"
        TextField { id: pass; width: parent.width - show.width - Style.s2; password: !reveal.checked; onAccepted: dlg.accepted() }
        Button { id: show; anchors.right: parent.right; text: reveal.checked ? "Ukryj" : "Pokaż"; onClicked: reveal.checked = !reveal.checked }
        QtObject { id: reveal; property bool checked: false }
    }
    FormRow {
        visible: dlg.eap; label: "Sprawdzanie serwera"
        Dropdown { id: check; width: parent.width; current: "system"; onSelected: (v) => current = v
                   model: [{ id: "system", label: "Certyfikaty systemowe i domena" }, { id: "file", label: "Certyfikat z pliku" }, { id: "none", label: "Nie sprawdzaj" }] }
    }
    FormRow { visible: dlg.eap && check.current === "file"; label: "Certyfikat (CA)"; FileButton { id: ca; prompt: "Certyfikat urzędu (CA)"; suffixes: ["pem", "crt", "cer", "der"] } }
    FormRow { visible: dlg.eap && check.current !== "none"; label: "Domena serwera"
              TextField { id: domain; width: parent.width; placeholder: check.current === "file" ? "nieobowiązkowa" : "np. radius.firma.pl"; onAccepted: dlg.accepted() } }
    FormRow { visible: dlg.eap && !dlg.certificate; label: "Nazwa anonimowa"; TextField { id: anonymous; width: parent.width; placeholder: "nieobowiązkowa"; onAccepted: dlg.accepted() } }
    InfoBar { visible: dlg.eap && check.current === "none"; kind: "warning"
              text: "Bez sprawdzania serwera ktoś może postawić sieć o tej samej nazwie i przejąć Twoje hasło." }
    InfoBar { visible: dlg.sec === "wep"; kind: "warning"; text: "Ta sieć używa WEP. To zabezpieczenie łatwo złamać, a nowsze systemy często już go nie obsługują." }
}
