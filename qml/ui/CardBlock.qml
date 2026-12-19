import QtQuick

// Dowolna treść w karcie (z marginesami i separatorem nad, jak SettingRow) – np. lista, schemat ekranów.
Item {
    id: blk
    default property alias content: col.data
    property alias spacing: col.spacing
    width: parent ? parent.width : 400
    implicitHeight: col.implicitHeight + 2 * Style.s4
    height: implicitHeight
    Rectangle {
        visible: !blk.Positioner.isFirstItem
        x: Style.s4; width: parent.width - 2 * Style.s4; height: 1
        color: Style.line
    }
    Column {
        id: col
        x: Style.s4; y: Style.s4
        width: parent.width - 2 * Style.s4
        spacing: Style.s3
    }
}
