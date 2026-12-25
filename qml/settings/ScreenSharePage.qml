import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: qsTr("Udostępnianie ekranu")
    description: qsTr("OBS, przeglądarki (Meet, Teams, Discord) i komunikatory mogą nagrywać lub transmitować ekran albo jedno okno. Przy każdym rozpoczęciu Kafel pyta, co udostępnić, a w zasobniku świeci czerwona kropka, dopóki coś jest udostępniane – kliknięcie jej kończy udostępnianie.")
    readonly property bool frontend: Backend.portalFrontendInstalled()
    readonly property bool portal: Backend.kafelPortalInstalled()
    readonly property bool pw: Backend.pipewireRunning()

    component Status: SettingRow {
        property bool ok
        icon: ok ? "success" : "warning"
        iconColor: ok ? Style.success : Style.warning
    }

    Section {
        title: qsTr("Stan")
        description: qsTr("Udostępnianie obsługuje sam Kafel: wybór w oknie Kafla, obraz prosto do PipeWire – bez dodatkowych pakietów portalu.")
        Status { ok: page.frontend; title: "xdg-desktop-portal"
                 description: page.frontend ? qsTr("Zainstalowany") : qsTr("Brak – przez niego programy pytają o ekran. Instalacja: %1 (potem wyloguj się i zaloguj ponownie)").arg(Backend.installCommand(["xdg-desktop-portal"])) }
        Status { ok: page.portal; title: qsTr("Portal Kafla")
                 description: page.portal ? qsTr("Zainstalowany") : qsTr("Brak pliku kafel.portal – uruchom scripts/install.sh") }
        Status { ok: page.pw; title: qsTr("PipeWire")
                 description: page.pw ? qsTr("Działa") : qsTr("Nie działa – potrzebny do przekazywania obrazu") }
    }

    Section {
        title: qsTr("Programy spoza portalu")
        SettingRow {
            icon: "screenshare"
            title: qsTr("Zezwalaj na przechwytywanie z pominięciem portalu")
            description: qsTr("grim, wf-recorder, własne skrypty. Kafel zapyta o zgodę osobno dla każdego programu, przy każdym nagraniu. Domyślnie wyłączone: wtedy ekran nagrywa tylko portal. Przy zablokowanym ekranie przechwytywanie jest zawsze blokowane.")
            Switch { checked: SystemConfig.screencastAllowAny; onToggled: (v) => SystemConfig.setScreencastAllowAny(v) }
        }
    }
}
