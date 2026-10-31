import QtQuick
import QtQuick.Shapes

// Tapeta pulpitu: gradient w odcieniach akcentu z miękkimi „falami”.
Item {
    id: wp
    clip: true
    // obraz tapety (ścieżka); pusty = generowana tapeta w kolorze akcentu
    property string image: ""
    readonly property bool hasImage: image !== "" && picture.status === Image.Ready

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            orientation: Gradient.Vertical
            GradientStop { position: 0.0; color: Qt.darker(KTheme.accent, 2.2) }
            GradientStop { position: 1.0; color: Qt.darker(KTheme.accent, 1.1) }
        }
    }

    Repeater {
        model: wp.hasImage ? 0 : 3
        Shape {
            anchors.fill: parent
            opacity: 0.10 + index * 0.05
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: "transparent"
                fillColor: Qt.lighter(KTheme.accent, 1.6 + index * 0.3)
                startX: 0; startY: wp.height * (0.55 + index * 0.1)
                PathCubic {
                    x: wp.width; y: wp.height * (0.35 + index * 0.12)
                    control1X: wp.width * 0.35; control1Y: wp.height * (0.25 + index * 0.1)
                    control2X: wp.width * 0.65; control2Y: wp.height * (0.85 - index * 0.05)
                }
                PathLine { x: wp.width; y: wp.height }
                PathLine { x: 0; y: wp.height }
            }
        }
    }

    Image {
        id: picture
        anchors.fill: parent
        source: wp.image ? "file://" + wp.image : ""
        sourceSize: Qt.size(wp.width, wp.height)
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        cache: false
        visible: wp.hasImage
    }
}
