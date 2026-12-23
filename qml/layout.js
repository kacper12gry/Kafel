.pragma library

// Rozmiary kafelków w jednostkach siatki (szerokość x wysokość).
var SIZES = {
    "small":  { w: 1, h: 1 },
    "medium": { w: 2, h: 2 },
    "wide":   { w: 4, h: 2 },
    "large":  { w: 4, h: 4 }
}

var SIZE_NAMES = ["small", "medium", "wide", "large"]
var SIZE_LABELS = { small: qsTr("Mały"), medium: qsTr("Średni"), wide: qsTr("Szeroki"), large: qsTr("Duży") }

// Pakuje kafelki grupy w pasy o szerokości bandWidth jednostek i wysokości maxRows.
// Wewnątrz pasa kafelki układają się wierszami; gdy pas jest pełny, zaczyna się kolejny po prawej.
// Zwraca { positions: [{x, y}], width } w jednostkach.
function pack(tiles, maxRows, bandWidth) {
    bandWidth = bandWidth || 6
    maxRows = Math.max(4, maxRows)
    var occ = {}   // "x,y" -> true
    function free(x, y, w, h) {
        for (var i = 0; i < w; ++i)
            for (var j = 0; j < h; ++j)
                if (occ[(x + i) + "," + (y + j)]) return false
        return true
    }
    function take(x, y, w, h) {
        for (var i = 0; i < w; ++i)
            for (var j = 0; j < h; ++j)
                occ[(x + i) + "," + (y + j)] = true
    }
    var positions = []
    var width = 0
    for (var t = 0; t < tiles.length; ++t) {
        var s = SIZES[tiles[t].size] || SIZES.medium
        var placed = false
        for (var band = 0; !placed && band < 64; ++band) {
            var bx = band * bandWidth
            for (var y = 0; !placed && y + s.h <= maxRows; ++y) {
                for (var x = bx; !placed && x + s.w <= bx + bandWidth; ++x) {
                    if (free(x, y, s.w, s.h)) {
                        take(x, y, s.w, s.h)
                        positions.push({ x: x, y: y })
                        width = Math.max(width, x + s.w)
                        placed = true
                    }
                }
            }
        }
        if (!placed)
            positions.push({ x: 0, y: 0 })
    }
    return { positions: positions, width: width }
}

// Domyślny układ ekranu Start na podstawie zainstalowanych aplikacji.
function defaultGroups(apps) {
    function has(app, cats) {
        for (var i = 0; i < cats.length; ++i)
            if (app.categories.indexOf(cats[i]) >= 0) return true
        return false
    }
    var daily = [{ id: "live:desktop", size: "wide" }, { id: "live:clock", size: "wide" }, { id: "live:calendar", size: "medium" }]
    var media = []
    var system = [{ id: "live:system", size: "wide" }]
    var preferred = {
        "firefox-esr": "wide", "firefox": "wide", "org.kde.dolphin": "medium",
        "org.kde.konsole": "medium", "foot": "medium", "org.kde.kate": "medium",
        "libreoffice-writer": "medium", "org.kde.gwenview": "medium", "org.kde.okular": "medium"
    }
    for (var i = 0; i < apps.length; ++i) {
        var a = apps[i]
        var size = preferred[a.appId] || "small"
        if (has(a, ["Network", "WebBrowser", "Office", "TextEditor"])) {
            if (daily.length < 9) daily.push({ id: a.appId, size: size })
        } else if (has(a, ["AudioVideo", "Audio", "Video", "Graphics", "Game"])) {
            if (media.length < 8) media.push({ id: a.appId, size: size === "small" ? "medium" : size })
        } else if (has(a, ["System", "Settings", "Utility", "FileManager", "TerminalEmulator"])) {
            if (system.length < 9) system.push({ id: a.appId, size: size })
        }
    }
    var groups = [{ name: qsTr("Codzienne"), tiles: daily }]
    if (media.length) groups.push({ name: "Multimedia", tiles: media })
    groups.push({ name: "System", tiles: system })
    return groups
}

function clone(o) { return JSON.parse(JSON.stringify(o)) }
