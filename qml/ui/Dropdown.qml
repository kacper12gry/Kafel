import QtQuick

// Lista rozwijana: przycisk z bieżącą opcją, kliknięcie otwiera listę nad resztą okna (własna warstwa w oknie –
// klik obok albo Esc zamyka). model: [{ id, label }], current: id, selected(id).
Item {
    id: dd
    property var model: []
    property var current
    property string placeholder: "Wybierz…"
    signal selected(var id)

    activeFocusOnTab: true
    implicitWidth: Math.max(180, widest.implicitWidth + 2 * Style.s3 + 24)
    implicitHeight: Style.controlHeight
    opacity: enabled ? 1 : 0.45

    readonly property int currentIndex: { for (var i = 0; i < model.length; ++i) if (model[i].id === current) return i; return -1 }
    readonly property string currentLabel: currentIndex >= 0 ? model[currentIndex].label : placeholder
    property bool opened: false

    // najszersza etykieta wyznacza szerokość (pole nie skacze przy zmianie wyboru)
    Label {
        id: widest
        visible: false
        wrapMode: Text.NoWrap
        text: { var w = dd.placeholder; for (var i = 0; i < dd.model.length; ++i) if (dd.model[i].label.length > w.length) w = dd.model[i].label; return w }
    }

    Rectangle {
        anchors.fill: parent
        color: ma.pressed || dd.opened ? Style.controlPressed : ma.containsMouse ? Style.controlHover : Style.control
        border.width: Style.border
        border.color: dd.opened ? Style.accent : Style.lineStrong
    }
    Label {
        x: Style.s3; width: parent.width - x - 30
        anchors.verticalCenter: parent.verticalCenter
        text: dd.currentLabel
        elide: Text.ElideRight; wrapMode: Text.NoWrap
        secondary: dd.currentIndex < 0
    }
    Icon {
        anchors.right: parent.right; anchors.rightMargin: Style.s3
        anchors.verticalCenter: parent.verticalCenter
        name: "chevron-down"; size: 14; color: Style.subtext
    }
    MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; enabled: dd.enabled; onClicked: dd.open() }
    Keys.onSpacePressed: open()
    Keys.onReturnPressed: open()
    Keys.onUpPressed: if (currentIndex > 0) selected(model[currentIndex - 1].id)
    Keys.onDownPressed: if (currentIndex < model.length - 1) selected(model[currentIndex + 1].id)
    FocusRing {}

    function open() {
        var root = dd.Window.window ? dd.Window.window.contentItem : null
        if (!root || !model.length) return
        layer.parent = root
        var p = dd.mapToItem(root, 0, 0)
        var h = Math.min(list.contentHeight + 2, root.height - 16)
        // lista zaczyna się tak, żeby bieżąca opcja była na miejscu przycisku; mieści się w oknie
        var y = p.y - Math.max(0, currentIndex) * rowH
        y = Math.max(8, Math.min(y, root.height - h - 8))
        box.x = Math.max(8, Math.min(p.x, root.width - box.width - 8))
        box.y = y
        box.height = h
        list.positionViewAtIndex(Math.max(0, currentIndex), ListView.Contain)
        list.currentIndex = Math.max(0, currentIndex)
        opened = true
        list.forceActiveFocus()
    }
    function close() { opened = false; dd.forceActiveFocus() }
    readonly property int rowH: 36

    Item {
        id: layer
        visible: dd.opened
        anchors.fill: parent        // po otwarciu rodzicem jest całe okno
        z: 100000
        MouseArea { anchors.fill: parent; onPressed: dd.close() }
        Rectangle {
            id: box
            width: Math.max(dd.width, widest.implicitWidth + 2 * Style.s4 + 24)
            color: Style.surface
            border.width: Style.border
            border.color: Style.lineStrong
            ListView {
                id: list
                x: 1; y: 1; width: parent.width - 2; height: parent.height - 2
                clip: true
                model: dd.model
                boundsBehavior: Flickable.StopAtBounds
                keyNavigationEnabled: true
                Keys.onEscapePressed: dd.close()
                Keys.onReturnPressed: { dd.selected(dd.model[currentIndex].id); dd.close() }
                Keys.onSpacePressed: { dd.selected(dd.model[currentIndex].id); dd.close() }
                delegate: Rectangle {
                    id: opt
                    required property var modelData
                    required property int index
                    readonly property bool chosen: dd.current === modelData.id
                    width: list.width; height: dd.rowH
                    color: om.pressed ? Style.surfacePressed : (om.containsMouse || list.currentIndex === index) ? Style.surfaceHover : "transparent"
                    Rectangle { visible: opt.chosen; width: 3; height: parent.height - 12; y: 6; color: Style.accent }
                    Label {
                        x: Style.s4; width: parent.width - x - Style.s3
                        anchors.verticalCenter: parent.verticalCenter
                        text: opt.modelData.label; wrapMode: Text.NoWrap; elide: Text.ElideRight
                        color: opt.chosen ? Style.accentInk : Style.text
                    }
                    MouseArea { id: om; anchors.fill: parent; hoverEnabled: true
                                onClicked: { dd.selected(opt.modelData.id); dd.close() } }
                }
            }
            ScrollBar { flickable: list; parent: box }
        }
    }
}
