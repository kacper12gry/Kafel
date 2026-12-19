import QtQuick

// Wiersz ustawienia w karcie: ikona (opcjonalnie), tytuł i opis po lewej, kontrolka po prawej (default property).
// clickable – cały wiersz jest przyciskiem (chevron: strzałka w prawo, np. przejście do podstrony).
// below – dodatkowa treść pod wierszem (np. rozwinięte szczegóły).
Item {
    id: row
    property string title
    property string description
    property string icon
    property url image                  // ikona programu (obraz) zamiast ikony wektorowej
    property bool dimmed: false         // np. wyłączony wpis – ikona i tytuł przygaszone
    property color iconColor: Style.accentInk
    property bool clickable: false
    property bool chevron: false
    property bool selected: false
    default property alias control: ctrl.data
    property alias below: belowCol.data
    signal clicked()

    width: parent ? parent.width : 400
    implicitHeight: head.height + (belowCol.children.length ? belowCol.implicitHeight + Style.s3 : 0)
    height: implicitHeight
    activeFocusOnTab: clickable
    opacity: enabled ? 1 : 0.5

    Rectangle {
        anchors.fill: parent
        color: row.selected ? Style.accentSoft : row.clickable && ma.pressed ? Style.surfacePressed
             : row.clickable && ma.containsMouse ? Style.surfaceHover : "transparent"
    }
    Rectangle {                     // separator nad wierszem (oprócz pierwszego w karcie)
        visible: !row.Positioner.isFirstItem
        x: Style.s4; width: parent.width - 2 * Style.s4; height: 1
        color: Style.line
    }
    Item {
        id: head
        width: parent.width
        height: Math.max(Style.rowMinHeight, texts.implicitHeight + 2 * Style.s3, ctrl.implicitHeight + 2 * Style.s3)
        Icon {
            id: ic
            visible: row.icon !== "" && row.image.toString() === ""
            x: Style.s4
            anchors.verticalCenter: parent.verticalCenter
            name: row.icon; color: row.iconColor; size: 22
        }
        Image {
            id: img
            visible: row.image.toString() !== ""
            x: Style.s4
            anchors.verticalCenter: parent.verticalCenter
            width: 32; height: 32; sourceSize: Qt.size(32, 32)
            source: row.image
            asynchronous: true
            opacity: row.dimmed ? 0.5 : 1
        }
        Column {
            id: texts
            x: img.visible ? img.x + img.width + Style.s4 : row.icon !== "" ? ic.x + ic.width + Style.s4 : Style.s4
            width: Math.max(80, parent.width - x - ctrl.width - (ctrl.width > 0 ? Style.s5 : 0) - (row.chevron ? 32 : 0) - Style.s4)
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2
            Label { width: parent.width; text: row.title; level: "subtitle"; visible: text !== ""; color: row.dimmed ? Style.subtext : Style.text }
            Label { width: parent.width; text: row.description; level: "caption"; secondary: true; visible: text !== "" }
        }
        Row {
            id: ctrl
            anchors.right: parent.right
            anchors.rightMargin: Style.s4 + (row.chevron ? 28 : 0)
            anchors.verticalCenter: parent.verticalCenter
            spacing: Style.s2
        }
        Icon {
            visible: row.chevron
            anchors.right: parent.right; anchors.rightMargin: Style.s4
            anchors.verticalCenter: parent.verticalCenter
            name: "chevron-right"; size: 16; color: Style.subtext
        }
        MouseArea {
            id: ma
            anchors.fill: parent
            enabled: row.clickable && row.enabled
            hoverEnabled: true
            onClicked: row.clicked()
            z: -1
        }
    }
    Column {
        id: belowCol
        x: Style.s4; y: head.height
        width: parent.width - 2 * Style.s4
        spacing: Style.s2
    }
    Keys.onSpacePressed: if (clickable) clicked()
    Keys.onReturnPressed: if (clickable) clicked()
    FocusRing { anchors.margins: 1 }
}
