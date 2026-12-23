import QtQuick
import Kafel.Core
import Kafel.Ui

// Program chce skrótów działających w tle (GlobalShortcuts, src/portal/globalshortcutsportal.*): lista działań z klawiszami do
// ustawienia. Jak LocationDialog zatrzymuje klawiaturę, a Enter sam nic nie potwierdza. Klawisze nagrywa ShellKeys.capture.
Item {
    id: ask
    property var shell
    property var combos: []             // w kolejności GlobalShortcuts.items
    property var errors: []
    property int active: -1             // nagrywany wiersz
    readonly property bool opened: GlobalShortcuts.asking && !shell.locked
    readonly property alias card: dlg
    readonly property var fields: { const out = []; for (let i = 0; i < rows.count; ++i) if (rows.itemAt(i)) out.push(rows.itemAt(i).box); return out }

    anchors.fill: parent
    visible: opened

    function ownsKeyboard() { return opened && !shell.passwordOwnsKeyboard() && !BluetoothAgent.active && !LocationAgent.active }
    function focusField() { if (ownsKeyboard()) { shell.takeKeyboard(); keys.forceActiveFocus() } }
    onOpenedChanged: if (opened) { shell.authOpened(); focusField() } else { active = -1; shell.authClosed() }
    Connections {
        target: GlobalShortcuts
        function onAskingChanged() { ask.active = -1; ask.combos = GlobalShortcuts.items.map(i => i.combo); ask.errors = ask.combos.map(() => "") }
    }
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
    function record(row) { active = row; keys.forceActiveFocus() }
    function set(row, combo) {
        const problem = combo === "" ? "" : Shortcuts.problem(combo)
        errors = errors.map((e, i) => i === row ? problem : e)
        if (problem === "") combos = combos.map((c, i) => i === row ? combo : c === combo ? "" : c)     // ten sam skrót w innym wierszu przechodzi tutaj
    }
    // kto straci klawisze – poza działaniami z tego okna
    function taken(row) {
        const c = combos[row] || ""
        if (c === "" || GlobalShortcuts.items.some(i => Shortcuts.owner(c, i.key) === "")) return ""
        return Shortcuts.owner(c, "")
    }
    Binding { target: ShellKeys; property: "capture"; value: ask.active >= 0 && keys.activeFocus && ask.opened }
    Connections { target: ShellKeys; function onCaptured(combo) { if (ask.active >= 0) ask.set(ask.active, combo) } }

    Rectangle { anchors.fill: parent; color: "black"; opacity: 0.5 }
    MouseArea { anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.AllButtons; onWheel: (w) => w.accepted = true; onClicked: { ask.active = -1; ask.focusField() } }
    Item {
        id: keys
        Keys.onPressed: (e) => {
            e.accepted = true
            switch (e.key) {
            case Qt.Key_Escape: if (ask.active >= 0) ask.active = -1; else GlobalShortcuts.answer(false); break
            case Qt.Key_Tab: ask.active = ask.active + 1 < rows.count ? ask.active + 1 : -1; break
            case Qt.Key_Backtab: ask.active = ask.active < 0 ? rows.count - 1 : ask.active - 1; break
            case Qt.Key_Backspace: case Qt.Key_Delete: if (ask.active >= 0) ask.set(ask.active, ""); break
            case Qt.Key_Return: case Qt.Key_Enter: ask.active = -1; break
            }
        }
    }

    Dialog {
        id: dlg
        width: Math.min(560, ask.width - 24)
        x: (ask.width - width) / 2
        y: Math.max(12, (Math.min(ask.shell.oskTop, ask.height) - height) / 2)
        title: qsTr("Skróty działające w tle")
        buttons: [{ id: "ok", label: qsTr("Zezwól"), kind: "accent" }, { id: "no", label: qsTr("Odmów") }]
        onClicked: (id) => GlobalShortcuts.answer(id === "ok", ask.combos)
        onRejected: GlobalShortcuts.answer(false)
        Label { width: parent.width; textFormat: Text.PlainText; maximumLineCount: 3; elide: Text.ElideRight
                text: GlobalShortcuts.app ? qsTr("„%1” chce reagować na te klawisze także wtedy, gdy używasz innego okna. Kliknij wiersz, aby zmienić skrót.").arg(Apps.nameForAppId(GlobalShortcuts.app) || GlobalShortcuts.app)
                                  : qsTr("Program chce reagować na te klawisze także wtedy, gdy używasz innego okna. Kliknij wiersz, aby zmienić skrót.") }
        Flickable {
            width: parent.width
            height: Math.min(contentHeight, Math.max(120, ask.height - 300))
            contentHeight: list.height; clip: true
            boundsBehavior: Flickable.StopAtBounds
            Column {
                id: list
                width: parent.width; spacing: Style.s2
                Repeater {
                    id: rows
                    model: GlobalShortcuts.items
                    Column {
                        id: row
                        required property var modelData
                        required property int index
                        property alias box: box
                        readonly property string combo: ask.combos[index] || ""
                        readonly property bool recording: ask.active === index
                        width: list.width; spacing: 2
                        Rectangle {
                            id: box
                            width: parent.width; height: 44
                            color: row.recording ? Style.surface : ma.containsMouse ? Style.controlHover : Style.control
                            border.width: row.recording ? 2 : Style.border
                            border.color: row.recording ? Style.accent : Style.lineStrong
                            Label { x: Style.s3; width: parent.width - caps.width - x - 2 * Style.s3; anchors.verticalCenter: parent.verticalCenter
                                    text: row.modelData.description; textFormat: Text.PlainText; wrapMode: Text.NoWrap; elide: Text.ElideRight }
                            Item {
                                id: caps
                                anchors.right: parent.right; anchors.rightMargin: Style.s3; anchors.verticalCenter: parent.verticalCenter
                                width: row.combo !== "" ? drawn.width : none.implicitWidth; height: 26
                                KeyCaps { id: drawn; visible: row.combo !== ""; keys: Shortcuts.keys(row.combo) }
                                Label { id: none; visible: row.combo === ""; anchors.verticalCenter: parent.verticalCenter; color: Style.faint; wrapMode: Text.NoWrap
                                        text: row.recording ? qsTr("Naciśnij skrót…") : qsTr("Brak") }
                            }
                            MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; onClicked: ask.record(row.index) }
                        }
                        Label {
                            readonly property string error: ask.errors[row.index] || ""
                            readonly property string other: ask.taken(row.index)
                            width: parent.width; level: "caption"; visible: text !== ""
                            color: error !== "" ? Style.danger : Style.subtext
                            text: error !== "" ? error : other !== "" ? qsTr("Ten skrót ma teraz „%1”. Po zgodzie przejdzie tutaj.").arg(other) : Shortcuts.warning(row.combo)
                        }
                    }
                }
            }
        }
        Label { width: parent.width; level: "caption"; secondary: true
                text: GlobalShortcuts.app ? qsTr("Kafel zapamięta odpowiedź. Klawisze zmienisz w Ustawieniach, na stronie Skróty klawiszowe.") : qsTr("Program nie podał nazwy, więc Kafel zapyta też następnym razem.") }
    }
}
