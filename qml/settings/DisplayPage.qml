import QtQuick
import QtQuick.Window
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: qsTr("Wyświetlacz")
    description: qsTr("Ekrany, rozdzielczość, skala interfejsu i światło nocne.")
    function scaleOf(name) { var own = SystemConfig.displayScales[name]; return own ? own : SystemConfig.displayScale }
    readonly property double screenScale: scaleOf(head ? head.name : "")
    readonly property double sessionScale: scaleOf(Screen.name)       // ekran, na którym stoi to okno

    // --- rozdzielczość ---
    property var outs: []
    property int outIndex: 0
    property int selW: 0
    property int selH: 0
    property double selHz: 0
    property bool applying: false
    property bool confirming: false
    onConfirmingChanged: if (confirming) contentY = 0      // pytanie jest na górze, a bez odpowiedzi zmiana się cofnie
    property string savedForLogin: ""      // rozdzielczość wyłączonego ekranu: zapisana, zacznie działać po zalogowaniu
    property bool refused: false           // karta albo monitor nie przyjęły trybu
    property int countdown: 15
    property var prevMode: null
    readonly property var head: outs.length > outIndex ? outs[outIndex] : null
    function refreshOutputs() {
        var picked = head ? head.name : ""         // lista zaczyna się od głównego – po jego zmianie kolejność jest inna
        outs = Backend.outputs()
        outIndex = Math.max(0, outs.findIndex(o => o.name === picked))
        loadLayout()
        if (head) {
            var c = head.current
            if (c) { selW = c.w; selH = c.h; selHz = c.hz }
        }
    }
    // unikalne rozdzielczości (malejąco) i częstotliwości wybranej
    function resolutions() {
        if (!head) return []
        var seen = {}, out = []
        for (var i = 0; i < head.modes.length; ++i) {
            var m = head.modes[i], k = m.w + "x" + m.h
            if (!seen[k]) { seen[k] = true; out.push({ w: m.w, h: m.h, preferred: m.preferred }) }
            else if (m.preferred) for (var j = 0; j < out.length; ++j) if (out[j].w === m.w && out[j].h === m.h) out[j].preferred = true
        }
        out.sort((a, b) => b.w * b.h - a.w * a.h)
        return out
    }
    function rates() {
        if (!head) return []
        var out = []
        for (var i = 0; i < head.modes.length; ++i)
            if (head.modes[i].w === selW && head.modes[i].h === selH) out.push(head.modes[i].hz)
        out.sort((a, b) => b - a)
        return out
    }
    function sameAsCurrent() {
        return head && head.current && head.current.w === selW && head.current.h === selH && Math.abs(head.current.hz - selHz) < 0.5
    }
    Component.onCompleted: refreshOutputs()
    function selectOutput(i) {
        outIndex = i
        var c = head ? head.current : null
        if (c && c.w) { selW = c.w; selH = c.h; selHz = c.hz }
        else if (head && head.modes.length) { var m = head.modes.find(x => x.preferred) || head.modes[0]; selW = m.w; selH = m.h; selHz = m.hz }
    }

    // --- układ kilku ekranów: kolejność od lewej, ekran główny, wyłączone (od razu, z potwierdzeniem) ---
    property var order: []
    property string primaryName: ""
    property var offList: []
    property var mirrorList: []            // kopie ekranu głównego
    property bool layoutSaved: false
    function loadLayout() {
        var on = outs.filter(o => o.enabled || o.lid).slice().sort((a, b) => (a.x || 0) - (b.x || 0)).map(o => o.name)
        var off = outs.filter(o => !o.enabled && !o.lid).map(o => o.name)
        // zapisany, jeszcze niezastosowany układ ma pierwszeństwo przed bieżącym
        var saved = SystemConfig.displayOrder.filter(n => outs.some(o => o.name === n))
        order = saved.length === outs.length ? saved : on.concat(off)
        var p = outs.find(o => o.primary)
        primaryName = SystemConfig.displayPrimary && outs.some(o => o.name === SystemConfig.displayPrimary) ? SystemConfig.displayPrimary : (p ? p.name : "")
        // wyłączone: zapisane w Ustawieniach i te, które teraz nie świecą
        offList = SystemConfig.displayOff.filter(n => outs.some(o => o.name === n) && n !== primaryName)
                      .concat(off.filter(n => SystemConfig.displayOff.indexOf(n) < 0))
        mirrorList = SystemConfig.displayMirror.filter(n => outs.some(o => o.name === n) && n !== primaryName)
    }
    function toggleMirror() {
        if (!head || head.name === primaryName) return
        mirrorList = mirrorList.indexOf(head.name) >= 0 ? mirrorList.filter(n => n !== head.name) : mirrorList.concat([head.name])
        layoutSaved = false
    }
    function outNamed(n) { return outs.find(o => o.name === n) }
    function moveSelected(d) {
        if (!head) return
        var i = order.indexOf(head.name), j = i + d
        if (i < 0 || j < 0 || j >= order.length) return
        var o = order.slice(); o[i] = o[j]; o[j] = head.name
        order = o; layoutSaved = false
    }
    function toggleSelected() {
        if (!head || head.name === primaryName) return
        offList = offList.indexOf(head.name) >= 0 ? offList.filter(n => n !== head.name) : offList.concat([head.name])
        layoutSaved = false
    }
    property bool confirmingLayout: false
    function saveLayout() { applying = true; layoutSaved = false; Backend.outputSetLayout(order, primaryName, offList, mirrorList) }
    Connections { target: SystemConfig; function onDisplayChanged() { if (!page.confirming) page.refreshOutputs() } }
    Connections {
        target: Backend
        function onOutputLayoutApplied(ok) {
            page.applying = false
            if (ok) { page.confirmingLayout = true; page.confirming = true; page.countdown = 15; confirmTimer.restart() }
            else { SystemConfig.setDisplayLayout(page.order, page.primaryName, page.offList, page.mirrorList); page.layoutSaved = true }
        }
        function onOutputModeApplied(ok) {
            page.confirmingLayout = false
            page.applying = false
            page.refused = !ok
            if (ok && page.head && (page.head.applyOnLogin || !page.head.enabled)) page.savedForLogin = page.selW + " × " + page.selH
            else if (ok) { page.confirming = true; page.countdown = 15; confirmTimer.restart() }
            page.refreshOutputs()
        }
    }
    Timer {
        id: confirmTimer
        interval: 1000; repeat: true
        onTriggered: {
            page.countdown--
            if (page.countdown <= 0) { stop(); page.confirming = false; Backend.outputRevert(); page.refreshOutputs() }
        }
    }

    readonly property bool multi: outs.length > 1
    function screenLabel(n) { var i = order.indexOf(n); return (i + 1) + "  ·  " + n }

    // na górze strony: bez odpowiedzi wraca poprzednie ustawienie, więc musi być widoczne
    InfoBar {
        visible: page.confirming
        kind: "warning"
        title: page.confirmingLayout ? qsTr("Zachować ten układ ekranów?") : qsTr("Zachować tę rozdzielczość?")
        text: (page.confirmingLayout ? qsTr("Jeśli nic nie zrobisz, za %1 s wróci poprzedni układ.") : qsTr("Jeśli nic nie zrobisz, za %1 s wróci poprzednia rozdzielczość.")).arg(page.countdown)
        Button { text: qsTr("Zachowaj"); kind: "accent"; onClicked: { confirmTimer.stop(); page.confirming = false; Backend.outputConfirm(); page.refreshOutputs() } }
        Button { text: qsTr("Przywróć"); onClicked: { confirmTimer.stop(); page.confirming = false; Backend.outputRevert(); page.refreshOutputs() } }
    }

    // --- kilka ekranów: schemat, kolejność, ekran główny ---
    Section {
        visible: page.multi
        title: qsTr("Ekrany")
        description: qsTr("Ekrany stoją obok siebie od lewej do prawej. Na ekranie głównym są ekran Start i pasek zadań; okno przeniesiesz na inny ekran, przeciągając je albo klawiszami Super+Shift+← / →. Kliknij ekran, żeby go wybrać.")
        CardBlock {
            Item {
                id: arrangement
                width: parent.width
                readonly property real total: page.order.reduce((s, n) => { const o = page.outNamed(n) || {}, c = o.current || {}; return s + ((o.rotation % 180 ? c.h : c.w) || 1920) }, 0)
                readonly property real k: Math.min(0.12, (width - 10 * page.order.length) / Math.max(1, total))
                height: 160
                Row {
                    anchors.centerIn: parent
                    spacing: Style.s2
                    Repeater {
                        model: page.order
                        Rectangle {
                            id: scr
                            required property string modelData
                            required property int index
                            readonly property var o: page.outNamed(modelData) || {}
                            readonly property var mode: (o.current && o.current.w) ? o.current : ((o.modes || [])[0] || { w: 1920, h: 1080 })
                            readonly property bool upright: !!o.rotation && o.rotation % 180 !== 0
                            readonly property bool off: page.offList.indexOf(modelData) >= 0
                            readonly property bool copy: page.mirrorList.indexOf(modelData) >= 0
                            readonly property bool chosen: !!page.head && page.head.name === modelData
                            anchors.verticalCenter: parent.verticalCenter
                            width: Math.max(96, (upright ? mode.h : mode.w) * arrangement.k); height: Math.min(arrangement.height, Math.max(64, (upright ? mode.w : mode.h) * arrangement.k))
                            color: off ? Style.bg : chosen ? Style.accent : scrMa.containsMouse ? Style.controlHover : Style.control
                            border.width: chosen ? 2 : 1
                            border.color: chosen ? Style.accent : Style.lineStrong
                            Column {
                                anchors.centerIn: parent
                                spacing: 2
                                readonly property color ink: scr.chosen && !scr.off ? Style.accentText : Style.text
                                Label { anchors.horizontalCenter: parent.horizontalCenter; text: String(scr.index + 1); level: "title"; color: parent.ink }
                                Label { anchors.horizontalCenter: parent.horizontalCenter; text: scr.modelData; level: "caption"; color: parent.ink; wrapMode: Text.NoWrap }
                                Label { anchors.horizontalCenter: parent.horizontalCenter; level: "caption"; color: parent.ink; wrapMode: Text.NoWrap
                                        visible: text !== ""; text: scr.o.lid ? qsTr("pokrywa zamknięta") : scr.off ? qsTr("wyłączony") : scr.copy ? qsTr("kopia") : (page.primaryName === scr.modelData ? qsTr("główny") : "") }
                            }
                            MouseArea { id: scrMa; anchors.fill: parent; hoverEnabled: true; onClicked: page.selectOutput(page.outs.findIndex(o => o.name === scr.modelData)) }
                        }
                    }
                }
            }
        }
        SettingRow {
            visible: !!page.head
            icon: "display"
            title: page.head ? qsTr("Ekran %1").arg(page.order.indexOf(page.head.name) + 1) + " – " + page.head.name : ""
            description: !page.head ? "" : page.head.lid ? qsTr("Wyłączony, bo pokrywa laptopa jest zamknięta. Wróci po otwarciu.") : page.head.description
            Button { icon: "arrow-left"; tip: qsTr("W lewo"); enabled: !!page.head && page.order.indexOf(page.head.name) > 0; onClicked: page.moveSelected(-1) }
            Button { icon: "arrow-right"; tip: qsTr("W prawo"); enabled: !!page.head && page.order.indexOf(page.head.name) < page.order.length - 1; onClicked: page.moveSelected(1) }
        }
        SettingRow {
            visible: !!page.head
            icon: "monitors"
            title: qsTr("Ekran główny")
            description: qsTr("Ekran Start, pasek zadań i paski boczne.")
            Switch { showState: false; checked: !!page.head && page.primaryName === page.head.name
                     enabled: !!page.head && page.primaryName !== page.head.name && page.offList.indexOf(page.head.name) < 0 && page.mirrorList.indexOf(page.head.name) < 0
                     onToggled: (v) => { if (v) { page.primaryName = page.head.name; page.layoutSaved = false } } }
        }
        SettingRow {
            visible: !!page.head
            icon: "copy"
            title: qsTr("Powielaj ekran główny")
            description: qsTr("Ten sam obraz co na głównym, np. na rzutniku podczas prezentacji.")
            Switch { checked: !!page.head && page.mirrorList.indexOf(page.head.name) >= 0
                     enabled: !!page.head && page.primaryName !== page.head.name && page.offList.indexOf(page.head.name) < 0
                     onToggled: page.toggleMirror() }
        }
        SettingRow {
            visible: !!page.head
            icon: "power"
            title: qsTr("Ekran włączony")
            description: qsTr("Wyłączonego ekranu Kafel nie używa. Ekranu głównego nie da się wyłączyć.")
            Switch { checked: !!page.head && page.offList.indexOf(page.head.name) < 0
                     enabled: !!page.head && page.primaryName !== page.head.name
                     onToggled: page.toggleSelected() }
        }
        CardBlock {
            Row {
                spacing: Style.s3
                Button { text: qsTr("Zastosuj układ"); kind: "accent"; enabled: !page.applying && !page.confirming; onClicked: page.saveLayout() }
                Label { anchors.verticalCenter: parent.verticalCenter; secondary: true; text: qsTr("Zmienia się od razu. Bez potwierdzenia wróci poprzedni.") }
            }
        }
    }
    InfoBar { visible: page.layoutSaved; kind: "success"; text: qsTr("Zapisano układ ekranów. Zacznie obowiązywać po ponownym zalogowaniu.") }

    // --- rozdzielczość ---
    Section {
        visible: !page.confirming
        title: page.multi && page.head ? qsTr("Rozdzielczość – ekran %1").arg(page.order.indexOf(page.head.name) + 1) : qsTr("Rozdzielczość")
        SettingRow {
            visible: !page.head
            icon: "info"; iconColor: Style.subtext
            title: qsTr("Zmiana rozdzielczości niedostępna")
            description: qsTr("Host sesji nie udostępnia zarządzania wyjściami albo Kafel działa w oknie.")
        }
        SettingRow {
            visible: !!page.head && !page.confirming
            icon: "display"
            title: qsTr("Rozdzielczość")
            description: page.head && !page.multi ? page.head.name + " – " + page.head.description : qsTr("★ – zalecana przez monitor")
            Dropdown {
                model: page.resolutions().map(r => ({ id: r.w + "x" + r.h, label: r.w + " × " + r.h + (r.preferred ? "  ★" : "") }))
                current: page.selW + "x" + page.selH
                onSelected: (id) => {
                    var p = id.split("x"); page.selW = parseInt(p[0]); page.selH = parseInt(p[1])
                    var r = page.rates(); page.selHz = r.length ? r[0] : 0
                }
            }
        }
        SettingRow {
            visible: !!page.head && !page.confirming && page.rates().length > 1
            icon: "refresh"
            title: qsTr("Częstotliwość odświeżania")
            Dropdown {
                model: page.rates().map(hz => ({ id: hz, label: hz.toFixed(hz % 1 < 0.05 ? 0 : 2) + " Hz" }))
                current: page.rates().find(hz => Math.abs(hz - page.selHz) < 0.5)
                onSelected: (id) => page.selHz = id
            }
        }
        CardBlock {
            visible: !!page.head && !page.confirming
            Row {
                spacing: Style.s2
                Button { text: page.applying ? qsTr("Stosowanie…") : qsTr("Zastosuj"); kind: "accent"; enabled: !page.applying && !page.sameAsCurrent()
                         onClicked: { page.applying = true; page.refused = false; page.savedForLogin = ""; Backend.outputSetMode(page.head.name, page.selW, page.selH, page.selHz) } }
                Button { icon: "refresh"; text: qsTr("Odśwież"); onClicked: page.refreshOutputs() }
            }
        }
    }
    InfoBar {
        visible: page.savedForLogin !== ""
        kind: "info"
        text: (page.head && !page.head.enabled ? qsTr("Zapisano rozdzielczość %1. Zacznie obowiązywać, gdy włączysz ekran.")
                                                 : qsTr("Zapisano rozdzielczość %1. Zacznie obowiązywać po ponownym zalogowaniu.")).arg(page.savedForLogin)
    }
    InfoBar { visible: page.refused; kind: "error"; text: qsTr("Nie udało się ustawić tej rozdzielczości. Została poprzednia.") }

    // --- obrót ---
    Section {
        visible: !!page.head && page.head.rotation !== undefined
        title: page.multi && page.head ? qsTr("Obrót – ekran %1").arg(page.order.indexOf(page.head.name) + 1) : qsTr("Obrót")
        SettingRow {
            icon: "refresh"
            title: qsTr("Obrót obrazu")
            description: qsTr("Dla monitora ustawionego pionowo albo do góry nogami. Od razu.")
            Dropdown {
                model: [{ id: 0, label: qsTr("Bez obrotu") }, { id: 90, label: qsTr("90° w prawo") }, { id: 180, label: "180°" }, { id: 270, label: qsTr("90° w lewo") }]
                current: page.head ? (SystemConfig.displayRotations[page.head.name] || 0) : 0
                onSelected: (id) => SystemConfig.setScreenRotation(page.head.name, id)
            }
        }
        SettingRow {
            visible: !!page.head && !!page.head.sensor
            icon: "tablet"
            title: qsTr("Obracaj razem z urządzeniem")
            description: qsTr("Według czujnika położenia. Blokadę obrotu włączysz w zasobniku.")
            Segmented {
                model: [{ id: "tablet", label: qsTr("W trybie tabletu") }, { id: "always", label: qsTr("Zawsze") }, { id: "off", label: qsTr("Nigdy") }]
                current: SystemConfig.autoRotate
                onSelected: (id) => SystemConfig.setAutoRotate(id)
            }
        }
    }

    // --- gry ---
    Section {
        visible: page.outs.some(o => o.tearing)
        title: qsTr("Gry")
        SettingRow {
            icon: "refresh"
            title: qsTr("Obraz bez czekania na odświeżenie")
            description: qsTr("Mniejsze opóźnienie na pełnym ekranie w grach z wyłączoną synchronizacją pionową. Przy szybkim ruchu obraz może się rozrywać.")
            Switch { checked: SystemConfig.tearing; onToggled: (v) => SystemConfig.setTearing(v) }
        }
    }

    // --- skala ---
    Section {
        title: qsTr("Skala")
        SettingRow {
            icon: "display"
            title: page.multi && page.head ? qsTr("Skala ekranu %1").arg(page.order.indexOf(page.head.name) + 1) + " – " + page.head.name : qsTr("Skala interfejsu")
            description: (page.multi ? qsTr("Każdy ekran ma własną skalę; inny wybierzesz u góry strony.") : qsTr("Pasek zadań, okna, panele i programy."))
                         + " " + qsTr("Od razu; starsze programy (X11) po ponownym uruchomieniu.")
            Dropdown {
                model: [1.0, 1.25, 1.5, 1.75, 2.0].map(v => ({ id: v, label: Math.round(v * 100) + "%" }))
                current: [1.0, 1.25, 1.5, 1.75, 2.0].find(v => Math.abs(page.screenScale - v) < 0.01)
                onSelected: (id) => SystemConfig.setScreenScale(page.head ? page.head.name : "", id, !page.multi)
            }
        }
        SettingRow {
            icon: "themes"
            title: qsTr("Skala ekranu Start")
            description: qsTr("Kafelki, lista aplikacji i wyszukiwanie – niezależnie od reszty. Mniejsza mieści więcej kafelków, większa ułatwia dotyk. Od razu.")
            Dropdown {
                model: [0, 0.75, 1.0, 1.25, 1.5, 1.75, 2.0].map(v => ({ id: v, label: v === 0 ? qsTr("Jak reszta") : Math.round(v * 100) + "%" }))
                current: SystemConfig.startScale === 0 ? 0 : [0.75, 1.0, 1.25, 1.5, 1.75, 2.0].find(v => Math.abs(SystemConfig.startScale - v) < 0.01)
                onSelected: (id) => SystemConfig.setStartScale(id)
            }
        }
        SettingRow {
            icon: "info"; iconColor: Style.subtext
            title: qsTr("Bieżąca sesja")
            description: qsTr("Ekran %1 × %2 (rozmiar logiczny), skala %3%").arg(Screen.width).arg(Screen.height).arg(Math.round(page.sessionScale * 100))
        }
    }

    // --- światło nocne ---
    // --- światło nocne ---
    property int nightTemp: SystemConfig.nightTemperature
    Connections { target: SystemConfig; function onNightLightChanged() { if (!tempSlider.dragging) page.nightTemp = SystemConfig.nightTemperature } }
    function saveNight(mode, from, to) {
        SystemConfig.setNightLight(mode === undefined ? SystemConfig.nightMode : mode, page.nightTemp,
                                   from === undefined ? SystemConfig.nightFrom : from, to === undefined ? SystemConfig.nightTo : to)
    }
    // „HH:mm” przesunięte o minuty (w obrębie doby)
    function shiftTime(t, minutes) {
        const p = t.split(":"), m = ((parseInt(p[0]) * 60 + parseInt(p[1]) + minutes) % 1440 + 1440) % 1440
        return String(Math.floor(m / 60)).padStart(2, "0") + ":" + String(m % 60).padStart(2, "0")
    }
    // barwa podglądu (to samo przybliżenie co w Kaflu, znormalizowane do 6500 K)
    function tint(k) {
        const t = k / 100
        const g = (99.4708025861 * Math.log(t) - 161.1195681661) / 254.1
        const b = t <= 19 ? 0 : (138.5177312231 * Math.log(t - 10) - 305.0447927307) / 250.0
        return Qt.rgba(1, Math.max(0, Math.min(1, g)), Math.max(0, Math.min(1, b)), 1)
    }
    Timer { id: nightSave; interval: 150; onTriggered: page.saveNight() }

    Section {
        title: qsTr("Światło nocne")
        description: qsTr("Cieplejsze barwy wieczorem – mniej niebieskiego światła. Szybki przełącznik jest też w zasobniku (ikona jasności). Działa w sesji Kafla na karcie graficznej; zmiany widać od razu.")
        SettingRow {
            icon: "moon"
            title: qsTr("Światło nocne")
            Segmented {
                model: [{ id: "off", label: qsTr("Wyłączone") }, { id: "schedule", label: qsTr("Harmonogram") }, { id: "always", label: qsTr("Zawsze") }]
                current: SystemConfig.nightMode
                onSelected: (id) => page.saveNight(id)
            }
        }
        Repeater {
            model: SystemConfig.nightMode === "schedule" ? [{ key: "from", label: qsTr("Od godziny") }, { key: "to", label: qsTr("Do godziny") }] : []
            SettingRow {
                id: timeRow
                required property var modelData
                readonly property string value: modelData.key === "from" ? SystemConfig.nightFrom : SystemConfig.nightTo
                function shift(m) {
                    if (modelData.key === "from") page.saveNight(undefined, page.shiftTime(value, m))
                    else page.saveNight(undefined, undefined, page.shiftTime(value, m))
                }
                title: modelData.label
                icon: "refresh"
                Button { icon: "minus"; tip: qsTr("Pół godziny wcześniej"); onClicked: timeRow.shift(-30) }
                Rectangle {
                    width: 72; height: Style.controlHeight
                    color: Style.control; border.color: Style.lineStrong; border.width: Style.border
                    Label { anchors.centerIn: parent; text: timeRow.value; level: "subtitle" }
                }
                Button { icon: "plus"; tip: qsTr("Pół godziny później"); onClicked: timeRow.shift(30) }
            }
        }
        SettingRow {
            icon: "appearance"
            title: qsTr("Barwa")
            description: qsTr("%1 K – w prawo cieplej").arg(page.nightTemp)
            enabled: SystemConfig.nightMode !== "off"
            Slider {
                id: tempSlider
                width: 220
                anchors.verticalCenter: parent.verticalCenter
                value: (6000 - page.nightTemp) / 3500          // w prawo = cieplej
                onMoved: v => { page.nightTemp = Math.round((6000 - v * 3500) / 100) * 100; nightSave.restart() }
            }
            Rectangle { width: 26; height: 26; color: page.tint(page.nightTemp); border.color: Style.lineStrong; anchors.verticalCenter: parent.verticalCenter }
        }
    }
}
