import QtQuick
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Autostart"
    property var entries: []
    property string error: ""
    readonly property int enabledCount: entries.filter(e => e.enabled).length
    function refresh() { entries = Backend.autostartEntries() }
    Component.onCompleted: refresh()

    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Programy uruchamiane razem z Kaflem. Wyłączenie dotyczy tylko Kafla – inne pulpity (np. Plasma) "
              + "uruchamiają je dalej. Zmiany obowiązują od następnego logowania."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14
    }

    Text {
        visible: page.entries.length > 0
        text: "Uruchamiane w Kaflu: " + page.enabledCount + " z " + page.entries.length
        color: Theme.text; font.family: Theme.font; font.pixelSize: 15
    }

    Text {
        visible: page.error !== ""
        width: parent.width; wrapMode: Text.WordWrap
        text: page.error
        color: "#d13438"; font.family: Theme.font; font.pixelSize: 14
    }

    Column {
        width: parent.width; spacing: 1
        Repeater {
            model: page.entries
            Rectangle {
                id: row
                required property var modelData
                width: parent.width; height: 64
                color: rowMa.containsMouse ? Theme.hover : Theme.panel
                border.color: Theme.line
                MouseArea { id: rowMa; anchors.fill: parent; hoverEnabled: true; onClicked: sw.toggled(!sw.checked) }
                Image {
                    id: icon
                    x: 16; anchors.verticalCenter: parent.verticalCenter
                    width: 32; height: 32; sourceSize: Qt.size(32, 32)
                    source: "image://icon/" + (row.modelData.icon || "application-x-executable")
                    opacity: row.modelData.enabled ? 1 : 0.5
                    asynchronous: true
                }
                Column {
                    anchors.left: icon.right; anchors.leftMargin: 14
                    anchors.right: sw.left; anchors.rightMargin: 16
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 3
                    Text {
                        width: parent.width; elide: Text.ElideRight
                        text: row.modelData.name
                        color: row.modelData.enabled ? Theme.text : Theme.subtext
                        font.family: Theme.font; font.pixelSize: 15
                    }
                    Text {
                        width: parent.width; elide: Text.ElideRight
                        text: row.modelData.hiddenEverywhere ? "Wyłączony we wszystkich pulpitach"
                              : (row.modelData.comment || row.modelData.exec)
                        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 12
                    }
                }
                SSwitch {
                    id: sw
                    anchors.right: parent.right; anchors.rightMargin: 16
                    anchors.verticalCenter: parent.verticalCenter
                    checked: row.modelData.enabled
                    onToggled: value => {
                        if (Backend.setAutostartEnabled(row.modelData.file, value)) {
                            page.error = ""
                        } else {
                            page.error = "Nie udało się zapisać zmiany dla „" + row.modelData.name + "” (katalog ~/.config/autostart)."
                        }
                        page.refresh()
                    }
                }
            }
        }
    }

    Text {
        visible: page.entries.length === 0
        width: parent.width; wrapMode: Text.WordWrap
        text: "Żaden program nie uruchamia się razem z Kaflem."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14
    }
}
