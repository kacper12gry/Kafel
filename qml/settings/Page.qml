import QtQuick
import QtQuick.Controls.Basic
import KafelSettings

// Strona z tytułem i przewijaną zawartością.
Flickable {
    id: page
    property string title
    default property alias content: col.data
    contentWidth: width
    contentHeight: col.implicitHeight + 90
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: SScrollBar {}

    Column {
        id: col
        x: 40; y: 32
        width: Math.min(page.width - 80, 740)
        spacing: 20
        Text {
            text: page.title
            color: Theme.text; font.family: Theme.font; font.pixelSize: 30; font.weight: Font.Light
        }
    }
}
