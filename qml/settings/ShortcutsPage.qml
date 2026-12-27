import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: qsTr("Skróty klawiszowe")
    description: qsTr("Kliknij działanie, aby zmienić jego skrót. Zmiany działają od razu.")
    readonly property var groups: [qsTr("System"), qsTr("Okna"), qsTr("Pulpity wirtualne"), qsTr("Zrzuty ekranu")]

    ShortcutDialog { id: dialog }

    component Combos: Row {
        id: combos
        property var list: []
        spacing: Style.s2
        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
        Label { visible: combos.list.length === 0; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Brak"); color: Style.faint }
        Repeater {
            model: combos.list
            Row {
                required property string modelData
                required property int index
                spacing: Style.s2
                Label { visible: parent.index > 0; anchors.verticalCenter: parent.verticalCenter; text: qsTr("lub"); level: "caption"; color: Style.faint }
                KeyCaps { keys: Shortcuts.keys(parent.modelData) }
            }
        }
    }

    Section {
        title: qsTr("Własne skróty")
        Repeater {
            model: Shortcuts.custom
            SettingRow {
                id: own
                required property var modelData
                readonly property var app: modelData.kind === "app" ? Apps.get(modelData.target) : ({})
                image: modelData.kind === "app" ? "image://icon/" + (app.icon || "application-x-executable") : ""
                icon: "autostart"
                title: modelData.name
                description: modelData.kind === "app" ? (app.name ? (app.name === modelData.name ? "" : app.name) : qsTr("Tego programu nie ma już w systemie")) : modelData.target
                clickable: true
                onClicked: dialog.editCustom(modelData)
                Combos { list: own.modelData.combo ? [own.modelData.combo] : [] }
                Button { kind: "subtle"; icon: "delete"; tip: qsTr("Usuń"); onClicked: Shortcuts.removeCustom(own.modelData.id) }
            }
        }
        SettingRow {
            icon: "plus"; title: qsTr("Dodaj skrót"); description: qsTr("Uruchamia wybrany program albo polecenie.")
            clickable: true
            onClicked: dialog.editCustom(null)
        }
    }
    Section {
        visible: Shortcuts.programs.length > 0
        title: qsTr("Skróty programów")
        description: qsTr("Działają w tle, gdy program jest uruchomiony. Po usunięciu program zapyta o skrót przy następnym uruchomieniu.")
        Repeater {
            model: Shortcuts.programs
            SettingRow {
                id: prog
                required property var modelData
                icon: "keyboard"
                title: modelData.description
                description: modelData.app ? Apps.nameForAppId(modelData.app) || modelData.app : qsTr("Program bez nazwy")
                clickable: true
                onClicked: dialog.editProgram(modelData)
                Combos { list: prog.modelData.combo ? [prog.modelData.combo] : [] }
                Button { kind: "subtle"; icon: "delete"; tip: qsTr("Usuń"); onClicked: Shortcuts.removeProgram(prog.modelData.app, prog.modelData.id) }
            }
        }
    }
    Repeater {
        model: page.groups
        Section {
            id: group
            required property string modelData
            title: modelData
            SettingRow {
                visible: group.modelData === qsTr("System")
                title: qsTr("Klawisz Super otwiera ekran Start")
                description: qsTr("Samo naciśnięcie i puszczenie, bez innego klawisza.")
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
                    Button { visible: row.modelData.changed; kind: "subtle"; icon: "refresh"; tip: qsTr("Przywróć domyślny skrót"); onClicked: Shortcuts.resetAction(row.modelData.id) }
                }
            }
        }
    }
    Section {
        title: qsTr("Stałe skróty")
        description: qsTr("Alt+Tab przełącza okna, Super+Esc odbiera skróty maszynie wirtualnej lub zdalnemu pulpitowi, a Ctrl+Alt+Backspace awaryjnie kończy sesję. Klawisze głośności, jasności i odtwarzania też działają zawsze.")
        SettingRow {
            title: qsTr("Przywróć domyślne skróty")
            description: qsTr("Własne skróty zostają, chyba że zajmują klawisze któregoś z domyślnych.")
            Button { text: qsTr("Przywróć"); enabled: !Shortcuts.superStart || Shortcuts.actions.some(a => a.changed); onClicked: Shortcuts.resetAll() }
        }
    }
}
