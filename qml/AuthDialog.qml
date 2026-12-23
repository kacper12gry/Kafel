import QtQuick
import Kafel.Core
import Kafel.Ui

// Prośba o hasło administratora (src/polkitagent.*). Rysuje ją kompozytor nad wszystkimi oknami, z przyciemnionym
// tłem; dopóki jest widoczna, klawiatura należy tylko do niej – żaden program nie przejmie wpisywanego hasła.
Item {
    id: auth
    property var shell
    readonly property bool opened: PolkitAgent.active && !shell.locked
    readonly property alias card: dlg
    readonly property bool fieldFocused: field.input.activeFocus
    readonly property bool asking: PolkitAgent.prompt !== ""

    visible: opened
    anchors.fill: parent

    // Czy klawiatura należy teraz do tego okna. Liczone wprost, nie z „opened”: przy blokadzie i zamykaniu powiązania
    // zmieniają się po kolei, a ze starą wartością okno odebrałoby klawiaturę ekranowi blokady albo programowi.
    function ownsKeyboard() { return PolkitAgent.active && !shell.locked }
    function focusField() {
        if (!ownsKeyboard()) return
        shell.takeKeyboard()
        if (asking) field.input.forceActiveFocus()
        else keys.forceActiveFocus()
    }
    function submit() {
        if (!ownsKeyboard() || !asking || PolkitAgent.busy) return
        const t = field.text
        field.text = ""
        PolkitAgent.submit(t)
    }
    onOpenedChanged: {
        field.text = ""
        if (opened) { shell.authOpened(); focusField() }
        else shell.authClosed()
    }
    onAskingChanged: if (opened) focusField()
    Connections {
        target: PolkitAgent
        function onRejected() { field.text = ""; if (auth.opened) shake.restart() }
    }
    // coś zabrało klawiaturę (nowe okno, kliknięcie na drugim ekranie) – wraca tutaj
    Connections {
        target: auth.shell
        enabled: auth.opened
        function onActiveFocusItemChanged() { if (auth.ownsKeyboard() && !auth.holdsFocus()) auth.focusField() }
        function onActiveChanged() { if (auth.ownsKeyboard() && !auth.shell.active) auth.shell.requestActivate() }
    }
    function holdsFocus() {
        for (let i = shell.activeFocusItem; i; i = i.parent) if (i === auth) return true
        return false
    }

    Rectangle { anchors.fill: parent; color: "black"; opacity: 0.5 }
    MouseArea { anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.AllButtons; onWheel: (w) => w.accepted = true
                onClicked: auth.focusField() }
    Item { id: keys; Keys.onEscapePressed: PolkitAgent.cancel() }

    Dialog {
        id: dlg
        width: Math.min(480, auth.width - 24)
        x: (auth.width - width) / 2 + shift
        y: Math.max(12, (Math.min(auth.shell.oskTop, auth.height) - height) / 2)
        property real shift: 0
        title: qsTr("Potrzebne potwierdzenie")
        buttons: PolkitAgent.canRetry
                 ? [{ id: "retry", label: qsTr("Spróbuj ponownie"), kind: "accent" }, { id: "cancel", label: qsTr("Anuluj") }]
                 : [{ id: "ok", label: PolkitAgent.busy ? qsTr("Sprawdzanie…") : qsTr("Potwierdź"), kind: "accent", enabled: auth.asking && !PolkitAgent.busy },
                    { id: "cancel", label: qsTr("Anuluj") }]
        onClicked: (id) => id === "ok" ? auth.submit() : id === "retry" ? PolkitAgent.retry() : PolkitAgent.cancel()
        onRejected: PolkitAgent.cancel()
        SequentialAnimation {
            id: shake
            NumberAnimation { target: dlg; property: "shift"; to: -12; duration: Style.ms(50) }
            NumberAnimation { target: dlg; property: "shift"; to: 12; duration: Style.ms(70) }
            NumberAnimation { target: dlg; property: "shift"; to: -8; duration: Style.ms(60) }
            NumberAnimation { target: dlg; property: "shift"; to: 0; duration: Style.ms(50) }
        }

        // PlainText: treść pochodzi od programów – bez formatowania i odsyłaczy
        Label { width: parent.width; text: PolkitAgent.message; textFormat: Text.PlainText; maximumLineCount: 6; elide: Text.ElideRight }
        Label { width: parent.width; textFormat: Text.PlainText; visible: PolkitAgent.command !== ""; text: qsTr("Polecenie: ") + PolkitAgent.command; wrapMode: Text.WrapAnywhere; maximumLineCount: 4; elide: Text.ElideRight }
        Label { width: parent.width; textFormat: Text.PlainText; level: "caption"; secondary: true; wrapMode: Text.WrapAnywhere
                text: (PolkitAgent.program !== "" ? qsTr("Program: ") + PolkitAgent.program + "\n" : "") + qsTr("Działanie: ") + PolkitAgent.actionId }

        // czyim hasłem: wybór tylko, gdy administratorów jest kilku
        Label { visible: PolkitAgent.users.length === 1; text: qsTr("Konto: ") + (PolkitAgent.users.length ? PolkitAgent.users[0].label : "") }
        Repeater {
            model: PolkitAgent.users.length > 1 ? PolkitAgent.users.slice(0, 6) : []
            Item {
                id: who
                required property var modelData
                width: parent.width; height: 30
                Radio { id: radio; anchors.verticalCenter: parent.verticalCenter; checked: PolkitAgent.user === who.modelData.id }
                Label { x: radio.width + Style.s2; anchors.verticalCenter: parent.verticalCenter; text: who.modelData.label }
                MouseArea { anchors.fill: parent; onClicked: { field.text = ""; PolkitAgent.selectUser(who.modelData.id) } }
            }
        }
        Label { width: parent.width; visible: text !== ""; text: PolkitAgent.info; textFormat: Text.PlainText }
        TextField {
            id: field
            width: parent.width
            visible: !PolkitAgent.canRetry
            enabled: auth.asking
            password: !PolkitAgent.echo
            placeholder: PolkitAgent.busy ? qsTr("Sprawdzanie…") : auth.asking ? PolkitAgent.prompt : qsTr("Czekaj…")
            onAccepted: auth.submit()
            onKeyPressed: (e) => { if (e.key === Qt.Key_Escape) { PolkitAgent.cancel(); e.accepted = true } }
        }
        Label { visible: ShellKeys.capsLock && auth.asking && !PolkitAgent.echo; text: qsTr("Caps Lock jest włączony"); level: "caption"; secondary: true }
        Label { visible: SystemConfig.layoutCodes.length > 1 && auth.asking; text: qsTr("Układ klawiatury: ") + auth.shell.layoutCode; level: "caption"; secondary: true }
        Label { width: parent.width; visible: text !== ""; text: PolkitAgent.error; textFormat: Text.PlainText; color: Style.danger }
    }
}
