import QtQuick
import Kafel.Core
import Kafel.Ui

// Pytanie o położenie (LocationAgent w src/locationagent.*). Jak PairingDialog: zatrzymuje klawiaturę, ustępuje oknom hasła
// i parowania, a Enter sam nic nie potwierdza – pytanie może wyskoczyć w trakcie pisania.
Item {
    id: ask
    property var shell
    readonly property bool opened: LocationAgent.active && !shell.locked
    readonly property alias card: dlg

    anchors.fill: parent
    visible: opened

    function ownsKeyboard() { return opened && !shell.passwordOwnsKeyboard() && !BluetoothAgent.active }
    function focusField() { if (ownsKeyboard()) { shell.takeKeyboard(); keys.forceActiveFocus() } }
    onOpenedChanged: if (opened) { shell.authOpened(); focusField() } else shell.authClosed()
    Connections {
        target: ask.shell
        enabled: ask.opened
        function onActiveFocusItemChanged() { if (ask.ownsKeyboard() && !ask.holdsFocus()) ask.focusField() }
        function onActiveChanged() { if (ask.ownsKeyboard() && !ask.shell.active) ask.shell.requestActivate() }
    }
    function holdsFocus() {
        for (let i = shell.activeFocusItem; i; i = i.parent) if (i === ask) return true
        return false
    }

    Rectangle { anchors.fill: parent; color: "black"; opacity: 0.5 }
    MouseArea { anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.AllButtons; onWheel: (w) => w.accepted = true; onClicked: ask.focusField() }
    Item { id: keys; Keys.onEscapePressed: LocationAgent.answer(false) }

    Dialog {
        id: dlg
        width: Math.min(460, ask.width - 24)
        x: (ask.width - width) / 2
        y: Math.max(12, (Math.min(ask.shell.oskTop, ask.height) - height) / 2)
        title: qsTr("Dostęp do położenia")
        buttons: [{ id: "ok", label: qsTr("Zezwól"), kind: "accent" }, { id: "no", label: qsTr("Odmów") }]
        onClicked: (id) => LocationAgent.answer(id === "ok")
        onRejected: LocationAgent.answer(false)
        Label { width: parent.width; textFormat: Text.PlainText; maximumLineCount: 4; elide: Text.ElideRight
                text: qsTr("Program „%1” chce znać położenie tego komputera.").arg(Apps.nameForAppId(LocationAgent.app) || LocationAgent.app) }
        Label { width: parent.width; level: "caption"; secondary: true; text: qsTr("Odpowiedź zostanie zapamiętana. Zmienisz ją w Ustawieniach, na stronie Prywatność.") }
    }
}
