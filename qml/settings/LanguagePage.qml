import QtQuick
import QtQuick.Controls.Basic
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Język i region"
    property string current: Backend.currentLocale()
    property string status: ""
    property string chosen: ""          // zaznaczony na liście; zmiana dopiero przyciskiem „Zastosuj”
    property bool busy: false
    // obecny język na górze, potem najczęstsze, reszta alfabetycznie
    readonly property var popular: ["pl_PL.UTF-8", "en_US.UTF-8", "en_GB.UTF-8", "de_DE.UTF-8", "uk_UA.UTF-8", "cs_CZ.UTF-8",
                                    "sk_SK.UTF-8", "fr_FR.UTF-8", "es_ES.UTF-8", "it_IT.UTF-8"]
    readonly property var all: {
        var l = Backend.locales().slice()
        function rank(c) { return c === page.current ? -1 : (page.popular.indexOf(c) >= 0 ? page.popular.indexOf(c) : 1000) }
        l.sort((a, b) => rank(a.code) - rank(b.code) || a.name.localeCompare(b.name))
        return l
    }
    function nameOf(code) { for (var i = 0; i < all.length; ++i) if (all[i].code === code) return all[i].name; return code }

    Connections {
        target: Backend
        function onOperationFinished(what, ok, message) {
            if (what !== "locale") return
            page.busy = false
            if (ok) page.chosen = ""
            page.status = ok ? "Zapisano. Zmiana wejdzie w życie po ponownym zalogowaniu."
                             : "Nie udało się zmienić języka" + (message ? ": " + message : "")
            page.current = Backend.currentLocale()
        }
    }

    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Język systemu: " + page.nameOf(page.current) + ". Wybierz język na liście i naciśnij Zastosuj – zmiana wymaga uprawnień administratora (pojawi się okno z hasłem) i wejdzie w życie po ponownym zalogowaniu."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14
    }
    Text { visible: page.status !== ""; width: parent.width; wrapMode: Text.WordWrap; text: page.status
           color: Theme.accent; font.family: Theme.font; font.pixelSize: 14 }

    Row {
        visible: page.chosen !== "" && page.chosen !== page.current
        spacing: 12
        SButton { text: page.busy ? "Zmienianie…" : "Zastosuj: " + page.nameOf(page.chosen); primary: true; enabled: !page.busy
                  onClicked: { page.busy = true; page.status = ""; Backend.setLocale(page.chosen) } }
        SButton { text: "Anuluj"; enabled: !page.busy; onClicked: page.chosen = "" }
    }
    TextField {
        id: search
        width: parent.width; height: 36
        placeholderText: "Szukaj języka"
        color: Theme.text; placeholderTextColor: Theme.subtext
        font.family: Theme.font; font.pixelSize: 14
        background: Rectangle { color: Theme.panel; border.color: Theme.line }
    }
    Rectangle {
        width: parent.width; height: 380
        color: Theme.panel; border.color: Theme.line
        ListView {
            anchors.fill: parent; anchors.margins: 1
            clip: true
            ScrollBar.vertical: SScrollBar {}
            model: {
                var q = search.text.toLowerCase(), out = []
                for (var i = 0; i < page.all.length; ++i)
                    if (!q || page.all[i].name.toLowerCase().indexOf(q) >= 0 || page.all[i].code.toLowerCase().indexOf(q) >= 0) out.push(page.all[i])
                return out
            }
            delegate: Rectangle {
                required property var modelData
                readonly property bool cur: modelData.code === page.current
                readonly property bool sel: modelData.code === page.chosen
                width: ListView.view.width; height: 38
                color: sel ? Theme.accent : ma.containsMouse ? Theme.hover : "transparent"
                Text { x: 14; anchors.verticalCenter: parent.verticalCenter; text: (parent.cur ? "✓  " : "") + modelData.name
                       color: parent.sel ? "white" : Theme.text; font.family: Theme.font; font.pixelSize: 14; font.bold: parent.cur }
                Text { anchors.right: parent.right; anchors.rightMargin: 14; anchors.verticalCenter: parent.verticalCenter
                       text: (parent.cur ? "obecny  ·  " : "") + modelData.code; color: parent.sel ? "white" : Theme.subtext; font.family: Theme.font; font.pixelSize: 12 }
                MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; enabled: !page.busy
                            onClicked: page.chosen = cur ? "" : modelData.code }
            }
        }
    }
}
