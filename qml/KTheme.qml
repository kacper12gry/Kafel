pragma Singleton
import QtQuick
import Kafel.Ui

// Wspólne kolory, rozmiary i czcionki powłoki. Tryb i akcent oraz kolory paneli pochodzą z żetonów Kafel.Ui (Style)
// – te same co w Ustawieniach; tu zostają rzeczy tylko powłoki (kafelki, siatka Startu, pasek zadań).
QtObject {
    // Kolor akcentu (ekran Start, pasek zadań) – zmieniany w Ustawieniach (ShellWindow ustawia Style.accent).
    readonly property color accent: Style.accent
    readonly property color accentDark: Qt.darker(accent, 1.35)
    readonly property color accentLight: Qt.lighter(accent, 1.45)

    // ---------- jasny / ciemny ----------
    // Menu, panele, okna dialogowe i nakładki powłoki idą za trybem z Ustawień (Wygląd); ekran Start, kafelki,
    // pasek zadań i ekran blokady leżą na akcencie lub tapecie i zostają białe. Wartości jak w Ustawieniach
    // i stylu Qt „Kafel”, żeby powłoka i programy wyglądały spójnie. `dark` ustawia ShellWindow z SystemConfig.
    readonly property bool dark: Style.dark
    readonly property color surface: Style.surface                         // tło menu, paneli, okien
    readonly property color surfaceAlt: Style.control                      // przyciski, wiersze, pola
    readonly property color hover: Style.controlHover
    readonly property color line: Style.line                               // separatory
    readonly property color outline: Style.lineStrong                      // obramowanie menu/paneli
    readonly property color text: Style.text
    readonly property color subtext: Style.subtext
    readonly property color faint: Style.faint                             // wyłączone, mało ważne
    readonly property color track: Style.lineStrong                        // tor suwaka
    readonly property color thumb: Style.text                              // uchwyt suwaka
    readonly property color danger: Style.danger                           // tekst „Zamknij”, błędy
    readonly property color dangerFill: Style.dangerFill                   // przyciski „Zakończ” (biały tekst)
    readonly property color dangerFillHover: Qt.lighter(Style.dangerFill, 1.12)
    readonly property color overlay: Style.highContrast ? Style.surface : dark ? Qt.rgba(0.11, 0.11, 0.125, 0.96) : Qt.rgba(0.97, 0.97, 0.98, 0.97)   // Alt+Tab, powiadomienia, OSD
    readonly property color scrim: Style.scrim                             // przyciemnienie pod oknem dialogowym
    // akcent jako tekst lub cienka linia na powierzchni (na ciemnym jaśniejszy, żeby był czytelny)
    readonly property color accentInk: Style.accentInk
    readonly property color accentText: Style.accentText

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

    readonly property string font: Style.font

    // Ikony programów z motywu ikon. Nazwa motywu w adresie: po zmianie motywu QML nie bierze starych ikon
    // z pamięci podręcznej (dostawca image://icon pomija część po „?”).
    property string iconTheme: ""
    function icon(name) { return "image://icon/" + name + (iconTheme ? "?" + iconTheme : "") }
    // ścieżka z dysku jako adres: „#”, „?” i „%” w nazwie pliku nie mogą stać się częścią adresu
    function fileUrl(path) { return path ? "file://" + encodeURI(path).replace(/#/g, "%23").replace(/\?/g, "%3F") : "" }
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
