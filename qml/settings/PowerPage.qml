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

    Text { text: "Tryb zasilania"; color: Theme.text; font.family: Theme.font; font.pixelSize: 18 }
    Column {
        visible: PowerProfiles.available
        width: parent.width; spacing: 1
        Repeater {
            model: PowerProfiles.profiles
            Rectangle {
                id: prow
                required property string modelData
                readonly property bool cur: PowerProfiles.active === modelData
                width: parent.width; height: pinfo.implicitHeight + 22
                color: pma.containsMouse ? Theme.hover : Theme.panel
                border.color: cur ? Theme.accent : Theme.line; border.width: cur ? 2 : 1
                opacity: PowerProfiles.busy && !cur ? 0.6 : 1
                Rectangle {
                    x: 16; anchors.verticalCenter: parent.verticalCenter; width: 16; height: 16; radius: 8
                    color: "transparent"; border.width: 2; border.color: prow.cur ? Theme.accent : Theme.subtext
                    Rectangle { anchors.centerIn: parent; width: 8; height: 8; radius: 4; color: Theme.accent; visible: prow.cur }
                }
                Column {
                    id: pinfo
                    x: 48; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 64; spacing: 3
                    Text { text: PowerProfiles.label(prow.modelData); color: Theme.text; font.family: Theme.font; font.pixelSize: 15 }
                    Text { width: parent.width; wrapMode: Text.WordWrap; text: PowerProfiles.description(prow.modelData)
                           color: Theme.subtext; font.family: Theme.font; font.pixelSize: 12 }
                }
                MouseArea { id: pma; anchors.fill: parent; hoverEnabled: true; enabled: !PowerProfiles.busy
                            onClicked: PowerProfiles.setActive(prow.modelData) }
            }
        }
    }
    Text {
        visible: PowerProfiles.available && PowerProfiles.degraded !== ""
        width: parent.width; wrapMode: Text.WordWrap
        text: PowerProfiles.degradedText(PowerProfiles.degraded)
        color: Theme.accentInk; font.family: Theme.font; font.pixelSize: 13
    }
    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: PowerProfiles.available
              ? "Ten sam tryb widzą Plasma i GNOME; zmienisz go też w zasobniku (ikona baterii) i klawiszem trybu w laptopie, jeśli go ma."
              : "Wybór trybu wymaga usługi trybów zasilania (power-profiles-daemon albo tuned-ppd). Instalacja: "
                + Backend.installCommand(["power-profiles-daemon"])
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 13
    }
    Connections { target: PowerProfiles; function onFailed(message) { profileError.text = message } }
    Text { id: profileError; visible: text !== ""; width: parent.width; wrapMode: Text.WordWrap
           color: Theme.accentInk; font.family: Theme.font; font.pixelSize: 13 }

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

    Text { text: "Wyłącz ekran po bezczynności"; color: Theme.text; font.family: Theme.font; font.pixelSize: 18 }
    Flow {
        width: parent.width; spacing: 8
        Repeater {
            model: [ { m: 0, label: "Nigdy" }, { m: 1, label: "1 minuta" }, { m: 2, label: "2 minuty" }, { m: 5, label: "5 minut" },
                     { m: 10, label: "10 minut" }, { m: 15, label: "15 minut" }, { m: 30, label: "30 minut" }, { m: 60, label: "1 godzina" } ]
            SButton {
                required property var modelData
                text: modelData.label
                checked: SystemConfig.blankMinutes === modelData.m
                onClicked: SystemConfig.setBlankMinutes(modelData.m)
            }
        }
    }
    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Wyłączony ekran budzi dowolny klawisz, ruch myszą albo dotyk – to pierwsze zdarzenie nie trafia do programów. "
              + "Zablokowany ekran gaśnie po minucie bez ruchu. Odtwarzane wideo (przeglądarka, mpv, VLC) wstrzymuje "
              + "wygaszanie i blokadę, dopóki jego okno jest widoczne."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 13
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
        text: "Zmiany obowiązują od razu. Zachowanie przycisku zasilania i zamknięcia pokrywy obsługuje logind (np. HandlePowerKey w logind.conf)."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 13
    }
}
