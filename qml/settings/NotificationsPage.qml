import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Powiadomienia"
    description: "Dymki w rogu ekranu, ich dźwięki i osobne reguły dla programów."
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
            title: "Nie przeszkadzaj"
            description: "Bez dymków i dźwięków. Powiadomienia czekają na liście na pasku; pilne i te od ważnych programów pokazują się dalej."
            Switch { checked: page.conf.dnd === true; onToggled: (v) => SystemConfig.setNotification("dnd", v) }
        }
        SettingRow {
            title: "Dźwięki powiadomień"
            description: "Krótki sygnał przy nowym dymku. Jeśli program ma własny dźwięk, zagra jego."
            Switch { checked: page.conf.sounds !== false; onToggled: (v) => SystemConfig.setNotification("sounds", v) }
        }
        SettingRow {
            visible: page.conf.sounds !== false
            title: "Głośność dźwięków"
            description: Math.round(page.conf.volume * 100) + "%"
            LevelSlider { width: 200; anchors.verticalCenter: parent.verticalCenter; level: page.conf.volume; onMoved: (v) => SystemConfig.setNotification("volume", v) }
            Button { text: "Posłuchaj"; onClicked: Sounds.preview(page.conf.volume) }
        }
    }
    Section {
        title: "Programy"
        description: page.keys.length ? "Ważny program pokazuje dymki także przy „Nie przeszkadzaj”." : "Programy pojawią się tu po pierwszym powiadomieniu."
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
                    model: [{ id: "all", label: "Dymki i lista" }, { id: "list", label: "Tylko lista" }, { id: "off", label: "Wyłączone" }]
                    current: app.rule.show
                    onSelected: (id) => SystemConfig.setNotificationRule(app.modelData, "show", id)
                }
                Button { text: "Dźwięk"; checked: app.rule.sound !== false; enabled: app.rule.show === "all"
                         onClicked: SystemConfig.setNotificationRule(app.modelData, "sound", app.rule.sound === false) }
                Button { text: "Ważny"; checked: app.rule.priority === true; enabled: app.rule.show === "all"
                         onClicked: SystemConfig.setNotificationRule(app.modelData, "priority", !app.rule.priority) }
            }
        }
    }
}
