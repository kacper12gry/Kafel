import QtQuick

// Strona aplikacji: przewijana kolumna o ograniczonej szerokości, tytuł i opis u góry, sekcje (default property)
// z równym odstępem.
Flickable {
    id: page
    property string title
    property string description
    default property alias content: col.data
    contentWidth: width
    contentHeight: col.implicitHeight + Style.s7 + Style.s6
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    flickableDirection: Flickable.VerticalFlick

    Column {
        id: col
        x: Style.s6; y: Style.s6
        width: Math.min(page.width - 2 * Style.s6, Style.contentMaxWidth)
        spacing: Style.s5
        Column {
            width: parent.width
            spacing: Style.s2
            Label { text: page.title; level: "display"; width: parent.width }
            Label { text: page.description; visible: text !== ""; secondary: true; width: parent.width }
        }
    }
    ScrollBar { flickable: page; parent: page; z: 5 }
}
