import QtQuick

// Przycisk: kind = standard | accent (główne działanie) | subtle (bez tła) | danger. icon – nazwa z icons.js.
// checked – przycisk przełączany (zaznaczony: tło akcentu w półprzezroczystości i ramka akcentu).
Item {
    id: b
    property string text
    property string icon
    property string kind: "standard"
    property bool checked: false
    signal clicked()

    activeFocusOnTab: true
    implicitHeight: Style.controlHeight
    implicitWidth: Math.max(Style.controlHeight, content.implicitWidth + (text !== "" ? 2 * Style.s4 : Style.s3))
    opacity: enabled ? 1 : 0.45

    readonly property bool hovered: ma.containsMouse
    readonly property bool down: ma.pressed
    readonly property color fg: kind === "accent" || kind === "danger" ? Style.accentText
                              : kind === "subtle" && checked ? Style.accentInk : Style.text

    Rectangle {
        anchors.fill: parent
        color: b.kind === "accent" ? (b.down ? Style.accentPressed : b.hovered ? Style.accentHover : Style.accent)
             : b.kind === "danger" ? (b.down ? Qt.darker(Style.dangerFill, 1.15) : b.hovered ? Qt.lighter(Style.dangerFill, 1.12) : Style.dangerFill)
             : b.kind === "subtle" ? (b.down ? Style.controlPressed : b.hovered ? Style.controlHover : "transparent")
             : b.checked ? Style.accentSoft
             : (b.down ? Style.controlPressed : b.hovered ? Style.controlHover : Style.control)
        border.width: b.kind === "standard" ? Style.border : 0
        border.color: b.checked ? Style.accent : Style.lineStrong
        Behavior on color { ColorAnimation { duration: Style.fast } }
    }
    Row {
        id: content
        anchors.centerIn: parent
        spacing: Style.s2
        Icon { visible: b.icon !== ""; name: b.icon; size: 16; color: b.fg; anchors.verticalCenter: parent.verticalCenter }
        Label { visible: b.text !== ""; text: b.text; color: b.fg; wrapMode: Text.NoWrap; anchors.verticalCenter: parent.verticalCenter }
    }
    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        enabled: b.enabled
        onClicked: b.clicked()
    }
    Keys.onSpacePressed: b.clicked()
    Keys.onReturnPressed: b.clicked()
    Keys.onEnterPressed: b.clicked()
    FocusRing {}
}
