import QtQuick
import Kafel.Ui

// Okno dialogowe nad całymi Ustawieniami: przyciemnia resztę i zabiera jej klawiaturę, za wysokie – przewija się.
// Treść to default property; accepted – przycisk główny albo Enter w polu, Esc zamyka.
Item {
    id: modal
    property bool opened: false
    property string title
    property string okText: qsTr("Zapisz")
    property bool okEnabled: true
    property string cancelText: qsTr("Anuluj")
    property string error
    property int dialogWidth: 520
    property var extraButtons: []
    default property alias content: body.data
    signal accepted()
    signal extra(string id)
    signal closed()

    parent: Window.window ? Window.window.contentItem : null
    anchors.fill: parent
    visible: opened
    z: 50000

    property Item before: null          // tu wraca klawiatura po zamknięciu (np. z wyboru pliku do formularza)
    function open() { if (opened) return; error = ""; before = Window.window.activeFocusItem; opened = true; Window.window.modals += 1; scope.forceActiveFocus() }
    function close() { if (!opened) return; opened = false; Window.window.modals -= 1; if (before) before.forceActiveFocus(); closed() }
    Component.onDestruction: if (opened && Window.window) Window.window.modals -= 1

    Rectangle { anchors.fill: parent; color: "black"; opacity: 0.5 }
    MouseArea { anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.AllButtons; onWheel: (w) => w.accepted = true }
    FocusScope {
        id: scope
        anchors.fill: parent
        Keys.onEscapePressed: modal.close()
        Flickable {
            id: flick
            width: dlg.width
            height: Math.min(parent.height - 24, dlg.height)
            anchors.centerIn: parent
            contentHeight: dlg.height
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            Dialog {
                id: dlg
                width: Math.min(modal.dialogWidth, scope.width - 24)
                title: modal.title
                buttons: [{ id: "ok", label: modal.okText, kind: "accent", enabled: modal.okEnabled }, { id: "no", label: modal.cancelText }].filter((b) => b.label !== "").concat(modal.extraButtons)
                onRejected: modal.close()           // Esc w polu wewnątrz okna
                onClicked: (id) => id === "ok" ? modal.accepted() : id === "no" ? modal.close() : modal.extra(id)
                Column { id: body; width: parent.width; spacing: Style.s2 }
                InfoBar { visible: modal.error !== ""; kind: "error"; text: modal.error }
            }
        }
        ScrollBar { flickable: flick; parent: flick }
    }
}
