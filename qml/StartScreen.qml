import QtQuick
import Kafel.Core
import "layout.js" as L

// Pełnoekranowy ekran Start: grupy kafelków przewijane w poziomie, widok wszystkich aplikacji, wyszukiwanie.
FocusScope {
    id: screen

    property var shell
    readonly property bool shown: shell.startOpen
    property bool allApps: false
    property var selection: null          // { g, t }
    property alias tilesRoot: tilesRow

    signal enterAnimation()

    visible: opacity > 0
    enabled: shown
    opacity: shown ? 1 : 0
    scale: shown ? 1 : 1.06
    Behavior on opacity { NumberAnimation { duration: 220 } }
    Behavior on scale { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }

    onShownChanged: {
        if (shown) {
            allApps = false
            selection = null
            tilesView.contentX = -tilesView.leftMargin
            screen.forceActiveFocus()
            screen.enterAnimation()
        } else {
            allAppsView.clearSearch()
            powerMenu.visible = false
        }
    }

    // --- akcje ---
    function activateTile(t) {
        if (t.id.indexOf("live:") === 0) {
            if (t.id === "live:system")
                shell.showDesktop()
            return
        }
        shell.launch(t.id)
    }
    function toggleSelection(g, t) {
        if (selection && selection.g === g && selection.t === t)
            selection = null
        else
            selection = { g: g, t: t }
    }
    function selectedTile() {
        return selection ? shell.groups[selection.g].tiles[selection.t] : null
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
            g.push({ name: "Nowa grupa", tiles: [t] })
        })
    }
    function pin(appId) {
        for (var i = 0; i < shell.groups.length; ++i)
            for (var j = 0; j < shell.groups[i].tiles.length; ++j)
                if (shell.groups[i].tiles[j].id === appId)
                    return
        editGroups(g => {
            if (!g.length) g.push({ name: "Przypięte", tiles: [] })
            g[g.length - 1].tiles.push({ id: appId, size: "medium" })
        })
    }
    function renameGroup(gi, name) {
        editGroups(g => g[gi].name = name)
    }
    // Upuszczenie przeciąganego kafelka: przed kafelkiem pod kursorem, na koniec grupy albo do nowej grupy.
    function dropTile(fromG, fromT, p) {
        var target = null
        for (var gi = 0; gi < groupRepeater.count; ++gi) {
            var grp = groupRepeater.itemAt(gi)
            var local = grp.tileArea.mapFromItem(tilesRow, p.x, p.y)
            if (local.x < -KTheme.gap * 3 || local.x > grp.tileArea.width + KTheme.gap * 3)
                continue
            target = { g: gi, t: grp.tileCount }
            for (var ti = 0; ti < grp.tileCount; ++ti) {
                var it = grp.tileAt(ti)
                if (gi === fromG && ti === fromT)
                    continue
                if (local.x >= it.homeX && local.x < it.homeX + it.width && local.y >= it.homeY && local.y < it.homeY + it.height) {
                    target.t = ti
                    break
                }
            }
            break
        }
        var lastGroup = groupRepeater.itemAt(groupRepeater.count - 1)
        if (!target && lastGroup && p.x > lastGroup.x + lastGroup.width)
            target = { g: -1, t: 0 }
        selection = null
        editGroups(g => {
            if (!target) return
            var t = g[fromG].tiles.splice(fromT, 1)[0]
            if (target.g === -1) {
                g.push({ name: "Nowa grupa", tiles: [t] })
                return
            }
            var idx = target.t
            if (target.g === fromG && fromT < idx) idx -= 1
            g[target.g].tiles.splice(idx, 0, t)
        })
    }
    function openSearch() {
        shell.startOpen = true
        allApps = true
        allAppsView.focusSearch("")
    }

    Keys.onPressed: (ev) => {
        if (ev.key === Qt.Key_Escape) {
            if (selection) selection = null
            else if (allApps) allApps = false
            else shell.startOpen = false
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
        color: KTheme.accent
    }
    Wallpaper {
        anchors.fill: parent
        visible: screen.shell.settings.startBackground === 3
    }
    Canvas {
        id: pattern
        anchors.fill: parent
        opacity: 0.18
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
        onClicked: {
            if (screen.selection) screen.selection = null
            else if (screen.shell.windows.length) screen.shell.startOpen = false
        }
    }

    // --- nagłówek ---
    Text {
        x: 120; y: 44
        text: "Start"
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
                text: SysInfo.fullName
                color: "white"; font.family: KTheme.font; font.pixelSize: 20; font.weight: Font.Light
            }
            Text {
                anchors.right: parent.right
                text: SysInfo.hostName
                color: Qt.rgba(1, 1, 1, 0.7); font.family: KTheme.font; font.pixelSize: 11
            }
        }
        Rectangle {
            width: 40; height: 40
            color: KTheme.accentDark
            CharmIcon { anchors.centerIn: parent; width: 26; height: 26; name: "user" }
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

    Rectangle {
        id: powerMenu
        visible: false
        z: 10
        anchors.right: parent.right
        anchors.rightMargin: 94
        y: 92
        width: 200
        height: powerCol.height + 8
        color: "#f2f2f2"
        border.color: "#bbbbbb"
        Column {
            id: powerCol
            y: 4
            width: parent.width
            Repeater {
                model: [["suspend", "Uśpij"], ["poweroff", "Zamknij"], ["reboot", "Uruchom ponownie"], ["logout", "Wyloguj"]]
                Rectangle {
                    required property var modelData
                    width: powerCol.width; height: 34
                    color: pm.containsMouse ? "#dddddd" : "transparent"
                    Text { x: 14; anchors.verticalCenter: parent.verticalCenter; text: parent.modelData[1]; font.family: KTheme.font; font.pixelSize: 14; color: "#111" }
                    MouseArea { id: pm; anchors.fill: parent; hoverEnabled: true; onClicked: Launcher.power(parent.modelData[0]) }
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
        contentWidth: tilesRow.width
        contentHeight: height
        flickableDirection: Flickable.HorizontalFlick
        boundsBehavior: Flickable.StopAtBounds
        opacity: screen.allApps ? 0 : 1
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 200 } }

        readonly property int maxRows: Math.max(4, Math.floor((height - 34 + KTheme.gap) / (KTheme.unit + KTheme.gap)))

        Row {
            id: tilesRow
            spacing: 56
            height: tilesView.height

            Repeater {
                id: groupRepeater
                model: screen.shell.groups

                delegate: Column {
                    id: group
                    required property var modelData
                    required property int index
                    readonly property var packed: L.pack(modelData.tiles, tilesView.maxRows, 6)
                    readonly property int tileCount: modelData.tiles.length
                    property alias tileArea: area
                    function tileAt(i) { return tileRepeater.itemAt(i) }
                    spacing: 10

                    TextInput {
                        id: groupName
                        width: Math.max(area.width, 120)
                        height: 24
                        text: group.modelData.name
                        color: "white"
                        font.family: KTheme.font
                        font.pixelSize: 16
                        selectByMouse: true
                        onEditingFinished: if (text !== group.modelData.name) screen.renameGroup(group.index, text)
                    }

                    Item {
                        id: area
                        width: KTheme.span(Math.max(group.packed.width, 2))
                        height: tilesView.height - 34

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
                                readonly property var pos: group.packed.positions[index]
                                homeX: pos.x * (KTheme.unit + KTheme.gap)
                                homeY: pos.y * (KTheme.unit + KTheme.gap)
                                x: homeX
                                y: homeY
                                enterDelay: Math.min(500, (group.x + homeX) * 0.35)
                                Connections {
                                    target: screen
                                    function onEnterAnimation() { playEnter() }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    // kółko myszy przewija w poziomie
    MouseArea {
        anchors.fill: tilesView
        acceptedButtons: Qt.NoButton
        enabled: !screen.allApps
        onWheel: (wheel) => {
            var d = wheel.angleDelta.y !== 0 ? wheel.angleDelta.y : wheel.angleDelta.x
            var maxX = tilesView.contentWidth - tilesView.width + tilesView.rightMargin
            tilesView.contentX = Math.max(-tilesView.leftMargin, Math.min(maxX, tilesView.contentX - d))
        }
    }

    // przycisk „wszystkie aplikacje”
    Item {
        id: arrowArea
        x: 120
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 24
        width: 40; height: 40
        opacity: !screen.allApps && !screen.selection ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 150 } }
        RoundButton { icon: "down"; diameter: 36; onClicked: screen.allApps = true }
    }

    AllApps {
        id: allAppsView
        start: screen
        width: parent.width
        height: parent.height
        y: screen.allApps ? 0 : parent.height
        visible: y < parent.height
        Behavior on y { NumberAnimation { duration: 350; easing.type: Easing.OutCubic } }
    }

    AppBar {
        id: appBar
        start: screen
        anchors.left: parent.left
        anchors.right: parent.right
        y: screen.selection ? parent.height - height : parent.height
        visible: y < parent.height
        Behavior on y { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
    }
}
