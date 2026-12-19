import QtQuick

// Pasek informacji: kind = info | success | warning | error; ikona, tekst i opcjonalne działanie (default property).
Rectangle {
    id: bar
    property string kind: "info"
    property string title
    property string text
    default property alias actions: act.data
    width: parent ? parent.width : 400
    implicitHeight: Math.max(48, col.implicitHeight + 2 * Style.s3, act.implicitHeight + 2 * Style.s3)
    height: implicitHeight
    color: kind === "success" ? Style.successFill : kind === "warning" ? Style.warningFill
         : kind === "error" ? Style.dangerFillSoft : Style.infoFill
    readonly property color ink: kind === "success" ? Style.success : kind === "warning" ? Style.warning
                               : kind === "error" ? Style.danger : Style.accentInk
    Rectangle { width: 3; height: parent.height; color: bar.ink }
    Icon {
        id: ic
        x: Style.s4; y: Style.s3 + 1
        name: bar.kind === "success" ? "success" : bar.kind === "warning" ? "warning" : bar.kind === "error" ? "error" : "info"
        color: bar.ink; size: 18
    }
    Column {
        id: col
        x: ic.x + ic.width + Style.s3
        width: parent.width - x - act.width - (act.width > 0 ? Style.s3 : 0) - Style.s4
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        Label { width: parent.width; text: bar.title; visible: text !== ""; font.weight: Font.DemiBold }
        Label { width: parent.width; text: bar.text; visible: text !== "" }
    }
    Row {
        id: act
        anchors.right: parent.right; anchors.rightMargin: Style.s4
        anchors.verticalCenter: parent.verticalCenter
        spacing: Style.s2
    }
}
