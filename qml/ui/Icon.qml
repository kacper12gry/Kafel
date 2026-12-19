import QtQuick
import QtQuick.Shapes
import "icons.js" as Icons

// Ikona z zestawu Kafla (icons.js): kreska w kolorze color, skalowana do size.
Item {
    id: icon
    property string name
    property color color: Style.text
    property real size: Style.iconSize
    property real stroke: 1.6          // w jednostkach siatki 24×24
    implicitWidth: size
    implicitHeight: size
    Shape {
        id: shape
        anchors.centerIn: parent
        width: 24; height: 24
        scale: icon.size / 24
        preferredRendererType: Shape.CurveRenderer
        // „fill:” na początku ścieżki (icons.js) – kształt wypełniony zamiast obrysu
        readonly property string raw: Icons.path(icon.name)
        readonly property bool filled: raw.indexOf("fill:") === 0
        ShapePath {
            strokeColor: shape.filled ? "transparent" : icon.color
            strokeWidth: shape.filled ? 0 : icon.stroke
            fillColor: shape.filled ? icon.color : "transparent"
            capStyle: ShapePath.FlatCap
            joinStyle: ShapePath.MiterJoin
            PathSvg { path: shape.filled ? shape.raw.substring(5) : shape.raw }
        }
    }
}
