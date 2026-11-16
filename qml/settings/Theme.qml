pragma Singleton
import QtQuick
import KafelSettings.Core

// Kolory aplikacji Ustawienia – jasny/ciemny zgodnie z motywem systemu, akcent z Kafla.
QtObject {
    readonly property bool dark: SystemConfig.scheme === "dark"
    readonly property color accent: SystemConfig.accent
    readonly property color accentText: "white"
    // akcent jako ikona/tekst na tle (na ciemnym jaśniejszy – ciemny akcent byłby niewidoczny)
    readonly property color accentInk: dark ? Qt.lighter(accent, 1.7) : accent
    readonly property color bg: dark ? "#1c1c20" : "#f3f3f6"
    readonly property color panel: dark ? "#27272c" : "#ffffff"
    readonly property color hover: dark ? "#34343b" : "#e9e9ee"
    readonly property color text: dark ? "#f2f2f4" : "#1a1a1d"
    readonly property color subtext: dark ? "#a9a9b2" : "#62626c"
    readonly property color line: dark ? "#3b3b44" : "#d9d9e0"
    readonly property string font: "Noto Sans"
}
