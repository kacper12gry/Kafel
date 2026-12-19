import QtQuick

// Pole tekstowe: tło kontrolki, fokus – dolna krawędź w kolorze akcentu (Metro). password – kropki zamiast znaków.
Item {
    id: tf
    property alias text: input.text
    property string placeholder
    property bool password: false
    property alias input: input
    signal accepted()
    signal keyPressed(var event)        // każdy klawisz w polu (np. strzałki dla listy podpowiedzi); event.accepted = true zatrzymuje

    implicitWidth: 260
    implicitHeight: Style.controlHeight
    opacity: enabled ? 1 : 0.45
    activeFocusOnTab: true
    onActiveFocusChanged: if (activeFocus) input.forceActiveFocus()

    Rectangle {
        anchors.fill: parent
        color: input.activeFocus ? Style.surface : ma.containsMouse ? Style.controlHover : Style.control
        border.width: Style.border
        border.color: input.activeFocus ? Style.accent : Style.lineStrong
        Rectangle {
            visible: input.activeFocus
            anchors.bottom: parent.bottom
            width: parent.width; height: 2
            color: Style.accent
        }
    }
    MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.IBeamCursor; onPressed: (m) => { input.forceActiveFocus(); m.accepted = false } }
    TextInput {
        id: input
        x: Style.s3; width: parent.width - 2 * Style.s3
        anchors.verticalCenter: parent.verticalCenter
        clip: true
        color: Style.text
        selectionColor: Style.accent
        selectedTextColor: Style.accentText
        font.family: Style.font; font.pixelSize: Style.bodySize
        echoMode: tf.password ? TextInput.Password : TextInput.Normal
        selectByMouse: true
        onAccepted: tf.accepted()
        Keys.onPressed: (e) => tf.keyPressed(e)
    }
    Label {
        x: input.x; anchors.verticalCenter: parent.verticalCenter
        width: input.width; elide: Text.ElideRight; wrapMode: Text.NoWrap
        visible: input.text === "" && !input.preeditText
        text: tf.placeholder
        color: Style.faint
    }
}
