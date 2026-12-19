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
        anchors.centerIn: parent
        width: 24; height: 24
        scale: icon.size / 24
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: icon.color
            strokeWidth: icon.stroke
            fillColor: "transparent"
            capStyle: ShapePath.FlatCap
            joinStyle: ShapePath.MiterJoin
            PathSvg { path: Icons.path(icon.name) }
        }
    }
}
