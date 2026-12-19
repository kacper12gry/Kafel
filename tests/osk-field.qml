// Program testowy klawiatury ekranowej (scripts/test-osk.sh, tests/osk_pan.py): okno z polem tekstowym na dole
// (zakrytym przez klawiaturę) i napisem na górze. Argumenty po „--”: title=NAZWA
import QtQuick

Window {
    id: w
    title: Qt.application.arguments.find(a => a.indexOf("title=") === 0)?.slice(6) || "pole"
    width: 700; height: 600
    visible: true
    color: "#2d6cdf"
    Text { x: 20; y: 16; text: "GÓRA OKNA"; color: "white"; font.pixelSize: 22 }
    Rectangle {
        x: 20; width: parent.width - 40; height: 44
        anchors.bottom: parent.bottom; anchors.bottomMargin: 24
        color: "white"
        TextInput { id: field; anchors.fill: parent; anchors.margins: 10; font.pixelSize: 20; focus: true }
    }
    Component.onCompleted: field.forceActiveFocus()
}
