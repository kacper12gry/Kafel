import QtQuick
import Kafel.Core
import Kafel.Ui

// Przycisk zasilania komputera (gdy w Ustawieniach zostaje „Zapytaj”): co zrobić. Strzałki i Enter albo mysz;
// Esc i klik obok zamykają. Wybór wykonuje shell.powerAction – jak z menu Start.
Item {
    id: menu
    property var shell
    property bool opened: false
    property int current: 0
    readonly property var actions: [{ id: "suspend", label: qsTr("Uśpij"), icon: "sleep" }]
        .concat(PowerControl.canHibernate ? [{ id: "hibernate", label: qsTr("Hibernuj"), icon: "sleep" }] : [],
                [{ id: "poweroff", label: qsTr("Zamknij", "zasilanie"), icon: "power" }, { id: "reboot", label: qsTr("Uruchom ponownie"), icon: "restart" },
                 { id: "logout", label: qsTr("Wyloguj"), icon: "logout" }, { id: "lock", label: qsTr("Zablokuj"), icon: "lock" }])
    readonly property Item card: dlg

    function open() {
        if (opened || shell.locked) return
        shell.startOpen = false
        shell.closeOverlays()
        current = 0
        opened = true
        keys.forceActiveFocus()
    }
    function close() { opened = false; keys.focus = false }
    function choose(id) { close(); shell.powerAction(id) }

    anchors.fill: parent
    visible: opened
    Rectangle { anchors.fill: parent; color: "black"; opacity: 0.45 }
    MouseArea { anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.AllButtons; onClicked: menu.close(); onWheel: (w) => w.accepted = true }
    Item {
        id: keys
        Keys.onPressed: (e) => {
            const n = menu.actions.length
            if (e.key === Qt.Key_Down || e.key === Qt.Key_Tab) menu.current = (menu.current + 1) % n
            else if (e.key === Qt.Key_Up || e.key === Qt.Key_Backtab) menu.current = (menu.current + n - 1) % n
            else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) menu.choose(menu.actions[menu.current].id)
            else if (e.key === Qt.Key_Escape) menu.close()
            e.accepted = true
        }
    }
    Dialog {
        id: dlg
        width: 340
        anchors.centerIn: parent
        title: qsTr("Zasilanie")
        buttons: [{ id: "cancel", label: qsTr("Anuluj") }]
        onClicked: menu.close()
        Column {
            width: parent.width
            Repeater {
                model: menu.actions
                Rectangle {
                    id: row
                    required property var modelData
                    required property int index
                    readonly property bool on: index === menu.current
                    width: parent.width; height: 42
                    color: on ? Style.accent : "transparent"
                    CharmIcon { x: Style.s3; anchors.verticalCenter: parent.verticalCenter; width: 18; height: 18; lineWidth: 1.5; name: row.modelData.icon; color: row.on ? Style.accentText : Style.subtext }
                    Label { x: 46; anchors.verticalCenter: parent.verticalCenter; text: row.modelData.label; color: row.on ? Style.accentText : Style.text }
                    MouseArea { anchors.fill: parent; hoverEnabled: true; onPositionChanged: menu.current = row.index; onClicked: menu.choose(row.modelData.id) }
                }
            }
        }
    }
}
