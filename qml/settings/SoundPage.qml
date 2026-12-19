import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Dźwięk"
    description: "Urządzenie domyślne i głośność. Głośność zmienisz też w zasobniku i klawiszami multimedialnymi."
    property var sinks: []
    property var sources: []
    property bool loaded: false
    // lista z serwera dźwięku przychodzi z tła (okno nie zamiera, gdy PipeWire nie odpowiada)
    function refresh() { Backend.refreshAudio() }
    Connections {
        target: Backend
        function onAudioListed(sinks, sources) {
            page.loaded = true
            if (outSlider.dragging || inSlider.dragging) return      // nie cofaj suwaka w trakcie przeciągania
            page.sinks = sinks
            page.sources = sources
        }
    }
    Component.onCompleted: refresh()
    Timer { interval: 2500; running: page.visible; repeat: true; onTriggered: page.refresh() }

    // od razu w interfejsie (polecenie idzie w tle, odświeżenie potwierdzi)
    function markDefault(kind, name) {
        var f = x => Object.assign({}, x, { isDefault: x.name === name })
        if (kind === "sink") sinks = sinks.map(f); else sources = sources.map(f)
    }
    function defaultOf(list) { for (var i = 0; i < list.length; ++i) if (list[i].isDefault) return list[i]; return list.length ? list[0] : null }
    function setVolume(kind, v) {
        var d = defaultOf(kind === "sink" ? sinks : sources)
        if (!d) return
        Backend.setAudioVolume(kind, d.name, v)
        var f = x => x.isDefault ? Object.assign({}, x, { volume: v }) : x
        if (kind === "sink") sinks = sinks.map(f); else sources = sources.map(f)
    }
    function toggleMute(kind) {
        var d = defaultOf(kind === "sink" ? sinks : sources)
        if (!d) return
        Backend.setAudioMute(kind, d.name, !d.muted)
        var f = x => x.isDefault ? Object.assign({}, x, { muted: !d.muted }) : x
        if (kind === "sink") sinks = sinks.map(f); else sources = sources.map(f)
    }

    Label { visible: !page.loaded; text: "Sprawdzanie urządzeń…"; secondary: true }

    component Devices: Section {
        id: sec
        property string kind
        property var devices: []
        property alias slider: vol
        readonly property var current: page.defaultOf(devices)
        visible: page.loaded
        SettingRow {
            visible: sec.current !== null
            icon: sec.kind === "sink" ? "sound" : "microphone"
            title: "Głośność"
            description: sec.current ? (sec.current.muted ? "Wyciszone" : Math.round(Math.min(1, sec.current.volume) * 100) + "%") : ""
            Slider { id: vol; width: 240; anchors.verticalCenter: parent.verticalCenter
                     value: sec.current ? Math.min(1, sec.current.volume) : 0
                     onMoved: (v) => page.setVolume(sec.kind, v) }
            Button { text: sec.current && sec.current.muted ? "Włącz" : "Wycisz"; onClicked: page.toggleMute(sec.kind) }
        }
        Repeater {
            model: sec.devices
            SettingRow {
                id: dev
                required property var modelData
                title: modelData.description || modelData.name
                icon: sec.kind === "sink" ? "sound" : "microphone"
                iconColor: modelData.isDefault ? Style.accentInk : Style.subtext
                clickable: true
                selected: modelData.isDefault
                onClicked: { Backend.setDefaultAudio(sec.kind, modelData.name); page.markDefault(sec.kind, modelData.name) }
                Radio { checked: dev.selected; anchors.verticalCenter: parent.verticalCenter }
            }
        }
        SettingRow {
            visible: sec.devices.length === 0
            icon: "warning"; iconColor: Style.subtext
            title: sec.kind === "sink" ? "Nie znaleziono urządzeń wyjściowych" : "Nie znaleziono mikrofonów"
            description: sec.kind === "sink" ? "Serwer dźwięku (PipeWire) nie odpowiada albo brak karty dźwiękowej." : ""
        }
    }

    Devices { id: outSec; title: "Wyjście (głośniki, słuchawki)"; kind: "sink"; devices: page.sinks }
    Devices { id: inSec; title: "Wejście (mikrofon)"; kind: "source"; devices: page.sources }
    property alias outSlider: outSec.slider
    property alias inSlider: inSec.slider
}
