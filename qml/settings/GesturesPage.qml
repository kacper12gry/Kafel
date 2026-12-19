import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Gesty i tablet"
    description: "Tryb tabletu dla laptopów 2 w 1 i gesty ekranu dotykowego oraz gładzika."
    readonly property string status: Backend.gestureStatus()
    readonly property bool padOk: status === "ok-host" || status === "ok"

    // gest → działanie (lista ściągawki)
    component GestureRow: SettingRow {
        property string action
        description: action
        height: Math.max(48, implicitHeight - 14)
    }

    Section {
        title: "Tryb tabletu"
        SettingRow {
            icon: "tablet"
            title: "Tryb tabletu"
            description: "Programy na całym ekranie, jeden na raz (okno o stałym rozmiarze – na środku). Pozostałe czekają na liście okien: przeciągnij od lewej krawędzi albo stuknij przycisk obok Start. Po zamknięciu ostatniego okna wraca ekran Start."
            Segmented {
                model: [{ id: "auto", label: "Automatycznie" }, { id: "on", label: "Zawsze" }, { id: "off", label: "Nigdy" }]
                current: SystemConfig.tabletMode
                onSelected: (id) => SystemConfig.setTabletMode(id)
            }
        }
        SettingRow {
            title: "Automatycznie"
            description: "Tryb tabletu włącza się po złożeniu laptopa 2 w 1 (ekran odwrócony za klawiaturę). Szybki przełącznik jest też w zasobniku."
            icon: "info"; iconColor: Style.subtext
        }
    }

    Section {
        title: "Gesty"
        SettingRow {
            icon: "gestures"
            title: "Gesty ekranu dotykowego"
            description: "Przeciągnięcia od krawędzi ekranu i gesty kilkoma palcami."
            Switch { checked: SystemConfig.gesturesTouch; onToggled: (v) => SystemConfig.setGestures(v, SystemConfig.gesturesTouchpad) }
        }
        SettingRow {
            icon: "gestures"
            title: "Gesty gładzika"
            description: page.status === "ok-host" ? "Działają: kompozytor, w którym działa Kafel, przekazuje je Kaflowi."
                       : page.status === "ok" ? "Działają – Kafel czyta gładzik bezpośrednio przez libinput."
                       : page.status === "no-touchpad" ? "Nie wykryto gładzika z obsługą gestów wielopalcowych."
                       : "Niedostępne w tej sesji – szczegóły niżej."
            Switch { checked: SystemConfig.gesturesTouchpad; onToggled: (v) => SystemConfig.setGestures(SystemConfig.gesturesTouch, v) }
        }
        SettingRow {
            icon: "gestures"
            title: "Czułość gestów"
            description: "Jak daleko trzeba przesunąć palec."
            Segmented {
                model: [{ id: 0.7, label: "Niska" }, { id: 1.0, label: "Średnia" }, { id: 1.4, label: "Wysoka" }]
                current: [0.7, 1.0, 1.4].find(v => Math.abs(SystemConfig.gesturesSensitivity - v) < 0.05)
                onSelected: (id) => SystemConfig.setGestureTuning(id, SystemConfig.gesturesInvert)
            }
        }
        SettingRow {
            icon: "monitors"
            title: "Odwróć kierunek przełączania pulpitów"
            description: "Trzy palce w lewo – poprzedni pulpit zamiast następnego."
            Switch { checked: SystemConfig.gesturesInvert; onToggled: (v) => SystemConfig.setGestureTuning(SystemConfig.gesturesSensitivity, v) }
        }
    }

    InfoBar {
        visible: !page.padOk && page.status !== "no-touchpad"
        kind: "warning"
        title: "Gesty gładzika są niedostępne"
        text: "Kafel nie działa jako sesja (tryb KMS czyta gładzik sam), a kompozytor, w którym go uruchomiono, nie przekazuje gestów. Wyloguj się i wybierz sesję „Kafel”. Zastępczo (mniej bezpiecznie): sudo usermod -aG input $USER – grupa „input” daje programom odczyt wszystkich klawiszy i myszy."
    }

    Section {
        title: "Ekran dotykowy – ściągawka"
        GestureRow { title: "Od prawej krawędzi"; action: "pasek boczny (Szukaj, Start, Ustawienia…)" }
        GestureRow { title: "Od lewej krawędzi"; action: "poprzednia aplikacja; w trybie tabletu – lista okien" }
        GestureRow { title: "Od dolnej krawędzi"; action: "ekran Start; na ekranie Start – pasek poleceń" }
        GestureRow { title: "Od górnej krawędzi w dół"; action: "krótko: menu okna; do połowy ekranu: zamknięcie okna" }
        GestureRow { title: "Trzy palce w górę / w dół"; action: "ekran Start / pulpit" }
        GestureRow { title: "Trzy palce w lewo / w prawo"; action: "następny / poprzedni pulpit wirtualny" }
        GestureRow { title: "Cztery palce w lewo / w prawo"; action: "poprzednia aplikacja" }
        GestureRow { title: "Szczypanie na ekranie Start"; action: "widok grup (zoom semantyczny)" }
        GestureRow { title: "Przytrzymanie palca"; action: "menu kontekstowe (kafelek, przycisk na pasku zadań)" }
    }
}
