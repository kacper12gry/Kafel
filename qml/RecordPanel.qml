import QtQuick
import Kafel.Core
import Kafel.Ui

// Nagrywanie ekranu: wybór, co nagrać i z jakim dźwiękiem, potem odliczanie. Samo nagranie prowadzi Recorder (src/recorder.*);
// kończy je ten sam skrót albo czerwony zegar na pasku zadań.
Item {
    id: panel
    property var shell
    property bool opened: false
    property bool picking: false
    property int count: 0                       // 3, 2, 1; 0 = nie odlicza
    property var target: null
    readonly property bool active: opened || picking || count > 0
    readonly property Item card: dlg
    readonly property bool waitingForPick: picking
    // zapamiętane ustawienia; źródłem zawsze jest na początku cały ekran
    readonly property var options: Object.assign({ sound: true, microphone: false, cursor: true, fps: 30 }, shell.settings.record || {})
    property string kind: "screen"
    property string screen: ""
    function set(key, value) { const o = Object.assign({}, options); o[key] = value; shell.setSetting("record", o) }

    // skrót i menu: rozpocznij albo zakończ
    function toggle() {
        if (["starting", "recording", "paused"].indexOf(Recorder.state) >= 0) Recorder.stop()
        else if (active) cancel()
        else open()
    }
    function open() {
        if (shell.locked || Recorder.state !== "") return
        shell.startOpen = false
        shell.closeOverlays()
        shell.takeKeyboard()
        kind = "screen"; screen = shell.screenName
        Recorder.prepare(options.fps)
        opened = true
        keys.forceActiveFocus()
    }
    function cancel() { opened = false; count = 0; tick.stop(); keys.focus = false }
    function begin() {
        if (!Recorder.available) return
        opened = false
        if (kind === "screen") countdown({ kind: "screen", screen: screen })
        else { picking = true; Recorder.pick(kind) }
    }
    function countdown(what) { target = what; count = 3; tick.restart(); keys.forceActiveFocus() }
    Connections {
        target: Recorder
        function onPicked(what) { panel.picking = false; panel.countdown(what) }
        function onPickCancelled() { panel.picking = false }
        function onFinished(path, error) {
            if (!path) { shell.toast(qsTr("Nie udało się nagrać ekranu"), error, true); return }
            shell.toast(error ? qsTr("Nagranie przerwane i zapisane") : qsTr("Zapisano nagranie ekranu"), (error ? error + " " : "") + path, false,
                        [{ key: "play", label: qsTr("Odtwórz") }, { key: "folder", label: qsTr("Pokaż folder") }],
                        (key) => Launcher.openFile(key === "folder" ? path.slice(0, path.lastIndexOf("/")) : path))
        }
    }
    Connections { target: panel.shell; function onLockedChanged() { if (panel.shell.locked) panel.cancel() } }
    Timer {
        id: tick
        interval: 1000; repeat: true
        onTriggered: {
            if (--panel.count > 0) return
            stop()
            keys.focus = false
            // następna klatka: cyfry odliczania nie mogą trafić na film
            settle.restart()
        }
    }
    Timer { id: settle; interval: 120; onTriggered: Recorder.start(panel.target, panel.options) }

    anchors.fill: parent
    visible: opened || count > 0

    Rectangle { anchors.fill: parent; visible: panel.opened; color: "black"; opacity: 0.45 }
    MouseArea { anchors.fill: parent; enabled: panel.opened; hoverEnabled: true; acceptedButtons: Qt.AllButtons; onClicked: panel.cancel(); onWheel: (w) => w.accepted = true }
    Item {
        id: keys
        Keys.onPressed: (e) => {
            if (e.key === Qt.Key_Escape) panel.cancel()
            else if (panel.opened && (e.key === Qt.Key_Return || e.key === Qt.Key_Enter)) panel.begin()
            else if (panel.opened && e.key === Qt.Key_Left) panel.step(-1)
            else if (panel.opened && e.key === Qt.Key_Right) panel.step(1)
            e.accepted = true
        }
    }
    function step(d) {
        const ids = sources.model.map(m => m.id), i = ids.indexOf(kind) + d
        if (i >= 0 && i < ids.length) kind = ids[i]
    }

    // odliczanie: samo pole na środku, reszta ekranu działa
    Rectangle {
        anchors.centerIn: parent
        visible: panel.count > 0
        width: 132; height: 132
        color: Style.accent
        Label { anchors.centerIn: parent; text: panel.count; color: Style.accentText; font.pixelSize: 72; font.weight: Font.Light }
        MouseArea { anchors.fill: parent; onClicked: panel.cancel() }
    }

    component Option: Item {
        id: option
        property string label
        property string detail
        property string key
        width: parent ? parent.width : 0; height: 44
        Column {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - toggleSwitch.width - Style.s3
            Label { width: parent.width; text: option.label; wrapMode: Text.NoWrap; elide: Text.ElideRight }
            Label { width: parent.width; visible: text !== ""; text: option.detail; level: "caption"; secondary: true; wrapMode: Text.NoWrap; elide: Text.ElideRight }
        }
        Switch { id: toggleSwitch; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                 checked: panel.options[option.key]; onToggled: (v) => panel.set(option.key, v) }
    }
    readonly property var shortcut: { const a = Shortcuts.actions.find(x => x.id === "record"); return a && a.combos.length ? Shortcuts.keys(a.combos[0]).join("+") : "" }
    Dialog {
        id: dlg
        visible: panel.opened
        width: 440
        anchors.centerIn: parent
        title: qsTr("Nagrywanie ekranu")
        buttons: [{ id: "start", label: qsTr("Nagraj"), kind: "accent", enabled: Recorder.available }, { id: "cancel", label: qsTr("Anuluj") }]
        onClicked: (id) => id === "start" ? panel.begin() : panel.cancel()
        Segmented {
            id: sources
            model: [{ id: "screen", label: qsTr("Cały ekran") }, { id: "area", label: qsTr("Obszar") }, { id: "window", label: qsTr("Okno") }]
            current: panel.kind
            onSelected: (id) => panel.kind = id
        }
        Segmented {
            visible: panel.kind === "screen" && panel.shell.hosts.length > 1
            model: panel.shell.hosts.map(h => ({ id: h.screenName, label: h.isPrimary ? qsTr("Główny") : h.screenName }))
            current: panel.screen
            onSelected: (id) => panel.screen = id
        }
        Option { label: qsTr("Dźwięk komputera"); key: "sound"; visible: Audio.available }
        Option { label: qsTr("Mikrofon"); key: "microphone"; visible: Audio.available && Audio.sources.length > 0
                 detail: Audio.micMuted ? qsTr("Wyciszony – włącz go w panelu dźwięku") : "" }
        Option { label: qsTr("Kursor myszy"); key: "cursor" }
        Item {
            width: parent.width; height: 44
            Label { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Klatki na sekundę") }
            Segmented { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                        model: [{ id: 30, label: "30" }, { id: 60, label: "60" }]; current: panel.options.fps; onSelected: (id) => panel.set("fps", id) }
        }
        InfoBar { visible: !Recorder.available; width: parent.width; kind: "warning"; title: qsTr("Brak programu ffmpeg"); text: qsTr("Zapisuje film na dysku. Instalacja: ") + Recorder.installCommand }
        Label { visible: Recorder.available; width: parent.width; level: "caption"; secondary: true
                text: panel.shortcut ? qsTr("Koniec nagrania: %1 albo czerwony zegar na pasku zadań, przerwa: przycisk obok zegara. Zablokowanie ekranu też kończy nagranie.").arg(panel.shortcut)
                            : qsTr("Koniec nagrania: czerwony zegar na pasku zadań, przerwa: przycisk obok zegara. Zablokowanie ekranu też kończy nagranie.") }
    }
}
