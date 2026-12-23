import QtQuick
import Kafel.Ui
import KafelSettings.Core

// Nowe konto albo zmiana cudzego konta: nazwa i typ. Własną nazwę zmienia ten sam formularz (tylko pierwsze pole).
Modal {
    id: dlg
    property var user: null             // null = nowe konto
    property bool waiting: false
    property bool typed: false          // nazwa konta wpisana ręcznie – nie podpowiadaj z imienia
    property string step
    title: !user ? qsTr("Nowe konto") : user.me ? qsTr("Wyświetlana nazwa") : user.title
    okText: waiting ? qsTr("Zapisywanie…") : user ? qsTr("Zapisz") : qsTr("Utwórz konto")
    okEnabled: !waiting && (!!user || (account.text !== "" && pass.text !== ""))

    function start(u) {
        user = u; typed = false
        full.text = u ? u.realName : ""; account.text = ""; pass.text = again.text = ""
        type.current = u && u.admin ? "admin" : "standard"
        open(); full.input.forceActiveFocus()
    }
    onClosed: { waiting = false; pass.text = again.text = "" }
    onAccepted: {
        if (!okEnabled) return
        if (!user) {
            error = Accounts.nameProblem(account.text) || Accounts.passwordProblem(pass.text, again.text)
            if (error) return
            waiting = true
            Accounts.create(account.text, full.text, pass.text, type.current === "admin")
        } else { error = ""; next("name") }
    }
    // zmiany po kolei: najpierw nazwa, potem typ konta
    function next(which) {
        step = which
        if (which === "name" && full.text.trim() !== user.realName) { waiting = true; Accounts.setRealName(user.uid, full.text) }
        else if (which === "name") next("type")
        else if (!user.me && (type.current === "admin") !== user.admin) { waiting = true; Accounts.setAdmin(user.uid, type.current === "admin") }
        else close()
    }
    Connections {
        target: Accounts
        enabled: dlg.waiting
        function onFinished(op, ok, message) {
            if (op !== "create" && op !== dlg.step) return
            dlg.waiting = false
            if (!ok) dlg.error = message
            else if (op === "name") dlg.next("type")
            else dlg.close()
        }
    }
    FormRow {
        label: qsTr("Wyświetlana nazwa")
        TextField { id: full; width: parent.width; placeholder: qsTr("np. Anna Nowak"); enabled: !dlg.waiting; onAccepted: dlg.accepted()
                    onTextChanged: if (!dlg.user && !dlg.typed) account.text = Accounts.suggestName(text) }
    }
    FormRow {
        visible: !dlg.user; label: qsTr("Nazwa konta")
        TextField { id: account; width: parent.width; placeholder: qsTr("np. anna"); enabled: !dlg.waiting; onAccepted: dlg.accepted(); onKeyPressed: dlg.typed = true }
    }
    FormRow { visible: !dlg.user; label: qsTr("Hasło"); TextField { id: pass; width: parent.width; password: true; enabled: !dlg.waiting; onAccepted: again.input.forceActiveFocus() } }
    FormRow { visible: !dlg.user; label: qsTr("Powtórz hasło"); TextField { id: again; width: parent.width; password: true; enabled: !dlg.waiting; onAccepted: dlg.accepted() } }
    FormRow {
        visible: !dlg.user || !dlg.user.me; label: qsTr("Typ konta")
        Dropdown { id: type; width: parent.width; enabled: !dlg.waiting; current: "standard"; onSelected: (v) => current = v
                   model: [{ id: "standard", label: qsTr("Zwykłe") }, { id: "admin", label: qsTr("Administrator") }] }
    }
    Label {
        visible: !dlg.user || !dlg.user.me
        width: parent.width; level: "caption"; secondary: true
        text: qsTr("Administrator może instalować programy, zmieniać ustawienia całego komputera i zarządzać kontami.")
    }
}
