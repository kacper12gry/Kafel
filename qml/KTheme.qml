pragma Singleton
import QtQuick

// Wspólne kolory, rozmiary i czcionki powłoki.
QtObject {
    // Kolor akcentu (ekran Start, pasek zadań) – zmieniany w Ustawieniach.
    property color accent: "#4a2a8c"
    readonly property color accentDark: Qt.darker(accent, 1.35)
    readonly property color accentLight: Qt.lighter(accent, 1.45)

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
