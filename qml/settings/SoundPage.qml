import QtQuick
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Dźwięk"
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
    Text { visible: !page.loaded; text: "Sprawdzanie urządzeń…"; color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14 }

    component DeviceList: Column {
        id: dl
        property string kind
        property var devices: []
        width: parent.width; spacing: 1
        Repeater {
            model: dl.devices
            Rectangle {
                required property var modelData
                width: dl.width; height: 42
                color: Theme.panel; border.color: Theme.line
                Rectangle { x: 14; anchors.verticalCenter: parent.verticalCenter; width: 16; height: 16; radius: 8
                            color: "transparent"; border.width: 2; border.color: modelData.isDefault ? Theme.accent : Theme.subtext
                            Rectangle { anchors.centerIn: parent; width: 8; height: 8; radius: 4; color: Theme.accent; visible: modelData.isDefault } }
                Text { x: 46; width: parent.width - 60; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideRight
                       text: modelData.description || modelData.name; color: Theme.text; font.family: Theme.font; font.pixelSize: 14 }
                MouseArea { anchors.fill: parent; onClicked: { Backend.setDefaultAudio(dl.kind, modelData.name); page.markDefault(dl.kind, modelData.name) } }
            }
        }
    }
    // od razu w interfejsie (polecenie idzie w tle, odświeżenie potwierdzi)
    function markDefault(kind, name) {
        var f = x => Object.assign({}, x, { isDefault: x.name === name })
        if (kind === "sink") sinks = sinks.map(f); else sources = sources.map(f)
    }
    function defaultOf(list) { for (var i = 0; i < list.length; ++i) if (list[i].isDefault) return list[i]; return list.length ? list[0] : null }

    Text { text: "Wyjście (głośniki, słuchawki)"; color: Theme.text; font.family: Theme.font; font.pixelSize: 18 }
    DeviceList { kind: "sink"; devices: page.sinks }
    Row {
        visible: page.defaultOf(page.sinks) !== null
        spacing: 14
        SSlider {
            id: outSlider
            width: 360
            value: page.defaultOf(page.sinks) ? Math.min(1, page.defaultOf(page.sinks).volume) : 0
            onMoved: (v) => { var d = page.defaultOf(page.sinks); Backend.setAudioVolume("sink", d.name, v) ; page.sinks = page.sinks.map(x => x.isDefault ? Object.assign({}, x, { volume: v }) : x) }
        }
        Text { anchors.verticalCenter: parent.verticalCenter; text: Math.round((page.defaultOf(page.sinks) ? page.defaultOf(page.sinks).volume : 0) * 100) + "%"
               color: Theme.text; font.family: Theme.font; font.pixelSize: 14 }
        SButton {
            text: page.defaultOf(page.sinks) && page.defaultOf(page.sinks).muted ? "Włącz dźwięk" : "Wycisz"
            onClicked: { var d = page.defaultOf(page.sinks); Backend.setAudioMute("sink", d.name, !d.muted); page.sinks = page.sinks.map(x => x.isDefault ? Object.assign({}, x, { muted: !d.muted }) : x) }
        }
    }
    Text { visible: page.loaded && page.sinks.length === 0; text: "Nie znaleziono urządzeń wyjściowych – serwer dźwięku (PipeWire) nie odpowiada albo brak karty dźwiękowej."
           color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14 }

    Text { text: "Wejście (mikrofon)"; color: Theme.text; font.family: Theme.font; font.pixelSize: 18 }
    DeviceList { kind: "source"; devices: page.sources }
    Row {
        visible: page.defaultOf(page.sources) !== null
        spacing: 14
        SSlider {
            id: inSlider
            width: 360
            value: page.defaultOf(page.sources) ? Math.min(1, page.defaultOf(page.sources).volume) : 0
            onMoved: (v) => { var d = page.defaultOf(page.sources); Backend.setAudioVolume("source", d.name, v); page.sources = page.sources.map(x => x.isDefault ? Object.assign({}, x, { volume: v }) : x) }
        }
        Text { anchors.verticalCenter: parent.verticalCenter; text: Math.round((page.defaultOf(page.sources) ? page.defaultOf(page.sources).volume : 0) * 100) + "%"
               color: Theme.text; font.family: Theme.font; font.pixelSize: 14 }
        SButton {
            text: page.defaultOf(page.sources) && page.defaultOf(page.sources).muted ? "Włącz mikrofon" : "Wycisz"
            onClicked: { var d = page.defaultOf(page.sources); Backend.setAudioMute("source", d.name, !d.muted); page.sources = page.sources.map(x => x.isDefault ? Object.assign({}, x, { muted: !d.muted }) : x) }
        }
    }
    Text { visible: page.loaded && page.sources.length === 0; text: "Nie znaleziono mikrofonów."; color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14 }
}
