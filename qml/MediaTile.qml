import QtQuick
import Kafel.Core
import Kafel.Ui

// Żywy kafelek „Multimedia”: co gra w odtwarzaczu (MPRIS) – okładka w tle, tytuł i wykonawca. Przyciski
// sterowania są w Tile.qml nad obszarem przeciągania (MediaControls), tu tylko obraz.
Item {
    id: mt
    property string size
    readonly property bool compact: size === "small"
    clip: true

    // okładka jako tło, przyciemniona, żeby napisy były czytelne
    Image {
        id: art
        anchors.fill: parent
        visible: Media.available && status === Image.Ready
        source: Media.artUrl
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        sourceSize: Qt.size(320, 320)
    }
    Rectangle {
        anchors.fill: parent
        visible: art.visible
        gradient: Gradient {
            GradientStop { position: 0.0; color: Qt.rgba(0, 0, 0, 0.15) }
            GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, 0.7) }
        }
    }
    Icon {
        visible: !art.visible
        anchors.centerIn: parent
        anchors.verticalCenterOffset: mt.compact ? 0 : -10
        name: "music"; color: "white"
        size: mt.compact ? 30 : 46
    }
    Column {
        visible: !mt.compact && Media.available
        x: 12; width: parent.width - 24
        anchors.bottom: parent.bottom; anchors.bottomMargin: mt.size === "medium" ? 44 : 40
        spacing: 2
        Text { width: parent.width; textFormat: Text.PlainText; text: Media.title || Media.player; elide: Text.ElideRight
               color: "white"; font.family: KTheme.font; font.pixelSize: mt.size === "medium" ? 13 : 16 }
        Text { width: parent.width; visible: text !== ""; textFormat: Text.PlainText; text: Media.artist; elide: Text.ElideRight
               color: Qt.rgba(1, 1, 1, 0.8); font.family: KTheme.font; font.pixelSize: 12 }
    }
    Text {
        visible: !mt.compact && !Media.available
        x: 12; anchors.bottom: parent.bottom; anchors.bottomMargin: 30
        width: parent.width - 24; wrapMode: Text.WordWrap
        text: qsTr("Nic nie gra")
        color: Qt.rgba(1, 1, 1, 0.8); font.family: KTheme.font; font.pixelSize: 12
    }
}
