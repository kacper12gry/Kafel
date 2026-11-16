import QtQuick
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Wygląd"

    // Zmiana zapisuje się od razu; wspólne ustawienia programów (GTK, KDE) stosowane są w tle
    function choose(fn) { fn(); SystemConfig.applyAppearance() }
    function cap(s) { return s === "kde" ? "KDE" : s ? s.charAt(0).toUpperCase() + s.slice(1) : "–" }

    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Jasny lub ciemny motyw i kolor akcentu obowiązują w całym Kaflu: na pulpicie, w Ustawieniach i w programach Qt oraz GTK."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14
    }

    Text { text: "Tryb"; color: Theme.text; font.family: Theme.font; font.pixelSize: 18 }
    Row {
        spacing: 24
        Repeater {
            model: [ { id: "light", label: "Jasny", bg: "#f3f3f6", bar: "#ffffff", fg: "#222" },
                     { id: "dark",  label: "Ciemny", bg: "#1c1c20", bar: "#2b2b31", fg: "#eee" } ]
            Column {
                id: card
                required property var modelData
                readonly property bool cur: SystemConfig.scheme === modelData.id
                spacing: 10
                Rectangle {
                    width: 250; height: 160
                    color: card.modelData.bg
                    border.width: card.cur ? 3 : 1
                    border.color: card.cur ? Theme.accent : cardArea.containsMouse ? Theme.subtext : Theme.line
                    Rectangle { x: 0; y: 0; width: parent.width; height: 26; color: card.modelData.bar }
                    Text { x: 10; y: 4; text: "Okno"; color: card.modelData.fg; font.family: Theme.font; font.pixelSize: 13 }
                    Rectangle { x: 16; y: 48; width: 120; height: 14; color: card.modelData.fg; opacity: 0.8 }
                    Rectangle { x: 16; y: 72; width: 180; height: 8; color: card.modelData.fg; opacity: 0.4 }
                    Rectangle { x: 16; y: 90; width: 150; height: 8; color: card.modelData.fg; opacity: 0.4 }
                    Rectangle { x: 16; y: 120; width: 70; height: 24; color: Theme.accent }
                    MouseArea { id: cardArea; anchors.fill: parent; hoverEnabled: true
                                onClicked: if (!card.cur) page.choose(() => SystemConfig.setScheme(card.modelData.id)) }
                }
                Text {
                    text: (card.cur ? "✓ " : "") + card.modelData.label
                    color: Theme.text; font.family: Theme.font; font.pixelSize: 15
                }
            }
        }
    }

    Text { text: "Kolor akcentu"; color: Theme.text; font.family: Theme.font; font.pixelSize: 18 }
    Flow {
        width: parent.width; spacing: 8
        Repeater {
            model: Backend.accents()
            Rectangle {
                id: sw
                required property string modelData
                readonly property bool cur: Qt.colorEqual(SystemConfig.accent, modelData)
                width: 52; height: 52
                color: modelData
                border.width: cur ? 3 : swArea.containsMouse ? 2 : 0
                border.color: Theme.text
                Text { anchors.centerIn: parent; visible: sw.cur; text: "✓"; color: "white"; font.pixelSize: 20 }
                MouseArea { id: swArea; anchors.fill: parent; hoverEnabled: true
                            onClicked: if (!sw.cur) page.choose(() => SystemConfig.setAccent(sw.modelData)) }
            }
        }
    }
    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Tło ekranu Start, tapetę i awatar zmienisz na ekranie Start: prawy przycisk myszy na pustym miejscu → Personalizuj."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 12
    }

    Text { text: "Programy"; color: Theme.text; font.family: Theme.font; font.pixelSize: 18 }
    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Styl Qt: " + page.cap(Backend.effectiveQtStyle()) + "  ·  GTK: " + Backend.effectiveGtkTheme() + "  ·  Ikony: " + Backend.effectiveIconTheme()
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 13
        // odśwież po zmianie (funkcje nie mają powiadomień)
        property string dep: SystemConfig.qtStyle + SystemConfig.gtkTheme + SystemConfig.iconTheme
        onDepChanged: text = "Styl Qt: " + page.cap(Backend.effectiveQtStyle()) + "  ·  GTK: " + Backend.effectiveGtkTheme() + "  ·  Ikony: " + Backend.effectiveIconTheme()
    }
    SButton { text: "Motywy programów i ikony…"; onClicked: win.current = "themes" }

    Text { text: "Pulpity wirtualne"; color: Theme.text; font.family: Theme.font; font.pixelSize: 18 }
    Flow {
        width: parent.width; spacing: 8
        Repeater {
            model: [1, 2, 3, 4, 5, 6, 8]
            SButton {
                required property int modelData
                text: modelData + (modelData === 1 ? " pulpit" : modelData < 5 ? " pulpity" : " pulpitów")
                checked: SystemConfig.workspaces === modelData
                onClicked: SystemConfig.setWorkspaces(modelData)
            }
        }
    }
}
