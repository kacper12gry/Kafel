import QtQuick
import Kafel.Ui
import KafelSettings.Core

// Zmiana hasła: własnego (trzeba znać obecne) albo – jako administrator – cudzego.
Modal {
    id: dlg
    property var user: null
    readonly property bool mine: !!user && user.me
    property bool waiting: false
    title: !user ? "" : mine ? qsTr("Zmień hasło") : qsTr("Nowe hasło: ") + user.title
    okText: waiting ? qsTr("Zmienianie…") : qsTr("Zmień hasło")
    okEnabled: !waiting && next.text !== "" && again.text !== "" && (!mine || current.text !== "")

    function start(u) { user = u; clear(); open(); (mine ? current : next).input.forceActiveFocus() }
    function clear() { current.text = next.text = again.text = "" }
    onClosed: { clear(); waiting = false }
    onAccepted: {
        if (!okEnabled) return
        error = Accounts.passwordProblem(next.text, again.text)
        if (error) return
        waiting = true
        if (mine) Accounts.changeMyPassword(current.text, next.text); else Accounts.setPassword(user.uid, next.text)
    }
    Connections {
        target: Accounts
        enabled: dlg.waiting
        function onFinished(op, ok, message) {
            if (op !== "password") return
            dlg.waiting = false
            if (ok) { dlg.close(); return }
            dlg.error = message
            const field = dlg.mine && message === qsTr("Obecne hasło jest nieprawidłowe.") ? current : next
            if (field === current) current.text = ""; else next.text = again.text = ""
            field.input.forceActiveFocus()
        }
    }
    FormRow { visible: dlg.mine; label: qsTr("Obecne hasło"); TextField { id: current; width: parent.width; password: true; enabled: !dlg.waiting; onAccepted: next.input.forceActiveFocus() } }
    FormRow { label: qsTr("Nowe hasło"); TextField { id: next; width: parent.width; password: true; enabled: !dlg.waiting; onAccepted: again.input.forceActiveFocus() } }
    FormRow { label: qsTr("Powtórz hasło"); TextField { id: again; width: parent.width; password: true; enabled: !dlg.waiting; onAccepted: dlg.accepted() } }
    Label {
        visible: dlg.mine && Accounts.hasWallet
        width: parent.width; level: "caption"; secondary: true
        text: qsTr("Portfel haseł KDE zachowa stare hasło i przestanie otwierać się sam. Hasło portfela zmienisz w programie KWalletManager.")
    }
    Label {
        visible: !dlg.mine
        width: parent.width; level: "caption"; secondary: true
        text: qsTr("Zapisane hasła tego konta (pęk kluczy, portfel) nadal będzie otwierać stare hasło.")
    }
}
