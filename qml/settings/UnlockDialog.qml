import QtQuick
import Kafel.Ui
import KafelSettings.Core

// Hasło do zaszyfrowanej partycji (LUKS, BitLocker)
Modal {
    id: dlg
    property string volume
    property string label
    property bool waiting: false
    title: qsTr("Zaszyfrowany nośnik")
    okText: waiting ? qsTr("Odblokowywanie…") : qsTr("Odblokuj")
    okEnabled: !waiting && field.text !== ""

    function start(id, name) { volume = id; label = name; field.text = ""; waiting = false; open(); field.input.forceActiveFocus() }
    onClosed: { field.text = ""; waiting = false }
    onAccepted: { if (!okEnabled) return; const t = field.text; field.text = ""; error = ""; waiting = true; Disks.unlock(volume, t) }
    Connections {
        target: Disks
        enabled: dlg.opened
        function onUnlocked(volume) { if (volume === dlg.volume) dlg.close() }
        function onUnlockFailed(volume, message) { if (volume !== dlg.volume) return; dlg.waiting = false; dlg.error = message; field.input.forceActiveFocus() }
    }
    Label { width: parent.width; textFormat: Text.PlainText; text: qsTr("Podaj hasło, aby otworzyć „%1”.").arg(dlg.label) }
    TextField { id: field; width: parent.width; password: true; enabled: !dlg.waiting; onAccepted: dlg.accepted() }
}
