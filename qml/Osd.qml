import QtQuick
import Kafel.Core
import Kafel.Ui

// Wskaźnik głośności, jasności, trybu zasilania i odtwarzacza (pokazuje go ShellWindow.showOsd).
Rectangle {
    id: osd
    property var shell
    z: 260001
    visible: opacity > 0
    opacity: shell.osdKind !== "" ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Style.ms(150) } }
    anchors.horizontalCenter: parent.horizontalCenter
    y: parent.height - KTheme.taskbarHeight - height - 60
    width: 260; height: 64
    color: KTheme.overlay
    border.color: KTheme.accent; border.width: 2
    readonly property bool profile: shell.osdKind === "profile"
    readonly property bool zoom: shell.osdKind === "zoom"
    readonly property bool pointerMode: shell.osdKind === "pointerMode"
    readonly property bool media: shell.osdKind === "media"
    readonly property int profileIndex: PowerProfiles.profiles.indexOf(PowerProfiles.active)
    readonly property real level: profile ? (profileIndex + 1) / Math.max(1, PowerProfiles.profiles.length)
                                  : shell.osdKind === "brightness" ? SysStatus.brightness : shell.osdKind === "dnd" ? (shell.dnd ? 1 : 0)
                                  : zoom ? (shell.magnifier.target - 1) / (shell.magnifier.maximum - 1) : pointerMode ? (KeyAssist.pointerMode ? 1 : 0)
                                  : shell.osdKind === "mic" ? (Audio.micMuted ? 0 : (Audio.items[Audio.source] || {}).volume || 0)
                                  : Audio.muted ? 0 : Audio.volume
    readonly property real full: shell.osdKind === "volume" || shell.osdKind === "mic" ? Audio.maximum : 1      // koniec paska
    readonly property string nameText: osd.zoom ? qsTr("Lupa") : osd.pointerMode ? qsTr("Wskaźnik na strzałkach") : osd.profile ? qsTr("Tryb zasilania") : shell.osdKind === "dnd" ? qsTr("Nie przeszkadzaj") : shell.osdKind === "brightness" ? qsTr("Jasność") : shell.osdKind === "mic" ? (Audio.micMuted ? qsTr("Mikrofon wyłączony") : qsTr("Mikrofon włączony")) : Audio.muted ? qsTr("Głośność: wyciszona") : qsTr("Głośność")
    readonly property string valueText: osd.zoom ? (shell.magnifier.target > 1 ? Math.round(shell.magnifier.target * 100) + "%" : qsTr("wyłączona")) : osd.pointerMode ? (KeyAssist.pointerMode ? qsTr("włączony") : qsTr("wyłączony")) : osd.profile ? PowerProfiles.label(PowerProfiles.active) : shell.osdKind === "dnd" ? (shell.dnd ? qsTr("włączone") : qsTr("wyłączone")) : Math.round(osd.level * 100) + "%"
    // dla czytnika ekranu
    readonly property string spoken: media ? (Media.playing ? qsTr("Odtwarzanie") : qsTr("Wstrzymano")) + (Media.title ? ": " + Media.title : "")
                                     : shell.osdKind === "mic" ? nameText : nameText + ", " + valueText
    // odtwarzacz: stan i tytuł zamiast paska
    Column {
        visible: osd.media
        x: 14; y: 9; width: parent.width - 28; spacing: 3
        Text {
            width: parent.width; elide: Text.ElideRight
            textFormat: Text.PlainText
            text: (Media.playing ? qsTr("Odtwarzanie") : qsTr("Wstrzymano")) + (Media.player ? " · " + Media.player : "")
            color: KTheme.text; font.family: KTheme.font; font.pixelSize: 13
        }
        Text {
            width: parent.width; elide: Text.ElideRight
            textFormat: Text.PlainText
            text: Media.title ? (Media.artist ? Media.artist + " – " : "") + Media.title : ""
            color: KTheme.text; opacity: 0.75; font.family: KTheme.font; font.pixelSize: 12
        }
    }
    Text {
        visible: !osd.media
        x: 14; y: 8
        text: osd.nameText
        color: KTheme.text; font.family: KTheme.font; font.pixelSize: 13
    }
    Text {
        visible: !osd.media
        anchors.right: parent.right; anchors.rightMargin: 14; y: 8
        text: osd.valueText
        color: KTheme.text; font.family: KTheme.font; font.pixelSize: 13
    }
    Rectangle { visible: !osd.media; x: 14; y: 40; width: parent.width - 28; height: 6; color: KTheme.track }
    Rectangle { visible: !osd.media; x: 14; y: 40; width: (parent.width - 28) * Math.max(0, Math.min(1, osd.level / osd.full)); height: 6; color: KTheme.accent }
}
