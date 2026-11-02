import QtQuick
import KafelSettings
import KafelSettings.Core

Page {
    title: "Blokada i zasilanie"

    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Ekran blokuje się skrótem Super+L, z menu zasilania albo poleceniem loginctl lock-session. Odblokowanie wymaga hasła konta."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14
    }

    Text { text: "Blokuj ekran po bezczynności"; color: Theme.text; font.family: Theme.font; font.pixelSize: 18 }
    Flow {
        width: parent.width; spacing: 8
        Repeater {
            model: [ { m: 0, label: "Nigdy" }, { m: 1, label: "1 minuta" }, { m: 2, label: "2 minuty" }, { m: 5, label: "5 minut" },
                     { m: 10, label: "10 minut" }, { m: 15, label: "15 minut" }, { m: 30, label: "30 minut" }, { m: 60, label: "1 godzina" } ]
            SButton {
                required property var modelData
                text: modelData.label
                checked: SystemConfig.lockMinutes === modelData.m
                onClicked: SystemConfig.setPower(modelData.m, SystemConfig.lockOnSleep)
            }
        }
    }

    Row {
        spacing: 16
        SSwitch { anchors.verticalCenter: parent.verticalCenter; checked: SystemConfig.lockOnSleep
                  onToggled: (v) => SystemConfig.setPower(SystemConfig.lockMinutes, v) }
        Text { anchors.verticalCenter: parent.verticalCenter; text: "Blokuj ekran przy uśpieniu komputera"
               color: Theme.text; font.family: Theme.font; font.pixelSize: 15 }
    }

    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Zmiany obowiązują od razu. Wygaszanie ekranu i zachowanie przycisku zasilania obsługuje logind (np. HandlePowerKey w logind.conf)."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 13
    }
}
