import QtQuick
import Kafel.Core
import Kafel.Ui

// Animacja otwierania: kafelek rozwija się na cały ekran w swoim kolorze, aż pojawi się okno.
Rectangle {
    id: splash
    property var shell
    z: 250000
    visible: false
    property string icon
    function play(item, c, ic) {
        var p = item.mapToItem(shell.contentRoot, 0, 0)
        hideAnim.stop()
        x = p.x; y = p.y; width = item.width; height = item.height
        color = c; icon = ic; opacity = 1; visible = true
        growAnim.restart()
        timeout.restart()
    }
    function finish() { if (visible) { timeout.stop(); hideAnim.restart() } }
    Image {
        anchors.centerIn: parent
        width: Math.min(128, parent.width * 0.5); height: width
        sourceSize: Qt.size(128, 128)
        source: splash.icon ? KTheme.icon(splash.icon) : ""
    }
    ParallelAnimation {
        id: growAnim
        NumberAnimation { target: splash; property: "x"; to: 0; duration: Style.ms(260); easing.type: Easing.OutCubic }
        NumberAnimation { target: splash; property: "y"; to: 0; duration: Style.ms(260); easing.type: Easing.OutCubic }
        NumberAnimation { target: splash; property: "width"; to: shell.width; duration: Style.ms(260); easing.type: Easing.OutCubic }
        NumberAnimation { target: splash; property: "height"; to: shell.height; duration: Style.ms(260); easing.type: Easing.OutCubic }
    }
    SequentialAnimation {
        id: hideAnim
        PauseAnimation { duration: Style.ms(120) }
        NumberAnimation { target: splash; property: "opacity"; to: 0; duration: Style.ms(220) }
        ScriptAction { script: splash.visible = false }
    }
    // aplikacja nie otworzyła okna (np. działa w tle) – nie zasłaniamy ekranu w nieskończoność
    Timer { id: timeout; interval: 3000; onTriggered: splash.finish() }
    MouseArea { anchors.fill: parent; onClicked: splash.finish() }
}
