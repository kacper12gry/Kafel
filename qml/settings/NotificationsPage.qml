import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: qsTr("Powiadomienia")
    description: qsTr("Dymki w rogu ekranu, ich dźwięki i osobne reguły dla programów.")
    readonly property var conf: SystemConfig.notifications
    readonly property var apps: conf.apps || ({})
    // lista zmienia się tylko z zestawem programów – wiersz przeżywa zmianę własnej reguły
    property var keys: []
    function refresh() {
        const k = Object.keys(apps).sort((a, b) => (apps[a].name || a).localeCompare(apps[b].name || b))
        if (k.join("\n") !== keys.join("\n")) keys = k
    }
    onAppsChanged: refresh()
    Component.onCompleted: refresh()

    Section {
        SettingRow {
            title: qsTr("Nie przeszkadzaj")
            description: qsTr("Bez dymków i dźwięków. Powiadomienia czekają na liście na pasku; pilne i te od ważnych programów pokazują się dalej.")
            Switch { checked: page.conf.dnd === true; onToggled: (v) => SystemConfig.setNotification("dnd", v) }
        }
        SettingRow {
            title: qsTr("Dźwięki powiadomień")
            description: qsTr("Krótki sygnał przy nowym dymku. Jeśli program ma własny dźwięk, zagra jego.")
            Switch { checked: page.conf.sounds !== false; onToggled: (v) => SystemConfig.setNotification("sounds", v) }
        }
        SettingRow {
            visible: page.conf.sounds !== false
            title: qsTr("Głośność dźwięków")
            description: Math.round(page.conf.volume * 100) + "%"
            LevelSlider { width: 200; anchors.verticalCenter: parent.verticalCenter; level: page.conf.volume; onMoved: (v) => SystemConfig.setNotification("volume", v) }
            Button { text: qsTr("Posłuchaj"); onClicked: Sounds.preview(page.conf.volume) }
        }
    }
    Section {
        title: qsTr("Programy")
        description: page.keys.length ? qsTr("Ważny program pokazuje dymki także przy „Nie przeszkadzaj”.") : qsTr("Programy pojawią się tu po pierwszym powiadomieniu.")
        visible: true
        Repeater {
            model: page.keys
            SettingRow {
                id: app
                required property string modelData
                readonly property var rule: page.apps[modelData] || ({})
                image: "image://icon/" + (rule.icon || modelData)
                title: rule.name || modelData
                Dropdown {
                    width: 170
                    model: [{ id: "all", label: qsTr("Dymki i lista") }, { id: "list", label: qsTr("Tylko lista") }, { id: "off", label: qsTr("Wyłączone") }]
                    current: app.rule.show
                    onSelected: (id) => SystemConfig.setNotificationRule(app.modelData, "show", id)
                }
                Button { text: qsTr("Dźwięk"); checked: app.rule.sound !== false; enabled: app.rule.show === "all"
                         onClicked: SystemConfig.setNotificationRule(app.modelData, "sound", app.rule.sound === false) }
                Button { text: qsTr("Ważny"); checked: app.rule.priority === true; enabled: app.rule.show === "all"
                         onClicked: SystemConfig.setNotificationRule(app.modelData, "priority", !app.rule.priority) }
            }
        }
    }
}
