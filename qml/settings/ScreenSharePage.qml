import QtQuick
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Udostępnianie ekranu"
    readonly property bool portal: Backend.screencastPortalInstalled()
    readonly property bool pw: Backend.pipewireRunning()

    component Status: Row {
        property string text
        property bool ok
        spacing: 10
        Rectangle { anchors.verticalCenter: parent.verticalCenter; width: 12; height: 12; radius: 6; color: parent.ok ? "#3fb950" : "#d29922" }
        Text { anchors.verticalCenter: parent.verticalCenter; text: parent.text; color: Theme.text; font.family: Theme.font; font.pixelSize: 15 }
    }

    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Dzięki temu OBS, przeglądarki (Meet, Teams, Discord) i komunikatory mogą nagrywać lub transmitować ekran. Każde rozpoczęcie udostępniania wymaga Twojej zgody w oknie dialogowym, a w zasobniku świeci czerwona kropka, dopóki ekran jest udostępniany."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14
    }

    Rectangle {
        width: parent.width; height: st.implicitHeight + 28
        color: Theme.panel; border.color: Theme.line
        Column {
            id: st
            x: 16; y: 14; width: parent.width - 32; spacing: 12
            Status { ok: page.portal; text: page.portal ? "Portal xdg-desktop-portal-wlr: zainstalowany" : "Portal xdg-desktop-portal-wlr: brak" }
            Status { ok: page.pw; text: page.pw ? "PipeWire: działa" : "PipeWire: nie działa (potrzebny do przekazywania obrazu)" }
            Text {
                visible: !page.portal
                width: parent.width; wrapMode: Text.WordWrap
                text: Backend.installCommand(["xdg-desktop-portal-wlr"]) + "   (potem wyloguj się i zaloguj ponownie)"
                color: Theme.accent; font.family: "monospace"; font.pixelSize: 14
            }
            Text {
                width: parent.width; wrapMode: Text.WordWrap
                text: "Kafel udostępnia portalowi protokół wlr-screencopy; bez pakietu portalu aplikacje nie zobaczą opcji udostępniania ekranu."
                color: Theme.subtext; font.family: Theme.font; font.pixelSize: 13
            }
        }
    }

    Row {
        spacing: 16
        SSwitch { anchors.verticalCenter: parent.verticalCenter; checked: SystemConfig.screencastAllowAny
                  onToggled: (v) => SystemConfig.setScreencastAllowAny(v) }
        Text { anchors.verticalCenter: parent.verticalCenter; width: page.width - 160; wrapMode: Text.WordWrap
               text: "Zezwalaj na przechwytywanie ekranu także programom spoza portalu (grim, wf-recorder, własne skrypty)"
               color: Theme.text; font.family: Theme.font; font.pixelSize: 15 }
    }
    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Domyślnie wyłączone: wtedy ekran może nagrywać tylko portal po Twojej zgodzie. Włączenie pozwala każdemu programowi uruchomionemu w sesji przechwytywać ekran bez pytania. Przy zablokowanym ekranie przechwytywanie jest zawsze blokowane."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 13
    }
}
