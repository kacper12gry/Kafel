import QtQuick

// Suwak: value 0..1 (from/to/stepSize przeliczają), uchwyt jak w Metro – pionowy prostokąt.
// moved(value) przy przeciąganiu i strzałkach; dragging – w trakcie przeciągania.
Item {
    id: sl
    property real from: 0
    property real to: 1
    property real stepSize: 0
    property real value: 0
    readonly property bool dragging: ma.pressed
    signal moved(real value)

    activeFocusOnTab: true
    implicitWidth: 240
    implicitHeight: 26
    opacity: enabled ? 1 : 0.45

    readonly property real ratio: to > from ? Math.max(0, Math.min(1, (value - from) / (to - from))) : 0
    function setFromRatio(r) {
        var v = from + Math.max(0, Math.min(1, r)) * (to - from)
        if (stepSize > 0) v = from + Math.round((v - from) / stepSize) * stepSize
        v = Math.max(Math.min(from, to), Math.min(Math.max(from, to), v))
        if (v !== value) { value = v; moved(v) }
    }

    Rectangle {
        id: track
        x: thumb.width / 2; width: parent.width - thumb.width
        anchors.verticalCenter: parent.verticalCenter
        height: 4
        color: Style.lineStrong
        Rectangle { width: parent.width * sl.ratio; height: parent.height; color: Style.accent }
    }
    Rectangle {
        id: thumb
        width: 10; height: 24
        anchors.verticalCenter: parent.verticalCenter
        x: sl.ratio * (sl.width - width)
        color: ma.pressed ? Style.text : ma.containsMouse ? Style.accentHover : Style.accent
        border.width: 1; border.color: Style.surface
        FocusRing { target: sl }
    }
    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        preventStealing: true
        enabled: sl.enabled
        function apply(mx) { sl.setFromRatio((mx - thumb.width / 2) / (sl.width - thumb.width)) }
        onPressed: (m) => apply(m.x)
        onPositionChanged: (m) => { if (pressed) apply(m.x) }
    }
    readonly property real keyStep: stepSize > 0 ? stepSize / (to - from) : 0.05
    Keys.onLeftPressed: setFromRatio(ratio - keyStep)
    Keys.onRightPressed: setFromRatio(ratio + keyStep)
}
