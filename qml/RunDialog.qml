import QtQuick
import Kafel.Core
import Kafel.Ui

// „Uruchom” (Super+R, Alt+F2): nazwa aplikacji albo polecenie.
Dialog {
    id: dlg
    property var shell
    property bool opened: false
    property var results: []
    property int current: 0

    function open() {
        if (shell.locked) return
        shell.startOpen = false
        field.text = ""
        results = []
        current = 0
        opened = true
        field.input.forceActiveFocus()
    }
    function close() {
        opened = false
        field.input.focus = false
    }
    function run() {
        var t = field.text.trim()
        if (results.length && current < results.length) {
            shell.launch(results[current].appId)
        } else if (t !== "") {
            Launcher.run(t)
        }
        close()
    }

    visible: opened
    width: 520
    x: (parent.width - width) / 2
    y: parent.height * 0.22
    title: qsTr("Uruchom")
    buttons: [{ id: "run", label: qsTr("Uruchom"), kind: "accent", enabled: field.text.trim() !== "" }, { id: "cancel", label: qsTr("Anuluj") }]
    onClicked: (id) => id === "run" ? run() : close()
    onRejected: close()

    // Start zamyka okno
    Connections { target: dlg.shell; function onStartOpenChanged() { if (dlg.shell.startOpen) dlg.close() } }

    TextField {
        id: field
        width: parent.width
        placeholder: qsTr("Nazwa aplikacji lub polecenie")
        onTextChanged: {
            var q = text.trim()
            dlg.results = q.length >= 1 ? Apps.list(q).slice(0, 6) : []
            dlg.current = 0
        }
        onAccepted: dlg.run()
        onKeyPressed: (e) => {
            if (e.key === Qt.Key_Escape) { dlg.close(); e.accepted = true }
            else if (e.key === Qt.Key_Down) { dlg.current = Math.min(dlg.results.length - 1, dlg.current + 1); e.accepted = true }
            else if (e.key === Qt.Key_Up) { dlg.current = Math.max(0, dlg.current - 1); e.accepted = true }
        }
    }
    Repeater {
        model: dlg.results
        Rectangle {
            required property var modelData
            required property int index
            width: parent.width; height: 36
            color: index === dlg.current ? Style.accent : ma.containsMouse ? Style.controlHover : "transparent"
            Image {
                x: Style.s2; anchors.verticalCenter: parent.verticalCenter
                width: 22; height: 22; sourceSize: Qt.size(22, 22)
                source: KTheme.icon(modelData.icon || "application-x-executable")
            }
            Label { x: Style.s2 + 22 + Style.s3; anchors.verticalCenter: parent.verticalCenter; text: modelData.name
                    color: index === dlg.current ? Style.accentText : Style.text }
            MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true
                        onClicked: { dlg.current = index; dlg.run() } }
        }
    }
    Label {
        visible: dlg.results.length === 0
        width: parent.width; elide: Text.ElideRight; wrapMode: Text.NoWrap
        text: field.text.trim() === "" ? qsTr("Wpisz nazwę aplikacji lub polecenie i naciśnij Enter") : qsTr("Enter uruchomi polecenie: ") + field.text.trim()
        secondary: true; level: "caption"
    }
}
