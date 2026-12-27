import QtQuick
import Kafel.Ui
import KafelSettings.Core

// Wybór pliku: katalogi i pliki o podanych rozszerzeniach. pick(tytuł, ["conf"], funkcja(ścieżka))
Modal {
    id: picker
    property string dir
    property var suffixes: []
    property var entries: []
    property var done
    okText: ""
    z: 50001                    // nad oknem, które pyta o plik
    dialogWidth: 600

    function pick(title, suffixes, done) {
        picker.title = title; picker.suffixes = suffixes; picker.done = done
        go(dir || Backend.downloadDir())
        open()
        list.forceActiveFocus()
    }
    function go(path) { dir = path; entries = Backend.listFiles(path, suffixes); list.currentIndex = entries.length ? 0 : -1; list.positionViewAtBeginning() }
    function choose(e) {
        if (!e) return
        if (e.folder) { go(e.path); return }
        const f = done
        close(); f(e.path)
    }
    Item {
        width: parent.width; height: Style.controlHeight
        Button { id: up; icon: "arrow-up"; tip: qsTr("Katalog wyżej"); enabled: picker.dir !== "/"; onClicked: picker.go(picker.dir.replace(/\/[^\/]*$/, "") || "/") }
        Label { x: up.width + Style.s3; width: parent.width - x; height: parent.height; verticalAlignment: Text.AlignVCenter
                text: picker.dir; textFormat: Text.PlainText; elide: Text.ElideLeft; wrapMode: Text.NoWrap; secondary: true }
    }
    Rectangle {
        width: parent.width; height: 300
        color: Style.control
        ListView {
            id: list
            anchors.fill: parent
            clip: true
            model: picker.entries
            boundsBehavior: Flickable.StopAtBounds
            activeFocusOnTab: true
            keyNavigationEnabled: true
            Keys.onReturnPressed: picker.choose(picker.entries[currentIndex])
            Keys.onEnterPressed: picker.choose(picker.entries[currentIndex])
            delegate: Rectangle {
                id: entry
                required property var modelData
                required property int index
                width: list.width; height: 36
                color: ma.pressed ? Style.surfacePressed : ma.containsMouse || (list.activeFocus && list.currentIndex === index) ? Style.surfaceHover : "transparent"
                Icon { x: Style.s3; anchors.verticalCenter: parent.verticalCenter; size: 16; name: entry.modelData.folder ? "chevron-right" : "defaults"
                       color: entry.modelData.folder ? Style.subtext : Style.accentInk }
                Label { x: 40; width: parent.width - x - Style.s3; anchors.verticalCenter: parent.verticalCenter; text: entry.modelData.name
                        textFormat: Text.PlainText; wrapMode: Text.NoWrap; elide: Text.ElideMiddle }
                MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; onClicked: picker.choose(entry.modelData) }
            }
        }
        ScrollBar { flickable: list; parent: list }
        Label { anchors.centerIn: parent; visible: !picker.entries.length; secondary: true
                text: qsTr("Nie ma tu plików ") + picker.suffixes.map((s) => "." + s).join(", ") }
    }
}
