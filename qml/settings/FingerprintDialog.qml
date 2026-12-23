import QtQuick
import Kafel.Ui
import KafelSettings.Core

// Dodanie odcisku: wybór palca, potem kolejne przyłożenia do czytnika.
Modal {
    id: dlg
    property bool complete: false
    readonly property bool running: Fingerprint.enrolling
    title: qsTr("Dodaj odcisk palca")
    okText: complete ? qsTr("Gotowe") : running ? "" : qsTr("Dalej")
    onAccepted: { if (complete) close(); else { error = ""; Fingerprint.enroll(finger.current) } }
    onClosed: Fingerprint.stop()
    function start() {
        complete = false
        const free = Fingerprint.fingers().find(f => Fingerprint.enrolled.indexOf(f) < 0)
        finger.current = free || Fingerprint.fingers()[0]
        open()
    }
    Connections {
        target: Fingerprint
        enabled: dlg.opened
        function onEnrollFinished(ok, message) { if (ok) dlg.complete = true; else dlg.error = message }
    }
    FormRow {
        visible: !dlg.running && !dlg.complete; label: qsTr("Palec")
        Dropdown { id: finger; width: parent.width; onSelected: (v) => current = v
                   model: Fingerprint.fingers().map(f => ({ id: f, label: Fingerprint.label(f) + (Fingerprint.enrolled.indexOf(f) >= 0 ? " (" + qsTr("dodany") + ")" : "") })) }
    }
    Label { visible: dlg.running || dlg.complete; width: parent.width
            text: dlg.complete ? qsTr("Odcisk dodany: ") + Fingerprint.label(finger.current) + "." : Fingerprint.hint || qsTr("Przygotowywanie czytnika…") }
    Rectangle {
        visible: dlg.running || dlg.complete
        width: parent.width; height: 6
        color: Style.control
        Rectangle { height: parent.height; color: Style.accent; width: parent.width * (dlg.complete ? 1 : Fingerprint.stage / Math.max(1, Fingerprint.stages))
                    Behavior on width { NumberAnimation { duration: Style.ms(200) } } }
    }
}
