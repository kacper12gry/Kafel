import QtQuick
import QtQuick.Controls.Basic
import KafelSettings

// Suwak przewijania Ustawień: widoczny zawsze, gdy treść się nie mieści (styl Basic pokazuje go tylko
// w trakcie przewijania), cienki, a pod myszą i przy przeciąganiu szerszy.
ScrollBar {
    id: bar
    policy: size < 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
    minimumSize: 0.08
    padding: 2
    contentItem: Rectangle {
        implicitWidth: bar.hovered || bar.pressed ? 8 : 4
        implicitHeight: implicitWidth
        radius: width / 2
        color: bar.pressed ? Theme.text : bar.hovered ? Theme.subtext : Qt.rgba(Theme.subtext.r, Theme.subtext.g, Theme.subtext.b, 0.6)
        Behavior on implicitWidth { NumberAnimation { duration: 100 } }
    }
    background: Rectangle {
        implicitWidth: 12
        color: bar.hovered || bar.pressed ? Qt.rgba(Theme.line.r, Theme.line.g, Theme.line.b, 0.5) : "transparent"
    }
}
