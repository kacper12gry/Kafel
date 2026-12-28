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

// --- siatka ekranu Start ---
// Przewija się w bok. Rząd i bok małego kafelka zależą tylko od wysokości ekranu; szerokość grupy ustawia użytkownik
// („Dostosuj”), a kafelek zostaje w kratce, w której go położono – nic nie układa się samo od nowa.
var GAP = 8, GROUP_GAP = 56, HEADER = 34                 // odstęp kafelków i grup, nazwa grupy nad kafelkami
var UNIT = 70, MIN_UNIT = 58                             // bok małego kafelka: zwykły i najmniejszy
var TOP = 112, BOTTOM = 52                               // nagłówek ekranu, pas przycisków na dole
var BAND = 4, MIN_BAND = 2, MAX_BAND = 24                // szerokość grupy w kratkach: zwykła i granice

function px(units, unit) { return units * unit + Math.max(0, units - 1) * GAP }
function sideMargin(width) { return width < 1000 ? Math.max(24, Math.round(width * 0.06)) : 120 }
// Dwa rzędy więcej, niż wchodzi przy zwykłej kratce i pełnych marginesach (200 px) – kosztem marginesów i kilku pikseli kratki
function grid(height) {
    var room = height - TOP - BOTTOM - HEADER + GAP
    var rows = Math.max(4, Math.floor((height - 200 - HEADER + GAP) / (UNIT + GAP)) + 2)
    while (rows > 4 && room / rows - GAP < MIN_UNIT) --rows
    return { rows: rows, unit: Math.max(40, Math.min(UNIT, Math.floor(room / rows - GAP))) }
}

// Miejsca kafelków grupy: { positions: [{ x, y }], width } w kratkach. tiles: [{ size, x?, y? }]; first – numer kafelka,
// któremu inne ustępują (upuszczany, powiększany) albo -1.
//  * kafelek z zapamiętaną kratką zostaje w niej, jeśli się tam mieści i nikt jej nie zajął,
//  * wypchnięty idzie do najbliższej wolnej kratki, nowy (bez kratki) – do pierwszej wolnej, rzędami od góry,
//  * dopiero gdy w grupie nie ma miejsca, grupa rośnie w prawo.
function place(tiles, rows, width, first) {
    var occ = {}, positions = [], i
    function size(t) { return SIZES[t.size] || SIZES.medium }
    function free(x, y, s) {
        for (var a = 0; a < s.w; ++a) for (var b = 0; b < s.h; ++b) if (occ[(x + a) + "," + (y + b)]) return false
        return true
    }
    function take(n, x, y) {
        var s = size(tiles[n])
        for (var a = 0; a < s.w; ++a) for (var b = 0; b < s.h; ++b) occ[(x + a) + "," + (y + b)] = true
        positions[n] = { x: x, y: y }
        width = Math.max(width, x + s.w)
    }
    function has(t) { return t.x !== undefined && t.y !== undefined }
    function find(n) {
        var t = tiles[n], s = size(t), best = null, x, y
        for (y = 0; y + s.h <= rows; ++y)
            for (x = 0; x + s.w <= width; ++x) {
                if (!free(x, y, s)) continue
                if (!has(t)) return { x: x, y: y }
                var d = Math.abs(x - t.x) + Math.abs(y - t.y)
                if (!best || d < best.d) best = { x: x, y: y, d: d }
            }
        if (best) return best
        for (x = width; ; ++x) for (y = 0; y + s.h <= rows; ++y) if (free(x, y, s)) return { x: x, y: y }
    }
    if (first >= 0) {
        var f = tiles[first], fs = size(f)
        width = Math.max(width, fs.w)
        take(first, Math.max(0, Math.min(width - fs.w, f.x || 0)), Math.max(0, Math.min(rows - fs.h, f.y || 0)))
    }
    for (i = 0; i < tiles.length; ++i) {
        var t = tiles[i], s = size(t)
        if (i !== first && has(t) && t.x >= 0 && t.y >= 0 && t.x + s.w <= width && t.y + s.h <= rows && free(t.x, t.y, s)) take(i, t.x, t.y)
    }
    for (i = 0; i < tiles.length; ++i) if (!positions[i]) { var p = find(i); take(i, p.x, p.y) }
    return { positions: positions, width: width }
}
// Kafelki z miejscami z place(), do zapisu albo dalszego układania
function at(tiles, placed) { return tiles.map((t, i) => Object.assign({}, t, placed.positions[i])) }

// Położenia grup (px) dla gotowych układów: { cells: [{ x, w, packed }], width }
function arrange(placed, unit) {
    var x = 0, cells = placed.map(p => { var c = { x: x, w: px(p.width, unit), packed: p }; x += c.w + GROUP_GAP; return c })
    return { cells: cells, width: Math.max(0, x - GROUP_GAP) }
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
        "org.kde.konsole": "medium", "kafel-terminal": "medium", "foot": "medium", "org.kde.kate": "medium",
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
