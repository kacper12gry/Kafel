import QtQuick
import QtQuick.Controls.Basic
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Język i region"
    property string current: Backend.currentLocale()
    property string status: ""
    readonly property var all: Backend.locales()

    Connections {
        target: Backend
        function onOperationFinished(what, ok, message) {
            if (what !== "locale") return
            page.status = ok ? "Zapisano. Zmiana wejdzie w życie po ponownym zalogowaniu."
                             : "Nie udało się zmienić języka" + (message ? ": " + message : "")
            page.current = Backend.currentLocale()
        }
    }

    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Język systemu: " + page.current + ". Zmiana wymaga uprawnień administratora (pojawi się okno z hasłem)."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14
    }
    Text { visible: page.status !== ""; width: parent.width; wrapMode: Text.WordWrap; text: page.status
           color: Theme.accent; font.family: Theme.font; font.pixelSize: 14 }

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
                width: ListView.view.width; height: 38
                color: cur ? Theme.accent : ma.containsMouse ? Theme.hover : "transparent"
                Text { x: 14; anchors.verticalCenter: parent.verticalCenter; text: modelData.name
                       color: cur ? "white" : Theme.text; font.family: Theme.font; font.pixelSize: 14 }
                Text { anchors.right: parent.right; anchors.rightMargin: 14; anchors.verticalCenter: parent.verticalCenter
                       text: modelData.code; color: cur ? "white" : Theme.subtext; font.family: Theme.font; font.pixelSize: 12 }
                MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; onClicked: if (!cur) Backend.setLocale(modelData.code) }
            }
        }
    }
}
