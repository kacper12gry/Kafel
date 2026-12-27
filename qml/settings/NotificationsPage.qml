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

    function shiftTime(t, minutes) {
        const p = t.split(":"), m = (parseInt(p[0]) * 60 + parseInt(p[1]) + minutes + 1440) % 1440
        return String(Math.floor(m / 60)).padStart(2, "0") + ":" + String(m % 60).padStart(2, "0")
    }

    Section {
        SettingRow {
            title: qsTr("Nie przeszkadzaj")
            description: qsTr("Bez dymków i dźwięków. Powiadomienia czekają na liście na pasku; pilne i te od ważnych programów pokazują się dalej.")
            Switch { checked: page.conf.dnd === true; onToggled: (v) => SystemConfig.setNotification("dnd", v) }
        }
        SettingRow {
            title: qsTr("Włączaj o stałych godzinach")
            description: qsTr("Codziennie, na przykład na noc. Zmiana ręczna działa do najbliższej z tych godzin.")
            Switch { checked: page.conf.quietHours === true; onToggled: (v) => SystemConfig.setNotification("quietHours", v) }
        }
        Repeater {
            model: page.conf.quietHours === true ? [{ key: "quietFrom", label: qsTr("Od godziny") }, { key: "quietTo", label: qsTr("Do godziny") }] : []
            SettingRow {
                id: timeRow
                required property var modelData
                readonly property string value: page.conf[modelData.key]
                function shift(m) { SystemConfig.setNotification(modelData.key, page.shiftTime(value, m)) }
                title: modelData.label
                Button { icon: "minus"; tip: qsTr("Pół godziny wcześniej"); onClicked: timeRow.shift(-30) }
                Rectangle {
                    width: 72; height: Style.controlHeight
                    color: Style.control; border.color: Style.lineStrong; border.width: Style.border
                    Label { anchors.centerIn: parent; text: timeRow.value; level: "subtitle" }
                }
                Button { icon: "plus"; tip: qsTr("Pół godziny później"); onClicked: timeRow.shift(30) }
            }
        }
        SettingRow {
            title: qsTr("Na ekranie blokady")
            description: page.conf.lock === "all" ? qsTr("Treść wiadomości zobaczy każdy, kto spojrzy na zablokowany ekran.")
                         : page.conf.lock === "apps" ? qsTr("Widać, który program coś przysłał, bez treści.") : qsTr("Widać tylko, ile powiadomień czeka.")
            Dropdown {
                width: 190
                model: [{ id: "count", label: qsTr("Tylko liczba") }, { id: "apps", label: qsTr("Nazwy programów") }, { id: "all", label: qsTr("Cała treść") }]
                current: page.conf.lock
                onSelected: (id) => SystemConfig.setNotification("lock", id)
            }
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
