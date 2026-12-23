import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: qsTr("Gesty i tablet")
    description: qsTr("Tryb tabletu dla laptopów 2 w 1 i gesty ekranu dotykowego oraz gładzika.")
    readonly property string status: Backend.gestureStatus()
    readonly property bool padOk: status === "ok-host" || status === "ok"

    // gest → działanie (lista ściągawki)
    component GestureRow: SettingRow {
        property string action
        description: action
        height: Math.max(48, implicitHeight - 14)
    }

    Section {
        title: qsTr("Tryb tabletu")
        SettingRow {
            icon: "tablet"
            title: qsTr("Tryb tabletu")
            description: qsTr("Programy na całym ekranie, jeden na raz (okno o stałym rozmiarze – na środku). Pozostałe czekają na liście okien: przeciągnij od lewej krawędzi albo stuknij przycisk obok Start. Po zamknięciu ostatniego okna wraca ekran Start.")
            Segmented {
                model: [{ id: "auto", label: qsTr("Automatycznie") }, { id: "on", label: qsTr("Zawsze") }, { id: "off", label: qsTr("Nigdy") }]
                current: SystemConfig.tabletMode
                onSelected: (id) => SystemConfig.setTabletMode(id)
            }
        }
        SettingRow {
            title: qsTr("Automatycznie")
            description: qsTr("Tryb tabletu włącza się po złożeniu laptopa 2 w 1 (ekran odwrócony za klawiaturę). Szybki przełącznik jest też w zasobniku.")
            icon: "info"; iconColor: Style.subtext
        }
    }

    Section {
        title: qsTr("Gesty")
        SettingRow {
            icon: "gestures"
            title: qsTr("Gesty ekranu dotykowego")
            description: qsTr("Przeciągnięcia od krawędzi ekranu i gesty kilkoma palcami.")
            Switch { checked: SystemConfig.gesturesTouch; onToggled: (v) => SystemConfig.setGestures(v, SystemConfig.gesturesTouchpad) }
        }
        SettingRow {
            icon: "gestures"
            title: qsTr("Gesty gładzika")
            description: page.status === "ok-host" ? qsTr("Działają: kompozytor, w którym działa Kafel, przekazuje je Kaflowi.")
                       : page.status === "ok" ? qsTr("Działają – Kafel czyta gładzik bezpośrednio przez libinput.")
                       : page.status === "no-touchpad" ? qsTr("Nie wykryto gładzika z obsługą gestów wielopalcowych.")
                       : qsTr("Niedostępne w tej sesji – szczegóły niżej.")
            Switch { checked: SystemConfig.gesturesTouchpad; onToggled: (v) => SystemConfig.setGestures(SystemConfig.gesturesTouch, v) }
        }
        SettingRow {
            icon: "gestures"
            title: qsTr("Czułość gestów")
            description: qsTr("Jak daleko trzeba przesunąć palec.")
            Segmented {
                model: [{ id: 0.7, label: qsTr("Niska") }, { id: 1.0, label: qsTr("Średnia") }, { id: 1.4, label: qsTr("Wysoka") }]
                current: [0.7, 1.0, 1.4].find(v => Math.abs(SystemConfig.gesturesSensitivity - v) < 0.05)
                onSelected: (id) => SystemConfig.setGestureTuning(id, SystemConfig.gesturesInvert)
            }
        }
        SettingRow {
            icon: "monitors"
            title: qsTr("Odwróć kierunek przełączania pulpitów")
            description: qsTr("Trzy palce w lewo – poprzedni pulpit zamiast następnego.")
            Switch { checked: SystemConfig.gesturesInvert; onToggled: (v) => SystemConfig.setGestureTuning(SystemConfig.gesturesSensitivity, v) }
        }
    }

    InfoBar {
        visible: !page.padOk && page.status !== "no-touchpad"
        kind: "warning"
        title: qsTr("Gesty gładzika są niedostępne")
        text: qsTr("Kafel nie działa jako sesja (tryb KMS czyta gładzik sam), a kompozytor, w którym go uruchomiono, nie przekazuje gestów. Wyloguj się i wybierz sesję „Kafel”. Zastępczo (mniej bezpiecznie): sudo usermod -aG input $USER – grupa „input” daje programom odczyt wszystkich klawiszy i myszy.")
    }

    Section {
        title: qsTr("Ekran dotykowy – ściągawka")
        GestureRow { title: qsTr("Od prawej krawędzi"); action: qsTr("pasek boczny (Szukaj, Start, Ustawienia…)") }
        GestureRow { title: qsTr("Od lewej krawędzi"); action: qsTr("poprzednia aplikacja; w trybie tabletu – lista okien") }
        GestureRow { title: qsTr("Od dolnej krawędzi"); action: qsTr("ekran Start; na ekranie Start – pasek poleceń") }
        GestureRow { title: qsTr("Od górnej krawędzi w dół"); action: qsTr("krótko: menu okna; do połowy ekranu: zamknięcie okna") }
        GestureRow { title: qsTr("Trzy palce w górę / w dół"); action: qsTr("ekran Start / pulpit") }
        GestureRow { title: qsTr("Trzy palce w lewo / w prawo"); action: qsTr("następny / poprzedni pulpit wirtualny") }
        GestureRow { title: qsTr("Cztery palce w lewo / w prawo"); action: qsTr("poprzednia aplikacja") }
        GestureRow { title: qsTr("Szczypanie na ekranie Start"); action: qsTr("widok grup (zoom semantyczny)") }
        GestureRow { title: qsTr("Przytrzymanie palca"); action: qsTr("menu kontekstowe (kafelek, przycisk na pasku zadań)") }
    }
}
