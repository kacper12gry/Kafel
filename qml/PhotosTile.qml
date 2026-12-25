import QtQuick
import Kafel.Core
import Kafel.Ui

// Żywy kafelek „Zdjęcia”: pokaz obrazów z folderu Obrazy (i tapet systemowych) – co kilka sekund następny,
// płynne przenikanie i lekkie przybliżanie (jak w Metro).
Item {
    id: pt
    property string size
    property bool running: true
    readonly property bool compact: size === "small"
    property var images: []
    property int index: 0
    clip: true

    Component.onCompleted: images = SysInfo.images().slice(0, 200)
    Timer {
        interval: 7000 + Math.random() * 3000
        running: pt.running && pt.images.length > 1
        repeat: true
        onTriggered: { pt.index = (pt.index + 1) % pt.images.length; front.swap() }
    }

    // dwie warstwy: nowy obraz przenika nad poprzedni
    Image { id: back; anchors.fill: parent; fillMode: Image.PreserveAspectCrop; asynchronous: true; sourceSize: Qt.size(400, 400) }
    Image {
        id: front
        anchors.fill: parent
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        sourceSize: Qt.size(400, 400)
        source: pt.images.length ? KTheme.fileUrl(pt.images[0].path) : ""
        function swap() {
            back.source = source
            opacity = 0
            source = KTheme.fileUrl(pt.images[pt.index].path)
        }
        onStatusChanged: if (status === Image.Ready) fadeIn.restart()
        NumberAnimation on opacity { id: fadeIn; running: false; to: 1; duration: Style.ms(900) }
        transform: Scale {
            origin.x: front.width / 2; origin.y: front.height / 2
            xScale: zoom.v; yScale: zoom.v
        }
        QtObject { id: zoom; property real v: 1.0 }
    }
    NumberAnimation { target: zoom; property: "v"; from: 1.0; to: 1.08; duration: 9000; running: pt.running && !Style.reduceMotion; loops: Animation.Infinite }
    Rectangle {
        anchors.fill: parent
        visible: pt.images.length > 0 && !pt.compact
        gradient: Gradient {
            GradientStop { position: 0.6; color: "transparent" }
            GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, 0.55) }
        }
    }
    Icon {
        visible: pt.images.length === 0
        anchors.centerIn: parent
        anchors.verticalCenterOffset: pt.compact ? 0 : -10
        name: "photo"; color: "white"; size: pt.compact ? 30 : 46
    }
}
