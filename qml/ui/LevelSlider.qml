import QtQuick

// Suwak poziomu, który zmienia się też z zewnątrz (głośność): level to stan źródłowy, w trakcie przeciągania rządzi palec
Slider {
    id: ls
    property real level: 0
    Binding { target: ls; property: "value"; value: ls.level; when: !ls.dragging; restoreMode: Binding.RestoreNone }
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.NoButton
                onWheel: (w) => { if (ls.enabled) ls.setFromRatio(ls.ratio + (w.angleDelta.y > 0 ? 0.05 : -0.05)) } }
}
