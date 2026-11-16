import QtQuick
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Domyślne aplikacje"
    property var categories: []
    property string open: ""
    Component.onCompleted: categories = Backend.defaultApps()
    Connections { target: Backend; function onDefaultAppsChanged() { page.categories = Backend.defaultApps() } }

    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Wybierz, czym otwierać strony internetowe, pliki i inne typy danych."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14
    }

    Column {
        width: parent.width; spacing: 1
        Repeater {
            model: page.categories
            Column {
                id: cat
                required property var modelData
                width: parent.width
                Rectangle {
                    width: parent.width; height: 54
                    color: ma.containsMouse ? Theme.hover : Theme.panel; border.color: Theme.line
                    Text { x: 16; anchors.verticalCenter: parent.verticalCenter; text: cat.modelData.label
                           color: Theme.text; font.family: Theme.font; font.pixelSize: 15 }
                    Text { anchors.right: parent.right; anchors.rightMargin: 16; anchors.verticalCenter: parent.verticalCenter
                           text: (cat.modelData.currentName || "nie ustawiono") + "  ▾"
                           color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14 }
                    MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true
                                onClicked: page.open = page.open === cat.modelData.id ? "" : cat.modelData.id }
                }
                Column {
                    visible: page.open === cat.modelData.id
                    width: parent.width
                    Repeater {
                        model: cat.modelData.candidates
                        Rectangle {
                            required property var modelData
                            readonly property bool cur: modelData.id === cat.modelData.current
                            width: cat.width; height: 38
                            color: cur ? Theme.accent : oa.containsMouse ? Theme.hover : Theme.bg
                            border.color: Theme.line
                            Text { x: 32; anchors.verticalCenter: parent.verticalCenter; text: (parent.cur ? "✓  " : "") + modelData.name
                                   color: parent.cur ? "white" : Theme.text; font.family: Theme.font; font.pixelSize: 14 }
                            MouseArea { id: oa; anchors.fill: parent; hoverEnabled: true
                                        onClicked: { Backend.setDefaultApp(cat.modelData.id, modelData.id); page.open = ""
                                                     // od razu w interfejsie; xdg-mime w tle, potem lista się odświeży
                                                     page.categories = page.categories.map(c => c.id === cat.modelData.id ? Object.assign({}, c, { current: modelData.id, currentName: modelData.name }) : c) } }
                        }
                    }
                    Text { visible: cat.modelData.candidates.length === 0; x: 32; height: 36; verticalAlignment: Text.AlignVCenter
                           text: "Brak zainstalowanych aplikacji dla tego typu"; color: Theme.subtext; font.family: Theme.font; font.pixelSize: 13 }
                }
            }
        }
    }
}
