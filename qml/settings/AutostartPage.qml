import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Autostart"
    description: "Programy uruchamiane razem z Kaflem. Wyłączenie dotyczy tylko Kafla – inne pulpity (np. Plasma) uruchamiają je dalej. Zmiany obowiązują od następnego logowania."
    property var entries: []
    property string error: ""
    readonly property int enabledCount: entries.filter(e => e.enabled).length
    function refresh() { entries = Backend.autostartEntries() }
    Component.onCompleted: refresh()

    InfoBar { visible: page.error !== ""; kind: "error"; text: page.error }

    Section {
        title: page.entries.length ? "Uruchamiane w Kaflu: " + page.enabledCount + " z " + page.entries.length : ""
        Repeater {
            model: page.entries
            SettingRow {
                id: row
                required property var modelData
                image: "image://icon/" + (modelData.icon || "application-x-executable")
                dimmed: !modelData.enabled
                title: modelData.name
                description: modelData.hiddenEverywhere ? "Wyłączony we wszystkich pulpitach" : (modelData.comment || modelData.exec)
                clickable: true
                onClicked: sw.toggled(!sw.checked)
                Switch {
                    id: sw
                    anchors.verticalCenter: parent.verticalCenter
                    checked: row.modelData.enabled
                    onToggled: value => {
                        page.error = Backend.setAutostartEnabled(row.modelData.file, value) ? ""
                                   : "Nie udało się zapisać zmiany dla „" + row.modelData.name + "” (katalog ~/.config/autostart)."
                        page.refresh()
                    }
                }
            }
        }
        SettingRow { visible: page.entries.length === 0; title: "Żaden program nie uruchamia się razem z Kaflem." }
    }
}
