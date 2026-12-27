import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: qsTr("Dostępność")
    description: qsTr("Ułatwienia dla wzroku i rąk. Wszystko działa od razu.")
    readonly property var access: SystemConfig.accessibility
    // wygląd dostają też programy GTK, Qt i KDE
    function setLook(key, on) { SystemConfig.setAccessibility(key, on); SystemConfig.applyAppearance() }

    Section {
        title: qsTr("Wzrok")
        SettingRow {
            icon: "sound"
            title: qsTr("Czytnik ekranu")
            description: Backend.screenReaderInstalled() ? qsTr("Orca czyta na głos okna, menu i powiadomienia, także na ekranie blokady. Skrót: Super + Alt + S. Klawisz poleceń Orki to Insert albo Caps Lock.")
                                                         : qsTr("Do czytania potrzebny jest program Orca – zainstaluj pakiet „orca”.")
            Switch { enabled: page.access.screenReader || Backend.screenReaderInstalled(); checked: page.access.screenReader; onToggled: (v) => page.setLook("screenReader", v) }
        }
        SliderRow {
            icon: "zoom"
            title: qsTr("Lupa")
            description: value > 1 ? qsTr("Powiększenie %1%. Obraz podąża za wskaźnikiem.").arg(Math.round(value * 100)) : qsTr("Wyłączona. Powiększa cały ekran i podąża za wskaźnikiem.")
            from: 1; to: 8; stepSize: 0.25
            saved: page.access.zoom
            onCommitted: (v) => SystemConfig.setAccessibility("zoom", v)
        }
        SettingRow {
            title: qsTr("Skróty lupy")
            description: qsTr("Super i „+” powiększa, „-” pomniejsza, „0” wyłącza. Działa też Super z kółkiem myszy. Na ekranie dotykowym przytrzymaj palec przy brzegu, a obraz się przesunie.")
        }
        SettingRow {
            icon: "accessibility"
            title: qsTr("Wysoki kontrast")
            description: qsTr("Czerń i biel z wyraźnymi obramowaniami w Kaflu i w programach. Programy otwarte wcześniej mogą wymagać ponownego uruchomienia.")
            Switch { checked: page.access.contrast; onToggled: (v) => page.setLook("contrast", v) }
        }
        SettingRow {
            title: qsTr("Mniej animacji")
            description: qsTr("Okna, menu i ekran Start pojawiają się od razu.")
            Switch { checked: page.access.reduceMotion; onToggled: (v) => page.setLook("reduceMotion", v) }
        }
    }

    Section {
        title: qsTr("Klawiatura")
        SettingRow {
            icon: "keyboard"
            title: qsTr("Klawisze trwałe")
            description: qsTr("Shift, Ctrl, Alt i Super naciskasz po kolei zamiast naraz: czekają na następny klawisz. Naciśnij dwa razy, żeby zatrzasnąć; dwa razy Super otwiera ekran Start.")
            Switch { checked: page.access.stickyKeys; onToggled: (v) => SystemConfig.setAccessibility("stickyKeys", v) }
        }
    }

    Section {
        title: qsTr("Mysz z klawiatury")
        SettingRow {
            icon: "mouse"
            title: qsTr("Klawiatura numeryczna rusza wskaźnikiem")
            description: qsTr("Gdy Num Lock jest wyłączony: cyfry wokół 5 to kierunki, 5 klika, + klika dwa razy, 0 trzyma przycisk, a kropka puszcza. Klawisze / * - wybierają lewy, środkowy i prawy przycisk.")
            Switch { checked: page.access.mouseKeys; onToggled: (v) => SystemConfig.setAccessibility("mouseKeys", v) }
        }
        SettingRow {
            title: qsTr("Bez klawiatury numerycznej")
            description: qsTr("Super + M włącza wskaźnik na strzałkach: Enter klika, Delete to prawy przycisk, spacja trzyma przycisk, Page Up i Page Down przewijają, Esc kończy.")
        }
        SliderRow {
            title: qsTr("Najwyższa szybkość")
            description: qsTr("%1 pikseli na sekundę. Wskaźnik przyspiesza, gdy trzymasz klawisz.").arg(Math.round(value))
            from: 200; to: 2000; stepSize: 100
            saved: page.access.mouseKeysSpeed
            onCommitted: (v) => SystemConfig.setAccessibility("mouseKeysSpeed", v)
        }
    }
}
