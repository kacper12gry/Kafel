import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Prywatność"
    description: "Kto może korzystać z mikrofonu, kamery, położenia i plików. Gdy program używa mikrofonu, kamery albo położenia, na pasku zadań widać ikonę."
    property string error: ""

    readonly property var micUsers: names(Audio.recorders)
    readonly property var cameraUsers: names(Audio.cameras).concat(CameraWatch.users.map(appName)).filter((n, i, all) => all.indexOf(n) === i)
    readonly property bool micsMuted: Audio.sources.length > 0 && Audio.sources.every((id) => (Audio.items[id] || {}).muted)
    readonly property var locationApps: Object.keys(SystemConfig.locationApps).sort((a, b) => appName(a).localeCompare(appName(b)))
    function names(ids) { return ids.map((id) => (Audio.items[id] || {}).name).filter((n, i, all) => n && all.indexOf(n) === i) }
    function appName(id) { return Apps.nameForAppId(id) || id }

    Component.onCompleted: { Audio.start(); CameraWatch.start(); FlatpakAccess.refresh() }
    Connections { target: FlatpakAccess; function onFailed(message) { page.error = message } }
    FlatpakDialog { id: details }

    InfoBar { visible: page.error !== ""; kind: "error"; text: page.error }

    Section {
        title: "Urządzenia"
        SettingRow {
            icon: "microphone"; title: "Mikrofon"
            description: !Audio.sources.length ? "Nie ma żadnego mikrofonu." : page.micUsers.length ? "Teraz używa: " + page.micUsers.join(", ") : "Nikt teraz nie nagrywa. Wyłączenie wycisza podłączone mikrofony."
            iconColor: page.micUsers.length ? Style.warning : Style.accentInk
            Switch { visible: Audio.sources.length > 0; checked: !page.micsMuted; onToggled: (on) => { for (const id of Audio.sources) Audio.setMuted(id, !on) } }
        }
        SettingRow {
            icon: "camera"; title: "Kamera"
            description: page.cameraUsers.length ? "Teraz używa: " + page.cameraUsers.join(", ")
                       : CameraWatch.present ? "Nikt teraz nie używa. Zwykłe programy mają do niej dostęp zawsze, ograniczyć można tylko te z Flatpaka." : "Nie ma żadnej kamery."
            iconColor: page.cameraUsers.length ? Style.warning : Style.accentInk
        }
    }

    Section {
        title: "Położenie"
        SettingRow {
            icon: "location"; title: "Udostępniaj położenie programom"
            description: "Komputer ustala je z sieci Wi-Fi w pobliżu i adresu internetowego, przez usługę w internecie. Programy z Flatpaka najpierw zapytają, zwykłe dostają je od razu."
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
                    Button { text: "Zapomnij"; onClicked: SystemConfig.forgetLocationApp(loc.modelData) }
                }
            }
        }
    }

    Section {
        title: "Programy z Flatpaka"
        description: "Tylko te programy system trzyma w zamknięciu. Pozostałe widzą wszystko, co Ty."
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
        SettingRow { visible: FlatpakAccess.apps.length === 0; title: "Nie ma żadnego programu z Flatpaka." }
    }
}
