// Program Qt Quick z kontrolkami w domyślnym stylu (scripts/test-qt-programs.sh); tytuł okna z argumentu po „--”
import QtQuick
import QtQuick.Controls

ApplicationWindow {
    width: 360; height: 240; visible: true
    title: Qt.application.arguments[Qt.application.arguments.length - 1]
    Column { anchors.centerIn: parent; spacing: 8
        Button { text: "Przycisk" }
        CheckBox { text: "Pole"; checked: true }
        Slider { value: 0.4 } }
}
