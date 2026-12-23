import QtQuick
import Kafel.Ui
import KafelSettings.Core

// Zmiana skrótu działania Kafla (dwa miejsca), skrót programu (jedno) albo własny skrót: program lub polecenie.
Modal {
    id: dlg
    property bool own: false
    property string actionId
    property var programEntry: null     // z Shortcuts.programs
    property var rest: []               // skróty ponad dwa, dopisane ręcznie w pliku
    property string entryId
    property string kind: "app"
    property string program

    function editAction(a) {
        own = false; programEntry = null; actionId = a.id; title = a.label
        first.combo = a.combos[0] || ""; second.combo = a.combos[1] || ""; rest = a.combos.slice(2)
        start(first)
    }
    function editProgram(p) {
        own = false; programEntry = p; actionId = p.key; title = p.description
        first.combo = p.combo; second.combo = ""; rest = []
        start(first)
    }
    function editCustom(c) {
        own = true; programEntry = null; actionId = ""; entryId = c ? c.id : ""
        title = c ? qsTr("Zmień własny skrót") : qsTr("Nowy skrót")
        kind = c ? c.kind : "app"
        nameField.text = c ? c.name : ""
        program = c && c.kind === "app" ? c.target : ""
        command.text = c && c.kind === "command" ? c.target : ""
        first.combo = c ? c.combo : ""; second.combo = ""; filter.text = ""
        start(c ? first : null)
    }
    function start(field) { first.error = second.error = ""; open(); if (field) field.record(); else (kind === "app" ? filter : command).forceActiveFocus() }
    function save() {
        if (!okEnabled) return
        if (own) Shortcuts.saveCustom({ id: entryId, name: nameField.text.trim() || (kind === "app" ? Apps.get(program).name : ""), kind: kind, target: kind === "app" ? program : command.text.trim(), combo: first.combo })
        else if (programEntry) Shortcuts.setProgram(programEntry.app, programEntry.id, first.combo)
        else Shortcuts.setAction(actionId, [first.combo, second.combo].filter(c => c !== "").concat(rest))
        close()
    }
    okEnabled: !own || (first.combo !== "" && (kind === "app" ? program !== "" : command.text.trim() !== ""))
    onAccepted: save()

    Segmented { visible: dlg.own; model: [{ id: "app", label: qsTr("Program") }, { id: "command", label: qsTr("Polecenie") }]; current: dlg.kind; onSelected: (id) => { dlg.kind = id; (id === "app" ? filter : command).forceActiveFocus() } }
    TextField { id: filter; visible: dlg.own && dlg.kind === "app"; width: parent.width; placeholder: qsTr("Szukaj programu")
                onAccepted: { const found = Apps.list(text); if (found.length) { dlg.program = found[0].id; first.record() } } }
    SelectList {
        visible: dlg.own && dlg.kind === "app"
        width: parent.width; height: 180
        model: visible ? Apps.list(filter.text).map(a => ({ id: a.id, label: a.name })) : []
        current: dlg.program
        emptyText: qsTr("Nic nie pasuje")
        onSelected: (id) => dlg.program = id
        onActivated: first.record()
    }
    TextField { id: command; visible: dlg.own && dlg.kind === "command"; width: parent.width; placeholder: qsTr("Np. foot -e htop"); onAccepted: first.record() }
    TextField { id: nameField; visible: dlg.own; width: parent.width; placeholder: qsTr("Nazwa (niekoniecznie)"); onAccepted: first.record() }
    Label { text: qsTr("Skrót"); level: "caption"; secondary: true }
    ShortcutField { id: first; except: dlg.own ? "custom:" + dlg.entryId : dlg.actionId; onAccepted: dlg.save() }
    Label { visible: !dlg.own && !dlg.programEntry; text: qsTr("Drugi skrót"); level: "caption"; secondary: true }
    ShortcutField { id: second; visible: !dlg.own && !dlg.programEntry; except: dlg.actionId; onAccepted: dlg.save() }
}
