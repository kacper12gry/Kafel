import QtQuick
import Kafel.Core
import Kafel.Ui

// Treść powiadomienia: obrazek, program i godzina, tytuł, tekst, przyciski akcji i pole odpowiedzi. Wspólna dla dymka
// i listy na pasku. note – wpis ShellWindow.note(); live – program wciąż czeka na akcję (inaczej bez przycisków).
Item {
    id: content
    property var host
    property var note: ({})
    property bool live: true
    property bool replying: false
    readonly property var buttons: live && note.actions ? JSON.parse(note.actions) : []
    readonly property alias pictureReady: picture.loaded
    signal invoked(string key)
    signal replied(string text)
    signal closeRequested()
    signal linkOpened()

    implicitHeight: Math.max(64, col.implicitHeight + 20)
    height: implicitHeight

    function startReply() { replying = true; host.takeKeyboard(); field.forceActiveFocus() }
    function stopReply() { if (!replying) return; replying = false; field.text = ""; Qt.callLater(host.authClosed) }
    function send() { if (field.text.trim() === "") return; const t = field.text; stopReply(); replied(t) }
    function press(key) { if (key === "inline-reply") startReply(); else invoked(key) }
    // środki przycisków we współrzędnych okna (stan dla testów)
    function points() {
        const at = (item, label) => { const p = item.mapToItem(null, item.width / 2, item.height / 2); return { label: label, x: Math.round(p.x), y: Math.round(p.y) } }
        const out = []
        for (let i = 0; i < row.count; ++i) if (row.itemAt(i) && !replying) out.push(at(row.itemAt(i), row.itemAt(i).text))
        if (replying) out.push(at(field, "pole"), at(sendButton, "wyślij"))   // bez tłumaczenia: klucze dla testów
        out.push(at(close, "zamknij"))
        return out
    }
    function bodyPoint() { const p = bodyText.mapToItem(null, 20, 8); return { x: Math.round(p.x), y: Math.round(p.y) } }     // początek treści (dla testów)
    onVisibleChanged: if (!visible) stopReply()
    onLiveChanged: if (!live) stopReply()
    Component.onDestruction: if (replying && host) Qt.callLater(host.authClosed)

    MouseArea {     // kliknięcie: akcja domyślna programu (np. otwarcie rozmowy)
        anchors.fill: parent
        onClicked: content.invoked("default")
    }
    Image {
        id: picture
        readonly property bool loaded: visible && status === Image.Ready
        x: 12; y: 12; width: 40; height: 40
        sourceSize: content.note.picture ? undefined : Qt.size(40, 40)
        fillMode: Image.PreserveAspectFit
        visible: source.toString() !== ""
        source: content.note.picture ? content.note.picture : content.note.icon ? KTheme.icon(content.note.icon) : ""
        smooth: true; mipmap: true
    }
    Column {
        id: col
        x: picture.visible ? 64 : 14; y: 10
        width: parent.width - x - 12
        spacing: 3
        Item {
            width: parent.width; height: 16
            Label { width: parent.width - when.width - 32; anchors.verticalCenter: parent.verticalCenter; text: content.note.app || ""; textFormat: Text.PlainText
                    wrapMode: Text.NoWrap; elide: Text.ElideRight; level: "caption"; color: Style.faint }
            Label { id: when; anchors.right: parent.right; anchors.rightMargin: 24; anchors.verticalCenter: parent.verticalCenter; level: "caption"; color: Style.faint
                    text: content.note.when ? Qt.formatTime(new Date(content.note.when), SystemConfig.timeFormat) : "" }
        }
        Label { width: parent.width; visible: text !== ""; text: content.note.summary || ""; textFormat: Text.PlainText; font.weight: Font.DemiBold
                maximumLineCount: 2; elide: Text.ElideRight }
        // nie Label: ten otwiera odnośniki sam, bez sprawdzenia adresu
        Text { id: bodyText; width: parent.width; visible: text !== ""; text: content.note.body || ""; textFormat: Text.StyledText
                color: Style.subtext; font.family: Style.font; wrapMode: Text.WordWrap; font.pixelSize: 13; maximumLineCount: 4; elide: Text.ElideRight; linkColor: Style.accentInk
                onLinkActivated: (link) => { if (Launcher.openLink(link)) content.linkOpened() } }
        Item {      // postęp podany przez program
            width: parent.width; height: 16
            visible: content.note.progress >= 0
            Rectangle { width: parent.width - amount.width - 8; height: 4; anchors.verticalCenter: parent.verticalCenter; color: Style.lineStrong
                        Rectangle { width: parent.width * Math.max(0, content.note.progress || 0) / 100; height: parent.height; color: Style.accent } }
            Label { id: amount; width: 34; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; horizontalAlignment: Text.AlignRight
                    level: "caption"; secondary: true; text: (content.note.progress || 0) + "%" }
        }
        Item { width: 1; height: 1; visible: content.buttons.length > 0 }
        Row {
            width: parent.width; spacing: 6
            visible: content.buttons.length > 0 && !content.replying
            Repeater {
                id: row
                model: content.buttons
                Button {
                    required property var modelData
                    width: (col.width - 6 * (content.buttons.length - 1)) / content.buttons.length; height: 30
                    text: modelData.label
                    clip: true
                    onClicked: content.press(modelData.key)
                }
            }
        }
        Row {
            width: parent.width; spacing: 6
            visible: content.replying
            TextField {
                id: field
                width: parent.width - sendButton.width - 6; height: 32
                placeholder: content.note.replyHint || qsTr("Napisz odpowiedź")
                onAccepted: content.send()
                onKeyPressed: (e) => { if (e.key === Qt.Key_Escape) { content.stopReply(); e.accepted = true } }
            }
            Button { id: sendButton; height: 32; kind: "accent"; text: content.note.replyLabel || qsTr("Wyślij"); enabled: field.text.trim() !== ""; onClicked: content.send() }
        }
    }
    Item {
        id: close
        anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 4
        width: 26; height: 26
        Rectangle { anchors.fill: parent; color: closeArea.containsMouse ? Style.controlHover : "transparent" }
        Icon { anchors.centerIn: parent; name: "close"; size: 12; color: Style.subtext }
        MouseArea { id: closeArea; anchors.fill: parent; hoverEnabled: true; onClicked: content.closeRequested() }
    }
}
