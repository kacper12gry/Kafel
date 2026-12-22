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
    readonly property var sleepTimes: times.filter(t => t.id === 0 || t.id >= 5).concat([{ id: 120, label: "2 godziny" }])
    // hibernacja na liście tylko tam, gdzie działa (albo gdy jest już wybrana)
    function withHibernate(list, now) { return list.filter(o => o.id !== "hibernate" || PowerControl.canHibernate || now === "hibernate") }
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
        title: "Usypianie"
        SettingRow {
            visible: Backend.hasBattery
            icon: "battery"
            title: "Uśpij po bezczynności na baterii"
            Dropdown { model: page.sleepTimes; current: SystemConfig.power.sleepBattery; onSelected: (id) => SystemConfig.setPowerOption("sleepBattery", id) }
        }
        SettingRow {
            icon: "power"
            title: Backend.hasBattery ? "Uśpij po bezczynności przy zasilaczu" : "Uśpij po bezczynności"
            description: "Komputer nie zasypia, gdy gra muzyka albo wideo i gdy program prosi o wstrzymanie, na przykład przy pobieraniu lub aktualizacji."
            Dropdown { model: page.sleepTimes; current: SystemConfig.power.sleepAc; onSelected: (id) => SystemConfig.setPowerOption("sleepAc", id) }
        }
        SettingRow {
            visible: PowerControl.canSuspendThenHibernate
            icon: "moon"
            title: "Hibernuj po dłuższym uśpieniu"
            description: "Uśpiony komputer sam zapisze pamięć na dysku i się wyłączy, zanim bateria się rozładuje. O czasie decyduje system."
            Switch { checked: SystemConfig.power.hibernateAfterSleep; onToggled: (v) => SystemConfig.setPowerOption("hibernateAfterSleep", v) }
        }
    }
    InfoBar { visible: !PowerControl.canHibernate && PowerControl.hibernateProblem !== ""; kind: "info"; title: "Hibernacja niedostępna"; text: PowerControl.hibernateProblem }

    Section {
        title: PowerControl.hasLid ? "Przycisk zasilania i pokrywa" : "Przycisk zasilania"
        SettingRow {
            icon: "power"
            title: "Po naciśnięciu przycisku zasilania"
            description: "Na wygaszonym ekranie pierwsze naciśnięcie tylko go włącza."
            Dropdown {
                model: page.withHibernate([{ id: "ask", label: "Zapytaj" }, { id: "suspend", label: "Uśpij" }, { id: "hibernate", label: "Hibernuj" },
                                           { id: "poweroff", label: "Zamknij komputer" }, { id: "nothing", label: "Nic nie rób" }], current)
                current: SystemConfig.power.powerButton
                onSelected: (id) => SystemConfig.setPowerOption("powerButton", id)
            }
        }
        SettingRow {
            visible: PowerControl.hasLid
            icon: "lock"
            title: "Po zamknięciu pokrywy"
            description: "Z podłączonym monitorem zamknięcie pokrywy nic nie zmienia."
            Dropdown {
                model: page.withHibernate([{ id: "suspend", label: "Uśpij" }, { id: "hibernate", label: "Hibernuj" },
                                           { id: "lock", label: "Zablokuj i wyłącz ekran" }, { id: "nothing", label: "Nic nie rób" }], current)
                current: SystemConfig.power.lidAction
                onSelected: (id) => SystemConfig.setPowerOption("lidAction", id)
            }
        }
    }
    Section {
        width: parent.width
        visible: Backend.hasBattery
        title: "Bateria"
        SettingRow {
            icon: "battery"
            title: "Gdy bateria jest prawie pusta"
            description: "Przy 5% Kafel ostrzega i czeka minutę, zanim to zrobi. Przy 15% przypomina o ładowarce."
            Dropdown {
                model: page.withHibernate([{ id: "suspend", label: "Uśpij" }, { id: "hibernate", label: "Hibernuj" }, { id: "nothing", label: "Tylko ostrzegaj" }], current)
                current: SystemConfig.power.criticalAction
                onSelected: (id) => SystemConfig.setPowerOption("criticalAction", id)
            }
        }
    }
    Label {
        width: parent.width; secondary: true; level: "caption"
        text: "Odtwarzane wideo (przeglądarka, mpv, VLC) wstrzymuje wygaszanie i blokadę, dopóki jego okno jest widoczne."
    }
}
