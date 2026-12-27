import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: qsTr("Wygląd")
    description: qsTr("Jasny lub ciemny motyw i kolor akcentu obowiązują w całym Kaflu: na pulpicie, w Ustawieniach i w programach Qt oraz GTK.")

    // Zmiana zapisuje się od razu; wspólne ustawienia programów (GTK, KDE) stosowane są w tle
    function choose(fn) { fn(); SystemConfig.applyAppearance() }
    function cap(s) { return s === "kde" ? "KDE" : s ? s.charAt(0).toUpperCase() + s.slice(1) : "–" }

    Section {
        title: qsTr("Tryb")
        bare: true
        Row {
            spacing: Style.s4
            Repeater {
                model: [ { id: "light", label: qsTr("Jasny"), bg: "#f2f2f5", bar: "#ffffff", fg: "#1b1b1f", line: "#e1e1e8" },
                         { id: "dark",  label: qsTr("Ciemny"), bg: "#1b1b1f", bar: "#26262c", fg: "#f2f2f4", line: "#37373f" } ]
                Item {
                    id: card
                    required property var modelData
                    readonly property bool cur: SystemConfig.scheme === modelData.id
                    width: 240; height: 176
                    Rectangle {
                        width: parent.width; height: 140
                        color: card.modelData.bg
                        border.width: card.cur ? 3 : 1
                        border.color: card.cur ? Style.accent : cardArea.containsMouse ? Style.subtext : Style.line
                        // miniatura okna Ustawień w danym trybie
                        Rectangle { x: 3; y: 3; width: 64; height: parent.height - 6; color: card.modelData.bar }
                        Repeater { model: 4; Rectangle { x: 12; y: 16 + index * 18; width: 40; height: 6; color: card.modelData.fg; opacity: index === 1 ? 0.9 : 0.35 } }
                        Rectangle { x: 78; y: 16; width: 90; height: 10; color: card.modelData.fg; opacity: 0.85 }
                        Rectangle { x: 78; y: 38; width: 148; height: 40; color: card.modelData.bar; border.color: card.modelData.line }
                        Rectangle { x: 86; y: 50; width: 70; height: 6; color: card.modelData.fg; opacity: 0.6 }
                        Rectangle { x: 196; y: 52; width: 22; height: 12; color: Style.accent }
                        Rectangle { x: 78; y: 88; width: 60; height: 20; color: Style.accent }
                    }
                    Row {
                        y: 150; spacing: Style.s2
                        Icon { visible: card.cur; name: "check"; size: 16; color: Style.accentInk; anchors.verticalCenter: parent.verticalCenter }
                        Label { text: card.modelData.label; level: "subtitle" }
                    }
                    MouseArea { id: cardArea; anchors.fill: parent; hoverEnabled: true
                                onClicked: if (!card.cur) page.choose(() => SystemConfig.setScheme(card.modelData.id)) }
                }
            }
        }
    }

    Section {
        title: qsTr("Kolor akcentu")
        description: qsTr("Tło ekranu Start, tapetę i awatar zmienisz na ekranie Start: prawy przycisk myszy na pustym miejscu → Personalizuj.")
        CardBlock {
            Flow {
                width: parent.width; spacing: Style.s2
                Repeater {
                    model: Backend.accents()
                    Rectangle {
                        id: sw
                        required property string modelData
                        readonly property bool cur: Qt.colorEqual(SystemConfig.accent, modelData)
                        width: 48; height: 48
                        color: modelData
                        border.width: cur ? 3 : swArea.containsMouse ? 2 : 0
                        border.color: Style.text
                        Icon { anchors.centerIn: parent; visible: sw.cur; name: "check"; color: "white"; size: 22; stroke: 2 }
                        MouseArea { id: swArea; anchors.fill: parent; hoverEnabled: true
                                    onClicked: if (!sw.cur) page.choose(() => SystemConfig.setAccent(sw.modelData)) }
                    }
                }
            }
        }
    }

    Section {
        title: qsTr("Programy i pulpit")
        SettingRow {
            id: progs
            icon: "themes"
            title: qsTr("Motywy programów i ikony")
            // odśwież po zmianie (funkcje Backend nie mają powiadomień)
            property string dep: SystemConfig.qtStyle + SystemConfig.gtkTheme + SystemConfig.iconTheme
            function summary() { return qsTr("Styl Qt: ") + page.cap(Backend.effectiveQtStyle()) + "  ·  GTK: " + Backend.effectiveGtkTheme() + "  ·  " + qsTr("Ikony: ") + Backend.effectiveIconTheme() }
            description: summary()
            onDepChanged: description = summary()
            clickable: true; chevron: true
            onClicked: win.current = "themes"
        }
        SettingRow {
            icon: "display"
            title: qsTr("Ikony na pulpicie")
            description: qsTr("Pliki, katalogi i skróty programów z katalogu Pulpit. Pokazuje je program Kafel Pliki.")
            Switch { checked: SystemConfig.desktopIcons; onToggled: (v) => SystemConfig.setDesktopIcons(v) }
        }
        SettingRow {
            icon: "monitors"
            title: qsTr("Pulpity wirtualne")
            description: qsTr("Przełączanie: Ctrl+Alt+← / →, gest trzema palcami w bok.")
            Dropdown {
                model: [1, 2, 3, 4, 5, 6, 8].map(n => ({ id: n, label: qsTr("%n pulpit", "", n) }))
                current: SystemConfig.workspaces
                onSelected: (id) => SystemConfig.setWorkspaces(id)
            }
        }
    }
}
