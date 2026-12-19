import QtQuick

// Okno dialogowe powłoki: pasek akcentu u góry (danger – czerwony), tytuł, opis, dowolna treść (default property)
// i przyciski (buttons: [{ id, label, kind? }], clicked(id)). Esc = rejected().
Rectangle {
    id: dlg
    property string title
    property string text
    property bool danger: false
    property var buttons: []
    default property alias content: extra.data
    signal clicked(var id)
    signal rejected()
    width: 460
    height: col.implicitHeight + 2 * Style.s5 + 4
    color: Style.surface
    border.width: Style.border
    border.color: Style.lineStrong
    Keys.onEscapePressed: rejected()
    MouseArea { anchors.fill: parent }
    Rectangle { width: parent.width; height: 4; color: dlg.danger ? Style.dangerFill : Style.accent }
    Column {
        id: col
        x: Style.s5; y: Style.s5 + 4
        width: parent.width - 2 * Style.s5
        spacing: Style.s3
        Label { width: parent.width; text: dlg.title; level: "title"; visible: text !== "" }
        Label { width: parent.width; text: dlg.text; secondary: true; visible: text !== "" }
        Column { id: extra; width: parent.width; spacing: Style.s2; visible: children.length > 0 }
        Row {
            spacing: Style.s2
            topPadding: Style.s2
            Repeater {
                model: dlg.buttons
                Button {
                    required property var modelData
                    text: modelData.label
                    kind: modelData.kind || "standard"
                    enabled: modelData.enabled !== false
                    onClicked: dlg.clicked(modelData.id)
                }
            }
        }
    }
}
