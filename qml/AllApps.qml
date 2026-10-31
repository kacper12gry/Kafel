import QtQuick
import Kafel.Core

// Widok „Aplikacje”: wszystkie programy alfabetycznie (kolumny przewijane w poziomie) + wyszukiwanie.
Rectangle {
    id: view
    property var start
    property string query: ""

    color: Qt.darker(KTheme.accent, 1.18)

    function clearSearch() { searchInput.text = "" }
    function focusSearch(initial) {
        searchInput.text = initial
        searchInput.forceActiveFocus()
        searchInput.cursorPosition = searchInput.text.length
    }

    // model z nagłówkami liter
    readonly property var entries: {
        var apps = Apps.list(query)
        var out = []
        var last = ""
        for (var i = 0; i < apps.length; ++i) {
            var letter = apps[i].letter
            if (query === "" && letter !== last) {
                out.push({ header: true, letter: letter })
                last = letter
            }
            out.push({ header: false, app: apps[i] })
        }
        return out
    }

    MouseArea { anchors.fill: parent; acceptedButtons: Qt.LeftButton | Qt.RightButton }

    Text {
        x: 120; y: 44
        text: view.query ? "Wyniki" : "Aplikacje"
        color: "white"; font.family: KTheme.font; font.weight: Font.Light; font.pixelSize: 42
    }
    Text {
        x: 330; y: 66
        visible: !view.query
        text: "według nazwy"
        color: Qt.rgba(1, 1, 1, 0.75); font.family: KTheme.font; font.pixelSize: 16
    }

    // pole wyszukiwania
    Rectangle {
        anchors.right: parent.right
        anchors.rightMargin: 40
        y: 50
        width: 300; height: 34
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
                if (text) text = ""
                else view.start.allApps = false
                view.start.forceActiveFocus()
            }
            Keys.onReturnPressed: {
                var first = view.entries.find(e => !e.header)
                if (first) view.start.shell.launch(first.app.appId)
            }
            Keys.onDownPressed: grid.forceActiveFocus()
        }
        Text {
            anchors.left: parent.left; anchors.leftMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            visible: !searchInput.text
            text: "Wyszukaj"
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
        leftMargin: 120
        rightMargin: 120
        flow: GridView.FlowTopToBottom
        cellWidth: 260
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
                color: "white"; font.family: KTheme.font; font.pixelSize: 26; font.weight: Font.Light
            }

            Rectangle {
                visible: !entry.modelData.header
                anchors.fill: parent
                anchors.rightMargin: 14
                color: appArea.containsMouse || (grid.activeFocus && grid.currentIndex === entry.index)
                       ? Qt.rgba(1, 1, 1, 0.15) : "transparent"
                Rectangle {
                    id: iconBox
                    x: 2
                    anchors.verticalCenter: parent.verticalCenter
                    width: 40; height: 40
                    color: entry.modelData.header ? "transparent" : KTheme.tileColor(entry.modelData.app.appId)
                    Image {
                        anchors.centerIn: parent
                        width: 30; height: 30
                        sourceSize: Qt.size(30, 30)
                        source: entry.modelData.header ? "" : "image://icon/" + (entry.modelData.app.icon || "application-x-executable")
                        asynchronous: true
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
                        text: entry.modelData.header ? "" : entry.modelData.app.name
                        color: "white"; font.family: KTheme.font; font.pixelSize: 14
                    }
                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        visible: text !== ""
                        text: entry.modelData.header ? "" : (entry.modelData.app.genericName || "")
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
                            pinMenu.appId = entry.modelData.app.appId
                            var p = mapToItem(view, ev.x, ev.y)
                            pinMenu.x = p.x; pinMenu.y = p.y
                            pinMenu.visible = true
                        } else {
                            view.start.shell.launch(entry.modelData.app.appId)
                        }
                    }
                }
            }
        }

        Keys.onReturnPressed: {
            var e = view.entries[currentIndex]
            if (e && !e.header) view.start.shell.launch(e.app.appId)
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

    Text {
        anchors.centerIn: grid
        visible: view.query !== "" && view.entries.length === 0
        text: "Brak wyników dla „" + view.query + "”"
        color: "white"; font.family: KTheme.font; font.pixelSize: 18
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
        width: 220
        height: 38
        color: "#f2f2f2"
        border.color: "#bbbbbb"
        Text { x: 14; anchors.verticalCenter: parent.verticalCenter; text: "Przypnij do ekranu Start"; font.family: KTheme.font; font.pixelSize: 14; color: "#111" }
        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            onClicked: { view.start.pin(pinMenu.appId); pinMenu.visible = false }
            onExited: pinMenu.visible = false
        }
    }
}
