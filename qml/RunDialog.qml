import QtQuick
import Kafel.Core

// „Uruchom” (Super+R, Alt+F2): nazwa aplikacji albo polecenie.
Rectangle {
    id: dlg
    property var shell
    property bool opened: false
    property var results: []
    property int current: 0

    function open() {
        if (shell.locked) return
        shell.startOpen = false
        input.text = ""
        results = []
        current = 0
        opened = true
        input.forceActiveFocus()
    }
    function close() {
        opened = false
        input.focus = false
    }
    function run() {
        var t = input.text.trim()
        if (results.length && current < results.length) {
            shell.launch(results[current].appId)
        } else if (t !== "") {
            Launcher.run(t)
        }
        close()
    }

    visible: opened
    width: 520
    height: col.implicitHeight + 28
    x: (parent.width - width) / 2
    y: parent.height * 0.22
    color: KTheme.surface
    border.color: KTheme.accent
    border.width: 2

    // klik poza oknem zamyka
    Connections { target: dlg.shell; function onStartOpenChanged() { if (dlg.shell.startOpen) dlg.close() } }

    Column {
        id: col
        x: 14; y: 14
        width: parent.width - 28
        spacing: 10
        Text { text: "Uruchom"; color: KTheme.text; font.family: KTheme.font; font.pixelSize: 15; font.bold: true }
        Rectangle {
            width: parent.width; height: 38
            color: KTheme.dark ? KTheme.surfaceAlt : "white"
            border.color: input.activeFocus ? KTheme.accent : KTheme.outline
            TextInput {
                id: input
                anchors.fill: parent; anchors.margins: 8
                verticalAlignment: TextInput.AlignVCenter
                color: KTheme.text
                selectionColor: KTheme.accent
                selectedTextColor: "white"
                font.family: KTheme.font; font.pixelSize: 17
                clip: true
                onTextChanged: {
                    var q = text.trim()
                    dlg.results = q.length >= 1 ? Apps.list(q).slice(0, 6) : []
                    dlg.current = 0
                }
                onAccepted: dlg.run()
                Keys.onEscapePressed: dlg.close()
                Keys.onDownPressed: dlg.current = Math.min(dlg.results.length - 1, dlg.current + 1)
                Keys.onUpPressed: dlg.current = Math.max(0, dlg.current - 1)
            }
        }
        Repeater {
            model: dlg.results
            Rectangle {
                required property var modelData
                required property int index
                width: col.width; height: 34
                color: index === dlg.current ? KTheme.accent : ma.containsMouse ? KTheme.hover : "transparent"
                Image {
                    x: 8; anchors.verticalCenter: parent.verticalCenter
                    width: 22; height: 22; sourceSize: Qt.size(22, 22)
                    source: KTheme.icon(modelData.icon || "application-x-executable")
                }
                Text { x: 40; anchors.verticalCenter: parent.verticalCenter; text: modelData.name
                       color: index === dlg.current ? "white" : KTheme.text; font.family: KTheme.font; font.pixelSize: 14 }
                MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true
                            onClicked: { dlg.current = index; dlg.run() } }
            }
        }
        Text {
            visible: dlg.results.length === 0
            text: input.text.trim() === "" ? "Wpisz nazwę aplikacji lub polecenie i naciśnij Enter" : "Enter uruchomi polecenie: " + input.text.trim()
            color: KTheme.subtext; font.family: KTheme.font; font.pixelSize: 13
            width: parent.width; elide: Text.ElideRight
        }
    }
}
