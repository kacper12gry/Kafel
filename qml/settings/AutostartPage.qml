import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: qsTr("Autostart")
    description: qsTr("Programy uruchamiane razem z Kaflem. Wyłączenie dotyczy tylko Kafla – inne pulpity (np. Plasma) uruchamiają je dalej. Zmiany obowiązują od następnego logowania.")
    property var entries: []
    property string error: ""
    readonly property int enabledCount: entries.filter(e => e.enabled || e.systemd).length
    function refresh() { entries = Backend.autostartEntries() }
    Component.onCompleted: refresh()

    InfoBar { visible: page.error !== ""; kind: "error"; text: page.error }

    Section {
        SettingRow {
            title: qsTr("Otwieraj programy z poprzedniej sesji")
            description: qsTr("Po zalogowaniu wracają programy, które były otwarte, a ich okna stają na swoich miejscach. Pliki i karty przywraca sam program, jeśli to potrafi.")
            clickable: true
            onClicked: SystemConfig.setRestoreWindows(!SystemConfig.restoreWindows)
            Switch {
                anchors.verticalCenter: parent.verticalCenter
                checked: SystemConfig.restoreWindows
                onToggled: value => SystemConfig.setRestoreWindows(value)
            }
        }
    }

    Section {
        title: page.entries.length ? qsTr("Uruchamiane w Kaflu: %1 z %2").arg(page.enabledCount).arg(page.entries.length) : ""
        Repeater {
            model: page.entries
            SettingRow {
                id: row
                required property var modelData
                image: "image://icon/" + (modelData.icon || "application-x-executable")
                dimmed: !modelData.enabled && !modelData.systemd
                title: modelData.name
                description: modelData.systemd ? qsTr("Uruchamiany przez system razem z sesją – tutaj nie da się go wyłączyć") : modelData.hiddenEverywhere ? qsTr("Wyłączony we wszystkich pulpitach") : (modelData.comment || modelData.exec)
                clickable: !modelData.systemd
                onClicked: sw.toggled(!sw.checked)
                Switch {
                    id: sw
                    visible: !row.modelData.systemd
                    anchors.verticalCenter: parent.verticalCenter
                    checked: row.modelData.enabled
                    onToggled: value => {
                        page.error = Backend.setAutostartEnabled(row.modelData.file, value) ? ""
                                   : qsTr("Nie udało się zapisać zmiany dla „%1” (katalog ~/.config/autostart).").arg(row.modelData.name)
                        page.refresh()
                    }
                }
            }
        }
        SettingRow { visible: page.entries.length === 0; title: qsTr("Żaden program nie uruchamia się razem z Kaflem.") }
    }
}
