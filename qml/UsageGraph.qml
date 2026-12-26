import QtQuick
import Kafel.Ui

// Wykres ostatnich próbek (menedżer zadań): najnowsza po prawej. second – druga, przerywana seria w tej samej skali.
Item {
    id: graph
    property string title
    property string value
    property string detail
    property var first: []
    property var second: []
    property int points: 60
    property real limit: 1                  // wartość na górze; 0 = według danych (co najmniej floor)
    property real floor: 1
    readonly property real scaleTop: limit > 0 ? limit : Math.max(floor, ...first, ...second) * 1.1

    Label { id: head; text: graph.title; level: "subtitle" }
    Label { anchors.right: parent.right; anchors.baseline: head.baseline; text: graph.value; level: "subtitle"; color: Style.accentInk }
    Label { id: sub; anchors.top: head.bottom; width: parent.width; text: graph.detail; level: "caption"; secondary: true; wrapMode: Text.NoWrap; elide: Text.ElideRight }
    Rectangle {
        anchors.top: sub.bottom; anchors.topMargin: Style.s2; anchors.bottom: parent.bottom
        width: parent.width
        color: Style.control
        border.color: Style.line; border.width: Style.border
        Canvas {
            id: canvas
            anchors.fill: parent; anchors.margins: 1
            property color ink: Style.accentInk
            property color grid: Style.line
            onInkChanged: requestPaint()
            onGridChanged: requestPaint()
            Connections { target: graph; function onFirstChanged() { canvas.requestPaint() } }
            onPaint: {
                const c = getContext("2d"), w = width, h = height, step = w / (graph.points - 1)
                c.reset()
                c.strokeStyle = grid; c.lineWidth = 1
                for (let i = 1; i < 4; ++i) { const y = Math.round(h * i / 4) + 0.5; c.beginPath(); c.moveTo(0, y); c.lineTo(w, y); c.stroke() }
                const line = (data) => {
                    c.beginPath()
                    data.forEach((v, i) => {
                        const x = w - (data.length - 1 - i) * step, y = h - 1 - Math.min(1, v / graph.scaleTop) * (h - 3)
                        if (i) c.lineTo(x, y); else c.moveTo(x, y)
                    })
                }
                c.strokeStyle = ink; c.lineWidth = 2
                if (graph.first.length > 1) {
                    line(graph.first); c.stroke()
                    c.lineTo(w, h); c.lineTo(w - (graph.first.length - 1) * step, h); c.closePath()
                    c.fillStyle = Qt.rgba(ink.r, ink.g, ink.b, 0.18); c.fill()
                }
                if (graph.second.length > 1) { c.setLineDash([3, 2]); line(graph.second); c.stroke() }
            }
        }
    }
}
