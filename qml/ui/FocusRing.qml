import QtQuick

// Obramowanie fokusu klawiatury (Tab) – tylko gdy fokus przyszedł z klawiatury, nie z kliknięcia.
Rectangle {
    property Item target: parent
    anchors.fill: parent
    anchors.margins: -3
    color: "transparent"
    border.width: Style.focusWidth
    border.color: Style.text
    visible: !!target && target.activeFocus
             && (target.focusReason === Qt.TabFocusReason || target.focusReason === Qt.BacktabFocusReason)
    z: 10
}
