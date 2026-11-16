import QtQuick
import QtQuick.Controls.Basic
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Klawiatura"

    property var layouts: SystemConfig.layouts()
    property string toggle: SystemConfig.layoutToggle
    property bool adding: false
    property string pickLayout: ""
    property string pickVariant: ""
    readonly property var allLayouts: Backend.allLayouts()

    Connections { target: SystemConfig; function onKeyboardChanged() { page.layouts = SystemConfig.layouts(); page.toggle = SystemConfig.layoutToggle } }

    function apply(list, tog) { SystemConfig.setKeyboard(list, tog) }
    function move(i, d) {
        var l = layouts.slice(); var j = i + d
        if (j < 0 || j >= l.length) return
        var t = l[i]; l[i] = l[j]; l[j] = t
        apply(l, toggle)
    }
    function remove(i) {
        if (layouts.length < 2) return
        var l = layouts.slice(); l.splice(i, 1); apply(l, toggle)
    }
    function addPicked() {
        if (!pickLayout) return
        var l = layouts.slice(); l.push({ layout: pickLayout, variant: pickVariant })
        apply(l, toggle)
        adding = false; pickLayout = ""; pickVariant = ""; search.text = ""
    }

    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Układy zmieniają się od razu we wszystkich aplikacjach. Pierwszy na liście jest domyślny."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14
    }

    // --- aktywne układy ---
    Text { text: "Aktywne układy"; color: Theme.text; font.family: Theme.font; font.pixelSize: 18 }
    Column {
        width: parent.width; spacing: 1
        Repeater {
            model: page.layouts
            Rectangle {
                id: row
                required property var modelData
                required property int index
                width: parent.width; height: 52
                color: Theme.panel; border.color: Theme.line
                Rectangle {
                    x: 12; anchors.verticalCenter: parent.verticalCenter; width: 40; height: 28; color: Theme.accent
                    Text { anchors.centerIn: parent; text: row.modelData.layout.toUpperCase(); color: "white"; font.family: Theme.font; font.pixelSize: 13; font.bold: true }
                }
                Text {
                    x: 66; width: parent.width - 66 - 190; anchors.verticalCenter: parent.verticalCenter
                    elide: Text.ElideRight
                    text: Backend.layoutName(row.modelData.layout, row.modelData.variant || "")
                    color: Theme.text; font.family: Theme.font; font.pixelSize: 15
                }
                Row {
                    anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter; spacing: 4
                    SButton { text: "↑"; enabled: row.index > 0; onClicked: page.move(row.index, -1) }
                    SButton { text: "↓"; enabled: row.index < page.layouts.length - 1; onClicked: page.move(row.index, 1) }
                    SButton { text: "Usuń"; enabled: page.layouts.length > 1; onClicked: page.remove(row.index) }
                }
            }
        }
    }
    SButton { text: page.adding ? "Anuluj" : "+ Dodaj układ"; onClicked: { page.adding = !page.adding; page.pickLayout = ""; page.pickVariant = "" } }

    // --- wybór nowego układu ---
    Rectangle {
        visible: page.adding
        width: parent.width; height: visible ? 360 : 0
        color: Theme.panel; border.color: Theme.line
        TextField {
            id: search
            x: 12; y: 12; width: parent.width - 24; height: 36
            placeholderText: "Szukaj układu (np. polski, niemiecki, us)"
            color: Theme.text; placeholderTextColor: Theme.subtext
            font.family: Theme.font; font.pixelSize: 14
            background: Rectangle { color: Theme.bg; border.color: Theme.line }
        }
        ListView {
            id: layoutList
            x: 12; y: 56; width: (parent.width - 36) / 2; height: parent.height - 68
            clip: true
            ScrollBar.vertical: SScrollBar {}
            model: {
                var q = search.text.toLowerCase(), out = []
                for (var i = 0; i < page.allLayouts.length; ++i) {
                    var e = page.allLayouts[i]
                    if (!q || e.name.toLowerCase().indexOf(q) >= 0 || e.code.indexOf(q) >= 0) out.push(e)
                }
                return out
            }
            delegate: Rectangle {
                required property var modelData
                width: ListView.view.width; height: 32
                color: page.pickLayout === modelData.code ? Theme.accent : lma.containsMouse ? Theme.hover : "transparent"
                Text { x: 8; width: parent.width - 16; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideRight
                       text: modelData.name; font.family: Theme.font; font.pixelSize: 13
                       color: page.pickLayout === modelData.code ? "white" : Theme.text }
                MouseArea { id: lma; anchors.fill: parent; hoverEnabled: true; onClicked: { page.pickLayout = modelData.code; page.pickVariant = "" } }
            }
        }
        Column {
            x: layoutList.x + layoutList.width + 12; y: 56; width: layoutList.width; height: parent.height - 68; spacing: 8
            Text { text: page.pickLayout ? "Odmiana" : "Wybierz układ z listy"; color: Theme.subtext; font.family: Theme.font; font.pixelSize: 13 }
            ListView {
                visible: page.pickLayout !== ""
                width: parent.width; height: parent.height - 90
                clip: true
                ScrollBar.vertical: SScrollBar {}
                model: page.pickLayout ? [ { code: "", name: "Podstawowa" } ].concat(Backend.variantsFor(page.pickLayout)) : []
                delegate: Rectangle {
                    required property var modelData
                    width: ListView.view.width; height: 32
                    color: page.pickVariant === modelData.code ? Theme.accent : vma.containsMouse ? Theme.hover : "transparent"
                    Text { x: 8; width: parent.width - 16; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideRight
                           text: modelData.name; font.family: Theme.font; font.pixelSize: 13
                           color: page.pickVariant === modelData.code ? "white" : Theme.text }
                    MouseArea { id: vma; anchors.fill: parent; hoverEnabled: true; onClicked: page.pickVariant = modelData.code }
                }
            }
            SButton { text: "Dodaj"; primary: true; enabled: page.pickLayout !== ""; onClicked: page.addPicked() }
        }
    }

    // --- przełączanie ---
    Text { text: "Przełączanie między układami"; color: Theme.text; font.family: Theme.font; font.pixelSize: 18; visible: page.layouts.length > 1 }
    Flow {
        visible: page.layouts.length > 1
        width: parent.width; spacing: 8
        Repeater {
            model: [ { id: "alt_shift", label: "Alt + Shift" }, { id: "ctrl_shift", label: "Ctrl + Shift" },
                     { id: "win_space", label: "Super + Spacja" }, { id: "caps", label: "Caps Lock" }, { id: "none", label: "Brak" } ]
            SButton {
                required property var modelData
                text: modelData.label
                checked: page.toggle === modelData.id
                onClicked: page.apply(page.layouts, modelData.id)
            }
        }
    }

    // --- test ---
    Text { text: "Test pisania"; color: Theme.text; font.family: Theme.font; font.pixelSize: 18 }
    TextField {
        width: parent.width; height: 40
        placeholderText: "Wpisz tutaj, np. zażółć gęślą jaźń (AltGr + litera)"
        color: Theme.text; placeholderTextColor: Theme.subtext
        font.family: Theme.font; font.pixelSize: 16
        background: Rectangle { color: Theme.panel; border.color: Theme.line }
    }
    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Pole wyszukiwania na ekranie Start korzysta z układu zapisanego przy logowaniu – po zmianie układów zalogowanie się ponownie ustawi go także tam."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 13
    }
}
