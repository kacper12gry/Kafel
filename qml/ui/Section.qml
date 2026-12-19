import QtQuick

// Sekcja strony: nagłówek, opcjonalny opis i karta z elementami (default property). bare: bez tła i ramki karty
// – zawartość sama układa się w kolumnie (np. podglądy motywów, schemat ekranów).
Column {
    id: sec
    property string title
    property string description
    property bool bare: false
    property alias contentSpacing: cardCol.spacing
    default property alias content: cardCol.data
    width: parent ? parent.width : 400
    spacing: Style.s2

    Label { visible: sec.title !== ""; text: sec.title; level: "title"; width: parent.width }
    Label { visible: sec.description !== ""; text: sec.description; secondary: true; width: parent.width; bottomPadding: Style.s1 }
    Rectangle {
        width: parent.width
        height: cardCol.implicitHeight + (sec.bare ? 0 : 2)
        color: sec.bare ? "transparent" : Style.surface
        border.width: sec.bare ? 0 : Style.border
        border.color: Style.line
        Column {
            id: cardCol
            x: sec.bare ? 0 : 1; y: sec.bare ? 0 : 1
            width: parent.width - (sec.bare ? 0 : 2)
            spacing: sec.bare ? Style.s3 : 0
        }
    }
}
