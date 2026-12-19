import QtQuick

// Wskaźnik wyboru jednej opcji (koło – jak w Metro); używany w wierszach list wyboru.
Rectangle {
    property bool checked: false
    width: 18; height: 18; radius: 9
    color: "transparent"
    border.width: 2
    border.color: checked ? Style.accentInk : Style.subtext
    Rectangle { anchors.centerIn: parent; width: 8; height: 8; radius: 4; color: Style.accentInk; visible: parent.checked }
}
