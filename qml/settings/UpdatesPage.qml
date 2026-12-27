import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: qsTr("Aktualizacje")
    property bool allShown: false
    readonly property int security: Updates.packages.filter((p) => p.security).length
    readonly property bool idle: Updates.busy === ""

    Component.onCompleted: Updates.open()

    InfoBar { visible: Updates.error !== ""; kind: "error"; text: Updates.error }
    InfoBar {
        visible: Updates.last.ok !== undefined
        kind: Updates.last.ok ? "success" : "error"
        text: Updates.last.ok ? qsTr("Ostatnia aktualizacja systemu się udała (%1).").arg(qsTr("%n pakiet", "", Updates.last.count)) : qsTr("Ostatnia aktualizacja systemu się nie udała. ") + (Updates.last.text || "")
        Button { text: qsTr("Zamknij"); onClicked: Updates.dismissLast() }
    }
    InfoBar { visible: !Updates.supported; kind: "warning"; title: qsTr("Brak usługi PackageKit"); text: qsTr("Bez niej Kafel nie zaktualizuje systemu. ") + (Updates.command ? qsTr("W terminalu: ") + Updates.command : "") }

    Section {
        SettingRow {
            icon: "updates"
            title: Updates.busy === "check" ? qsTr("Sprawdzanie…") : Updates.busy === "download" ? qsTr("Pobieranie") + (Updates.progress >= 0 ? ": " + Updates.progress + "%" : "…")
                 : Updates.busy === "apps" ? qsTr("Aktualizowanie programów z Flatpaka…") : !Updates.checked ? qsTr("Nie udało się sprawdzić aktualizacji")
                 : Updates.packages.length + Updates.apps.length === 0 ? Updates.checkingApps ? qsTr("Sprawdzanie programów z Flatpaka…") : qsTr("Wszystko jest aktualne") : qsTr("Są aktualizacje")
            description: page.idle ? "" : qsTr("Możesz w tym czasie dalej pracować.")
            Button { visible: page.idle; text: qsTr("Sprawdź ponownie"); onClicked: Updates.check() }
            Button { visible: Updates.busy === "download"; text: qsTr("Przerwij"); onClicked: Updates.cancel() }
        }
        SettingRow {
            title: qsTr("Powiadamiaj o aktualizacjach")
            description: qsTr("Kafel sprawdza raz dziennie, ale nie na połączeniu z limitem danych. Niczego sam nie pobiera ani nie instaluje.")
            Switch { checked: SystemConfig.updateNotify; onToggled: (v) => SystemConfig.setUpdateNotify(v) }
        }
    }

    Section {
        visible: Updates.packages.length > 0
        title: qsTr("System")
        description: qsTr("Pobrane pakiety instalują się przy uruchamianiu komputera, zanim się zalogujesz. Potrwa to kilka minut.")
        SettingRow {
            title: qsTr("%n pakiet", "", Updates.packages.length)
            description: Updates.scheduled ? qsTr("Pobrane. Zainstalują się przy następnym uruchomieniu komputera.") : Updates.prepared ? qsTr("Pobrane, ale jeszcze nie zainstalowane.")
                       : page.security ? qsTr("W tym poprawki bezpieczeństwa: ") + page.security : ""
            iconColor: Style.accentInk
            Button { visible: !Updates.prepared; enabled: page.idle; kind: "accent"; text: qsTr("Pobierz i zainstaluj"); onClicked: Updates.download() }
            Button { visible: Updates.prepared; enabled: page.idle; kind: Updates.scheduled ? "standard" : "accent"; text: Updates.scheduled ? qsTr("Jednak nie instaluj") : qsTr("Zainstaluj przy uruchomieniu")
                     onClicked: Updates.schedule(!Updates.scheduled) }
        }
        Repeater {
            model: page.allShown ? Updates.packages : Updates.packages.slice(0, 5)
            SettingRow {
                id: pkg
                required property var modelData
                title: modelData.name; description: modelData.summary
                Row {
                    spacing: Style.s2
                    Badge { visible: pkg.modelData.security; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Bezpieczeństwo") }
                    Label { anchors.verticalCenter: parent.verticalCenter; secondary: true; level: "caption"; text: pkg.modelData.version }
                }
            }
        }
        SettingRow { visible: !page.allShown && Updates.packages.length > 5; title: qsTr("Pokaż wszystkie"); clickable: true; chevron: true; onClicked: page.allShown = true }
    }

    Section {
        visible: Updates.apps.length > 0
        title: qsTr("Programy z Flatpaka")
        description: qsTr("Aktualizują się od razu. Otwarty program będzie nowy po ponownym uruchomieniu.")
        SettingRow {
            title: qsTr("%n pozycja", "", Updates.apps.length)
            Button { enabled: page.idle && !Updates.checkingApps; kind: "accent"; text: qsTr("Zaktualizuj"); onClicked: Updates.updateApps() }
        }
        Repeater {
            model: Updates.apps
            SettingRow { required property var modelData; title: modelData.name; description: modelData.version }
        }
    }
}
