import QtQuick

// Menu (okna, pulpitu, paska zadań, programu w zasobniku): pozycje jedna pod drugą w ramce.
// items: [{ id, label, icon?, image?, checked?, enabled?, danger?, separator?, header?, depth? }];
// icon – nazwa z icons.js, image – adres obrazu (ikona programu). triggered(item) po wybraniu.
Rectangle {
    id: menu
    property var items: []
    property int maxHeight: 480
    signal triggered(var item)
    width: 260
    height: Math.min(list.contentHeight, maxHeight) + 2 * Style.s1 + 2
    color: Style.surface
    border.width: Style.border
    border.color: Style.lineStrong
    readonly property bool hasIcons: items.some(i => !!i.icon || !!i.image || i.checked !== undefined)

    ListView {
        id: list
        x: 1; y: Style.s1 + 1
        width: parent.width - 2
        height: parent.height - 2 * Style.s1 - 2
        clip: true
        interactive: contentHeight > height
        boundsBehavior: Flickable.StopAtBounds
        model: menu.items
        delegate: Item {
            id: it
            required property var modelData
            readonly property bool sep: !!modelData.separator
            readonly property bool off: modelData.enabled === false
            width: list.width
            height: sep ? 9 : 34
            Rectangle { visible: it.sep; anchors.centerIn: parent; width: parent.width - 2 * Style.s3; height: 1; color: Style.line }
            Rectangle {
                visible: !it.sep
                anchors.fill: parent
                color: ma.pressed && !it.off ? Style.surfacePressed : ma.containsMouse && !it.off && !it.modelData.header ? Style.surfaceHover : "transparent"
            }
            readonly property real indent: Style.s3 + (modelData.depth || 0) * 14
            Icon {
                visible: !it.sep && (!!it.modelData.icon || it.modelData.checked === true) && !it.modelData.image
                x: it.indent; anchors.verticalCenter: parent.verticalCenter
                name: it.modelData.icon || "check"; size: 16
                color: it.off ? Style.faint : it.modelData.danger ? Style.danger : it.modelData.checked ? Style.accentInk : Style.text
            }
            Image {
                visible: !it.sep && !!it.modelData.image
                x: it.indent; anchors.verticalCenter: parent.verticalCenter
                width: 16; height: 16; sourceSize: Qt.size(16, 16)
                source: it.modelData.image || ""
            }
            Label {
                visible: !it.sep
                x: it.indent + (menu.hasIcons ? 16 + Style.s3 : 0)
                width: parent.width - x - Style.s3
                anchors.verticalCenter: parent.verticalCenter
                text: it.modelData.label || ""
                wrapMode: Text.NoWrap; elide: Text.ElideRight
                font.weight: it.modelData.header ? Font.DemiBold : Font.Normal
                color: it.off ? Style.faint : it.modelData.danger ? Style.danger : it.modelData.header ? Style.subtext : Style.text
            }
            MouseArea {
                id: ma
                anchors.fill: parent
                hoverEnabled: true
                enabled: !it.sep && !it.off && !it.modelData.header
                onClicked: menu.triggered(it.modelData)
            }
        }
    }
    ScrollBar { flickable: list; parent: menu }
}
