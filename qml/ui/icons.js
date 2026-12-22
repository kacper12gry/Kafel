.pragma library
// Ikony Kafla: własne, liniowe, siatka 24×24, rysowane kreską (Icon.qml) – kolor i grubość z komponentu.
// Ścieżki w składni SVG; „fill:” na początku = kształt wypełniony zamiast obrysu.

var paths = {
    // nawigacja Ustawień
    "keyboard": "M2.5 6.5h19v11h-19z M5.5 9.5h1 M8.5 9.5h1 M11.5 9.5h1 M14.5 9.5h1 M17.5 9.5h1 M5.5 12h1 M8.5 12h1 M11.5 12h1 M14.5 12h1 M17.5 12h1 M7.5 14.5h9",
    "appearance": "M12 3a9 9 0 1 0 0 18z M12 3a9 9 0 0 1 0 18 M12 3v18",
    "language": "M12 3a9 9 0 1 0 0.01 0z M3 12h18 M12 3c-3 3.2-3 14.8 0 18 M12 3c3 3.2 3 14.8 0 18 M4.5 7.5h15 M4.5 16.5h15",
    "themes": "M4 4h7v7h-7z M13 4h7v7h-7z M4 13h7v7h-7z M16.5 13v7 M13 16.5h7",
    "display": "M3 4.5h18v12h-18z M9 20h6 M12 16.5v3.5",
    "mouse": "M12 2.5a5.5 5.5 0 0 1 5.5 5.5v8a5.5 5.5 0 0 1-11 0v-8a5.5 5.5 0 0 1 5.5-5.5z M12 6v4",
    "touchpad": "M3 4.5h18v15h-18z M3 15h18 M12 15v4.5",
    "clock": "M12 3a9 9 0 1 0 0.01 0z M12 7v5l3.5 2.5",
    "gestures": "M9 11V5.5a1.5 1.5 0 0 1 3 0V11 M12 10V8.5a1.5 1.5 0 0 1 3 0V12 M15 11a1.5 1.5 0 0 1 3 0v3c0 3.5-2.5 6.5-6 6.5h-1c-2.2 0-3.6-1-4.8-2.8L4 14a1.5 1.5 0 0 1 2.5-1.6L9 15",
    "screenshare": "M3 5h18v11h-18z M8 20h8 M12 16v4 M9 10.5l3-3 3 3 M12 7.5v5.5",
    "sound": "M4 9.5h3.5l5-4v13l-5-4h-3.5z M16 9a4 4 0 0 1 0 6 M18.5 6.5a7.5 7.5 0 0 1 0 11",
    "power": "M12 3v8 M7.5 5.8a7.5 7.5 0 1 0 9 0",
    "bluetooth": "M7 7.5l10 9-5 4.5v-18l5 4.5-10 9",
    "network": "M2.5 9a14 14 0 0 1 19 0 M5.5 12.3a9.5 9.5 0 0 1 13 0 M8.5 15.6a5 5 0 0 1 7 0 M12 19.2v0.3",
    "defaults": "M12 3.5l2.6 5.4 5.9 0.8-4.3 4.1 1 5.8L12 16.8l-5.2 2.8 1-5.8-4.3-4.1 5.9-0.8z",
    "autostart": "M3.5 4h17v16h-17z M10 8.5v7l5.5-3.5z",
    "about": "M12 3a9 9 0 1 0 0.01 0z M12 10.5v6.5 M12 7v1",
    "lock": "M5.5 10.5h13v10h-13z M8 10.5V7.5a4 4 0 0 1 8 0v3 M12 14.5v2",
    "tablet": "M6 2.5h12v19h-12z M10.5 18.5h3",
    "moon": "M19.5 14.5A8 8 0 0 1 9.5 4.5a8 8 0 1 0 10 10z",
    "battery": "M2.5 7.5h17v9h-17z M19.5 10.5h2v3h-2 M5 10h7v4h-7z",
    "microphone": "M9 5.5a3 3 0 0 1 6 0v6a3 3 0 0 1-6 0z M5.5 11.5a6.5 6.5 0 0 0 13 0 M12 18v3 M8.5 21h7",
    "calculator": "M5 2.5h14v19h-14z M8 5.5h8v4h-8z M8.5 13h1 M11.5 13h1 M14.5 13h1 M8.5 16h1 M11.5 16h1 M14.5 16h1 M8.5 19h1 M11.5 19h1 M14.5 19h1",
    "photo": "M3 5h18v14h-18z M3 16l5-5 4 4 3-3 6 6 M15.5 8.5a1.5 1.5 0 1 0 0.01 0z",
    "music": "M9 18.5V5.5l11-2.5v13 M9 18.5a2.5 2.5 0 1 1-5 0 2.5 2.5 0 0 1 5 0z M20 16a2.5 2.5 0 1 1-5 0 2.5 2.5 0 0 1 5 0z",
    "play": "fill:M7 4.5l13 7.5-13 7.5z",
    "pause": "fill:M6 4.5h4v15h-4z M14 4.5h4v15h-4z",
    "next": "fill:M5 4.5l10 7.5-10 7.5z M16.5 4.5h2.5v15h-2.5z",
    "previous": "fill:M19 4.5l-10 7.5 10 7.5z M7.5 4.5h-2.5v15h2.5z",
    "monitors": "M2 5h11v8h-11z M11 9h11v8h-11z M5 16h4 M14 20h5",

    // działania i stany
    "chevron-right": "M9 5l7 7-7 7",
    "chevron-left": "M15 5l-7 7 7 7",
    "chevron-down": "M5 9l7 7 7-7",
    "chevron-up": "M5 15l7-7 7 7",
    "check": "M4.5 12.5l5 5 10-11",
    "close": "M5.5 5.5l13 13 M18.5 5.5l-13 13",
    "plus": "M12 4.5v15 M4.5 12h15",
    "minus": "M4.5 12h15",
    "arrow-up": "M12 19.5v-15 M6 10.5l6-6 6 6",
    "arrow-down": "M12 4.5v15 M6 13.5l6 6 6-6",
    "arrow-left": "M19.5 12h-15 M10.5 6l-6 6 6 6",
    "arrow-right": "M4.5 12h15 M13.5 6l6 6-6 6",
    "search": "M10.5 3.5a7 7 0 1 0 0.01 0z M15.5 15.5l5 5",
    "refresh": "M19.5 12a7.5 7.5 0 1 1-2.2-5.3 M19.5 4v4.5H15",
    "delete": "M4 6.5h16 M9 6.5V4h6v2.5 M6.5 6.5l1 14h9l1-14 M10 10v7 M14 10v7",
    "edit": "M4 20l1-4.5L15.5 5l3.5 3.5L8.5 19z M13.5 7l3.5 3.5",
    "info": "M12 3a9 9 0 1 0 0.01 0z M12 10.5v6.5 M12 7v1",
    "success": "M12 3a9 9 0 1 0 0.01 0z M7.5 12.5l3 3 6-6.5",
    "warning": "M12 3.5l9.5 16.5h-19z M12 9.5v5 M12 16.5v1",
    "error": "M12 3a9 9 0 1 0 0.01 0z M8.5 8.5l7 7 M15.5 8.5l-7 7",
    "external": "M13.5 4.5h6v6 M19.5 4.5l-8 8 M10 5.5H4.5v14h14V14",
    "drag": "M9 6h1 M14 6h1 M9 12h1 M14 12h1 M9 18h1 M14 18h1"
}

function path(name) { return paths[name] || paths["info"] }
