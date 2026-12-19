import QtQuick

// Mała etykieta w kolorze akcentu (np. skrót układu klawiatury „PL”, „główny”).
Rectangle {
    property alias text: lbl.text
    property bool soft: false
    implicitWidth: Math.max(28, lbl.implicitWidth + 2 * Style.s2)
    implicitHeight: 22
    color: soft ? Style.accentSoft : Style.accent
    Label {
        id: lbl
        anchors.centerIn: parent
        level: "caption"
        wrapMode: Text.NoWrap
        font.weight: Font.DemiBold
        color: parent.soft ? Style.accentInk : Style.accentText
    }
}
