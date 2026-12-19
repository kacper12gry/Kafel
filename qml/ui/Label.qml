import QtQuick

// Tekst w skali typograficznej Kafla: display (tytuł strony), title (nagłówek sekcji), subtitle (tytuł wiersza),
// body, caption. secondary = kolor pomocniczy.
Text {
    property string level: "body"
    property bool secondary: false
    color: secondary ? Style.subtext : Style.text
    font.family: Style.font
    font.pixelSize: level === "display" ? Style.displaySize : level === "title" ? Style.titleSize
                  : level === "subtitle" ? Style.subtitleSize : level === "caption" ? Style.captionSize : Style.bodySize
    font.weight: level === "display" ? Font.Light : Font.Normal
    wrapMode: Text.WordWrap
    linkColor: Style.accentInk
    onLinkActivated: (link) => Qt.openUrlExternally(link)
}
