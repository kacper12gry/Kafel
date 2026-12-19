import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Udostępnianie ekranu"
    description: "OBS, przeglądarki (Meet, Teams, Discord) i komunikatory mogą nagrywać lub transmitować ekran albo jedno okno. Przy każdym rozpoczęciu Kafel pyta, co udostępnić, a w zasobniku świeci czerwona kropka, dopóki coś jest udostępniane – kliknięcie jej kończy udostępnianie."
    readonly property bool frontend: Backend.portalFrontendInstalled()
    readonly property bool portal: Backend.kafelPortalInstalled()
    readonly property bool pw: Backend.pipewireRunning()

    component Status: SettingRow {
        property bool ok
        icon: ok ? "success" : "warning"
        iconColor: ok ? Style.success : Style.warning
    }

    Section {
        title: "Stan"
        description: "Udostępnianie obsługuje sam Kafel: wybór w oknie Kafla, obraz prosto do PipeWire – bez dodatkowych pakietów portalu."
        Status { ok: page.frontend; title: "xdg-desktop-portal"
                 description: page.frontend ? "Zainstalowany" : "Brak – przez niego programy pytają o ekran. Instalacja: " + Backend.installCommand(["xdg-desktop-portal"]) + " (potem wyloguj się i zaloguj ponownie)" }
        Status { ok: page.portal; title: "Portal Kafla"
                 description: page.portal ? "Zainstalowany" : "Brak pliku kafel.portal – uruchom scripts/install.sh" }
        Status { ok: page.pw; title: "PipeWire"
                 description: page.pw ? "Działa" : "Nie działa – potrzebny do przekazywania obrazu" }
    }

    Section {
        title: "Programy spoza portalu"
        SettingRow {
            icon: "screenshare"
            title: "Zezwalaj na przechwytywanie bez pytania"
            description: "grim, wf-recorder, własne skrypty. Domyślnie wyłączone: wtedy ekran nagrywa tylko portal po Twojej zgodzie. Przy zablokowanym ekranie przechwytywanie jest zawsze blokowane."
            Switch { checked: SystemConfig.screencastAllowAny; onToggled: (v) => SystemConfig.setScreencastAllowAny(v) }
        }
    }
}
