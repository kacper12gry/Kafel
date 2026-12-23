import QtQuick
import Kafel.Ui
import KafelSettings.Core

// Pole nagrywające skrót: z klawiaturą w środku łapie następną kombinację (także te, które ma Kafel – ShortcutGrab).
Column {
    id: field
    property string combo
    property string owner               // komu skrót zostanie zabrany (id działania edytowanego pomijamy)
    property string except
    property string error
    readonly property bool recording: box.activeFocus
    signal accepted()                   // Enter
    function record() { box.forceActiveFocus() }
    function take(c) { error = Shortcuts.problem(c); if (error === "") combo = c }
    width: parent ? parent.width : 300
    spacing: 4

    Item {
        id: box
        width: parent.width; height: 48
        activeFocusOnTab: true
        onActiveFocusChanged: { if (activeFocus) ShortcutGrab.start(Window.window); else ShortcutGrab.stop() }
        Component.onDestruction: if (activeFocus) ShortcutGrab.stop()
        Keys.onPressed: (e) => {
            const plain = !(e.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))
            if (plain && (e.key === Qt.Key_Escape || e.key === Qt.Key_Tab || e.key === Qt.Key_Backtab)) return     // zamknięcie okna, następne pole
            e.accepted = true;
            if (plain && (e.key === Qt.Key_Return || e.key === Qt.Key_Enter)) { field.accepted(); return }
            if (plain && (e.key === Qt.Key_Backspace || e.key === Qt.Key_Delete)) { field.combo = ""; field.error = ""; return }
            const c = Shortcuts.combo(e.key, e.modifiers, e.nativeScanCode)
            if (c !== "" && !e.isAutoRepeat) field.take(c)
        }
        Rectangle {
            anchors.fill: parent
            color: box.activeFocus ? Style.surface : ma.containsMouse ? Style.controlHover : Style.control
            border.width: box.activeFocus ? 2 : Style.border
            border.color: box.activeFocus ? Style.accent : Style.lineStrong
        }
        MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; onClicked: box.forceActiveFocus() }
        KeyCaps { visible: field.combo !== ""; x: Style.s3; anchors.verticalCenter: parent.verticalCenter; keys: Shortcuts.keys(field.combo) }
        Label { visible: field.combo === ""; x: Style.s3; anchors.verticalCenter: parent.verticalCenter; color: Style.faint
                text: box.activeFocus ? qsTr("Naciśnij skrót na klawiaturze…") : qsTr("Brak – kliknij, aby ustawić") }
        Button { visible: field.combo !== ""; anchors.right: parent.right; anchors.rightMargin: 6; anchors.verticalCenter: parent.verticalCenter
                 kind: "subtle"; icon: "close"; activeFocusOnTab: false; onClicked: { field.combo = ""; field.error = ""; box.forceActiveFocus() } }
    }
    Label {
        readonly property string taken: field.combo === "" ? "" : Shortcuts.owner(field.combo, field.except)
        width: parent.width; level: "caption"
        visible: text !== ""
        color: field.error !== "" ? Style.danger : Style.subtext
        text: field.error !== "" ? field.error : taken !== "" ? qsTr("Ten skrót ma teraz „%1”. Po zapisaniu przejdzie tutaj.").arg(taken) : Shortcuts.warning(field.combo)
    }
}
