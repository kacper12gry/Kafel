import QtQuick
import Kafel.Core
import Kafel.Ui

// Wybór, co udostępnić, przy kilku monitorach: na każdym jego nazwa, a wybrany ma ramkę – widać, który to.
// Zasłania pulpit tylko brzegiem i nie przyjmuje kliknięć.
Item {
    id: frame
    property var host                   // ShellWindow albo ExtraScreen
    property var shell
    readonly property bool chosen: !!shell && shell.shareTarget === host
    anchors.fill: parent
    visible: !!shell && shell.sharePicking && shell.hosts.length > 1 && !shell.locked

    Rectangle {
        anchors.fill: parent
        visible: frame.chosen
        color: "transparent"
        border.color: KTheme.accent; border.width: 6
    }
    Rectangle {
        x: 6; y: 6
        width: name.implicitWidth + 24; height: name.implicitHeight + 12
        color: frame.chosen ? KTheme.accent : KTheme.overlay
        Text {
            id: name
            anchors.centerIn: parent
            text: frame.host ? frame.host.screenName : ""
            color: frame.chosen ? Style.accentText : KTheme.text
            font.family: KTheme.font; font.pixelSize: 20
        }
    }
}
