import QtQuick
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Gesty"
    readonly property string status: Backend.gestureStatus()
    readonly property bool padOk: status === "ok-host" || status === "ok"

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

    // --- tryb tabletu ---
    Text { text: "Tryb tabletu"; color: Theme.text; font.family: Theme.font; font.pixelSize: 18 }
    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Programy zajmują cały ekran i widać jeden na raz (okno o stałym rozmiarze – na środku). Pozostałe "
              + "czekają na liście okien z boku: przeciągnij od lewej krawędzi albo stuknij przycisk obok Start na "
              + "pasku zadań. Po zamknięciu ostatniego okna wraca ekran Start. „Automatycznie” włącza tryb tabletu, "
              + "gdy laptop 2 w 1 zostanie złożony. Szybki przełącznik jest też w zasobniku."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 13
    }
    Flow {
        width: parent.width; spacing: 8
        Repeater {
            model: [{ id: "auto", label: "Automatycznie" }, { id: "on", label: "Zawsze" }, { id: "off", label: "Nigdy" }]
            SButton {
                required property var modelData
                text: modelData.label
                checked: SystemConfig.tabletMode === modelData.id
                onClicked: SystemConfig.setTabletMode(modelData.id)
            }
        }
    }

    Text { text: "Gesty"; color: Theme.text; font.family: Theme.font; font.pixelSize: 18 }
    Toggle { text: "Gesty ekranu dotykowego"; checked: SystemConfig.gesturesTouch
             onToggled: (v) => SystemConfig.setGestures(v, SystemConfig.gesturesTouchpad) }
    Toggle { text: "Gesty gładzika (wielopalcowe)"; checked: SystemConfig.gesturesTouchpad
             onToggled: (v) => SystemConfig.setGestures(SystemConfig.gesturesTouch, v) }

    Text { text: "Czułość gestów"; color: Theme.text; font.family: Theme.font; font.pixelSize: 17 }
    Flow {
        width: parent.width; spacing: 8
        Repeater {
            model: [ { v: 0.7, label: "Niska" }, { v: 1.0, label: "Średnia" }, { v: 1.4, label: "Wysoka" } ]
            SButton {
                required property var modelData
                text: modelData.label
                checked: Math.abs(SystemConfig.gesturesSensitivity - modelData.v) < 0.05
                onClicked: SystemConfig.setGestureTuning(modelData.v, SystemConfig.gesturesInvert)
            }
        }
    }
    Toggle { text: "Odwróć kierunek przełączania pulpitów"; checked: SystemConfig.gesturesInvert
             onToggled: (v) => SystemConfig.setGestureTuning(SystemConfig.gesturesSensitivity, v) }

    Rectangle {
        width: parent.width; height: ci.implicitHeight + 28
        color: Theme.panel; border.color: Theme.line
        Column {
            id: ci
            x: 16; y: 14; width: parent.width - 32; spacing: 10
            Text { text: "Ekran dotykowy"; color: Theme.text; font.family: Theme.font; font.pixelSize: 17 }
            Row2 { gesture: "Przeciągnięcie od prawej krawędzi"; action: "pasek boczny (Szukaj, Start, Ustawienia…)" }
            Row2 { gesture: "Przeciągnięcie od lewej krawędzi"; action: "poprzednia aplikacja (w trybie tabletu: lista okien)" }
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
        color: Theme.panel; border.color: page.padOk ? Theme.line : "#c0504a"
        Column {
            id: ti
            x: 16; y: 14; width: parent.width - 32; spacing: 10
            Text { text: "Gładzik"; color: Theme.text; font.family: Theme.font; font.pixelSize: 17 }
            Text {
                width: parent.width; wrapMode: Text.WordWrap
                color: page.padOk ? Theme.text : Theme.subtext; font.family: Theme.font; font.pixelSize: 14
                text: page.status === "ok-host" ? "Gesty gładzika działają: kompozytor, w którym działa Kafel, przekazuje je Kaflowi. Trzy palce w górę/dół/lewo/prawo oraz cztery palce w lewo/prawo (jak powyżej), szczypanie na ekranie Start."
                    : page.status === "ok" ? "Gesty gładzika działają (Kafel czyta gładzik bezpośrednio przez libinput)."
                    : page.status === "no-touchpad" ? "Nie wykryto gładzika z obsługą gestów wielopalcowych."
                    : "Gesty gładzika są niedostępne: Kafel nie działa jako sesja (tryb KMS czyta gładzik sam), a kompozytor, w którym go uruchomiono, nie przekazuje gestów. Wyloguj się i wybierz sesję „Kafel” albo – zastępczo – dodaj użytkownika do grupy „input”, aby Kafel czytał gładzik przez libinput."
            }
            Text {
                visible: !page.padOk && page.status !== "no-touchpad"
                width: parent.width; wrapMode: Text.WordWrap
                text: "Zastępczo (mniej bezpiecznie): sudo usermod -aG input $USER, potem wyloguj się i zaloguj ponownie. Grupa „input” daje programom użytkownika odczyt wszystkich klawiszy i myszy w systemie."
                color: Theme.subtext; font.family: Theme.font; font.pixelSize: 13
            }
            Text {
                visible: page.padOk && !SystemConfig.gesturesTouchpad
                text: "Gesty gładzika są wyłączone powyżej."; color: Theme.subtext; font.family: Theme.font; font.pixelSize: 13
            }
        }
    }
}
