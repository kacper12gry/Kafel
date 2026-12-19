import QtQuick

// Panel wysuwany (zasobnik, kalendarz, powiadomienia): powierzchnia z ramką, nagłówek i kolumna treści.
Rectangle {
    id: fly
    property string title
    default property alias content: col.data
    property alias spacing: col.spacing
    property int padding: Style.s4
    width: 300
    height: col.implicitHeight + 2 * padding + (title !== "" ? head.height + Style.s3 : 0)
    color: Style.surface
    border.width: Style.border
    border.color: Style.lineStrong
    MouseArea { anchors.fill: parent }          // kliknięcia w tło panelu nie przechodzą pod spód
    Label {
        id: head
        visible: fly.title !== ""
        x: fly.padding; y: fly.padding
        width: parent.width - 2 * fly.padding
        text: fly.title
        level: "subtitle"
        font.weight: Font.DemiBold
    }
    Column {
        id: col
        x: fly.padding
        y: fly.padding + (fly.title !== "" ? head.height + Style.s3 : 0)
        width: parent.width - 2 * fly.padding
        spacing: Style.s2
    }
}
