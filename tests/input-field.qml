// Program testowy metody wprowadzania (tests/input_method.py): zwykłe pole i pole hasła; tytuł okna = zawartość „zwykłe|hasło”
import QtQuick

Window {
    id: w
    title: field.text + "|" + secret.text
    width: 600; height: 300
    visible: true
    color: "#2d6cdf"
    Column {
        x: 20; y: 20; spacing: 20
        Rectangle { width: 560; height: 44; TextInput { id: field; anchors.fill: parent; anchors.margins: 10; font.pixelSize: 20; focus: true; KeyNavigation.tab: secret } }
        Rectangle { width: 560; height: 44; TextInput { id: secret; anchors.fill: parent; anchors.margins: 10; font.pixelSize: 20; echoMode: TextInput.Password; KeyNavigation.tab: field } }
    }
}
