import QtQuick
import Kafel.Ui
import QtCore
import Kafel.Core
import "layout.js" as L

// Pełnoekranowy ekran Start: grupy kafelków przewijane w poziomie, widok wszystkich aplikacji, wyszukiwanie.
FocusScope {
    id: screen

    property var shell
    readonly property bool shown: shell.startOpen
    property bool allApps: false
    property var selection: null          // { g, t }
    property var dragInfo: null           // przeciąganie: { g, t, toG, x, y } – kratka docelowa (toG = -1: nowa grupa)
    property Item dragItem: null
    property var kbFocus: null            // fokus klawiatury: { g, t }
    property bool zoomedOut: false        // zoom semantyczny (widok grup)
    property bool startBar: false         // dolny pasek ekranu Start (prawy przycisk w puste miejsce)
    property bool customizing: false      // tryb „Dostosuj”: nazwy grup do edycji, klik zaznacza kafelek
    property bool personalizing: false    // panel personalizacji
    property alias tilesRoot: tilesRow

    // --- siatka (layout.js) ---
    readonly property int margin: L.sideMargin(width)
    onMarginChanged: toBeginning()            // rozmiar ekranu ustala się po starcie i zmienia przy obrocie
    readonly property var grid: L.grid(height)
    // układ zapisany i układ z podglądem przeciągania (różni się tylko grupą źródłową i docelową)
    readonly property var settled: shell.groups.map(g => L.place(g.tiles, grid.rows, g.width || L.BAND, -1))
    readonly property var previews: shell.groups.map((g, i) => previewTiles(i, g.tiles))
    readonly property var places: L.arrange(settled.map((s, i) => {
        const d = dragInfo
        if (!d || (d.g !== i && d.toG !== i)) return s
        return L.place(previews[i], grid.rows, s.width, d.toG === i ? previews[i].length - 1 : -1)
    }), grid.unit)
    readonly property real scrolled: tilesView.contentX      // dla testów
    function focusedTile() { return kbFocus ? tileItemFor(kbFocus.g, kbFocus.t) : null }
    function toBeginning() { tilesView.contentX = -margin }

    signal enterAnimation()

    visible: opacity > 0
    enabled: shown
    opacity: shown ? 1 : 0
    scale: shown ? 1 : 1.06
    Behavior on opacity { NumberAnimation { duration: Style.ms(220) } }
    Behavior on scale { NumberAnimation { duration: Style.ms(260); easing.type: Easing.OutCubic } }

    onShownChanged: {
        if (shown) {
            allApps = false
            selection = null
            powerMenu.visible = false
            zoomedOut = false
            kbFocus = null
            startBar = false
            customizing = false
            personalizing = false
            toBeginning()
            screen.forceActiveFocus()
            screen.enterAnimation()
        } else {
            allAppsView.clearSearch()
            allAppsView.releaseFocus()
            powerMenu.visible = false
        }
    }
    // powrót z widoku „Aplikacje”/wyników: fokus wraca na ekran Start (pisanie znów otwiera wyszukiwanie)
    onAllAppsChanged: if (!allApps) { allAppsView.releaseFocus(); screen.forceActiveFocus() }

    // --- akcje ---
    function activateTile(t, item) {
        if (t.id.indexOf("live:") === 0) {
            if (t.id === "live:desktop") {
                shell.startOpen = false          // powrót do pulpitu: okna zostają jak były
                return
            }
            if (t.id === "live:system")
                shell.showDesktop()
            if (t.id === "live:media") {
                if (Media.available) { Media.raise(); shell.startOpen = false }
            }
            if (t.id === "live:photos") Launcher.openFile(decodeURIComponent(StandardPaths.writableLocation(StandardPaths.PicturesLocation).toString().replace("file://", "")))
            return
        }
        shell.launch(t.id, item)
    }
    function tileItemFor(g, t) {
        var grp = groupRepeater.itemAt(g)
        return grp ? grp.tileAt(t) : null
    }
    function toggleSelection(g, t) {
        if (selection && selection.g === g && selection.t === t)
            selection = null
        else
            selection = { g: g, t: t }
    }
    function selectedTile() {
        const g = selection ? shell.groups[selection.g] : null          // układ mógł się zmienić, gdy kafelek był zaznaczony
        return g && g.tiles[selection.t] || null
    }
    // Zmiana układu. Najpierw utrwala to, co widać: kafelki i grupy, które nie miały jeszcze swojego miejsca albo szerokości
    // (świeży układ), dostają je – od tej chwili nic nie rusza się samo.
    function editGroups(fn) {
        var g = L.clone(shell.groups)
        g.forEach((group, i) => {
            const now = settled[i]
            if (!group.width) group.width = now.width
            group.tiles.forEach((t, n) => { if (t.x === undefined) Object.assign(t, now.positions[n]) })
        })
        fn(g)
        g = g.filter(x => x.tiles.length > 0)
        shell.setGroups(g)
    }
    // Kafelek t grupy ma pierwszeństwo (nowe miejsce albo rozmiar), zasłonięte ustępują
    function makeRoom(group, t) {
        const placed = L.place(group.tiles, grid.rows, group.width || L.BAND, t)
        group.tiles = L.at(group.tiles, placed)
        group.width = placed.width
    }
    // Szerokość grupy („Dostosuj”): węższa tylko wtedy, gdy kafelki się w niej zmieszczą
    function widthPossible(gi, width) {
        const g = shell.groups[gi]
        return !!g && !!settled[gi] && width >= L.MIN_BAND && width <= L.MAX_BAND && L.place(L.at(g.tiles, settled[gi]), grid.rows, width, -1).width === width
    }
    function setGroupWidth(gi, width) {
        if (!widthPossible(gi, width)) return
        editGroups(g => {
            g[gi].tiles = L.at(g[gi].tiles, L.place(L.at(g[gi].tiles, settled[gi]), grid.rows, width, -1))
            g[gi].width = width
        })
    }
    function unpinSelected() {
        var s = selection
        selection = null
        editGroups(g => g[s.g].tiles.splice(s.t, 1))
    }
    function resizeSelected(size) {
        var s = selection
        editGroups(g => { g[s.g].tiles[s.t].size = size; makeRoom(g[s.g], s.t) })
    }
    function moveSelectedToNewGroup() {
        var s = selection
        selection = null
        editGroups(g => {
            var t = g[s.g].tiles.splice(s.t, 1)[0]
            g.push({ name: qsTr("Nowa grupa"), tiles: [{ id: t.id, size: t.size, x: 0, y: 0 }], width: L.BAND })
        })
    }
    function pin(appId) {
        for (var i = 0; i < shell.groups.length; ++i)
            for (var j = 0; j < shell.groups[i].tiles.length; ++j)
                if (shell.groups[i].tiles[j].id === appId)
                    return
        editGroups(g => {
            if (!g.length) g.push({ name: qsTr("Przypięte"), tiles: [] })
            g[g.length - 1].tiles.push({ id: appId, size: "medium" })
        })
    }
    // żywe kafelki, które można dodać (na pasku ekranu Start: „Dodaj kafelek”)
    readonly property var liveKinds: [
        { id: "live:clock", label: qsTr("Zegar"), icon: "about", size: "wide" },
        { id: "live:calendar", label: qsTr("Kalendarz"), icon: "about", size: "medium" },
        { id: "live:media", label: qsTr("Multimedia"), icon: "music", size: "wide" },
        { id: "live:photos", label: qsTr("Zdjęcia"), icon: "photo", size: "wide" },
        { id: "live:system", label: qsTr("Ten komputer"), icon: "display", size: "wide" },
        { id: "live:desktop", label: qsTr("Pulpit"), icon: "monitors", size: "wide" }
    ]
    function hasTile(id) {
        for (var i = 0; i < shell.groups.length; ++i)
            for (var j = 0; j < shell.groups[i].tiles.length; ++j)
                if (shell.groups[i].tiles[j].id === id) return true
        return false
    }
    function addLiveTile(id) {
        var k = liveKinds.find(x => x.id === id)
        if (!k || hasTile(id)) return
        editGroups(g => {
            if (!g.length) g.push({ name: qsTr("Przypięte"), tiles: [] })
            g[g.length - 1].tiles.push({ id: id, size: k.size })
        })
    }
    function renameGroup(gi, name) {
        editGroups(g => g[gi].name = name)
    }
    // --- przeciąganie z podglądem na żywo ---
    // Lista kafelków grupy w podglądzie: bez przeciąganego, na końcu miejsce docelowe (ref = -1).
    function previewTiles(g, tiles) {
        const d = dragInfo, now = settled[g]
        const out = tiles.map((t, i) => ({ size: t.size, ref: i, x: now ? now.positions[i].x : undefined, y: now ? now.positions[i].y : undefined }))
        if (!d) return out
        const rest = out.filter(t => !(d.g === g && d.t === t.ref))
        if (d.toG === g) rest.push({ size: shell.groups[d.g].tiles[d.t].size, ref: -1, x: d.x, y: d.y })
        return rest
    }
    function beginDrag(item, g, t) {
        selection = null
        dragItem = item
        const p = settled[g].positions[t]
        dragInfo = { g: g, t: t, toG: g, x: p.x, y: p.y }
        dragMoved()
    }
    // o ile przesunęła się na ekranie grupa przeciąganego kafelka od ostatniego ruchu (przy ruchu Qt liczy położenie od nowa)
    property real dragFrom
    function dragMoved() {
        const cell = dragInfo ? groupRepeater.itemAt(dragInfo.g) : null
        if (cell) dragFrom = cell.x - tilesView.contentX
    }
    readonly property real dragOffset: {
        const cell = dragInfo ? groupRepeater.itemAt(dragInfo.g) : null
        return cell ? dragFrom - cell.x + tilesView.contentX : 0
    }
    function updateDrag() {
        if (!dragInfo || !dragItem)
            return
        const corner = dragItem.mapToItem(tilesRow, 0, 0), middle = corner.x + dragItem.width / 2, step = grid.unit + L.GAP
        const size = L.SIZES[shell.groups[dragInfo.g].tiles[dragInfo.t].size] || L.SIZES.medium
        for (let gi = 0; gi < places.cells.length; ++gi) {
            const cell = places.cells[gi]
            if (middle < cell.x - L.GROUP_GAP / 2 || middle > cell.x + cell.w + L.GROUP_GAP / 2) continue
            // kratka, nad którą jest lewy górny róg kafelka
            const x = Math.round((corner.x - cell.x) / step), y = Math.round((corner.y - L.HEADER) / step)
            setDragTarget(gi, Math.max(0, Math.min(Math.max(0, settled[gi].width - size.w), x)), Math.max(0, Math.min(grid.rows - size.h, y)))
            return
        }
        if (middle > places.width) setDragTarget(-1, 0, 0)          // za ostatnią grupą – nowa
    }
    function setDragTarget(g, x, y) {
        const d = dragInfo
        if (d.toG !== g || d.x !== x || d.y !== y) dragInfo = { g: d.g, t: d.t, toG: g, x: x, y: y }
    }
    function endDrag() {
        const d = dragInfo
        dragItem.settle()                 // miejsce mogło się nie zmienić – wtedy lista kafelków nie powstaje od nowa
        dragInfo = null
        dragItem = null
        const was = d ? settled[d.g].positions[d.t] : null
        if (!d || (d.toG === d.g && d.x === was.x && d.y === was.y)) return
        editGroups(g => {
            const t = g[d.g].tiles.splice(d.t, 1)[0]
            t.x = d.x; t.y = d.y
            if (d.toG === -1) { g.push({ name: qsTr("Nowa grupa"), tiles: [t], width: L.BAND }); return }
            // reszta grupy docelowej tak, jak ją widać
            const to = g[d.toG], shown = settled[d.toG].positions.filter((p, i) => !(d.toG === d.g && i === d.t))
            to.tiles.forEach((o, i) => { o.x = shown[i].x; o.y = shown[i].y })
            to.tiles.push(t)
            makeRoom(to, to.tiles.length - 1)
        })
    }
    // Start zniknął w trakcie (Super, okno z hasłem): kafelek wraca na miejsce
    function cancelDrag() {
        if (dragInfo) { const p = settled[dragInfo.g].positions[dragInfo.t]; dragInfo = { g: dragInfo.g, t: dragInfo.t, toG: dragInfo.g, x: p.x, y: p.y } }
        endDrag()
    }
    // przewijanie przy krawędzi podczas przeciągania
    Timer {
        interval: 16
        repeat: true
        running: screen.dragInfo !== null
        onTriggered: {
            const p = screen.dragItem.mapToItem(tilesView, screen.dragItem.width / 2, screen.dragItem.height / 2)
            const d = p.x < 90 ? -14 : p.x > tilesView.width - 90 ? 14 : 0
            if (!d || !screen.scrollBy(d, 400)) return
            screen.updateDrag()
        }
    }

    // przewinięcie; true, gdy coś się ruszyło
    function scrollBy(d, extra) {
        const was = tilesView.contentX
        tilesView.contentX = Math.max(-margin, Math.min(Math.max(-margin, tilesView.contentWidth - tilesView.width + margin + (extra || 0)), was + d))
        return tilesView.contentX !== was
    }

    // --- nawigacja klawiaturą (strzałki: najbliższy kafelek w danym kierunku) ---
    function allTileItems() {
        var out = []
        for (var gi = 0; gi < groupRepeater.count; ++gi) {
            var grp = groupRepeater.itemAt(gi)
            for (var ti = 0; ti < grp.tileCount; ++ti) {
                var it = grp.tileAt(ti)
                if (it) out.push(it)
            }
        }
        return out
    }
    function moveFocus(dx, dy) {
        var items = allTileItems()
        if (!items.length) return
        var cur = null
        for (var i = 0; i < items.length; ++i)
            if (kbFocus && items[i].groupIndex === kbFocus.g && items[i].tileIndex === kbFocus.t)
                cur = items[i]
        if (!cur) {
            focusItem(items[0])
            return
        }
        var c = cur.mapToItem(tilesRow, cur.width / 2, cur.height / 2)
        var best = null, bestScore = 1e9
        for (var j = 0; j < items.length; ++j) {
            var it = items[j]
            if (it === cur) continue
            var q = it.mapToItem(tilesRow, it.width / 2, it.height / 2)
            var along = dx ? (q.x - c.x) * dx : (q.y - c.y) * dy
            var across = dx ? Math.abs(q.y - c.y) : Math.abs(q.x - c.x)
            if (along <= 4) continue
            var score = along + across * 2.5
            if (score < bestScore) { bestScore = score; best = it }
        }
        if (best) focusItem(best)
    }
    function focusItem(it) {
        kbFocus = { g: it.groupIndex, t: it.tileIndex }
        const x = it.mapToItem(tilesView, 0, 0).x, spare = Math.min(120, margin)
        if (x < 40) scrollBy(x - spare)
        else if (x + it.width > tilesView.width - 40) scrollBy(x + it.width - tilesView.width + spare)
    }

    // --- zoom semantyczny ---
    readonly property real zoomScale: zoomedOut ? Math.min(0.5, (tilesView.width - 2 * margin) / Math.max(1, places.width)) : 1
    function zoomInTo(gi) {
        zoomedOut = false
        const cell = places.cells[gi]
        if (!cell) return
        toBeginning()
        scrollBy(cell.x + margin)
    }

    readonly property alias searchText: allAppsView.query
    readonly property alias appsText: allAppsView.spoken
    function openSearch() {
        shell.startOpen = true
        allApps = true
        allAppsView.focusSearch("")
    }

    Keys.onPressed: (ev) => {
        if (ev.key === Qt.Key_Escape) {
            if (powerMenu.visible) powerMenu.visible = false
            else if (personalizing) personalizing = false
            else if (selection) selection = null
            else if (customizing || startBar) { customizing = false; startBar = false }
            else if (zoomedOut) zoomedOut = false
            else if (allApps) allApps = false
            else shell.startOpen = false
            ev.accepted = true
        } else if (!allApps && (ev.key === Qt.Key_Left || ev.key === Qt.Key_Right || ev.key === Qt.Key_Up || ev.key === Qt.Key_Down)) {
            zoomedOut = false
            moveFocus(ev.key === Qt.Key_Left ? -1 : ev.key === Qt.Key_Right ? 1 : 0,
                      ev.key === Qt.Key_Up ? -1 : ev.key === Qt.Key_Down ? 1 : 0)
            ev.accepted = true
        } else if (!allApps && kbFocus && (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter)) {
            activateTile(shell.groups[kbFocus.g].tiles[kbFocus.t], tileItemFor(kbFocus.g, kbFocus.t))
            ev.accepted = true
        } else if (!allApps && kbFocus && (ev.key === Qt.Key_Menu || (ev.key === Qt.Key_F10 && (ev.modifiers & Qt.ShiftModifier)))) {
            toggleSelection(kbFocus.g, kbFocus.t)
            ev.accepted = true
        } else if (ev.modifiers & Qt.ControlModifier && (ev.key === Qt.Key_Minus || ev.key === Qt.Key_Plus || ev.key === Qt.Key_Equal)) {
            zoomedOut = ev.key === Qt.Key_Minus
            ev.accepted = true
        } else if (ev.text.length === 1 && ev.text.trim().length === 1 && !(ev.modifiers & (Qt.ControlModifier | Qt.AltModifier))) {
            // pisanie na ekranie Start = wyszukiwanie
            allApps = true
            allAppsView.focusSearch(ev.text)
            ev.accepted = true
        }
    }

    // --- tło ---
    Rectangle {
        anchors.fill: parent
        color: Style.highContrast ? "black" : KTheme.accent
    }
    Wallpaper {
        anchors.fill: parent
        visible: screen.shell.settings.startBackground === 3 && !Style.highContrast
        image: screen.shell.settings.wallpaper || ""
    }
    // własny obraz tła ekranu Start (przyciemniony, żeby kafelki były czytelne)
    Wallpaper {
        anchors.fill: parent
        visible: screen.shell.settings.startBackground === 4 && !Style.highContrast
        image: screen.shell.settings.startImage || ""
        Rectangle { anchors.fill: parent; color: Qt.rgba(0, 0, 0, 0.25) }
    }
    Canvas {
        id: pattern
        anchors.fill: parent
        opacity: 0.18
        visible: !Style.highContrast
        property int kind: screen.shell.settings.startBackground
        property color c: KTheme.accentLight
        onKindChanged: requestPaint()
        onCChanged: requestPaint()
        onWidthChanged: requestPaint()
        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            ctx.strokeStyle = c
            ctx.fillStyle = c
            if (kind === 1) {          // ukośne pasy
                ctx.lineWidth = 2
                for (var x = -height; x < width; x += 46) {
                    ctx.beginPath(); ctx.moveTo(x, height); ctx.lineTo(x + height, 0); ctx.stroke()
                }
            } else if (kind === 2) {   // kropki
                for (var yy = 20; yy < height; yy += 36)
                    for (var xx = 20 + ((yy / 36) % 2) * 18; xx < width; xx += 36) {
                        ctx.beginPath(); ctx.arc(xx, yy, 2.2, 0, Math.PI * 2); ctx.fill()
                    }
            }
        }
    }
    MouseArea {
        // klik w puste miejsce: odznacz, a drugi raz – wróć do pulpitu
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: (ev) => {
            if (powerMenu.visible) { powerMenu.visible = false; return }
            if (ev.button === Qt.RightButton) {
                screen.selection = null
                screen.startBar = !screen.startBar
            } else if (screen.selection || screen.startBar || screen.customizing) {
                screen.selection = null
                screen.startBar = false
                screen.customizing = false
            } else if (screen.shell.windows.length) {
                screen.shell.startOpen = false
            }
        }
    }

    // --- nagłówek ---
    Text {
        x: screen.margin; y: 44
        text: qsTr("Start")
        color: "white"
        font.family: KTheme.font
        font.weight: Font.Light
        font.pixelSize: 42
    }

    Row {
        id: userArea
        anchors.right: parent.right
        anchors.rightMargin: 40
        y: 46
        spacing: 14

        Column {
            anchors.verticalCenter: parent.verticalCenter
            Text {
                anchors.right: parent.right
                textFormat: Text.PlainText
                text: Accounts.me.title
                color: "white"; font.family: KTheme.font; font.pixelSize: 20; font.weight: Font.Light
            }
            Text {
                anchors.right: parent.right
                textFormat: Text.PlainText
                text: SysInfo.hostName
                color: Qt.rgba(1, 1, 1, 0.7); font.family: KTheme.font; font.pixelSize: 11
            }
        }
        Rectangle {
            width: 40; height: 40
            color: KTheme.accentDark
            CharmIcon { anchors.centerIn: parent; width: 26; height: 26; name: "user"; visible: !avatarImage.visible }
            Image {
                id: avatarImage
                anchors.fill: parent
                source: screen.shell.avatarSource
                sourceSize: Qt.size(80, 80)
                fillMode: Image.PreserveAspectCrop
                visible: status === Image.Ready
            }
            MouseArea { anchors.fill: parent; onClicked: screen.personalizing = true }
        }
        HeaderButton { icon: "power"; onClicked: powerMenu.visible = !powerMenu.visible }
        HeaderButton { icon: "search"; onClicked: screen.openSearch() }
    }

    component HeaderButton: Rectangle {
        property string icon
        signal clicked()
        width: 40; height: 40
        anchors.verticalCenter: parent.verticalCenter
        color: hb.containsMouse ? Qt.rgba(1, 1, 1, 0.15) : "transparent"
        CharmIcon { anchors.centerIn: parent; width: 20; height: 20; name: parent.icon }
        MouseArea { id: hb; anchors.fill: parent; hoverEnabled: true; onClicked: parent.clicked() }
    }

    // klik obok otwartego menu zasilania zamyka je (kafelki pod spodem dostałyby ten klik)
    MouseArea {
        anchors.fill: parent
        z: 9
        visible: powerMenu.visible
        acceptedButtons: Qt.AllButtons
        onPressed: powerMenu.visible = false
        onWheel: (wheel) => powerMenu.visible = false
    }
    Rectangle {
        id: powerMenu
        visible: false
        z: 10
        anchors.right: parent.right
        anchors.rightMargin: 94
        y: 92
        width: 200
        height: powerCol.height + 8
        color: KTheme.surface
        border.color: KTheme.outline
        Column {
            id: powerCol
            y: 4
            width: parent.width
            Repeater {
                model: [["lock", qsTr("Zablokuj"), "lock"], ["suspend", qsTr("Uśpij"), "sleep"]].concat(PowerControl.canHibernate ? [["hibernate", qsTr("Hibernuj"), "sleep"]] : [], [["poweroff", qsTr("Zamknij", "zasilanie"), "power"],
                        ["reboot", qsTr("Uruchom ponownie"), "restart"], ["logout", qsTr("Wyloguj"), "logout"]], Accounts.canGreet && Launcher.session ? [["switch", qsTr("Zmień użytkownika"), "user"]] : [])
                Rectangle {
                    required property var modelData
                    width: powerCol.width; height: 36
                    color: pm.containsMouse ? KTheme.hover : "transparent"
                    CharmIcon { x: 14; anchors.verticalCenter: parent.verticalCenter; width: 16; height: 16
                                name: parent.modelData[2]; color: KTheme.subtext; lineWidth: 1.5 }
                    Text { x: 42; anchors.verticalCenter: parent.verticalCenter; text: parent.modelData[1]; font.family: KTheme.font; font.pixelSize: 14; color: KTheme.text }
                    MouseArea { id: pm; anchors.fill: parent; hoverEnabled: true; onClicked: screen.shell.powerAction(parent.modelData[0]) }
                }
            }
        }
    }

    // --- kafelki ---
    Flickable {
        id: tilesView
        y: L.TOP
        width: parent.width
        height: parent.height - L.TOP - L.BOTTOM
        leftMargin: screen.margin
        rightMargin: screen.margin
        contentWidth: screen.places.width * screen.zoomScale + (screen.dragInfo ? 400 : 0)
        contentHeight: height
        flickableDirection: Flickable.HorizontalFlick
        boundsBehavior: Flickable.StopAtBounds
        interactive: !screen.dragInfo
        opacity: screen.allApps ? 0 : 1
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Style.ms(200) } }

        Item {
            id: tilesRow
            width: screen.places.width; height: tilesView.height
            y: screen.zoomedOut ? (tilesView.height - height * screen.zoomScale) / 2 : 0
            transform: Scale { xScale: screen.zoomScale; yScale: screen.zoomScale }
            Behavior on y { NumberAnimation { duration: Style.ms(250); easing.type: Easing.OutCubic } }

            Repeater {
                id: groupRepeater
                model: screen.shell.groups

                delegate: Item {
                    id: group
                    required property var modelData
                    required property int index
                    readonly property var preview: screen.previews[index] || []
                    readonly property var cell: screen.places.cells[index] || ({ x: 0, w: 0, packed: { positions: [] } })
                    readonly property var packed: cell.packed
                    readonly property int tileCount: modelData.tiles.length
                    readonly property real step: screen.grid.unit + L.GAP
                    property alias tileArea: area
                    function tileAt(i) { return tileRepeater.itemAt(i) }
                    function slotOf(t) {
                        for (var i = 0; i < preview.length; ++i)
                            if (preview[i].ref === t) return packed.positions[i] || { x: 0, y: 0 }
                        return { x: 0, y: 0 }
                    }
                    // obrys miejsca docelowego przeciąganego kafelka (w układzie `area`)
                    readonly property var placeholderRect: {
                        for (var i = 0; i < preview.length; ++i)
                            if (preview[i].ref === -1 && packed.positions[i]) {
                                var s = L.SIZES[preview[i].size] || L.SIZES.medium
                                return Qt.rect(packed.positions[i].x * step, packed.positions[i].y * step,
                                               L.px(s.w, screen.grid.unit), L.px(s.h, screen.grid.unit))
                            }
                        return null
                    }

                    x: cell.x
                    width: cell.w; height: tilesView.height
                    Behavior on x { enabled: screen.dragInfo !== null; NumberAnimation { duration: Style.ms(180) } }

                    TextInput {
                        id: groupName
                        width: Math.max(area.width, 200) - (screen.customizing ? widthTools.width + 10 : 0)
                        height: 24
                        clip: true
                        text: group.modelData.name
                        color: "white"
                        font.family: KTheme.font
                        font.pixelSize: screen.zoomedOut ? 30 : 16
                        selectByMouse: true
                        enabled: !screen.zoomedOut
                        onEditingFinished: if (text !== group.modelData.name) screen.renameGroup(group.index, text)
                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: -4
                            visible: screen.customizing
                            color: Qt.rgba(1, 1, 1, 0.1)
                            border.color: Qt.rgba(1, 1, 1, 0.5)
                            z: -1
                        }
                        Text {
                            visible: !parent.text && !parent.activeFocus
                            text: qsTr("Nazwij grupę")
                            color: Qt.rgba(1, 1, 1, 0.5); font: parent.font
                        }
                    }

                    // „Dostosuj”: szerokość grupy w małych kratkach, przy jej nazwie
                    Row {
                        id: widthTools
                        x: Math.max(area.width, 200) - width
                        y: -4
                        visible: screen.customizing && !screen.zoomedOut
                        readonly property int now: screen.settled[group.index] ? screen.settled[group.index].width : L.BAND
                        component Step: Rectangle {
                            property int to
                            property string sign
                            readonly property bool possible: screen.customizing && screen.widthPossible(group.index, to)
                            width: 34; height: 32
                            color: stepArea.pressed ? Qt.rgba(1, 1, 1, 0.4) : stepArea.containsMouse ? Qt.rgba(1, 1, 1, 0.25) : Qt.rgba(1, 1, 1, 0.12)
                            opacity: possible ? 1 : 0.35
                            Text { anchors.centerIn: parent; text: parent.sign; color: "white"; font.family: KTheme.font; font.pixelSize: 20 }
                            MouseArea { id: stepArea; anchors.fill: parent; hoverEnabled: true; enabled: parent.possible; onClicked: screen.setGroupWidth(group.index, parent.to) }
                        }
                        Step { sign: "−"; to: widthTools.now - 1 }
                        Text { width: 30; height: 32; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                               text: widthTools.now; color: "white"; font.family: KTheme.font; font.pixelSize: 15 }
                        Step { sign: "+"; to: widthTools.now + 1 }
                    }

                    Item {
                        id: area
                        y: L.HEADER
                        width: group.width
                        height: group.height - L.HEADER

                        Rectangle {
                            visible: group.placeholderRect !== null
                            x: group.placeholderRect ? group.placeholderRect.x : 0
                            y: group.placeholderRect ? group.placeholderRect.y : 0
                            width: group.placeholderRect ? group.placeholderRect.width : 0
                            height: group.placeholderRect ? group.placeholderRect.height : 0
                            color: Qt.rgba(1, 1, 1, 0.08)
                            border.color: Qt.rgba(1, 1, 1, 0.55)
                            border.width: 2
                        }

                        Repeater {
                            id: tileRepeater
                            model: group.modelData.tiles
                            delegate: Tile {
                                required property var modelData
                                required property int index
                                start: screen
                                tileData: modelData
                                groupIndex: group.index
                                tileIndex: index
                                readonly property var slot: group.slotOf(index)
                                slotX: slot.x * group.step
                                slotY: slot.y * group.step
                                enterDelay: Math.min(500, (group.x + slotX) * 0.35)
                                Connections {
                                    target: screen
                                    function onEnterAnimation() { playEnter() }
                                }
                            }
                        }
                    }

                    // zoom semantyczny: klik w grupę wraca do niej
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: -16
                        visible: screen.zoomedOut
                        color: zoomArea.containsMouse ? Qt.rgba(1, 1, 1, 0.12) : "transparent"
                        border.color: zoomArea.containsMouse ? Qt.rgba(1, 1, 1, 0.5) : "transparent"
                        border.width: 3
                        MouseArea {
                            id: zoomArea
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: screen.zoomInTo(group.index)
                        }
                    }
                }
            }

            // upuszczenie za ostatnią grupą = nowa grupa
            Item {
                x: screen.places.width + L.GROUP_GAP
                width: 200; height: tilesView.height
                visible: screen.dragInfo !== null
                Rectangle {
                    y: L.HEADER
                    width: 6
                    height: L.px(4, screen.grid.unit)
                    color: Qt.rgba(1, 1, 1, screen.dragInfo && screen.dragInfo.toG === -1 ? 0.8 : 0.15)
                }
            }
        }
    }
    // kółko myszy przewija w poziomie, Ctrl+kółko – zoom semantyczny
    MouseArea {
        anchors.fill: tilesView
        acceptedButtons: Qt.NoButton
        enabled: !screen.allApps
        onWheel: (wheel) => {
            var d = wheel.angleDelta.y !== 0 ? wheel.angleDelta.y : wheel.angleDelta.x
            if (wheel.modifiers & Qt.ControlModifier) {
                screen.zoomedOut = d < 0
                return
            }
            if (screen.zoomedOut)
                return
            screen.scrollBy(-d)
        }
    }

    // szczypanie dwoma palcami: zoom semantyczny (widok grup)
    PinchHandler {
        id: pinch
        target: null
        enabled: !screen.allApps && !screen.selection
        property real last: 1
        onActiveScaleChanged: last = activeScale
        onActiveChanged: {
            if (active) { last = 1; return }
            if (last < 0.8) screen.zoomedOut = true
            else if (last > 1.25) screen.zoomedOut = false
        }
    }

    // przycisk zoomu semantycznego (prawy dolny róg)
    Rectangle {
        anchors.right: parent.right
        anchors.rightMargin: 40
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 10
        width: 32; height: 32
        visible: !screen.allApps && !screen.selection && !screen.startBar && !screen.customizing
        color: zb.containsMouse ? Qt.rgba(1, 1, 1, 0.2) : Qt.rgba(1, 1, 1, 0.08)
        border.color: Qt.rgba(1, 1, 1, 0.6)
        Text {
            anchors.centerIn: parent
            text: screen.zoomedOut ? "+" : "−"
            color: "white"; font.family: KTheme.font; font.pixelSize: 20
        }
        MouseArea { id: zb; anchors.fill: parent; hoverEnabled: true; onClicked: screen.zoomedOut = !screen.zoomedOut }
    }

    // przycisk „wszystkie aplikacje”
    Item {
        id: arrowArea
        x: screen.margin
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 6
        width: 40; height: 40
        opacity: !screen.allApps && !screen.selection && !screen.startBar && !screen.customizing ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Style.ms(150) } }
        RoundButton { icon: "down"; diameter: 36; onClicked: screen.allApps = true }
    }

    AllApps {
        id: allAppsView
        start: screen
        width: parent.width
        height: parent.height
        y: screen.allApps ? 0 : parent.height
        visible: y < parent.height
        Behavior on y { NumberAnimation { duration: Style.ms(350); easing.type: Easing.OutCubic } }
    }

    AppBar {
        id: appBar
        start: screen
        anchors.left: parent.left
        anchors.right: parent.right
        y: screen.selection || screen.startBar || screen.customizing ? parent.height - height : parent.height
        visible: y < parent.height
        Behavior on y { NumberAnimation { duration: Style.ms(180); easing.type: Easing.OutCubic } }
    }

    PersonalizePane {
        shell: screen.shell
        z: 50
        shown: screen.personalizing
        onCloseRequested: screen.personalizing = false
    }
}
