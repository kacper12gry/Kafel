import QtQuick

// Wybór jednej z kilku opcji (2–5): połączone pola, wybrane wypełnione akcentem.
// model: [{ id, label }], current: id wybranej, selected(id) po kliknięciu. Więcej opcji – Dropdown.
Row {
    id: seg
    property var model: []
    property var current
    signal selected(var id)
    spacing: -1
    opacity: enabled ? 1 : 0.45

    Repeater {
        model: seg.model
        Item {
            id: cell
            required property var modelData
            required property int index
            readonly property bool chosen: seg.current === modelData.id
            activeFocusOnTab: true
            width: Math.max(Style.controlHeight + 20, lbl.implicitWidth + 2 * Style.s4)
            height: Style.controlHeight
            z: chosen ? 2 : (ma.containsMouse ? 1 : 0)
            Rectangle {
                anchors.fill: parent
                color: cell.chosen ? Style.accent : ma.pressed ? Style.controlPressed : ma.containsMouse ? Style.controlHover : Style.control
                border.width: Style.border
                border.color: cell.chosen ? Style.accent : Style.lineStrong
                Behavior on color { ColorAnimation { duration: Style.fast } }
            }
            Label {
                id: lbl
                anchors.centerIn: parent
                text: cell.modelData.label
                wrapMode: Text.NoWrap
                color: cell.chosen ? Style.accentText : Style.text
            }
            MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; enabled: seg.enabled; onClicked: seg.selected(cell.modelData.id) }
            Keys.onSpacePressed: seg.selected(modelData.id)
            Keys.onLeftPressed: if (index > 0) seg.selected(seg.model[index - 1].id)
            Keys.onRightPressed: if (index < seg.model.length - 1) seg.selected(seg.model[index + 1].id)
            FocusRing {}
        }
    }
}
