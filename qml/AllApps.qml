import QtQuick
import Kafel.Core
import Kafel.Ui

// Widok „Aplikacje”: wszystkie programy alfabetycznie (kolumny przewijane w poziomie) + wyszukiwanie.
// Wyniki wyszukiwania w grupach: obliczenie (kalkulator), aplikacje, ustawienia, pliki, polecenie (Search).
Rectangle {
    id: view
    property var start
    property string query: ""
    property string sortMode: "name"     // name | category
    readonly property int margin: start.margin
    readonly property bool narrow: width < 760      // sortowanie pod tytułem, krótsze pole wyszukiwania

    // główne kategorie freedesktop -> nazwy grup
    function categoryOf(app) {
        var map = [
            ["AudioVideo", qsTr("Multimedia")], ["Audio", qsTr("Multimedia")], ["Video", qsTr("Multimedia")],
            ["Development", qsTr("Programowanie")], ["Education", qsTr("Edukacja")], ["Game", qsTr("Gry")],
            ["Graphics", qsTr("Grafika")], ["Network", "Internet"], ["Office", qsTr("Biuro")],
            ["Science", qsTr("Nauka")], ["Settings", qsTr("Ustawienia")], ["System", "System"], ["Utility", qsTr("Akcesoria")]
        ]
        for (var i = 0; i < map.length; ++i)
            if (app.categories.indexOf(map[i][0]) >= 0)
                return map[i][1]
        return qsTr("Inne")
    }

    color: Qt.darker(KTheme.accent, 1.18)

    function clearSearch() { searchInput.text = "" }
    // otwarte menu (sortowanie, przypinanie) – Esc i klik obok najpierw zamykają je
    function closeMenus() {
        var was = sortMenu.visible || pinMenu.visible
        sortMenu.visible = false; pinMenu.visible = false
        return was
    }
    // nazwa z wyróżnionym dopasowaniem (pogrubione litery z zapytania)
    function highlighted(app) {
        function esc(s) { return s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;") }
        if (!query || app.matchStart === undefined || app.matchStart < 0) return esc(app.name)
        var a = app.matchStart, b = a + app.matchLength
        return esc(app.name.substring(0, a)) + "<b>" + esc(app.name.substring(a, b)) + "</b>" + esc(app.name.substring(b))
    }
    // indeks pierwszego wyniku (bez nagłówków) – to on działa po Enter w polu wyszukiwania
    readonly property int firstAppIndex: entries.findIndex(e => !e.header)
    // dla czytnika ekranu (Narrator): pozycja pod strzałkami albo to, co uruchomi Enter
    function entryText(e) { return !e ? "" : e.kind === "app" ? e.app.name : e.title + (e.detail ? ", " + e.detail : "") }
    readonly property string spoken: grid.activeFocus ? entryText(entries[grid.currentIndex]) || (entries[grid.currentIndex] || {}).letter || ""
                                     : query === "" ? qsTr("Wszystkie aplikacje. Wpisz, czego szukasz.")
                                     : firstAppIndex < 0 ? qsTr("Brak wyników dla „%1”").arg(query)
                                     : entryText(entries[firstAppIndex]) + ", " + qsTr("%n wynik", "", entries.filter(e => !e.header).length)
    // Wynik: uruchom aplikację, otwórz stronę Ustawień albo plik, skopiuj wynik obliczenia, wykonaj polecenie
    function activate(e, fromItem) {
        if (!e || e.header) return
        var sh = start.shell
        switch (e.kind) {
        case "app": sh.launch(e.app.appId, fromItem); break
        case "setting": sh.openSettings(e.page); break
        case "file": Launcher.openFile(e.path); sh.startOpen = false; break
        case "command": Launcher.run(e.command); sh.startOpen = false; break
        case "calc":
            Clipboard.addText(e.value)
            if (Clipboard.entries.length) Clipboard.activate(Clipboard.entries[0].id)
            sh.toast(qsTr("Skopiowano wynik"), e.value)
            break
        }
    }
    // Po zamknięciu widoku fokus nie może zostać w ukrytym polu/siatce – inaczej kolejne litery z klawiatury
    // wpadają do niewidocznego pola wyszukiwania, a ekran Start nie przełącza się na wyniki.
    function releaseFocus() {
        searchInput.focus = false
        grid.focus = false
    }
    onVisibleChanged: if (!visible) releaseFocus()
    function focusSearch(initial) {
        searchInput.text = initial
        searchInput.forceActiveFocus()
        searchInput.cursorPosition = searchInput.text.length
    }

    // model z nagłówkami (litery albo kategorie)
    readonly property var entries: {
        var apps = Apps.list(query, start.shell.settings.usage || {})
        var out = []
        if (query !== "") {
            var c = Search.calculate(query)
            if (c.ok) {
                out.push({ header: true, letter: qsTr("Wynik") })
                out.push({ header: false, kind: "calc", title: "= " + c.text, detail: qsTr("Enter – kopiuj do schowka"), value: c.text, vector: "calculator" })
            }
            if (apps.length) out.push({ header: true, letter: qsTr("Aplikacje") })
            for (var k = 0; k < apps.length; ++k)
                out.push({ header: false, kind: "app", app: apps[k] })
            var st = Search.settings(query)
            if (st.length) out.push({ header: true, letter: qsTr("Ustawienia") })
            for (var s2 = 0; s2 < st.length; ++s2)
                out.push({ header: false, kind: "setting", title: st[s2].title, detail: qsTr("Ustawienia → ") + st[s2].detail, page: st[s2].page, vector: st[s2].icon })
            var dep = Search.fileCount        // wyniki odświeżają się, gdy indeks plików się zbuduje
            var fl = Search.files(query, 8)
            if (fl.length) out.push({ header: true, letter: qsTr("Pliki") })
            for (var f2 = 0; f2 < fl.length; ++f2)
                out.push({ header: false, kind: "file", title: fl[f2].name, detail: fl[f2].dir, path: fl[f2].path, icon: fl[f2].icon, fallbackIcon: fl[f2].fallbackIcon })
            var cmd = Search.command(query)
            if (cmd) {
                out.push({ header: true, letter: qsTr("Polecenie") })
                out.push({ header: false, kind: "command", title: query.trim(), detail: qsTr("Uruchom polecenie"), command: query.trim(), vector: "autostart" })
            }
            return out
        }
        if (sortMode === "category") {
            var groups = {}
            for (var i = 0; i < apps.length; ++i) {
                var c = categoryOf(apps[i])
                if (!groups[c]) groups[c] = []
                groups[c].push(apps[i])
            }
            var names = Object.keys(groups).sort((a, b) => a === qsTr("Inne") ? 1 : b === qsTr("Inne") ? -1 : a.localeCompare(b))
            for (var n = 0; n < names.length; ++n) {
                out.push({ header: true, letter: names[n] })
                for (var j = 0; j < groups[names[n]].length; ++j)
                    out.push({ header: false, kind: "app", app: groups[names[n]][j] })
            }
            return out
        }
        // najczęściej używane (z liczników uruchomień)
        var usage = start.shell.settings.usage || {}
        var frequent = Object.keys(usage).filter(id => Apps.contains(id))
                                         .sort((a, b) => usage[b] - usage[a]).slice(0, 5)
        if (frequent.length) {
            out.push({ header: true, letter: qsTr("Najczęściej używane") })
            for (var f = 0; f < frequent.length; ++f)
                out.push({ header: false, kind: "app", app: Apps.get(frequent[f]) })
        }
        var last = ""
        for (var a = 0; a < apps.length; ++a) {
            var letter = apps[a].letter
            if (letter !== last) {
                out.push({ header: true, letter: letter })
                last = letter
            }
            out.push({ header: false, kind: "app", app: apps[a] })
        }
        return out
    }

    MouseArea { anchors.fill: parent; acceptedButtons: Qt.LeftButton | Qt.RightButton; onClicked: view.closeMenus() }

    Text {
        x: view.margin; y: 44
        text: view.query ? qsTr("Wyniki") : qsTr("Aplikacje")
        color: "white"; font.family: KTheme.font; font.weight: Font.Light; font.pixelSize: 42
    }
    // wybór sortowania
    Item {
        id: sortSelector
        x: view.margin + (view.narrow ? 0 : 210); y: view.narrow ? 98 : 62
        width: sortText.implicitWidth + 24
        height: 28
        visible: !view.query
        Rectangle { anchors.fill: parent; color: sortArea.containsMouse ? Qt.rgba(1, 1, 1, 0.12) : "transparent" }
        Text {
            id: sortText
            x: 4
            anchors.verticalCenter: parent.verticalCenter
            text: (view.sortMode === "name" ? qsTr("według nazwy") : qsTr("według kategorii")) + "  ▾"
            color: Qt.rgba(1, 1, 1, 0.85); font.family: KTheme.font; font.pixelSize: 16
        }
        MouseArea { id: sortArea; anchors.fill: parent; hoverEnabled: true; onClicked: sortMenu.visible = !sortMenu.visible }
    }
    Rectangle {
        id: sortMenu
        visible: false
        z: 20
        x: sortSelector.x
        y: sortSelector.y + sortSelector.height + 4
        width: 200
        height: sortCol.height + 8
        color: KTheme.surface
        border.color: KTheme.outline
        Column {
            id: sortCol
            y: 4
            width: parent.width
            Repeater {
                model: [["name", qsTr("według nazwy")], ["category", qsTr("według kategorii")]]
                Rectangle {
                    required property var modelData
                    width: sortCol.width; height: 32
                    color: sma.containsMouse ? KTheme.hover : "transparent"
                    Text {
                        x: 14; anchors.verticalCenter: parent.verticalCenter
                        text: (view.sortMode === parent.modelData[0] ? "✓  " : "    ") + parent.modelData[1]
                        font.family: KTheme.font; font.pixelSize: 14; color: KTheme.text
                    }
                    MouseArea {
                        id: sma
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: { view.sortMode = parent.modelData[0]; sortMenu.visible = false; grid.contentX = -grid.leftMargin }
                    }
                }
            }
        }
    }

    // pole wyszukiwania
    Rectangle {
        anchors.right: parent.right
        anchors.rightMargin: Math.min(40, view.margin)
        y: 50
        width: Math.max(120, Math.min(300, view.width - 2 * view.margin - 200)); height: 34
        color: "white"
        border.color: searchInput.activeFocus ? KTheme.accentLight : "#cccccc"
        border.width: 2
        TextInput {
            id: searchInput
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 34
            verticalAlignment: TextInput.AlignVCenter
            font.family: KTheme.font
            font.pixelSize: 15
            color: "#111"
            clip: true
            onTextChanged: view.query = text
            Keys.onEscapePressed: {
                if (view.closeMenus()) return
                if (text) text = ""
                else view.start.allApps = false
                view.start.forceActiveFocus()
            }
            function launchFirst() {
                view.activate(view.entries[view.firstAppIndex], grid.itemAtIndex(view.firstAppIndex))
            }
            Keys.onReturnPressed: launchFirst()
            Keys.onEnterPressed: launchFirst()
            Keys.onDownPressed: {
                if (view.firstAppIndex < 0) return
                grid.currentIndex = view.firstAppIndex
                grid.forceActiveFocus()
            }
        }
        Text {
            anchors.left: parent.left; anchors.leftMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            visible: !searchInput.text
            text: qsTr("Wyszukaj")
            color: "#888"; font.family: KTheme.font; font.pixelSize: 15
        }
        CharmIcon {
            anchors.right: parent.right; anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            width: 18; height: 18
            name: "search"
            color: "#555"
        }
    }

    GridView {
        id: grid
        x: 0
        y: 130
        width: parent.width
        height: parent.height - y - 80
        leftMargin: view.margin
        rightMargin: view.margin
        flow: GridView.FlowTopToBottom
        // ekran pionowy: tyle całych kolumn, ile wejdzie
        cellWidth: width < view.height ? Math.floor((width - 2 * view.margin) / Math.max(1, Math.floor((width - 2 * view.margin) / 230))) : 260
        cellHeight: 52
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: view.entries
        keyNavigationEnabled: true
        highlightFollowsCurrentItem: true

        delegate: Item {
            id: entry
            required property var modelData
            required property int index
            width: grid.cellWidth
            height: grid.cellHeight

            Text {
                visible: entry.modelData.header
                anchors.verticalCenter: parent.verticalCenter
                text: entry.modelData.header ? entry.modelData.letter : ""
                color: "white"; font.family: KTheme.font; font.weight: Font.Light
                font.pixelSize: text.length > 14 ? 17 : text.length > 2 ? 22 : 26
                width: grid.cellWidth - 10
                elide: Text.ElideRight
            }

            Rectangle {
                visible: !entry.modelData.header
                anchors.fill: parent
                anchors.rightMargin: 14
                // pierwszy wynik podświetlony, gdy fokus jest w polu wyszukiwania: to on uruchomi się po Enter
                readonly property bool isDefault: view.query !== "" && searchInput.activeFocus && entry.index === view.firstAppIndex
                color: appArea.containsMouse || (grid.activeFocus && grid.currentIndex === entry.index)
                       ? Qt.rgba(1, 1, 1, 0.15) : isDefault ? Qt.rgba(1, 1, 1, 0.1) : "transparent"
                border.width: isDefault ? 1 : 0
                border.color: Qt.rgba(1, 1, 1, 0.45)
                Behavior on color { ColorAnimation { duration: Style.ms(90) } }
                readonly property bool isApp: entry.modelData.kind === "app"
                Rectangle {
                    id: iconBox
                    x: 2
                    anchors.verticalCenter: parent.verticalCenter
                    width: 40; height: 40
                    color: entry.modelData.header ? "transparent"
                         : parent.isApp ? (Apps.iconColor(entry.modelData.app.icon || "") || KTheme.tileColor(entry.modelData.app.appId))
                         : entry.modelData.kind === "file" ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(1, 1, 1, 0.2)
                    Image {
                        visible: !entry.modelData.vector
                        anchors.centerIn: parent
                        width: 30; height: 30
                        sourceSize: Qt.size(30, 30)
                        source: entry.modelData.header || entry.modelData.vector ? ""
                              : parent.parent.isApp ? KTheme.icon(entry.modelData.app.icon || "application-x-executable")
                              : KTheme.icon(entry.modelData.icon || entry.modelData.fallbackIcon || "text-x-generic")
                    }
                    Icon {
                        visible: !!entry.modelData.vector
                        anchors.centerIn: parent
                        name: entry.modelData.vector || "info"
                        size: 24; color: "white"
                    }
                }
                Column {
                    anchors.left: iconBox.right
                    anchors.leftMargin: 10
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        text: entry.modelData.header ? "" : parent.parent.isApp ? view.highlighted(entry.modelData.app)
                              : entry.modelData.title.replace(/&/g, "&amp;").replace(/</g, "&lt;")
                        textFormat: Text.StyledText
                        font.bold: entry.modelData.kind === "calc"
                        color: "white"; font.family: KTheme.font; font.pixelSize: 14
                    }
                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        visible: text !== ""
                        textFormat: Text.PlainText
                        text: entry.modelData.header ? "" : parent.parent.isApp ? (entry.modelData.app.genericName || "") : (entry.modelData.detail || "")
                        color: Qt.rgba(1, 1, 1, 0.65); font.family: KTheme.font; font.pixelSize: 11
                    }
                }
                MouseArea {
                    id: appArea
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: (ev) => {
                        if (ev.button === Qt.RightButton) {
                            if (entry.modelData.kind !== "app") return
                            pinMenu.appId = entry.modelData.app.appId
                            var p = mapToItem(view, ev.x, ev.y)
                            pinMenu.x = Math.max(0, Math.min(p.x, view.width - pinMenu.width))
                            pinMenu.y = Math.max(0, Math.min(p.y, view.height - pinMenu.height))
                            pinMenu.visible = true
                        } else {
                            view.activate(entry.modelData, iconBox)
                        }
                    }
                }
            }
        }

        function launchCurrent() { view.activate(view.entries[currentIndex], currentItem) }
        Keys.onReturnPressed: launchCurrent()
        Keys.onEnterPressed: launchCurrent()
        // w górę z pierwszej pozycji: z powrotem do pola wyszukiwania
        Keys.onUpPressed: {
            if (currentIndex <= Math.max(0, view.firstAppIndex)) searchInput.forceActiveFocus()
            else moveCurrentIndexUp()
        }
    }
    MouseArea {
        anchors.fill: grid
        acceptedButtons: Qt.NoButton
        onWheel: (wheel) => {
            var d = wheel.angleDelta.y !== 0 ? wheel.angleDelta.y : wheel.angleDelta.x
            var maxX = Math.max(-grid.leftMargin, grid.contentWidth - grid.width + grid.rightMargin)
            grid.contentX = Math.max(-grid.leftMargin, Math.min(maxX, grid.contentX - d))
        }
    }

    Column {
        anchors.centerIn: grid
        visible: view.query !== "" && view.entries.length === 0
        spacing: 6
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            textFormat: Text.PlainText
            text: qsTr("Brak wyników dla „%1”").arg(view.query)
            color: "white"; font.family: KTheme.font; font.pixelSize: 18
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Szukam w programach, ustawieniach i plikach w katalogu domowym") + (Search.indexing ? " " + qsTr("(indeksowanie plików…)") : "")
            color: Qt.rgba(1, 1, 1, 0.65); font.family: KTheme.font; font.pixelSize: 13
        }
    }
    // podpowiedź pod wynikami
    Text {
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 33
        anchors.left: parent.left; anchors.leftMargin: 176
        visible: view.query !== "" && view.firstAppIndex >= 0
        text: qsTr("Enter – pierwszy wynik   ·   ↓ – wybierz z listy   ·   Esc – wyczyść   ·   działania: 2+2*3, sqrt(2), 15%")
        color: Qt.rgba(1, 1, 1, 0.6); font.family: KTheme.font; font.pixelSize: 12
    }

    RoundButton {
        x: 120
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 24
        icon: "up"
        diameter: 36
        onClicked: { view.start.allApps = false; view.clearSearch(); view.start.forceActiveFocus() }
    }

    // menu kontekstowe „Przypnij”
    Rectangle {
        id: pinMenu
        property string appId
        visible: false
        width: 240
        height: 76
        color: KTheme.surface
        border.color: KTheme.outline
        MouseArea { anchors.fill: parent; hoverEnabled: true; onExited: pinMenu.visible = false }
        Column {
            anchors.fill: parent
            Repeater {
                model: [ { label: qsTr("Przypnij do ekranu Start"), task: false },
                         { label: view.start.shell.isTaskPinned(pinMenu.appId) ? qsTr("Odepnij od paska zadań") : qsTr("Przypnij do paska zadań"), task: true } ]
                delegate: Rectangle {
                    required property var modelData
                    width: pinMenu.width; height: 38
                    color: pa.containsMouse ? KTheme.hover : "transparent"
                    Text { x: 14; anchors.verticalCenter: parent.verticalCenter; text: parent.modelData.label; font.family: KTheme.font; font.pixelSize: 14; color: KTheme.text }
                    MouseArea {
                        id: pa
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: {
                            if (parent.modelData.task) {
                                var sh = view.start.shell
                                sh.isTaskPinned(pinMenu.appId) ? sh.unpinFromTaskbar(pinMenu.appId) : sh.pinToTaskbar(pinMenu.appId)
                            } else {
                                view.start.pin(pinMenu.appId)
                            }
                            pinMenu.visible = false
                        }
                    }
                }
            }
        }
    }
}
