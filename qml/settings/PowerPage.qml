import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: qsTr("Blokada i zasilanie")
    description: qsTr("Ekran blokuje się skrótem Super+L, z menu zasilania albo poleceniem loginctl lock-session. Odblokowanie wymaga hasła konta. Zmiany obowiązują od razu.")

    readonly property var times: [{ id: 0, label: qsTr("Nigdy") }, { id: 1, label: qsTr("1 minuta") }, { id: 2, label: qsTr("2 minuty") }, { id: 5, label: qsTr("5 minut") },
                                  { id: 10, label: qsTr("10 minut") }, { id: 15, label: qsTr("15 minut") }, { id: 30, label: qsTr("30 minut") }, { id: 60, label: qsTr("1 godzina") }]
    readonly property var sleepTimes: times.filter(t => t.id === 0 || t.id >= 5).concat([{ id: 120, label: qsTr("2 godziny") }])
    // hibernacja na liście tylko tam, gdzie działa (albo gdy jest już wybrana)
    function withHibernate(list, now) { return list.filter(o => o.id !== "hibernate" || PowerControl.canHibernate || now === "hibernate") }
    property string profileError: ""
    Connections { target: PowerProfiles; function onFailed(message) { page.profileError = message } }

    Section {
        title: qsTr("Tryb zasilania")
        description: PowerProfiles.available ? qsTr("Ten sam tryb widzą Plasma i GNOME; zmienisz go też w zasobniku (ikona baterii) i klawiszem trybu w laptopie, jeśli go ma.") : ""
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
        title: qsTr("Tryb zasilania niedostępny")
        text: qsTr("Wybór trybu wymaga usługi trybów zasilania (power-profiles-daemon albo tuned-ppd). Instalacja: ") + Backend.installCommand(["power-profiles-daemon"])
    }

    Section {
        title: qsTr("Blokada i ekran")
        SettingRow {
            icon: "lock"
            title: qsTr("Blokuj ekran po bezczynności")
            Dropdown { model: page.times; current: SystemConfig.lockMinutes; onSelected: (id) => SystemConfig.setPower(id, SystemConfig.lockOnSleep) }
        }
        SettingRow {
            icon: "display"
            title: qsTr("Wyłącz ekran po bezczynności")
            description: qsTr("Wyłączony ekran budzi dowolny klawisz, ruch myszą albo dotyk – to pierwsze zdarzenie nie trafia do programów. Zablokowany ekran gaśnie po minucie bez ruchu.")
            Dropdown { model: page.times; current: SystemConfig.blankMinutes; onSelected: (id) => SystemConfig.setBlankMinutes(id) }
        }
        SettingRow {
            icon: "moon"
            title: qsTr("Blokuj ekran przy uśpieniu komputera")
            Switch { checked: SystemConfig.lockOnSleep; onToggled: (v) => SystemConfig.setPower(SystemConfig.lockMinutes, v) }
        }
    }
    Section {
        title: qsTr("Usypianie")
        SettingRow {
            visible: Backend.hasBattery
            icon: "battery"
            title: qsTr("Uśpij po bezczynności na baterii")
            Dropdown { model: page.sleepTimes; current: SystemConfig.power.sleepBattery; onSelected: (id) => SystemConfig.setPowerOption("sleepBattery", id) }
        }
        SettingRow {
            icon: "power"
            title: Backend.hasBattery ? qsTr("Uśpij po bezczynności przy zasilaczu") : qsTr("Uśpij po bezczynności")
            description: qsTr("Komputer nie zasypia, gdy gra muzyka albo wideo i gdy program prosi o wstrzymanie, na przykład przy pobieraniu lub aktualizacji.")
            Dropdown { model: page.sleepTimes; current: SystemConfig.power.sleepAc; onSelected: (id) => SystemConfig.setPowerOption("sleepAc", id) }
        }
        SettingRow {
            visible: PowerControl.canSuspendThenHibernate
            icon: "moon"
            title: qsTr("Hibernuj po dłuższym uśpieniu")
            description: qsTr("Uśpiony komputer sam zapisze pamięć na dysku i się wyłączy, zanim bateria się rozładuje. O czasie decyduje system.")
            Switch { checked: SystemConfig.power.hibernateAfterSleep; onToggled: (v) => SystemConfig.setPowerOption("hibernateAfterSleep", v) }
        }
    }
    InfoBar { visible: !PowerControl.canHibernate && PowerControl.hibernateProblem !== ""; kind: "info"; title: qsTr("Hibernacja niedostępna"); text: PowerControl.hibernateProblem }

    Section {
        title: PowerControl.hasLid ? qsTr("Przycisk zasilania i pokrywa") : qsTr("Przycisk zasilania")
        SettingRow {
            icon: "power"
            title: qsTr("Po naciśnięciu przycisku zasilania")
            description: qsTr("Na wygaszonym ekranie pierwsze naciśnięcie tylko go włącza.")
            Dropdown {
                model: page.withHibernate([{ id: "ask", label: qsTr("Zapytaj") }, { id: "suspend", label: qsTr("Uśpij") }, { id: "hibernate", label: qsTr("Hibernuj") },
                                           { id: "poweroff", label: qsTr("Zamknij komputer") }, { id: "nothing", label: qsTr("Nic nie rób") }], current)
                current: SystemConfig.power.powerButton
                onSelected: (id) => SystemConfig.setPowerOption("powerButton", id)
            }
        }
        SettingRow {
            visible: PowerControl.hasLid
            icon: "lock"
            title: qsTr("Po zamknięciu pokrywy")
            description: qsTr("Gdy nie ma podłączonego innego monitora.")
            Dropdown {
                model: page.withHibernate([{ id: "suspend", label: qsTr("Uśpij") }, { id: "hibernate", label: qsTr("Hibernuj") },
                                           { id: "lock", label: qsTr("Zablokuj i wyłącz ekran") }, { id: "nothing", label: qsTr("Nic nie rób") }], current)
                current: SystemConfig.power.lidAction
                onSelected: (id) => SystemConfig.setPowerOption("lidAction", id)
            }
        }
        SettingRow {
            visible: PowerControl.hasLid
            icon: "monitors"
            title: qsTr("Z monitorem: wyłącz ekran laptopa")
            description: qsTr("Po zamknięciu pokrywy okna i pasek zadań przechodzą na monitor, a po otwarciu wracają.")
            Switch { checked: SystemConfig.power.lidScreenOff; onToggled: (v) => SystemConfig.setPowerOption("lidScreenOff", v) }
        }
    }
    Section {
        width: parent.width
        visible: Backend.hasBattery
        title: qsTr("Bateria")
        SettingRow {
            icon: "battery"
            title: qsTr("Gdy bateria jest prawie pusta")
            description: qsTr("Przy 5% Kafel ostrzega i czeka minutę, zanim to zrobi. Przy 15% przypomina o ładowarce.")
            Dropdown {
                model: page.withHibernate([{ id: "suspend", label: qsTr("Uśpij") }, { id: "hibernate", label: qsTr("Hibernuj") }, { id: "nothing", label: qsTr("Tylko ostrzegaj") }], current)
                current: SystemConfig.power.criticalAction
                onSelected: (id) => SystemConfig.setPowerOption("criticalAction", id)
            }
        }
    }
    Label {
        width: parent.width; secondary: true; level: "caption"
        text: qsTr("Odtwarzane wideo (przeglądarka, mpv, VLC) wstrzymuje wygaszanie i blokadę, dopóki jego okno jest widoczne.")
    }
}
