import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Motywy aplikacji"
    description: "Wygląd programów. Nowy styl lub motyw obejmuje programy uruchomione od teraz – już otwarte trzeba uruchomić ponownie. Tryb jasny/ciemny i kolor akcentu ustawisz na stronie Wygląd (otwarte programy Qt ze stylem Kafel zmieniają je od razu)."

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

    // lista motywów: wiersz z kółkiem wyboru, cały wiersz klikalny
    component ThemeRows: Repeater {
        id: tr
        property string current
        signal chosen(string id)
        SettingRow {
            id: row
            required property var modelData
            title: modelData.label
            description: modelData.desc || ""
            clickable: true
            selected: modelData.id === tr.current
            onClicked: tr.chosen(modelData.id)
            Radio { checked: row.selected; anchors.verticalCenter: parent.verticalCenter }
        }
    }

    Section {
        visible: page.qtList.length > 0
        title: "Programy Qt (Widgets)"
        description: "Programy Qt 6 z klasycznymi kontrolkami (np. Kate, Dolphin, OBS). Programy w QML i Qt 5 używają własnych stylów. Do stylu Kafel należą schematy kolorów KDE „Kafel” i „Kafel Dark” – Kafel ustawia je razem z trybem i odświeża po zmianie akcentu."
        ThemeRows { model: page.qtList; current: page.qtCurrent
                    onChosen: (id) => { SystemConfig.setQtStyle(id); SystemConfig.applyAppearance() } }
    }
    Section {
        visible: page.gtkList.length > 0
        title: "Programy GTK"
        description: "Motyw Kafel obejmuje GTK 3, GTK 4 i programy libadwaita; inne motywy działają w programach GTK 3. Wybrany wygląd obowiązuje tylko w sesji Kafla – po wylogowaniu Plasma i GNOME wracają do własnych ustawień."
        ThemeRows { model: page.gtkList; current: page.gtkCurrent
                    onChosen: (id) => { SystemConfig.setGtkTheme(id); SystemConfig.applyAppearance() } }
    }
    Section {
        visible: page.iconList.length > 0
        title: "Ikony"
        description: "Tylko motywy zainstalowane w systemie. Zmiana obejmuje ten pulpit oraz programy GTK i Qt uruchomione od teraz."
        ThemeRows { model: page.iconList; current: page.iconCurrent
                    onChosen: (id) => { SystemConfig.setIconTheme(id); SystemConfig.applyAppearance() } }
    }
}
