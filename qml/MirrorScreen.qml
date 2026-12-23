import QtQuick
import QtQuick.Window
import Kafel.Core

// Monitor, który powtarza obraz ekranu głównego (Ustawienia → Wyświetlacz). Nie jest częścią pulpitu: nie ma na nim
// okien ani wskaźnika, programy go nie widzą.
Window {
    id: host
    property var shell
    property string screenName
    color: "black"
    title: qsTr("Kafel – kopia ") + screenName
    visible: false                                // pokazuje je Displays.place, jak ExtraScreen
    Component.onCompleted: Displays.place(host, screenName)
    ScreenMirror { anchors.fill: parent; source: host.shell }
}
