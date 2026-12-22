import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Skróty klawiszowe"
    description: "Kliknij działanie, aby zmienić jego skrót. Zmiany działają od razu."
    readonly property var groups: ["System", "Okna", "Pulpity wirtualne", "Zrzuty ekranu"]

    ShortcutDialog { id: dialog }

    component Combos: Row {
        id: combos
        property var list: []
        spacing: Style.s2
        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
        Label { visible: combos.list.length === 0; anchors.verticalCenter: parent.verticalCenter; text: "Brak"; color: Style.faint }
        Repeater {
            model: combos.list
            Row {
                required property string modelData
                required property int index
                spacing: Style.s2
                Label { visible: parent.index > 0; anchors.verticalCenter: parent.verticalCenter; text: "lub"; level: "caption"; color: Style.faint }
                KeyCaps { keys: Shortcuts.keys(parent.modelData) }
            }
        }
    }

    Section {
        title: "Własne skróty"
        Repeater {
            model: Shortcuts.custom
            SettingRow {
                id: own
                required property var modelData
                readonly property var app: modelData.kind === "app" ? Apps.get(modelData.target) : ({})
                image: modelData.kind === "app" ? "image://icon/" + (app.icon || "application-x-executable") : ""
                icon: "autostart"
                title: modelData.name
                description: modelData.kind === "app" ? (app.name ? (app.name === modelData.name ? "" : app.name) : "Tego programu nie ma już w systemie") : modelData.target
                clickable: true
                onClicked: dialog.editCustom(modelData)
                Combos { list: own.modelData.combo ? [own.modelData.combo] : [] }
                Button { kind: "subtle"; icon: "delete"; onClicked: Shortcuts.removeCustom(own.modelData.id) }
            }
        }
        SettingRow {
            icon: "plus"; title: "Dodaj skrót"; description: "Uruchamia wybrany program albo polecenie."
            clickable: true
            onClicked: dialog.editCustom(null)
        }
    }
    Repeater {
        model: page.groups
        Section {
            id: group
            required property string modelData
            title: modelData
            SettingRow {
                visible: group.modelData === "System"
                title: "Klawisz Super otwiera ekran Start"
                description: "Samo naciśnięcie i puszczenie, bez innego klawisza."
                Switch { checked: Shortcuts.superStart; onToggled: (v) => Shortcuts.superStart = v }
            }
            Repeater {
                model: Shortcuts.actions.filter(a => a.group === group.modelData)
                SettingRow {
                    id: row
                    required property var modelData
                    title: modelData.label
                    clickable: true
                    onClicked: dialog.editAction(modelData)
                    Combos { list: row.modelData.combos }
                    Button { visible: row.modelData.changed; kind: "subtle"; icon: "refresh"; onClicked: Shortcuts.resetAction(row.modelData.id) }
                }
            }
        }
    }
    Section {
        title: "Stałe skróty"
        description: "Alt+Tab przełącza okna, Super+Esc odbiera skróty maszynie wirtualnej lub zdalnemu pulpitowi, a Ctrl+Alt+Backspace awaryjnie kończy sesję. Klawisze głośności, jasności i odtwarzania też działają zawsze."
        SettingRow {
            title: "Przywróć domyślne skróty"
            description: "Własne skróty zostają, chyba że zajmują klawisze któregoś z domyślnych."
            Button { text: "Przywróć"; enabled: !Shortcuts.superStart || Shortcuts.actions.some(a => a.changed); onClicked: Shortcuts.resetAll() }
        }
    }
}
