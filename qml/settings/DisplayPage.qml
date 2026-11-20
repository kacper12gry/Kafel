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
