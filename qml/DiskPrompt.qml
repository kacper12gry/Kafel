import QtQuick
import Kafel.Core
import Kafel.Ui

// Nośniki wymienne (src/disks.*): dymki o włożonym, wysuniętym i wyrwanym nośniku oraz okno hasła do zaszyfrowanego.
// Okno zatrzymuje klawiaturę tak samo jak AuthDialog, ale ustępuje mu miejsca (i ekranowi blokady).
Item {
    id: prompt
    property var shell
    property string volume: ""          // zaszyfrowany nośnik czekający na hasło ("" = okno zamknięte)
    property string label
    property string error
    property bool busy: false
    property var toasts: ({})           // dysk → numer dymka
    property int statusToast: 0         // „Zapisywanie…” albo „Nie można wysunąć” – następny komunikat go zastępuje
    readonly property bool opened: volume !== "" && !shell.locked
    readonly property bool fieldFocused: field.input.activeFocus
    readonly property alias card: dlg

    anchors.fill: parent
    visible: opened

    Binding { target: Disks; property: "paused"; value: prompt.shell.locked }

    function ownsKeyboard() { return volume !== "" && !shell.locked && !shell.adminPasswordShown() }
    function focusField() {
        if (!ownsKeyboard()) return
        shell.takeKeyboard()
        field.input.forceActiveFocus()
    }
    function close() { volume = ""; field.text = ""; error = ""; busy = false }
    function submit() {
        if (!ownsKeyboard() || busy || field.text === "") return
        const t = field.text
        field.text = ""; error = ""; busy = true
        Disks.unlock(volume, t)
    }
    onOpenedChanged: {
        field.text = ""
        if (opened) { shell.authOpened(); focusField() }
        else shell.authClosed()
    }
    Connections {
        target: prompt.shell
        enabled: prompt.opened
        function onActiveFocusItemChanged() { if (prompt.ownsKeyboard() && !prompt.holdsFocus()) prompt.focusField() }
        function onActiveChanged() { if (prompt.ownsKeyboard() && !prompt.shell.active) prompt.shell.requestActivate() }
    }
    function holdsFocus() {
        for (let i = shell.activeFocusItem; i; i = i.parent) if (i === prompt) return true
        return false
    }

    // nazwy nośników są cudze, a dymek rozumie formatowanie
    function dropToast(drive) {
        if (toasts[drive] === undefined) return
        shell.closeToast(toasts[drive])
        delete toasts[drive]
    }
    function openDrive(d) {
        if (d.volumes.length === 1) Disks.open(d.volumes[0].id)
        else shell.showTrayPanel("disks", shell.width - 260)
    }

    Connections {
        target: Disks
        function onAdded(id) {
            const d = Disks.drive(id)
            if (!d.volumes) return
            prompt.dropToast(id)
            if (d.kind === "phone" || d.kind === "camera") {
                prompt.toasts[id] = prompt.shell.toast(d.name, d.kind === "phone" ? qsTr("Podłączono telefon.") : qsTr("Podłączono aparat."), false,
                                                       [{ key: "open", label: qsTr("Otwórz pliki") }], () => Disks.open(id))
                return
            }
            const one = d.volumes.length === 1 ? d.volumes[0] : null
            if (one && one.blank) {
                prompt.toasts[id] = prompt.shell.toast(one.label, qsTr("Nośnik jest niesformatowany albo ma nieznany system plików."), false,
                                                       [{ key: "format", label: qsTr("Formatuj…") }, { key: "eject", label: qsTr("Wysuń") }], (key) => key === "eject" ? Disks.eject(id) : Disks.partition(id))
                return
            }
            prompt.toasts[id] = prompt.shell.toast(one ? one.label : d.name,
                !one ? qsTr("Partycje: ") + d.volumes.map(v => v.label).join(", ") : one.locked ? qsTr("Nośnik jest zaszyfrowany.") : one.mounted ? qsTr("Nośnik gotowy do użycia.") : qsTr("Podłączono nośnik."),
                false,
                [{ key: "open", label: one && one.locked ? qsTr("Odblokuj") : qsTr("Otwórz") }, { key: "eject", label: qsTr("Wysuń") }],
                (key) => {
                    const now = Disks.drive(id)
                    if (!now.volumes) return
                    if (key === "eject") Disks.eject(id)
                    else prompt.openDrive(now)
                })
        }
        function onRemoved(id) {
            prompt.dropToast(id)
            if (prompt.volume !== "" && !Disks.drives.some(d => d.volumes.some(v => v.id === prompt.volume))) prompt.close()
        }
        function onOpened(path) { prompt.shell.hideTrayPanel(); prompt.shell.closeToast(prompt.statusToast); Launcher.openFile(path) }
        function onPasswordNeeded(volume, label) { prompt.shell.hideTrayPanel(); prompt.error = ""; prompt.busy = false; prompt.label = label; prompt.volume = volume }
        function onUnlocked(volume) { if (volume === prompt.volume) prompt.close() }
        function onUnlockFailed(volume, message) {
            if (volume !== prompt.volume) return
            prompt.busy = false; prompt.error = message; prompt.focusField()
        }
        function onWriting(id, name) {
            prompt.dropToast(id)
            prompt.shell.closeToast(prompt.statusToast)
            prompt.statusToast = prompt.shell.toast(qsTr("Zapisywanie danych…"), qsTr("Nie odłączaj jeszcze „%1”.").arg(name), true)
        }
        function onEjected(name, kind) {
            prompt.shell.closeToast(prompt.statusToast)
            prompt.shell.toast(qsTr("Można odłączyć „%1”").arg(name), kind === "phone" ? qsTr("Wszystkie pliki są zapisane.") : kind === "optical" ? qsTr("Płyta została wysunięta.") : kind === "card" ? qsTr("Kartę można bezpiecznie wyjąć.") : qsTr("Wszystkie dane są zapisane."))
        }
        function onPulledOut(name) {
            prompt.shell.toast(qsTr("Nośnik odłączony bez wysunięcia"), qsTr("Ostatnio zapisane pliki na „%1” mogą być uszkodzone. Następnym razem najpierw wybierz „Wysuń”.").arg(name), true)
        }
        function onAttention(title, message) { prompt.shell.closeToast(prompt.statusToast); prompt.statusToast = prompt.shell.toast(title, message, false) }
        function onFailed(title, message) { prompt.shell.closeToast(prompt.statusToast); prompt.statusToast = prompt.shell.toast(title, message, true) }
    }

    Rectangle { anchors.fill: parent; color: "black"; opacity: 0.5 }
    MouseArea { anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.AllButtons; onWheel: (w) => w.accepted = true
                onClicked: prompt.focusField() }
    Dialog {
        id: dlg
        width: Math.min(440, prompt.width - 24)
        x: (prompt.width - width) / 2
        y: Math.max(12, (Math.min(prompt.shell.oskTop, prompt.height) - height) / 2)
        title: qsTr("Zaszyfrowany nośnik")
        buttons: [{ id: "ok", label: prompt.busy ? qsTr("Odblokowywanie…") : qsTr("Odblokuj"), kind: "accent", enabled: !prompt.busy && field.text !== "" },
                  { id: "cancel", label: qsTr("Anuluj") }]
        onClicked: (id) => id === "ok" ? prompt.submit() : prompt.close()
        onRejected: prompt.close()
        Label { width: parent.width; textFormat: Text.PlainText; text: qsTr("Podaj hasło, aby otworzyć „%1”.").arg(prompt.label); maximumLineCount: 3; elide: Text.ElideRight }
        TextField {
            id: field
            width: parent.width
            password: true
            placeholder: prompt.busy ? qsTr("Sprawdzanie…") : qsTr("Hasło nośnika")
            onAccepted: prompt.submit()
            onKeyPressed: (e) => { if (e.key === Qt.Key_Escape) { prompt.close(); e.accepted = true } }
        }
        Label { visible: ShellKeys.capsLock; text: qsTr("Caps Lock jest włączony"); level: "caption"; secondary: true }
        Label { visible: SystemConfig.layoutCodes.length > 1; text: qsTr("Układ klawiatury: ") + prompt.shell.layoutCode; level: "caption"; secondary: true }
        Label { width: parent.width; visible: text !== ""; text: prompt.error; textFormat: Text.PlainText; color: Style.danger }
    }
}
