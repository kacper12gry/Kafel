pragma Singleton
import QtQuick

// Żetony stylu Kafla (Metro: ostre narożniki, płasko, akcent). Jedno źródło kolorów, odstępów, typografii i ruchu
// dla wszystkich komponentów Kafel.Ui. Aplikacja ustawia tylko „dark” i „accent” (Ustawienia: z SystemConfig).
QtObject {
    id: s
    property bool dark: false
    property color accent: "#4a2a8c"

    // --- kolory ---
    readonly property color bg: dark ? "#1b1b1f" : "#f2f2f5"              // tło okna
    readonly property color nav: dark ? "#232328" : "#fafafc"             // panel nawigacji
    readonly property color surface: dark ? "#26262c" : "#ffffff"         // karty, panele
    readonly property color surfaceHover: dark ? "#2e2e35" : "#f6f6f9"    // wiersz pod kursorem
    readonly property color surfacePressed: dark ? "#34343c" : "#ececf1"
    readonly property color control: dark ? "#33333b" : "#f4f4f7"         // tło przycisków i pól
    readonly property color controlHover: dark ? "#3d3d46" : "#e9e9ef"
    readonly property color controlPressed: dark ? "#46464f" : "#dcdce4"
    readonly property color line: dark ? "#37373f" : "#e1e1e8"            // obramowanie kart, separatory
    readonly property color lineStrong: dark ? "#5a5a64" : "#b9b9c3"       // obramowanie przycisków i pól
    readonly property color text: dark ? "#f2f2f4" : "#1b1b1f"
    readonly property color subtext: dark ? "#a7a7b0" : "#5f5f69"
    readonly property color faint: dark ? "#74747e" : "#9696a0"           // wyłączone
    readonly property color accentHover: Qt.lighter(accent, 1.15)
    readonly property color accentPressed: Qt.darker(accent, 1.15)
    readonly property color accentText: "white"
    // akcent jako tekst/ikona na tle (na ciemnym jaśniejszy – ciemny akcent byłby niewidoczny)
    readonly property color accentInk: dark ? Qt.lighter(accent, 1.75) : accent
    readonly property color accentSoft: Qt.rgba(accent.r, accent.g, accent.b, dark ? 0.28 : 0.12)   // zaznaczony wiersz
    readonly property color danger: dark ? "#ff7a6e" : "#b3261e"
    readonly property color dangerFill: "#c42b1c"
    readonly property color success: dark ? "#6ccb5f" : "#0f7b0f"
    readonly property color warning: dark ? "#fce100" : "#9d5d00"
    readonly property color infoFill: dark ? "#2b2a3a" : "#f1effa"
    readonly property color successFill: dark ? "#253526" : "#dff6dd"
    readonly property color warningFill: dark ? "#433519" : "#fff4ce"
    readonly property color dangerFillSoft: dark ? "#442726" : "#fde7e9"
    readonly property color scrim: dark ? Qt.rgba(0, 0, 0, 0.5) : Qt.rgba(0, 0, 0, 0.3)

    // --- odstępy (siatka 4 px) ---
    readonly property int s1: 4
    readonly property int s2: 8
    readonly property int s3: 12
    readonly property int s4: 16
    readonly property int s5: 24
    readonly property int s6: 32
    readonly property int s7: 48

    // --- rozmiary ---
    readonly property int controlHeight: 34
    readonly property int rowMinHeight: 62
    readonly property int iconSize: 20
    readonly property int navWidth: 270
    readonly property int contentMaxWidth: 880
    readonly property int border: 1
    readonly property int focusWidth: 2

    // --- typografia ---
    property string font: "Noto Sans"         // zmieniana w Ustawieniach (Czcionki)
    readonly property int displaySize: 30      // tytuł strony
    readonly property int titleSize: 20        // nagłówek sekcji
    readonly property int subtitleSize: 15     // tytuł wiersza
    readonly property int bodySize: 14
    readonly property int captionSize: 12

    // --- ruch ---
    readonly property int fast: 100
    readonly property int normal: 160
}
