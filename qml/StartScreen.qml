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
    property var dragInfo: null           // przeciąganie: { g, t, toG, toT } (toG = -1: nowa grupa)
    property Item dragItem: null
    property var kbFocus: null            // fokus klawiatury: { g, t }
    property bool zoomedOut: false        // zoom semantyczny (widok grup)
    property bool startBar: false         // dolny pasek ekranu Start (prawy przycisk w puste miejsce)
    property bool customizing: false      // tryb „Dostosuj”: nazwy grup do edycji, klik zaznacza kafelek
    property bool personalizing: false    // panel personalizacji
    property alias tilesRoot: tilesRow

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
            tilesView.contentX = -tilesView.leftMargin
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
    function editGroups(fn) {
        var g = L.clone(shell.groups)
        fn(g)
        g = g.filter(x => x.tiles.length > 0)
        shell.setGroups(g)
    }
    function unpinSelected() {
        var s = selection
        selection = null
        editGroups(g => g[s.g].tiles.splice(s.t, 1))
    }
    function resizeSelected(size) {
        var s = selection
        editGroups(g => g[s.g].tiles[s.t].size = size)
    }
    function moveSelectedToNewGroup() {
        var s = selection
        selection = null
        editGroups(g => {
            var t = g[s.g].tiles.splice(s.t, 1)[0]
            g.push({ name: qsTr("Nowa grupa"), tiles: [t] })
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
    // Lista kafelków grupy w podglądzie: bez przeciąganego, z miejscem docelowym (ref = -1).
    function previewTiles(g, tiles) {
        var d = dragInfo
        var out = []
        for (var i = 0; i < tiles.length; ++i)
            if (!(d && d.g === g && d.t === i))
                out.push({ size: tiles[i].size, ref: i })
        if (d && d.toG === g)
            out.splice(Math.min(d.toT, out.length), 0, { size: shell.groups[d.g].tiles[d.t].size, ref: -1 })
        return out
    }
    function beginDrag(item, g, t) {
        selection = null
        dragItem = item
        dragInfo = { g: g, t: t, toG: g, toT: t }
    }
    function updateDrag() {
        if (!dragInfo || !dragItem)
            return
        var p = dragItem.mapToItem(tilesRow, dragItem.width / 2, dragItem.height / 2)
        var d = dragInfo
        for (var gi = 0; gi < groupRepeater.count; ++gi) {
            var grp = groupRepeater.itemAt(gi)
            var local = grp.tileArea.mapFromItem(tilesRow, p.x, p.y)
            if (local.x < -KTheme.gap * 4 || local.x > grp.tileArea.width + KTheme.gap * 4)
                continue
            // nad obrysem miejsca docelowego – bez zmian (inaczej podgląd by migotał)
            var ph = grp.placeholderRect
            if (ph && local.x >= ph.x && local.x < ph.x + ph.width && local.y >= ph.y && local.y < ph.y + ph.height)
                return
            var n = 0, target = -1
            for (var ti = 0; ti < grp.tileCount; ++ti) {
                if (d.g === gi && d.t === ti)
                    continue
                var it = grp.tileAt(ti)
                if (it && local.x >= it.slotX && local.x < it.slotX + it.width && local.y >= it.slotY && local.y < it.slotY + it.height) {
                    target = n
                    break
                }
                ++n
            }
            setDragTarget(gi, target >= 0 ? target : n)
            return
        }
        var last = groupRepeater.itemAt(groupRepeater.count - 1)
        if (last && p.x > last.x + last.width + KTheme.gap * 4)
            setDragTarget(-1, 0)
    }
    function setDragTarget(g, t) {
        if (dragInfo.toG !== g || dragInfo.toT !== t)
            dragInfo = { g: dragInfo.g, t: dragInfo.t, toG: g, toT: t }
    }
    function endDrag() {
        var d = dragInfo
        dragItem.settle()                 // miejsce mogło się nie zmienić – wtedy lista kafelków nie powstaje od nowa
        dragInfo = null
        dragItem = null
        editGroups(g => {
            if (!d || (d.toG === d.g && d.toT === d.t))
                return
            var t = g[d.g].tiles.splice(d.t, 1)[0]
            if (d.toG === -1)
                g.push({ name: qsTr("Nowa grupa"), tiles: [t] })
            else
                g[d.toG].tiles.splice(d.toT, 0, t)
        })
    }
    // Start zniknął w trakcie (Super, okno z hasłem): kafelek wraca na miejsce
    function cancelDrag() {
        if (dragInfo) dragInfo = { g: dragInfo.g, t: dragInfo.t, toG: dragInfo.g, toT: dragInfo.t }
        endDrag()
    }
    // przewijanie przy krawędzi podczas przeciągania
    Timer {
        interval: 16
        repeat: true
        running: screen.dragInfo !== null
        onTriggered: {
            var p = screen.dragItem.mapToItem(tilesView, screen.dragItem.width / 2, 0)
            var d = p.x < 90 ? -14 : p.x > tilesView.width - 90 ? 14 : 0
            if (!d) return
            var maxX = Math.max(-tilesView.leftMargin, tilesView.contentWidth - tilesView.width + tilesView.rightMargin + 400)
            var nx = Math.max(-tilesView.leftMargin, Math.min(maxX, tilesView.contentX + d))
            screen.dragItem.x += nx - tilesView.contentX
            tilesView.contentX = nx
            screen.updateDrag()
        }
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
        var p = it.mapToItem(tilesView.contentItem, 0, 0)
        if (p.x - tilesView.contentX < 40)
            tilesView.contentX = Math.max(-tilesView.leftMargin, p.x - 120)
        else if (p.x + it.width - tilesView.contentX > tilesView.width - 40)
            tilesView.contentX = p.x + it.width - tilesView.width + 120
    }

    // --- zoom semantyczny ---
    readonly property real zoomScale: zoomedOut ? Math.min(0.5, (tilesView.width - 240) / Math.max(1, tilesRow.width)) : 1
    function zoomInTo(gi) {
        zoomedOut = false
        var grp = groupRepeater.itemAt(gi)
        if (grp)
            tilesView.contentX = Math.max(-tilesView.leftMargin,
                                          Math.min(grp.x - 0, tilesRow.width - tilesView.width + tilesView.rightMargin))
    }

    readonly property alias searchText: allAppsView.query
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
        x: 120; y: 44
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
        y: 130
        width: parent.width
        height: parent.height - y - 70
        leftMargin: 120
        rightMargin: 120
        contentWidth: tilesRow.width * screen.zoomScale + (screen.dragInfo ? 400 : 0)
        contentHeight: height
        flickableDirection: Flickable.HorizontalFlick
        boundsBehavior: Flickable.StopAtBounds
        interactive: !screen.dragInfo
        opacity: screen.allApps ? 0 : 1
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Style.ms(200) } }

        readonly property int maxRows: Math.max(4, Math.floor((height - 34 + KTheme.gap) / (KTheme.unit + KTheme.gap)))

        Row {
            id: tilesRow
            spacing: 56
            height: tilesView.height
            y: (tilesView.height - height * screen.zoomScale) / 2 * (screen.zoomedOut ? 1 : 0)
            transform: Scale { xScale: screen.zoomScale; yScale: screen.zoomScale }
            Behavior on y { NumberAnimation { duration: Style.ms(250); easing.type: Easing.OutCubic } }

            Repeater {
                id: groupRepeater
                model: screen.shell.groups

                delegate: Item {
                    id: group
                    required property var modelData
                    required property int index
                    readonly property var preview: screen.previewTiles(index, modelData.tiles)
                    readonly property var packed: L.pack(preview, tilesView.maxRows, 6)
                    readonly property int tileCount: modelData.tiles.length
                    readonly property real step: KTheme.unit + KTheme.gap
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
                                               KTheme.span(s.w), KTheme.span(s.h))
                            }
                        return null
                    }

                    width: area.width
                    height: tilesView.height

                    TextInput {
                        id: groupName
                        width: Math.max(area.width, 120)
                        height: 24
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

                    Item {
                        id: area
                        y: 34
                        width: KTheme.span(Math.max(group.packed.width, 2))
                        height: tilesView.height - 34
                        Behavior on width { enabled: screen.dragInfo !== null; NumberAnimation { duration: Style.ms(180) } }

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
                width: 200
                height: tilesView.height
                visible: screen.dragInfo !== null
                Rectangle {
                    y: 34
                    width: 6
                    height: KTheme.span(4)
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
            var maxX = tilesView.contentWidth - tilesView.width + tilesView.rightMargin
            tilesView.contentX = Math.max(-tilesView.leftMargin, Math.min(maxX, tilesView.contentX - d))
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
        anchors.bottomMargin: 30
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
        x: 120
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 24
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
