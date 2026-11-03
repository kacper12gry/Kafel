import QtQuick
import KafelSettings
import KafelSettings.Core

Page {
    title: "Wygląd"

    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Motyw aplikacji. Dotyczy programów GTK (w tym libadwaita) oraz Qt/KDE – już uruchomione programy mogą wymagać ponownego otwarcia."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14
    }

    Row {
        spacing: 24
        Repeater {
            model: [ { id: "light", label: "Jasny", bg: "#f3f3f6", bar: "#ffffff", fg: "#222" },
                     { id: "dark",  label: "Ciemny", bg: "#1c1c20", bar: "#2b2b31", fg: "#eee" } ]
            Column {
                id: card
                required property var modelData
                spacing: 10
                Rectangle {
                    width: 250; height: 160
                    color: card.modelData.bg
                    border.width: SystemConfig.scheme === card.modelData.id ? 3 : 1
                    border.color: SystemConfig.scheme === card.modelData.id ? Theme.accent : Theme.line
                    Rectangle { x: 0; y: 0; width: parent.width; height: 26; color: card.modelData.bar }
                    Text { x: 10; y: 4; text: "Okno"; color: card.modelData.fg; font.family: Theme.font; font.pixelSize: 13 }
                    Rectangle { x: 16; y: 48; width: 120; height: 14; color: card.modelData.fg; opacity: 0.8 }
                    Rectangle { x: 16; y: 72; width: 180; height: 8; color: card.modelData.fg; opacity: 0.4 }
                    Rectangle { x: 16; y: 90; width: 150; height: 8; color: card.modelData.fg; opacity: 0.4 }
                    Rectangle { x: 16; y: 120; width: 70; height: 24; color: Theme.accent }
                    MouseArea { anchors.fill: parent; onClicked: Backend.setScheme(card.modelData.id) }
                }
                Text {
                    text: (SystemConfig.scheme === card.modelData.id ? "✓ " : "") + card.modelData.label
                    color: Theme.text; font.family: Theme.font; font.pixelSize: 15
                }
            }
        }
    }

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

    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Kolor akcentu, tło ekranu Start i tapetę zmienisz na ekranie Start: prawy przycisk myszy na pustym miejscu → Personalizuj."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 13
    }
}
