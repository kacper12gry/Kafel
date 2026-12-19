import QtQuick

// Przewijana lista wyboru w ramce: model [{ id, label, detail? }], current: id, selected(id). Strzałki zmieniają wybór.
Rectangle {
    id: sel
    property var model: []
    property var current
    property string emptyText: "Brak pozycji"
    signal selected(var id)
    signal activated(var id)            // dwuklik / Enter
    implicitWidth: 300
    implicitHeight: 260
    color: Style.surface
    border.width: Style.border
    border.color: list.activeFocus ? Style.accent : Style.lineStrong

    ListView {
        id: list
        x: 1; y: 1; width: parent.width - 2; height: parent.height - 2
        clip: true
        model: sel.model
        boundsBehavior: Flickable.StopAtBounds
        activeFocusOnTab: true
        currentIndex: { for (var i = 0; i < sel.model.length; ++i) if (sel.model[i].id === sel.current) return i; return -1 }
        onCurrentIndexChanged: if (currentIndex >= 0) positionViewAtIndex(currentIndex, ListView.Contain)
        Keys.onUpPressed: if (currentIndex > 0) sel.selected(sel.model[currentIndex - 1].id)
        Keys.onDownPressed: if (currentIndex < count - 1) sel.selected(sel.model[currentIndex + 1].id)
        Keys.onReturnPressed: if (currentIndex >= 0) sel.activated(sel.model[currentIndex].id)
        delegate: Rectangle {
            id: item
            required property var modelData
            readonly property bool chosen: sel.current === modelData.id
            width: list.width; height: modelData.detail ? 48 : 34
            color: chosen ? Style.accent : ma.pressed ? Style.surfacePressed : ma.containsMouse ? Style.surfaceHover : "transparent"
            Column {
                x: Style.s3; width: parent.width - 2 * Style.s3
                anchors.verticalCenter: parent.verticalCenter
                Label { width: parent.width; text: item.modelData.label; wrapMode: Text.NoWrap; elide: Text.ElideRight
                        color: item.chosen ? Style.accentText : Style.text }
                Label { width: parent.width; visible: !!item.modelData.detail; text: item.modelData.detail || ""; level: "caption"
                        wrapMode: Text.NoWrap; elide: Text.ElideRight; color: item.chosen ? Style.accentText : Style.subtext }
            }
            MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true
                        onClicked: { list.forceActiveFocus(); sel.selected(item.modelData.id) }
                        onDoubleClicked: sel.activated(item.modelData.id) }
        }
    }
    Label { anchors.centerIn: parent; visible: sel.model.length === 0; text: sel.emptyText; secondary: true }
    ScrollBar { flickable: list; parent: sel }
}
