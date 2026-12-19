import QtQuick

// Przełącznik Metro: prostokątny tor z kwadratowym suwakiem; z lewej opis stanu („Wł.” / „Wył.”).
Item {
    id: sw
    property bool checked: false
    property bool showState: true
    signal toggled(bool value)

    activeFocusOnTab: true
    implicitWidth: (showState ? stateLabel.width + Style.s3 : 0) + track.width
    implicitHeight: 24
    opacity: enabled ? 1 : 0.45

    Label {
        id: stateLabel
        visible: sw.showState
        width: 36
        anchors.verticalCenter: parent.verticalCenter
        horizontalAlignment: Text.AlignRight
        text: sw.checked ? "Wł." : "Wył."
        secondary: true
    }
    Rectangle {
        id: track
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        width: 44; height: 22
        color: sw.checked ? (ma.containsMouse ? Style.accentHover : Style.accent) : "transparent"
        border.width: 2
        border.color: sw.checked ? color : (ma.containsMouse ? Style.text : Style.subtext)
        Behavior on color { ColorAnimation { duration: Style.fast } }
        Rectangle {
            y: 5; width: 12; height: 12
            x: sw.checked ? parent.width - width - 5 : 5
            color: sw.checked ? Style.accentText : (ma.containsMouse ? Style.text : Style.subtext)
            Behavior on x { NumberAnimation { duration: Style.normal; easing.type: Easing.OutCubic } }
        }
        FocusRing { target: sw }
    }
    MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; enabled: sw.enabled; onClicked: sw.toggled(!sw.checked) }
    Keys.onSpacePressed: sw.toggled(!sw.checked)
}
