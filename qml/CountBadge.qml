import QtQuick
import Kafel.Ui

// Czerwony znaczek z liczbą (nieprzeczytane): dzwonek w zasobniku, ikony na pasku zadań, kafelki.
Rectangle {
    property real count: 0
    property int limit: 99
    property int size: 14
    visible: count > 0
    width: Math.max(size, label.implicitWidth + Math.round(size * 0.43)); height: size; radius: size / 2
    color: Style.highContrast ? "white" : "#e0453d"
    Text {
        id: label
        anchors.centerIn: parent
        text: parent.count > parent.limit ? parent.limit + "+" : parent.count
        color: Style.highContrast ? "black" : "white"; font.pixelSize: Math.round(parent.size * 0.71); font.bold: true
    }
}
