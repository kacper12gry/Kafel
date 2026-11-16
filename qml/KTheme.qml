pragma Singleton
import QtQuick

// Wspólne kolory, rozmiary i czcionki powłoki.
QtObject {
    // Kolor akcentu (ekran Start, pasek zadań) – zmieniany w Ustawieniach.
    property color accent: "#4a2a8c"
    readonly property color accentDark: Qt.darker(accent, 1.35)
    readonly property color accentLight: Qt.lighter(accent, 1.45)

    // ---------- jasny / ciemny ----------
    // Menu, panele, okna dialogowe i nakładki powłoki idą za trybem z Ustawień (Wygląd); ekran Start, kafelki,
    // pasek zadań i ekran blokady leżą na akcencie lub tapecie i zostają białe. Wartości jak w Ustawieniach
    // i stylu Qt „Kafel”, żeby powłoka i programy wyglądały spójnie. `dark` ustawia ShellWindow z SystemConfig.
    property bool dark: true
    readonly property color surface: dark ? "#27272c" : "#f7f7f9"          // tło menu, paneli, okien
    readonly property color surfaceAlt: dark ? "#34343b" : "#e7e7ec"       // przyciski, wiersze, pola
    readonly property color hover: dark ? "#40404a" : "#d9d9e1"
    readonly property color line: dark ? "#3b3b44" : "#d2d2da"             // separatory
    readonly property color outline: dark ? "#4c4c56" : "#a9a9b2"          // obramowanie menu/paneli
    readonly property color text: dark ? "#f2f2f4" : "#1a1a1d"
    readonly property color subtext: dark ? "#a9a9b2" : "#5c5c66"
    readonly property color faint: dark ? "#777781" : "#93939c"            // wyłączone, mało ważne
    readonly property color track: dark ? "#4c4c56" : "#c3c3cc"            // tor suwaka
    readonly property color thumb: dark ? "#e6e6ea" : "#3a3a41"            // uchwyt suwaka
    readonly property color danger: dark ? "#ff7a6e" : "#b3261e"           // tekst „Zamknij”, błędy
    readonly property color dangerFill: "#c42b1c"                          // przyciski „Zakończ” (biały tekst)
    readonly property color dangerFillHover: "#d83b2b"
    readonly property color overlay: dark ? Qt.rgba(0.11, 0.11, 0.125, 0.96) : Qt.rgba(0.97, 0.97, 0.98, 0.97)   // Alt+Tab, powiadomienia, OSD
    readonly property color scrim: dark ? Qt.rgba(0, 0, 0, 0.45) : Qt.rgba(0, 0, 0, 0.25)                        // przyciemnienie pod oknem dialogowym
    // akcent jako tekst lub cienka linia na powierzchni (na ciemnym jaśniejszy, żeby był czytelny)
    readonly property color accentInk: dark ? Qt.lighter(accent, 1.7) : accent
    readonly property color accentText: "white"

    readonly property var accents: [
        "#4a2a8c", "#2d5aa8", "#1f7a5c", "#a33a24", "#8c1d4a",
        "#23606e", "#5c6b20", "#6b3d1c", "#2a2a2a", "#7a2a8c"
    ]

    // Paleta kolorów kafelków (przydzielana deterministycznie po nazwie aplikacji).
    readonly property var tilePalette: [
        "#2672ec", "#00a03e", "#8c0095", "#dc572e", "#ac193d",
        "#008299", "#d24726", "#5133ab", "#00a8a8", "#e6a800",
        "#2e8b57", "#bf1e4b"
    ]

    // Siatka kafelków: jednostka = mały kafelek.
    readonly property int unit: 70
    readonly property int gap: 8
    function span(n) { return n * unit + (n - 1) * gap }

    readonly property string font: "Noto Sans"

    // Ikony programów z motywu ikon. Nazwa motywu w adresie: po zmianie motywu QML nie bierze starych ikon
    // z pamięci podręcznej (dostawca image://icon pomija część po „?”).
    property string iconTheme: ""
    function icon(name) { return "image://icon/" + name + (iconTheme ? "?" + iconTheme : "") }
    readonly property int taskbarHeight: 40
    readonly property int titleBarHeight: 30
    readonly property int borderWidth: 1

    function tileColor(key) {
        var h = 0
        for (var i = 0; i < key.length; ++i)
            h = (h * 31 + key.charCodeAt(i)) & 0x7fffffff
        return tilePalette[h % tilePalette.length]
    }
}
