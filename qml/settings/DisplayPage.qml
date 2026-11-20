import QtQuick
import QtQuick.Window
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Wyświetlacz"
    property double chosen: SystemConfig.displayScale

    // --- rozdzielczość ---
    property var outs: []
    property int outIndex: 0
    property int selW: 0
    property int selH: 0
    property double selHz: 0
    property bool applying: false
    property bool confirming: false
    property string savedForLogin: ""      // tryb KMS: rozdzielczość zapisana, zmieni się po zalogowaniu
    property int countdown: 15
    property var prevMode: null
    readonly property var head: outs.length > outIndex ? outs[outIndex] : null
    function refreshOutputs() {
        outs = Backend.outputs()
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
    Connections {
        target: Backend
        function onOutputModeApplied(ok) {
            page.applying = false
            if (ok && page.head && page.head.applyOnLogin) page.savedForLogin = page.selW + " × " + page.selH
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

    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Skalowanie powiększa Kafla i aplikacje na ekranach o dużej rozdzielczości. Ekran Start może mieć własną skalę."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14
    }

    // --- rozdzielczość ekranu ---
    Text { text: "Rozdzielczość"; color: Theme.text; font.family: Theme.font; font.pixelSize: 18 }
    Text {
        visible: !page.head
        width: parent.width; wrapMode: Text.WordWrap
        text: "Zmiana rozdzielczości jest niedostępna w tej sesji (host sesji nie udostępnia zarządzania wyjściami albo Kafel działa w oknie)."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14
    }
    Text {
        visible: page.savedForLogin !== ""
        width: parent.width; wrapMode: Text.WordWrap
        text: "Zapisano rozdzielczość " + page.savedForLogin + ". Kafel rysuje bezpośrednio na karcie graficznej, więc nowa rozdzielczość zacznie obowiązywać po ponownym zalogowaniu."
        color: Theme.accent; font.family: Theme.font; font.pixelSize: 14
    }
    Column {
        visible: !!page.head && !page.confirming
        width: parent.width; spacing: 12
        Text { visible: page.outs.length > 1; text: page.head ? page.head.name + " – " + page.head.description : ""
               color: Theme.subtext; font.family: Theme.font; font.pixelSize: 13 }
        Flow {
            width: parent.width; spacing: 8
            Repeater {
                model: page.resolutions()
                SButton {
                    required property var modelData
                    text: modelData.w + " × " + modelData.h + (modelData.preferred ? "  ★" : "")
                    checked: modelData.w === page.selW && modelData.h === page.selH
                    onClicked: {
                        page.selW = modelData.w; page.selH = modelData.h
                        var r = page.rates(); page.selHz = r.length ? r[0] : 0
                    }
                }
            }
        }
        Flow {
            visible: page.rates().length > 1
            width: parent.width; spacing: 8
            Text { height: 34; verticalAlignment: Text.AlignVCenter; text: "Odświeżanie:"; color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14 }
            Repeater {
                model: page.rates()
                SButton {
                    required property real modelData
                    text: modelData.toFixed(modelData % 1 < 0.05 ? 0 : 2) + " Hz"
                    checked: Math.abs(modelData - page.selHz) < 0.5
                    onClicked: page.selHz = modelData
                }
            }
        }
        Row {
            spacing: 10
            SButton {
                text: page.applying ? "Stosowanie…" : "Zastosuj"
                primary: true
                enabled: !page.applying && !page.sameAsCurrent()
                onClicked: { page.applying = true; Backend.outputSetMode(page.head.name, page.selW, page.selH, page.selHz) }
            }
            SButton { text: "Odśwież"; onClicked: page.refreshOutputs() }
        }
        Text { text: "Gwiazdką (★) oznaczono rozdzielczość zalecaną przez monitor."
               color: Theme.subtext; font.family: Theme.font; font.pixelSize: 12 }
    }
    Rectangle {
        visible: page.confirming
        width: parent.width; height: cf.implicitHeight + 28
        color: Theme.panel; border.color: Theme.accent; border.width: 2
        Column {
            id: cf
            x: 16; y: 14; width: parent.width - 32; spacing: 12
            Text { text: "Zachować tę rozdzielczość?"; color: Theme.text; font.family: Theme.font; font.pixelSize: 17 }
            Text { text: "Jeśli nic nie zrobisz, za " + page.countdown + " s wróci poprzednia."
                   color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14 }
            Row {
                spacing: 10
                SButton { text: "Zachowaj"; primary: true
                          onClicked: { confirmTimer.stop(); page.confirming = false; Backend.outputConfirm(); page.refreshOutputs() } }
                SButton { text: "Przywróć"
                          onClicked: { confirmTimer.stop(); page.confirming = false; Backend.outputRevert(); page.refreshOutputs() } }
            }
        }
    }

    Text { text: "Skala interfejsu"; color: Theme.text; font.family: Theme.font; font.pixelSize: 18 }
    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Pasek zadań, okna, panele i programy. Zmiana obowiązuje po ponownym zalogowaniu."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 13
    }
    Flow {
        width: parent.width; spacing: 8
        Repeater {
            model: [1.0, 1.25, 1.5, 1.75, 2.0]
            SButton {
                required property real modelData
                text: Math.round(modelData * 100) + "%"
                checked: Math.abs(SystemConfig.displayScale - modelData) < 0.01
                onClicked: SystemConfig.setDisplayScale(modelData)
            }
        }
    }

    Text { text: "Skala ekranu Start"; color: Theme.text; font.family: Theme.font; font.pixelSize: 18 }
    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Kafelki, lista aplikacji i wyszukiwanie – niezależnie od reszty. Mniejsza skala mieści więcej kafelków, "
              + "większa ułatwia dotyk. Zmiana obowiązuje od razu."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 13
    }
    Flow {
        width: parent.width; spacing: 8
        Repeater {
            model: [0, 0.75, 1.0, 1.25, 1.5, 1.75, 2.0]
            SButton {
                required property real modelData
                text: modelData === 0 ? "Jak reszta" : Math.round(modelData * 100) + "%"
                checked: modelData === 0 ? SystemConfig.startScale === 0 : Math.abs(SystemConfig.startScale - modelData) < 0.01
                onClicked: SystemConfig.setStartScale(modelData)
            }
        }
    }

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

    Text { text: "Światło nocne"; color: Theme.text; font.family: Theme.font; font.pixelSize: 18 }
    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Cieplejsze barwy wieczorem – mniej niebieskiego światła. Szybki przełącznik jest też w zasobniku "
              + "(ikona jasności). Działa w sesji Kafla na karcie graficznej; zmiany widać od razu."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 13
    }
    Flow {
        width: parent.width; spacing: 8
        Repeater {
            model: [{ id: "off", label: "Wyłączone" }, { id: "schedule", label: "Według harmonogramu" }, { id: "always", label: "Zawsze" }]
            SButton {
                required property var modelData
                text: modelData.label
                checked: SystemConfig.nightMode === modelData.id
                onClicked: page.saveNight(modelData.id)
            }
        }
    }
    Row {
        visible: SystemConfig.nightMode === "schedule"
        spacing: 10
        Repeater {
            model: [{ key: "from", label: "Od" }, { key: "to", label: "Do" }]
            Row {
                id: timeRow
                required property var modelData
                readonly property string value: modelData.key === "from" ? SystemConfig.nightFrom : SystemConfig.nightTo
                spacing: 4
                Text { width: 30; height: 34; verticalAlignment: Text.AlignVCenter; text: timeRow.modelData.label
                       color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14 }
                SButton { text: "−"; width: 34
                          onClicked: timeRow.modelData.key === "from" ? page.saveNight(undefined, page.shiftTime(timeRow.value, -30))
                                                                      : page.saveNight(undefined, undefined, page.shiftTime(timeRow.value, -30)) }
                Rectangle {
                    width: 64; height: 34; color: Theme.panel; border.color: Theme.line
                    Text { anchors.centerIn: parent; text: timeRow.value; color: Theme.text; font.family: Theme.font; font.pixelSize: 15 }
                }
                SButton { text: "+"; width: 34
                          onClicked: timeRow.modelData.key === "from" ? page.saveNight(undefined, page.shiftTime(timeRow.value, 30))
                                                                      : page.saveNight(undefined, undefined, page.shiftTime(timeRow.value, 30)) }
                Item { width: 14; height: 1 }
            }
        }
    }
    Row {
        spacing: 14
        opacity: SystemConfig.nightMode === "off" ? 0.6 : 1
        Text { height: 26; verticalAlignment: Text.AlignVCenter; text: "Barwa"; color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14 }
        SSlider {
            id: tempSlider
            width: 260
            value: (6000 - page.nightTemp) / 3500          // w prawo = cieplej
            onMoved: v => { page.nightTemp = Math.round((6000 - v * 3500) / 100) * 100; nightSave.restart() }
        }
        Rectangle { width: 26; height: 26; color: page.tint(page.nightTemp); border.color: Theme.line }
        Text { height: 26; verticalAlignment: Text.AlignVCenter; text: page.nightTemp + " K"
               color: Theme.text; font.family: Theme.font; font.pixelSize: 14 }
    }

    Rectangle {
        width: parent.width; height: info.implicitHeight + 28
        color: Theme.panel; border.color: Theme.line
        Column {
            id: info
            x: 16; y: 14; width: parent.width - 32; spacing: 8
            Text { text: "Ekran: " + Screen.width + " × " + Screen.height + " (rozmiar logiczny w tej sesji)"
                   color: Theme.text; font.family: Theme.font; font.pixelSize: 14 }
            Text { text: "Skala bieżącej sesji: " + Math.round(Screen.devicePixelRatio * 100) + "%"
                   color: Theme.text; font.family: Theme.font; font.pixelSize: 14 }
        }
    }
    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Układ wielu monitorów nie jest jeszcze dostępny."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 13
    }
}
