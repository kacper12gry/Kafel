import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Aktualizacje"
    property bool allShown: false
    readonly property int security: Updates.packages.filter((p) => p.security).length
    readonly property bool idle: Updates.busy === ""
    function count(n, one, few, many) { return n + " " + (n === 1 ? one : n % 10 >= 2 && n % 10 <= 4 && (n % 100 < 12 || n % 100 > 14) ? few : many) }

    Component.onCompleted: Updates.open()

    InfoBar { visible: Updates.error !== ""; kind: "error"; text: Updates.error }
    InfoBar {
        visible: Updates.last.ok !== undefined
        kind: Updates.last.ok ? "success" : "error"
        text: Updates.last.ok ? "Ostatnia aktualizacja systemu się udała (" + page.count(Updates.last.count, "pakiet", "pakiety", "pakietów") + ")." : "Ostatnia aktualizacja systemu się nie udała. " + (Updates.last.text || "")
        Button { text: "Zamknij"; onClicked: Updates.dismissLast() }
    }
    InfoBar { visible: !Updates.supported; kind: "warning"; title: "Brak usługi PackageKit"; text: "Bez niej Kafel nie zaktualizuje systemu. " + (Updates.command ? "W terminalu: " + Updates.command : "") }

    Section {
        SettingRow {
            icon: "updates"
            title: Updates.busy === "check" ? "Sprawdzanie…" : Updates.busy === "download" ? "Pobieranie" + (Updates.progress >= 0 ? ": " + Updates.progress + "%" : "…")
                 : Updates.busy === "apps" ? "Aktualizowanie programów z Flatpaka…" : !Updates.checked ? "Nie udało się sprawdzić aktualizacji"
                 : Updates.packages.length + Updates.apps.length === 0 ? Updates.checkingApps ? "Sprawdzanie programów z Flatpaka…" : "Wszystko jest aktualne" : "Są aktualizacje"
            description: page.idle ? "" : "Możesz w tym czasie dalej pracować."
            Button { visible: page.idle; text: "Sprawdź ponownie"; onClicked: Updates.check() }
            Button { visible: Updates.busy === "download"; text: "Przerwij"; onClicked: Updates.cancel() }
        }
    }

    Section {
        visible: Updates.packages.length > 0
        title: "System"
        description: "Pobrane pakiety instalują się przy uruchamianiu komputera, zanim się zalogujesz. Potrwa to kilka minut."
        SettingRow {
            title: page.count(Updates.packages.length, "pakiet", "pakiety", "pakietów")
            description: Updates.scheduled ? "Pobrane. Zainstalują się przy następnym uruchomieniu komputera." : Updates.prepared ? "Pobrane, ale jeszcze nie zainstalowane."
                       : page.security ? "W tym poprawki bezpieczeństwa: " + page.security : ""
            iconColor: Style.accentInk
            Button { visible: !Updates.prepared; enabled: page.idle; kind: "accent"; text: "Pobierz i zainstaluj"; onClicked: Updates.download() }
            Button { visible: Updates.prepared; enabled: page.idle; kind: Updates.scheduled ? "standard" : "accent"; text: Updates.scheduled ? "Jednak nie instaluj" : "Zainstaluj przy uruchomieniu"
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
                    Badge { visible: pkg.modelData.security; anchors.verticalCenter: parent.verticalCenter; text: "Bezpieczeństwo" }
                    Label { anchors.verticalCenter: parent.verticalCenter; secondary: true; level: "caption"; text: pkg.modelData.version }
                }
            }
        }
        SettingRow { visible: !page.allShown && Updates.packages.length > 5; title: "Pokaż wszystkie"; clickable: true; chevron: true; onClicked: page.allShown = true }
    }

    Section {
        visible: Updates.apps.length > 0
        title: "Programy z Flatpaka"
        description: "Aktualizują się od razu. Otwarty program będzie nowy po ponownym uruchomieniu."
        SettingRow {
            title: page.count(Updates.apps.length, "pozycja", "pozycje", "pozycji")
            Button { enabled: page.idle && !Updates.checkingApps; kind: "accent"; text: "Zaktualizuj"; onClicked: Updates.updateApps() }
        }
        Repeater {
            model: Updates.apps
            SettingRow { required property var modelData; title: modelData.name; description: modelData.version }
        }
    }
}
