import QtQuick

// Skrót narysowany jak klawisze: keys – napisy ["Super", "L"]
Row {
    id: caps
    property var keys: []
    spacing: 4
    Repeater {
        model: caps.keys
        Rectangle {
            required property string modelData
            width: Math.max(26, name.implicitWidth + 14); height: 26
            color: Style.surface
            border.width: Style.border; border.color: Style.lineStrong
            Rectangle { x: 1; y: parent.height - 3; width: parent.width - 2; height: 2; color: Style.lineStrong; opacity: 0.6 }
            Label { id: name; anchors.centerIn: parent; anchors.verticalCenterOffset: -1; text: parent.modelData; level: "caption"; wrapMode: Text.NoWrap; font.weight: Font.DemiBold }
        }
    }
}
