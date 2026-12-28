import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: qsTr("Domyślne aplikacje")
    description: qsTr("Czym otwierać strony internetowe, pliki i inne typy danych.")
    property var categories: []
    Component.onCompleted: categories = Backend.defaultApps()
    Connections { target: Backend; function onDefaultAppsChanged() { page.categories = Backend.defaultApps() } }

    Section {
        Repeater {
            model: page.categories
            SettingRow {
                id: cat
                required property var modelData
                title: modelData.label
                description: modelData.candidates.length === 0 ? qsTr("Brak zainstalowanych aplikacji dla tego typu")
                           : modelData.id === "terminal" ? qsTr("Do „Otwórz terminal” w Plikach i do programów, które działają w terminalu") : ""
                Dropdown {
                    visible: cat.modelData.candidates.length > 0
                    model: cat.modelData.candidates.map(c => ({ id: c.id, label: c.name }))
                    current: cat.modelData.current
                    placeholder: qsTr("Nie ustawiono")
                    onSelected: (id) => {
                        var c = cat.modelData.candidates.find(x => x.id === id)
                        Backend.setDefaultApp(cat.modelData.id, id)
                        // od razu w interfejsie; xdg-mime w tle, potem lista się odświeży
                        page.categories = page.categories.map(x => x.id === cat.modelData.id ? Object.assign({}, x, { current: id, currentName: c ? c.name : "" }) : x)
                    }
                }
            }
        }
    }

    Section {
        title: qsTr("Nośniki wymienne")
        SettingRow {
            title: qsTr("Montuj podłączone nośniki od razu")
            description: qsTr("Pendrive'y, karty i płyty są gotowe zaraz po włożeniu. Przy zablokowanym ekranie czekają na odblokowanie.")
            Switch { checked: SystemConfig.autoMount; onToggled: (v) => SystemConfig.setAutoMount(v) }
        }
    }
}
