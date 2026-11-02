import QtQuick
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Gesty"
    readonly property bool access: Backend.inputReadable()
    readonly property bool grouped: Backend.inInputGroup()

    component Toggle: Row {
        id: tg
        property string text
        property bool checked
        signal toggled(bool value)
        spacing: 16
        SSwitch { anchors.verticalCenter: parent.verticalCenter; checked: tg.checked; onToggled: (v) => tg.toggled(v) }
        Text { anchors.verticalCenter: parent.verticalCenter; text: tg.text; color: Theme.text; font.family: Theme.font; font.pixelSize: 15 }
    }
    component Row2: Row {
        property string gesture
        property string action
        width: parent.width; spacing: 12
        Text { width: 270; text: parent.gesture; color: Theme.text; font.family: Theme.font; font.pixelSize: 14; wrapMode: Text.WordWrap }
        Text { width: parent.width - 282; text: parent.action; color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14; wrapMode: Text.WordWrap }
    }

    Toggle { text: "Gesty ekranu dotykowego"; checked: SystemConfig.gesturesTouch
             onToggled: (v) => SystemConfig.setGestures(v, SystemConfig.gesturesTouchpad) }
    Toggle { text: "Gesty gładzika (wielopalcowe)"; checked: SystemConfig.gesturesTouchpad
             onToggled: (v) => SystemConfig.setGestures(SystemConfig.gesturesTouch, v) }

    Rectangle {
        width: parent.width; height: ci.implicitHeight + 28
        color: Theme.panel; border.color: Theme.line
        Column {
            id: ci
            x: 16; y: 14; width: parent.width - 32; spacing: 10
            Text { text: "Ekran dotykowy"; color: Theme.text; font.family: Theme.font; font.pixelSize: 17 }
            Row2 { gesture: "Przeciągnięcie od prawej krawędzi"; action: "pasek boczny (Szukaj, Start, Ustawienia…)" }
            Row2 { gesture: "Przeciągnięcie od lewej krawędzi"; action: "poprzednia aplikacja" }
            Row2 { gesture: "Przeciągnięcie od dolnej krawędzi"; action: "ekran Start; na ekranie Start – pasek poleceń" }
            Row2 { gesture: "Przeciągnięcie od górnej krawędzi"; action: "krótko: menu okna; do połowy ekranu: zamknięcie okna" }
            Row2 { gesture: "Trzy palce w górę / w dół"; action: "ekran Start / pulpit" }
            Row2 { gesture: "Trzy palce w lewo / w prawo"; action: "następny / poprzedni pulpit wirtualny" }
            Row2 { gesture: "Cztery palce w lewo / w prawo"; action: "poprzednia aplikacja" }
            Row2 { gesture: "Szczypanie na ekranie Start"; action: "widok grup (zoom semantyczny)" }
            Row2 { gesture: "Przytrzymanie palca"; action: "menu kontekstowe (kafelek, przycisk na pasku zadań)" }
        }
    }

    Rectangle {
        width: parent.width; height: ti.implicitHeight + 28
        color: Theme.panel; border.color: page.access ? Theme.line : "#c0504a"
        Column {
            id: ti
            x: 16; y: 14; width: parent.width - 32; spacing: 10
            Text { text: "Gładzik"; color: Theme.text; font.family: Theme.font; font.pixelSize: 17 }
            Text {
                width: parent.width; wrapMode: Text.WordWrap
                text: page.access ? "Dostęp do urządzeń wejścia jest dostępny – gesty gładzika działają: trzy palce w górę/dół/lewo/prawo oraz cztery palce w lewo/prawo (jak powyżej), szczypanie na ekranie Start."
                                  : "Kafel działa wewnątrz kompozytora cage, który nie przekazuje gestów wielopalcowych. Aby je włączyć, Kafel musi czytać gładzik bezpośrednio (libinput), a do tego użytkownik musi należeć do grupy „input”."
                color: page.access ? Theme.text : Theme.subtext; font.family: Theme.font; font.pixelSize: 14
            }
            Text {
                visible: !page.access
                width: parent.width; wrapMode: Text.WordWrap
                text: "sudo usermod -aG input $USER   (potem wyloguj się i zaloguj ponownie)"
                color: Theme.accent; font.family: "monospace"; font.pixelSize: 14
            }
            Text {
                visible: !page.access
                width: parent.width; wrapMode: Text.WordWrap
                text: "Uwaga: grupa „input” daje programom użytkownika odczyt wszystkich klawiszy i myszy w systemie. Włącz ją tylko, jeśli akceptujesz to ryzyko."
                color: Theme.subtext; font.family: Theme.font; font.pixelSize: 13
            }
            Text {
                visible: page.access && !SystemConfig.gesturesTouchpad
                text: "Gesty gładzika są wyłączone powyżej."; color: Theme.subtext; font.family: Theme.font; font.pixelSize: 13
            }
        }
    }
}
