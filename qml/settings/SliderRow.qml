import QtQuick
import Kafel.Ui

// Wiersz z suwakiem: zapis dopiero po puszczeniu (albo chwilę po strzałce na klawiaturze) – zmiana szybkości
// myszy w trakcie przeciągania suwaka utrudniałaby trafienie, a każdy ruch zapisywałby plik ustawień.
SettingRow {
    id: row
    property real from: 0
    property real to: 1
    property real stepSize: 0
    property real saved: 0              // wartość z ustawień
    readonly property real value: slider.value
    signal committed(real value)
    onSavedChanged: if (!slider.dragging && !later.running) slider.value = saved
    Component.onCompleted: slider.value = saved
    Slider {
        id: slider
        width: 220
        anchors.verticalCenter: parent.verticalCenter
        from: row.from; to: row.to; stepSize: row.stepSize
        onMoved: if (!dragging) later.restart()
        onDraggingChanged: if (!dragging) later.restart()
    }
    Timer { id: later; interval: 200; onTriggered: if (slider.value !== row.saved) row.committed(slider.value) }
}
