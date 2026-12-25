import QtQuick
import Kafel.Core

// Historia schowka (Super+V): ostatnio skopiowane teksty i obrazy. Klik albo Enter wkleja do okna, które było
// aktywne przed otwarciem; Delete usuwa wpis; Esc zamyka. Tylko w pamięci – po wylogowaniu historia znika.
Rectangle {
    id: panel
    property var shell
    property bool opened: false
    property var target: null           // okno, do którego wkleimy
    property int current: 0
    readonly property var entries: Clipboard.entries
    signal paste(int id, var target)

    function open() {
        if (shell.locked) return
        shell.startOpen = false
        target = shell.activeWindow && !shell.activeWindow.minimized ? shell.activeWindow : null
        current = 0
        opened = true
        keys.forceActiveFocus()
    }
    function close() {
        opened = false
        keys.focus = false
    }
    function choose(i) {
        if (i < 0 || i >= entries.length) return
        const id = entries[i].id, t = target
        close()
        panel.paste(id, t)
    }
    function age(t) {
        const s = Math.max(0, (Date.now() - t.getTime()) / 1000)
        if (s < 60) return qsTr("przed chwilą")
        if (s < 3600) return qsTr("%1 min temu").arg(Math.floor(s / 60))
        return Qt.formatTime(t, SystemConfig.timeFormat)
    }

    visible: opened
    width: 380
    height: Math.min(shell.visibleArea.height - 40, Math.max(150, col.implicitHeight + 24))
    x: (parent.width - width) / 2
    y: shell.visibleArea.height - height - 16
    color: KTheme.overlay
    border.color: KTheme.outline
    clip: true

    Connections { target: panel.shell; function onStartOpenChanged() { if (panel.shell.startOpen) panel.close() } }
    onEntriesChanged: current = Math.min(current, Math.max(0, entries.length - 1))

    Item {
        id: keys
        Keys.onEscapePressed: panel.close()
        Keys.onReturnPressed: panel.choose(panel.current)
        Keys.onEnterPressed: panel.choose(panel.current)
        Keys.onDownPressed: { panel.current = Math.min(panel.entries.length - 1, panel.current + 1); list.positionViewAtIndex(panel.current, ListView.Contain) }
        Keys.onUpPressed: { panel.current = Math.max(0, panel.current - 1); list.positionViewAtIndex(panel.current, ListView.Contain) }
        Keys.onDeletePressed: if (panel.entries.length) Clipboard.remove(panel.entries[panel.current].id)
    }

    Column {
        id: col
        x: 12; y: 12
        width: parent.width - 24
        spacing: 10
        Item {
            width: parent.width; height: 24
            Text { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Schowek")
                   color: KTheme.text; font.family: KTheme.font; font.pixelSize: 15; font.bold: true }
            Text {
                visible: panel.entries.length > 0
                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Wyczyść wszystko")
                color: clr.containsMouse ? KTheme.text : KTheme.accentInk
                font.family: KTheme.font; font.pixelSize: 13
                MouseArea { id: clr; anchors.fill: parent; anchors.margins: -4; hoverEnabled: true; onClicked: Clipboard.clear() }
            }
        }
        Text {
            visible: panel.entries.length === 0
            width: parent.width; wrapMode: Text.WordWrap
            text: qsTr("Tu pojawi się to, co skopiujesz (Ctrl+C) – tekst i obrazy. Historia jest tylko w pamięci i znika po wylogowaniu; hasła z menedżerów haseł nie są zapamiętywane.")
            color: KTheme.subtext; font.family: KTheme.font; font.pixelSize: 13
        }
        ListView {
            id: list
            visible: panel.entries.length > 0
            width: parent.width
            height: Math.min(contentHeight, panel.shell.visibleArea.height - 140)
            spacing: 6
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: panel.entries
            delegate: Rectangle {
                id: card
                required property var modelData
                required property int index
                readonly property bool sel: index === panel.current
                width: list.width
                height: body.implicitHeight + 34
                color: sel ? Qt.rgba(KTheme.accent.r, KTheme.accent.g, KTheme.accent.b, 0.28) : ca.containsMouse ? KTheme.hover : KTheme.surfaceAlt
                border.color: sel ? KTheme.accent : "transparent"
                border.width: 2
                MouseArea { id: ca; anchors.fill: parent; hoverEnabled: true
                            onEntered: panel.current = card.index
                            onClicked: panel.choose(card.index) }
                Item {
                    id: body
                    x: 12; y: 10
                    width: parent.width - 44
                    implicitHeight: card.modelData.kind === "image" ? thumb.height : txt.implicitHeight
                    Text {
                        id: txt
                        visible: card.modelData.kind === "text"
                        width: parent.width
                        text: card.modelData.text
                        textFormat: Text.PlainText
                        wrapMode: Text.WrapAnywhere
                        maximumLineCount: 3
                        elide: Text.ElideRight
                        color: KTheme.text; font.family: KTheme.font; font.pixelSize: 13
                    }
                    Image {
                        id: thumb
                        visible: card.modelData.kind === "image"
                        width: Math.min(parent.width, implicitWidth); height: visible ? Math.min(120, implicitHeight) : 0
                        fillMode: Image.PreserveAspectFit
                        horizontalAlignment: Image.AlignLeft
                        sourceSize: Qt.size(parent.width, 120)
                        source: card.modelData.kind === "image" ? "image://clip/" + card.modelData.id : ""
                        cache: false
                    }
                }
                Text {
                    x: 12; anchors.bottom: parent.bottom; anchors.bottomMargin: 6
                    text: (card.modelData.kind === "image" ? qsTr("Obraz ") + card.modelData.size + " · " : "") + panel.age(card.modelData.time)
                    color: KTheme.subtext; font.family: KTheme.font; font.pixelSize: 11
                }
                // usuń wpis
                Rectangle {
                    anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 6
                    width: 22; height: 22
                    visible: ca.containsMouse || xa.containsMouse || card.sel
                    color: xa.containsMouse ? KTheme.hover : "transparent"
                    Text { anchors.centerIn: parent; text: "✕"; color: KTheme.subtext; font.pixelSize: 12 }
                    MouseArea { id: xa; anchors.fill: parent; hoverEnabled: true; onClicked: Clipboard.remove(card.modelData.id) }
                }
            }
        }
        Text {
            visible: panel.entries.length > 0
            text: qsTr("Enter – wklej · ↑↓ – wybierz · Delete – usuń · Esc – zamknij")
            color: KTheme.faint; font.family: KTheme.font; font.pixelSize: 11
        }
    }
}
