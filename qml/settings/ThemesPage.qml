import QtQuick
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Motywy aplikacji"

    property var qtList: Backend.qtStyles()
    property var gtkList: Backend.gtkThemes()
    property string qtCurrent: Backend.effectiveQtStyle()
    property string gtkCurrent: Backend.effectiveGtkTheme()
    property var iconList: Backend.iconThemes()
    property string iconCurrent: Backend.effectiveIconTheme()
    Connections {
        target: SystemConfig
        function onAppearanceChanged() { page.qtCurrent = Backend.effectiveQtStyle(); page.gtkCurrent = Backend.effectiveGtkTheme(); page.iconCurrent = Backend.effectiveIconTheme() }
    }

    component ThemeList: Column {
        id: tl
        property var items: []
        property string current
        signal chosen(string id)
        width: parent.width; spacing: 1
        Repeater {
            model: tl.items
            Rectangle {
                id: row
                required property var modelData
                readonly property bool cur: modelData.id === tl.current
                width: tl.width; height: info.implicitHeight + 24
                color: ma.containsMouse ? Theme.hover : Theme.panel
                border.color: cur ? Theme.accent : Theme.line; border.width: cur ? 2 : 1
                Rectangle {
                    x: 16; anchors.verticalCenter: parent.verticalCenter; width: 16; height: 16; radius: 8
                    color: "transparent"; border.width: 2; border.color: row.cur ? Theme.accent : Theme.subtext
                    Rectangle { anchors.centerIn: parent; width: 8; height: 8; radius: 4; color: Theme.accent; visible: row.cur }
                }
                Column {
                    id: info
                    x: 48; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 64; spacing: 3
                    Text { text: row.modelData.label; color: Theme.text; font.family: Theme.font; font.pixelSize: 15 }
                    Text { width: parent.width; wrapMode: Text.WordWrap; text: row.modelData.desc || ""
                           color: Theme.subtext; font.family: Theme.font; font.pixelSize: 12 }
                }
                MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; onClicked: tl.chosen(row.modelData.id) }
            }
        }
    }

    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Wybierz wygląd programów. Nowy styl lub motyw obejmuje programy uruchomione od teraz – już otwarte trzeba uruchomić ponownie. Jasny lub ciemny tryb i kolor akcentu ustawisz na stronie Wygląd (te otwarte programy Qt ze stylem Kafel zmieniają od razu)."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14
    }

    Text { visible: page.qtList.length > 0; text: "Programy Qt (Widgets)"; color: Theme.text; font.family: Theme.font; font.pixelSize: 18 }
    ThemeList {
        visible: page.qtList.length > 0
        items: page.qtList; current: page.qtCurrent
        onChosen: (id) => { SystemConfig.setQtStyle(id); SystemConfig.applyAppearance() }
    }
    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Dotyczy programów Qt 6 z klasycznymi kontrolkami (np. Kate, Dolphin, OBS). Programy w QML (Qt Quick) i Qt 5 używają własnych stylów. Do stylu należą schematy kolorów KDE „Kafel” i „Kafel Dark” (ustawienia KDE → Kolory); Kafel ustawia je razem z jasnym/ciemnym motywem i odświeża po zmianie akcentu."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 12
    }

    Text { visible: page.gtkList.length > 0; text: "Programy GTK"; color: Theme.text; font.family: Theme.font; font.pixelSize: 18 }
    ThemeList {
        visible: page.gtkList.length > 0
        items: page.gtkList; current: page.gtkCurrent
        onChosen: (id) => { SystemConfig.setGtkTheme(id); SystemConfig.applyAppearance() }
    }
    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Motyw Kafel obejmuje GTK 3, GTK 4 i programy libadwaita (kolory, akcent, kwadratowe kontrolki); inne motywy działają w programach GTK 3. Wybrany wygląd obowiązuje tylko w sesji Kafla – po wylogowaniu Plasma i GNOME wracają do własnych ustawień."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 12
    }

    Text { visible: page.iconList.length > 0; text: "Ikony"; color: Theme.text; font.family: Theme.font; font.pixelSize: 18 }
    ThemeList {
        visible: page.iconList.length > 0
        items: page.iconList; current: page.iconCurrent
        onChosen: (id) => { SystemConfig.setIconTheme(id); SystemConfig.applyAppearance() }
    }
    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Na liście są tylko motywy ikon faktycznie zainstalowane w systemie. Zmiana obejmuje ten pulpit, programy GTK i Qt (przez kdeglobals) uruchomione od teraz."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 12
    }
}
