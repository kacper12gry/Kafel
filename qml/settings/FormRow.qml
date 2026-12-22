import QtQuick
import Kafel.Ui

// Wiersz formularza w oknie: podpis z lewej, kontrolka z prawej (rozciągnięta na resztę szerokości)
Item {
    id: row
    property string label
    default property alias control: slot.data
    width: parent ? parent.width : 400
    height: Math.max(Style.controlHeight, slot.childrenRect.height)
    Label { width: 160; height: Style.controlHeight; text: row.label; verticalAlignment: Text.AlignVCenter }
    Item { id: slot; x: 168; width: parent.width - x; height: childrenRect.height }
}
