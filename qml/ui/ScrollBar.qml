import QtQuick

// Pasek przewijania dla Flickable/ListView: cienki, pogrubia się pod kursorem; uchwyt da się przeciągać,
// kliknięcie w tor przewija o stronę.
Item {
    id: sb
    property Flickable flickable
    // wewnątrz Flickable (rodzic = on sam) albo obok niego (wspólny rodzic) – bez kotwic, żeby działało w obu
    readonly property bool inside: parent === flickable
    x: flickable ? (inside ? flickable.width - width : flickable.x + flickable.width - width) : 0
    y: flickable ? (inside ? 0 : flickable.y) : 0
    height: flickable ? flickable.height : 0
    width: 12
    readonly property real ratio: flickable && flickable.contentHeight > 0 ? Math.min(1, flickable.height / flickable.contentHeight) : 1
    visible: ratio < 1
    readonly property real maxY: flickable ? Math.max(1, flickable.contentHeight - flickable.height) : 1

    Rectangle {
        id: handle
        readonly property bool wide: ma.containsMouse || ma.pressed
        anchors.right: parent.right; anchors.rightMargin: 2
        width: wide ? 8 : 4
        height: Math.max(30, sb.height * sb.ratio)
        y: sb.flickable ? (sb.height - height) * Math.max(0, Math.min(1, sb.flickable.contentY / sb.maxY)) : 0
        color: wide ? Style.subtext : Style.lineStrong
        Behavior on width { NumberAnimation { duration: Style.fast } }
    }
    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        preventStealing: true
        property real grab: -1
        onPressed: (m) => {
            if (m.y >= handle.y && m.y <= handle.y + handle.height) grab = m.y - handle.y
            else { grab = -1; sb.flickable.contentY = Math.max(0, Math.min(sb.maxY, sb.flickable.contentY + (m.y < handle.y ? -1 : 1) * sb.flickable.height * 0.9)) }
        }
        onPositionChanged: (m) => {
            if (!pressed || grab < 0) return
            var r = (m.y - grab) / Math.max(1, sb.height - handle.height)
            sb.flickable.contentY = Math.max(0, Math.min(1, r)) * sb.maxY
        }
    }
}
