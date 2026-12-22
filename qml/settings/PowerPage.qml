import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Blokada i zasilanie"
    description: "Ekran blokuje się skrótem Super+L, z menu zasilania albo poleceniem loginctl lock-session. Odblokowanie wymaga hasła konta. Zmiany obowiązują od razu."

    readonly property var times: [{ id: 0, label: "Nigdy" }, { id: 1, label: "1 minuta" }, { id: 2, label: "2 minuty" }, { id: 5, label: "5 minut" },
                                  { id: 10, label: "10 minut" }, { id: 15, label: "15 minut" }, { id: 30, label: "30 minut" }, { id: 60, label: "1 godzina" }]
    property string profileError: ""
    Connections { target: PowerProfiles; function onFailed(message) { page.profileError = message } }

    Section {
        title: "Tryb zasilania"
        description: PowerProfiles.available ? "Ten sam tryb widzą Plasma i GNOME; zmienisz go też w zasobniku (ikona baterii) i klawiszem trybu w laptopie, jeśli go ma." : ""
        visible: PowerProfiles.available
        Repeater {
            model: PowerProfiles.profiles
            SettingRow {
                id: prow
                required property string modelData
                title: PowerProfiles.label(modelData)
                description: PowerProfiles.description(modelData)
                clickable: !PowerProfiles.busy
                selected: PowerProfiles.active === modelData
                onClicked: PowerProfiles.setActive(modelData)
                Radio { checked: prow.selected; anchors.verticalCenter: parent.verticalCenter }
            }
        }
    }
    InfoBar { visible: PowerProfiles.available && PowerProfiles.degraded !== ""; kind: "warning"; text: PowerProfiles.degradedText(PowerProfiles.degraded) }
    InfoBar { visible: page.profileError !== ""; kind: "error"; text: page.profileError }
    InfoBar {
        visible: !PowerProfiles.available
        kind: "info"
        title: "Tryb zasilania niedostępny"
        text: "Wybór trybu wymaga usługi trybów zasilania (power-profiles-daemon albo tuned-ppd). Instalacja: " + Backend.installCommand(["power-profiles-daemon"])
    }

    Section {
        title: "Blokada i ekran"
        SettingRow {
            icon: "lock"
            title: "Blokuj ekran po bezczynności"
            Dropdown { model: page.times; current: SystemConfig.lockMinutes; onSelected: (id) => SystemConfig.setPower(id, SystemConfig.lockOnSleep) }
        }
        SettingRow {
            icon: "display"
            title: "Wyłącz ekran po bezczynności"
            description: "Wyłączony ekran budzi dowolny klawisz, ruch myszą albo dotyk – to pierwsze zdarzenie nie trafia do programów. Zablokowany ekran gaśnie po minucie bez ruchu."
            Dropdown { model: page.times; current: SystemConfig.blankMinutes; onSelected: (id) => SystemConfig.setBlankMinutes(id) }
        }
        SettingRow {
            icon: "moon"
            title: "Blokuj ekran przy uśpieniu komputera"
            Switch { checked: SystemConfig.lockOnSleep; onToggled: (v) => SystemConfig.setPower(SystemConfig.lockMinutes, v) }
        }
    }
    Section {
        width: parent.width
        visible: Backend.hasBattery
        title: "Bateria"
        SettingRow {
            icon: "power"
            title: "Uśpij, gdy bateria jest prawie pusta"
            description: "Przy 5% Kafel ostrzega i po minucie usypia komputer, żeby otwarte programy przetrwały. Przy 15% przypomina o ładowarce."
            Switch { checked: SystemConfig.criticalSleep; onToggled: (v) => SystemConfig.setCriticalSleep(v) }
        }
    }
    Label {
        width: parent.width; secondary: true; level: "caption"
        text: "Odtwarzane wideo (przeglądarka, mpv, VLC) wstrzymuje wygaszanie i blokadę, dopóki jego okno jest widoczne. Zachowanie przycisku zasilania i zamknięcia pokrywy obsługuje logind (np. HandlePowerKey w logind.conf)."
    }
}
