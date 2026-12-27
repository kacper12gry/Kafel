import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: qsTr("Dźwięk")
    description: qsTr("Urządzenia, głośność programów i profile kart. Głośność zmienisz też na pasku i klawiszami multimedialnymi.")
    Component.onCompleted: Audio.start()
    function item(id) { return Audio.items[id] || ({}) }
    function percent(i) { return i.muted ? qsTr("Wyciszone") : Math.round((i.volume || 0) * 100) + "%" }

    InfoBar { visible: Audio.known && !Audio.available; kind: "error"; text: qsTr("Serwer dźwięku (PipeWire) nie działa. Kafel połączy się z nim, gdy tylko wystartuje.") }

    component Level: Row {
        property int target: 0
        readonly property var info: page.item(target)
        spacing: Style.s2
        LevelSlider { width: 200; anchors.verticalCenter: parent.verticalCenter; to: Audio.maximum; level: parent.info.volume || 0; onMoved: (v) => Audio.setVolume(parent.target, v) }
        Button { text: parent.info.muted ? qsTr("Włącz") : qsTr("Wycisz"); width: 84; onClicked: Audio.toggleMuted(parent.target) }
    }

    component Devices: Section {
        id: sec
        property bool output: true
        property var devices: []
        readonly property int current: output ? Audio.sink : Audio.source
        readonly property var info: page.item(current)
        visible: Audio.available
        SettingRow {
            visible: sec.current !== 0
            icon: sec.output ? "sound" : "microphone"
            title: qsTr("Głośność")
            description: page.percent(sec.info)
            Level { target: sec.current }
        }
        SettingRow {
            id: balanceRow
            readonly property real now: Math.abs(sec.info.balance || 0) < 0.01 ? 0 : sec.info.balance
            visible: sec.output && sec.current !== 0 && sec.info.balance !== undefined
            title: qsTr("Balans")
            description: now === 0 ? qsTr("Lewa i prawa strona tak samo głośno") : (now < 0 ? qsTr("Głośniej z lewej: ") : qsTr("Głośniej z prawej: ")) + Math.round(Math.abs(now) * 100) + "%"
            Row {
                spacing: Style.s2
                LevelSlider { width: 200; anchors.verticalCenter: parent.verticalCenter; from: -1; to: 1; stepSize: 0.05; level: balanceRow.now; onMoved: (v) => Audio.setBalance(sec.current, Math.abs(v) < 0.01 ? 0 : v) }
                Button { text: qsTr("Środek"); width: 84; enabled: balanceRow.now !== 0; onClicked: Audio.setBalance(sec.current, 0) }
            }
        }
        SettingRow {
            visible: sec.output && sec.current !== 0
            title: qsTr("Głośność do 150%")
            description: qsTr("Dla cichych nagrań i słabych głośników. Powyżej 100% dźwięk może trzeszczeć.")
            Switch { checked: SystemConfig.soundBoost; onToggled: (v) => SystemConfig.setSoundBoost(v) }
        }
        SettingRow {
            visible: (sec.info.ports || []).length > 1
            title: sec.output ? qsTr("Gniazdo") : qsTr("Mikrofon w użyciu")
            description: sec.output ? qsTr("Głośniki czy słuchawki tej samej karty. Po podłączeniu zmienia się samo.") : qsTr("Wbudowany czy podłączony. Po podłączeniu zmienia się samo.")
            Dropdown { model: sec.info.ports || []; current: sec.info.port; onSelected: (id) => Audio.setPort(sec.current, id) }
        }
        Repeater {
            model: sec.devices
            SettingRow {
                id: dev
                required property int modelData
                readonly property var info: page.item(modelData)
                title: info.name || ""
                description: info.detail || ""
                icon: sec.output ? "sound" : "microphone"
                iconColor: selected ? Style.accentInk : Style.subtext
                clickable: true
                selected: info.isDefault === true
                onClicked: Audio.setDefault(modelData)
                Radio { checked: dev.selected; anchors.verticalCenter: parent.verticalCenter }
            }
        }
        SettingRow {
            visible: Audio.known && sec.devices.length === 0
            icon: "warning"; iconColor: Style.subtext
            title: sec.output ? qsTr("Nie znaleziono urządzeń wyjściowych") : qsTr("Nie znaleziono mikrofonów")
            description: qsTr("Jeśli karta jest podłączona, sprawdź jej profil na dole strony.")
        }
    }

    component Programs: Section {
        id: progs
        property var streams: []
        property var devices: []
        visible: streams.length > 0
        Repeater {
            model: progs.streams
            SettingRow {
                id: prog
                required property int modelData
                readonly property var info: page.item(modelData)
                image: "image://icon/" + (info.icon || "application-x-executable")
                title: info.name || ""
                description: (info.detail ? info.detail + "  ·  " : "") + page.percent(info)
                Dropdown {
                    visible: progs.devices.length > 1; width: 180
                    model: [{ id: 0, label: qsTr("Domyślne") }].concat(progs.devices.map((d) => ({ id: d, label: page.item(d).name || "" })))
                    current: prog.info.target || 0
                    onSelected: (id) => Audio.setTarget(prog.modelData, id)
                }
                Level { target: prog.modelData }
            }
        }
    }

    Devices { title: qsTr("Wyjście (głośniki, słuchawki)"); devices: Audio.sinks }
    Devices { title: qsTr("Wejście (mikrofon)"); output: false; devices: Audio.sources }
    Programs { title: qsTr("Programy"); description: qsTr("Programy, które teraz odtwarzają dźwięk. Głośność każdego zostaje zapamiętana."); streams: Audio.streams; devices: Audio.sinks }
    Programs { title: qsTr("Programy, które nagrywają"); streams: Audio.recorders; devices: Audio.sources }
    Section {
        title: qsTr("Karty dźwiękowe")
        description: qsTr("Profil decyduje, które wyjścia i wejścia karty działają. W słuchawkach Bluetooth to wybór między lepszym dźwiękiem a działającym mikrofonem.")
        visible: Audio.cards.length > 0
        Repeater {
            model: Audio.cards
            SettingRow {
                id: card
                required property int modelData
                readonly property var info: page.item(modelData)
                icon: "sound"
                title: info.name || ""
                Dropdown { width: 320; model: card.info.profiles || []; current: card.info.profile; onSelected: (id) => Audio.setProfile(card.modelData, id) }
            }
        }
    }
}
