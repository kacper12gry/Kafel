import QtQuick
import Kafel.Core
import Kafel.Ui

// Parowanie Bluetooth (BluetoothAgent w src/bluetooth.*): porównanie kodu, zgoda, wpisanie kodu PIN albo kod do wpisania
// na urządzeniu. Zatrzymuje klawiaturę jak AuthDialog, ale ustępuje oknom hasła. Enter sam nic nie potwierdza –
// prośba może przyjść z zewnątrz w trakcie pisania.
Item {
    id: pairing
    property var shell
    readonly property bool opened: BluetoothAgent.active && !shell.locked
    readonly property string kind: BluetoothAgent.kind
    readonly property bool typing: kind === "pin" || kind === "passkey"
    readonly property bool fieldFocused: field.input.activeFocus
    readonly property alias card: dlg

    anchors.fill: parent
    visible: opened

    Binding { target: BluetoothAgent; property: "locked"; value: pairing.shell.locked }

    function ownsKeyboard() { return BluetoothAgent.active && !shell.locked && !shell.passwordOwnsKeyboard() }
    function focusField() {
        if (!ownsKeyboard()) return
        shell.takeKeyboard()
        if (typing) field.input.forceActiveFocus()
        else keys.forceActiveFocus()
    }
    function accept() { if (ownsKeyboard()) BluetoothAgent.accept(field.text) }
    onOpenedChanged: {
        field.text = ""
        if (opened) { shell.authOpened(); focusField() }
        else shell.authClosed()
    }
    onKindChanged: { field.text = ""; if (opened) focusField() }
    Connections {
        target: pairing.shell
        enabled: pairing.opened
        function onActiveFocusItemChanged() { if (pairing.ownsKeyboard() && !pairing.holdsFocus()) pairing.focusField() }
        function onActiveChanged() { if (pairing.ownsKeyboard() && !pairing.shell.active) pairing.shell.requestActivate() }
    }
    function holdsFocus() {
        for (let i = shell.activeFocusItem; i; i = i.parent) if (i === pairing) return true
        return false
    }
    Connections {
        target: BluetoothAgent
        function onPaired(name) { pairing.shell.toast(qsTr("Sparowano „%1”").arg(name), qsTr("Urządzenie połączy się samo, gdy będzie w pobliżu.")) }
    }

    Rectangle { anchors.fill: parent; color: "black"; opacity: 0.5 }
    MouseArea { anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.AllButtons; onWheel: (w) => w.accepted = true
                onClicked: pairing.focusField() }
    Item { id: keys; Keys.onEscapePressed: BluetoothAgent.reject() }

    Dialog {
        id: dlg
        width: Math.min(460, pairing.width - 24)
        x: (pairing.width - width) / 2
        y: Math.max(12, (Math.min(pairing.shell.oskTop, pairing.height) - height) / 2)
        title: pairing.kind === "service" ? qsTr("Połączenie Bluetooth") : qsTr("Parowanie Bluetooth")
        buttons: pairing.kind === "confirm" ? [{ id: "ok", label: qsTr("Kody są takie same"), kind: "accent" }, { id: "no", label: qsTr("Różnią się") }]
               : pairing.kind === "authorize" || pairing.kind === "service" ? [{ id: "ok", label: qsTr("Zezwól"), kind: "accent" }, { id: "no", label: qsTr("Odmów") }]
               : pairing.typing ? [{ id: "ok", label: qsTr("Sparuj"), kind: "accent", enabled: BluetoothAgent.validCode(pairing.kind, field.text) }, { id: "no", label: qsTr("Anuluj") }]
               : [{ id: "no", label: qsTr("Anuluj") }]
        onClicked: (id) => id === "ok" ? pairing.accept() : BluetoothAgent.reject()
        onRejected: BluetoothAgent.reject()

        // PlainText: nazwę wybiera sobie drugie urządzenie
        Label {
            width: parent.width; textFormat: Text.PlainText; maximumLineCount: 5; elide: Text.ElideRight
            readonly property string name: BluetoothAgent.device
            text: pairing.kind === "confirm" ? qsTr("Czy urządzenie „%1” pokazuje ten sam kod?").arg(name)
                : pairing.kind === "authorize" ? qsTr("Urządzenie „%1” chce się sparować z tym komputerem.").arg(name)
                : pairing.kind === "service" ? qsTr("Urządzenie „%1” chce się połączyć z tym komputerem.").arg(name)
                : pairing.kind === "pin" ? qsTr("Wpisz kod PIN urządzenia „%1”. Jest na jego ekranie albo w instrukcji, często 0000 lub 1234.").arg(name)
                : pairing.kind === "passkey" ? qsTr("Wpisz kod, który pokazuje urządzenie „%1”.").arg(name)
                : qsTr("Wpisz ten kod na urządzeniu „%1” i naciśnij na nim Enter.").arg(name)
        }
        Row {
            visible: BluetoothAgent.code !== ""
            topPadding: Style.s2; bottomPadding: Style.s2
            spacing: Style.s2
            Repeater {
                model: BluetoothAgent.code.split("")
                Rectangle {
                    required property string modelData
                    required property int index
                    readonly property bool done: index < BluetoothAgent.entered
                    width: 40; height: 52
                    color: done ? Style.accent : Style.control
                    Label { anchors.centerIn: parent; text: parent.modelData; level: "display"; font.pixelSize: 28; color: parent.done ? Style.accentText : Style.text }
                }
            }
        }
        TextField {
            id: field
            width: parent.width
            visible: pairing.typing
            placeholder: pairing.kind === "passkey" ? qsTr("Kod (do 6 cyfr)") : qsTr("Kod PIN")
            onAccepted: pairing.accept()
            onKeyPressed: (e) => { if (e.key === Qt.Key_Escape) { BluetoothAgent.reject(); e.accepted = true } }
        }
        Label { width: parent.width; visible: pairing.kind === "authorize" || pairing.kind === "service"; level: "caption"; secondary: true
                text: qsTr("Zezwól tylko wtedy, gdy znasz to urządzenie.") }
    }
}
