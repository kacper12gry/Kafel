import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: qsTr("Prywatność")
    description: qsTr("Kto może korzystać z mikrofonu, kamery, położenia i plików. Gdy program używa mikrofonu, kamery albo położenia, na pasku zadań widać ikonę.")
    property string error: ""

    readonly property var micUsers: names(Audio.recorders)
    readonly property var cameraUsers: names(Audio.cameras).concat(CameraWatch.users.map(appName)).filter((n, i, all) => all.indexOf(n) === i)
    readonly property bool micsMuted: Audio.sources.length > 0 && Audio.sources.every((id) => (Audio.items[id] || {}).muted)
    readonly property var locationApps: Object.keys(SystemConfig.locationApps).sort((a, b) => appName(a).localeCompare(appName(b)))
    readonly property var remoteApps: Object.keys(SystemConfig.remoteApps)
    function names(ids) { return ids.map((id) => (Audio.items[id] || {}).name).filter((n, i, all) => n && all.indexOf(n) === i) }
    function appName(id) { return Apps.nameForAppId(id) || id }

    Component.onCompleted: { Audio.start(); CameraWatch.start(); FlatpakAccess.refresh() }
    Connections { target: FlatpakAccess; function onFailed(message) { page.error = message } }
    FlatpakDialog { id: details }

    InfoBar { visible: page.error !== ""; kind: "error"; text: page.error }

    Section {
        title: qsTr("Urządzenia")
        SettingRow {
            icon: "microphone"; title: qsTr("Mikrofon")
            description: !Audio.sources.length ? qsTr("Nie ma żadnego mikrofonu.") : page.micUsers.length ? qsTr("Teraz używa: ") + page.micUsers.join(", ") : qsTr("Nikt teraz nie nagrywa. Wyłączenie wycisza podłączone mikrofony.")
            iconColor: page.micUsers.length ? Style.warning : Style.accentInk
            Switch { visible: Audio.sources.length > 0; checked: !page.micsMuted; onToggled: (on) => { for (const id of Audio.sources) Audio.setMuted(id, !on) } }
        }
        SettingRow {
            icon: "camera"; title: qsTr("Kamera")
            description: page.cameraUsers.length ? qsTr("Teraz używa: ") + page.cameraUsers.join(", ")
                       : CameraWatch.present ? qsTr("Nikt teraz nie używa. Zwykłe programy mają do niej dostęp zawsze, ograniczyć można tylko te z Flatpaka.") : qsTr("Nie ma żadnej kamery.")
            iconColor: page.cameraUsers.length ? Style.warning : Style.accentInk
        }
    }

    Section {
        title: qsTr("Położenie")
        SettingRow {
            icon: "location"; title: qsTr("Udostępniaj położenie programom")
            description: qsTr("Komputer ustala je z sieci Wi-Fi w pobliżu i adresu internetowego, przez usługę w internecie. Programy z Flatpaka najpierw zapytają, zwykłe dostają je od razu.")
            Switch { checked: SystemConfig.locationEnabled; onToggled: (on) => SystemConfig.setLocationEnabled(on) }
        }
        Repeater {
            model: page.locationApps
            SettingRow {
                id: loc
                required property string modelData
                image: "image://icon/" + (Apps.iconForAppId(modelData) || "application-x-executable")
                title: page.appName(modelData)
                dimmed: !SystemConfig.locationEnabled
                Row {
                    spacing: Style.s2
                    Switch { anchors.verticalCenter: parent.verticalCenter; checked: SystemConfig.locationApps[loc.modelData] === true; onToggled: (on) => SystemConfig.setLocationApp(loc.modelData, on) }
                    Button { text: qsTr("Zapomnij"); onClicked: SystemConfig.forgetLocationApp(loc.modelData) }
                }
            }
        }
    }

    Section {
        title: qsTr("Zdalne sterowanie")
        visible: page.remoteApps.length > 0
        description: qsTr("Te programy nie pytają już o zgodę.")
        Repeater {
            model: page.remoteApps
            SettingRow {
                id: rem
                required property string modelData
                readonly property string app: (SystemConfig.remoteApps[modelData] || {}).app || ""
                image: "image://icon/" + (Apps.iconForAppId(app) || "application-x-executable")
                title: app ? page.appName(app) : qsTr("Nieznany program")
                description: (SystemConfig.remoteApps[modelData] || {}).capture ? qsTr("Dzieli mysz i klawiaturę z innym komputerem.") : qsTr("Steruje tym komputerem.")
                Button { text: qsTr("Zapomnij"); onClicked: SystemConfig.forgetRemoteApp(rem.modelData) }
            }
        }
    }

    Section {
        title: qsTr("Programy z Flatpaka")
        description: qsTr("Tylko te programy system trzyma w zamknięciu. Pozostałe widzą wszystko, co Ty.")
        Repeater {
            model: FlatpakAccess.apps
            SettingRow {
                required property var modelData
                image: "image://icon/" + (modelData.icon || "application-x-executable")
                title: modelData.name; description: modelData.summary
                clickable: true; chevron: true
                onClicked: { page.error = ""; details.show(modelData) }
            }
        }
        SettingRow { visible: FlatpakAccess.apps.length === 0; title: qsTr("Nie ma żadnego programu z Flatpaka.") }
    }
}
