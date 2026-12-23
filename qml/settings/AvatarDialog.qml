import QtQuick
import Kafel.Ui
import KafelSettings.Core

// Obraz konta: miniatury z folderu Obrazy i tapet albo dowolny plik. Kafel wycina z niego środkowy kwadrat.
Modal {
    id: dlg
    property var user: null
    property var picker
    property var images: []
    title: user ? (user.me ? qsTr("Obraz konta") : qsTr("Obraz konta: ") + user.title) : ""
    okText: ""
    dialogWidth: 596
    extraButtons: [{ id: "file", label: qsTr("Wybierz plik…") }].concat(user && user.icon ? [{ id: "none", label: qsTr("Usuń obraz") }] : [])
    onExtra: (id) => id === "none" ? choose("") : picker.pick(qsTr("Obraz konta"), ["png", "jpg", "jpeg", "webp", "bmp", "gif"], (p) => choose(p))
    function start(u) { user = u; images = SysInfo.images(); open() }
    function choose(path) { Accounts.setIcon(user.uid, path); close() }

    Rectangle {
        width: parent.width; height: 332
        color: Style.control
        GridView {
            id: grid
            anchors.fill: parent; anchors.margins: Style.s1
            cellWidth: Math.floor(width / 6); cellHeight: cellWidth
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: dlg.images
            activeFocusOnTab: true
            keyNavigationEnabled: true
            Keys.onReturnPressed: if (currentIndex >= 0) dlg.choose(dlg.images[currentIndex].path)
            delegate: Item {
                id: cell
                required property var modelData
                required property int index
                width: grid.cellWidth; height: width
                Image {
                    anchors.fill: parent; anchors.margins: Style.s1
                    source: "file://" + encodeURI(cell.modelData.path).replace(/#/g, "%23").replace(/\?/g, "%3F")
                    sourceSize: Qt.size(180, 180)
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                }
                Rectangle { anchors.fill: parent; anchors.margins: Style.s1; color: "transparent"; border.width: 3; border.color: Style.accent
                            visible: ma.containsMouse || (grid.activeFocus && grid.currentIndex === cell.index) }
                MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; onClicked: dlg.choose(cell.modelData.path) }
            }
        }
        ScrollBar { flickable: grid; parent: grid }
        Label { anchors.centerIn: parent; visible: dlg.images.length === 0; secondary: true; text: qsTr("W folderze Obrazy nic nie ma. Wybierz plik.") }
    }
}
