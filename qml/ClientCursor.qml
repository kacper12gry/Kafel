import QtQuick
import QtWayland.Compositor

// Kursor programu pod wskaźnikiem: jego własna powierzchnia kursora (CursorShape.surface – osobno dla każdego
// programu). Zamiast WaylandCursorItem z Qt, który pokazuje ostatnią prośbę dowolnego programu: program w tle
// (np. po zmianie rozmiaru swojego okna) podmieniał kursor nad innym oknem i strzałki zostawały.
WaylandQuickItem {
    id: cursorItem
    property QtObject seat
    property QtObject cursorShape
    property real pixelRatio: 1          // skala ekranu, na którym stoi
    readonly property int hotspotX: cursorShape ? cursorShape.hotspotX : 0
    readonly property int hotspotY: cursorShape ? cursorShape.hotspotY : 0

    surface: cursorShape ? cursorShape.surface : null
    inputEventsEnabled: false
    enabled: false
    transform: Translate {
        // przy skali wyjścia innej niż devicePixelRatio element jest skalowany – przesunięcie punktu aktywnego też
        x: -cursorItem.hotspotX * (cursorItem.output ? cursorItem.output.scaleFactor / cursorItem.pixelRatio : 1)
        y: -cursorItem.hotspotY * (cursorItem.output ? cursorItem.output.scaleFactor / cursorItem.pixelRatio : 1)
    }

    // ikona przeciągania (jak w WaylandCursorItem)
    WaylandQuickItem {
        id: dragIcon
        property point offset
        inputEventsEnabled: false
        x: cursorItem.hotspotX + offset.x
        y: cursorItem.hotspotY + offset.y
        z: -1
        surface: cursorItem.seat ? cursorItem.seat.drag.icon : null
        Connections {
            target: dragIcon.surface
            function onOffsetForNextFrame(offset) { dragIcon.offset = offset }
        }
    }
}
