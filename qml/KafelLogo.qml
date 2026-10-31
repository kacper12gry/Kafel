import QtQuick

// Logo Kafel: kontur kafelka z mniejszym, wypełnionym kafelkiem w prawym dolnym rogu.
Item {
    id: logo
    property color color: "white"
    width: 20
    height: 20

    Rectangle {
        anchors.fill: parent
        color: "transparent"
        border.color: logo.color
        border.width: Math.max(1.5, logo.width * 0.11)
        radius: logo.width * 0.12
    }
    Rectangle {
        width: logo.width * 0.42
        height: width
        x: logo.width * 0.42
        y: logo.height * 0.42
        radius: logo.width * 0.06
        color: logo.color
    }
}
