import QtQuick
import Kafel.Core
import Kafel.Ui

// Klawiatura ekranowa (styl Windows 8): zadokowana na dole ekranu, ciemna, duże klawisze do pisania kciukami.
// Polskie znaki: przytrzymaj literę (a→ą, c→ć, e→ę, l→ł, n→ń, o→ó, s→ś, z→ż, x→ź). Shift: raz – jedna wielka
// litera, dwa razy – Caps Lock. Każdy klawisz ma własny TapHandler – kilka palców naraz działa.
// Pisze do pola powłoki z fokusem (hasło na ekranie blokady, Uruchom, wyszukiwanie), inaczej do programu (Osk).
Item {
    id: kb
    property var shell
    property bool shown: false
    property string page: "abc"            // abc | sym | sym2
    property bool shift: false
    property bool caps: false
    property bool ctrl: false
    property double lastShiftTap: 0
    signal hideRequested()

    readonly property var variants: ({ a: "ą", c: "ć", e: "ę", l: "ł", n: "ń", o: "ó", s: "ś", z: "ż", x: "ź" })     // bez tłumaczenia
    readonly property real units: 11.5
    readonly property real gap: Math.max(4, Math.round(width / 260))
    readonly property real unit: (width - 2 * gap - (units - 1) * gap) / units

    readonly property var pages: ({
        abc: [
            ["q", "w", "e", "r", "t", "y", "u", "i", "o", "p", { k: "bksp", w: 1.5 }],
            [{ k: "pad", w: 0.5 }, "a", "s", "d", "f", "g", "h", "j", "k", "l", { k: "enter", w: 2 }],
            [{ k: "shift", w: 1.25 }, "z", "x", "c", "v", "b", "n", "m", ",", ".", { k: "shift", w: 1.25 }],
            [{ k: "sym", w: 1.5, label: "&123" }, { k: "ctrl", w: 1.25, label: "Ctrl" }, { k: "space", w: 5.25 },
             { k: "left" }, { k: "right" }, { k: "hide", w: 1.5 }]
        ],
        sym: [
            ["1", "2", "3", "4", "5", "6", "7", "8", "9", "0", { k: "bksp", w: 1.5 }],
            ["@", "#", "$", "%", "&", "*", "-", "+", "(", ")", { k: "enter", w: 1.5 }],
            [{ k: "sym2", w: 1.25, label: "1/2" }, "!", "\"", "'", ":", ";", "/", "?", "=", "_", { k: "tab", w: 1.25, label: "Tab" }],
            [{ k: "abc", w: 1.5, label: "abc" }, { k: "ctrl", w: 1.25, label: "Ctrl" }, { k: "space", w: 5.25 },
             { k: "left" }, { k: "right" }, { k: "hide", w: 1.5 }]
        ],
        sym2: [
            ["[", "]", "{", "}", "<", ">", "~", "`", "^", "|", { k: "bksp", w: 1.5 }],
            ["\\", "€", "£", "§", "°", "«", "»", "„", "”", "–", { k: "enter", w: 1.5 }],     // bez tłumaczenia
            [{ k: "sym", w: 1.25, label: "2/2" }, "…", "·", "×", "÷", "±", "²", "³", "µ", "©", { k: "tab", w: 1.25, label: "Tab" }],
            [{ k: "abc", w: 1.5, label: "abc" }, { k: "ctrl", w: 1.25, label: "Ctrl" }, { k: "space", w: 5.25 },
             { k: "left" }, { k: "right" }, { k: "hide", w: 1.5 }]
        ]
    })

    // pole powłoki z fokusem (TextInput) – wtedy piszemy w nie zamiast do programu
    function shellField() {
        const f = shell ? shell.activeFocusItem : null
        return f && f.visible && f.cursorPosition !== undefined && f.insert !== undefined ? f : null
    }
    function typeText(t) {
        const f = shellField()
        if (f) {
            if (f.selectedText && f.selectedText.length) f.remove(f.selectionStart, f.selectionEnd)
            f.insert(f.cursorPosition, t)
        } else {
            Osk.typeText(t)
        }
    }
    function sendKey(qtKey) {
        const f = shellField()
        if (!f) { Osk.pressKey(qtKey, false); return }
        if (qtKey === Qt.Key_Backspace) {
            if (f.selectedText && f.selectedText.length) f.remove(f.selectionStart, f.selectionEnd)
            else if (f.cursorPosition > 0) f.remove(f.cursorPosition - 1, f.cursorPosition)
        } else if (qtKey === Qt.Key_Return) {
            f.accepted()
        } else if (qtKey === Qt.Key_Left) {
            f.cursorPosition = Math.max(0, f.cursorPosition - 1)
        } else if (qtKey === Qt.Key_Right) {
            f.cursorPosition = Math.min(f.text.length, f.cursorPosition + 1)
        }
    }
    function letter(ch) {
        if (ctrl && /^[a-z]$/.test(ch)) {
            Osk.pressKey(Qt.Key_A + ch.charCodeAt(0) - 97, true)       // Ctrl+A/C/V/Z… do programu
            ctrl = false
            return
        }
        typeText((shift || caps) ? ch.toUpperCase() : ch)
        if (shift && !caps) shift = false
        ctrl = false
    }
    function action(k) {
        switch (k) {
        case "enter": sendKey(Qt.Key_Return); break
        case "space": typeText(" "); if (shift && !caps) shift = false; break
        case "tab": Osk.pressKey(Qt.Key_Tab, false); break
        case "shift": {
            const now = Date.now()
            if (caps) { caps = false; shift = false }
            else if (shift && now - lastShiftTap < 400) caps = true
            else shift = !shift
            lastShiftTap = now
            break
        }
        case "ctrl": ctrl = !ctrl; break
        case "sym": page = "sym"; break
        case "sym2": page = "sym2"; break
        case "abc": page = "abc"; break
        case "hide": kb.hideRequested(); break
        }
    }

    visible: y < (parent ? parent.height : 0)
    width: parent ? parent.width : 0
    height: Math.round(Math.min(parent.height * 0.4, 380, Math.max(230, parent.width * 0.26)))
    y: shown ? parent.height - height : parent.height
    Behavior on y { NumberAnimation { duration: Style.ms(180); easing.type: Easing.OutCubic } }
    onShownChanged: if (!shown) { shift = false; caps = false; ctrl = false; page = "abc" }

    Rectangle { anchors.fill: parent; color: "#151518" }
    Rectangle { width: parent.width; height: 1; color: "#3a3a42" }
    // klawisze nie przekazują dotyku pod spód (do okien i pulpitu)
    MouseArea { anchors.fill: parent }

    Column {
        x: kb.gap; y: kb.gap
        spacing: kb.gap
        Repeater {
            model: kb.pages[kb.page]
            Row {
                id: row
                required property var modelData
                spacing: kb.gap
                Repeater {
                    model: row.modelData
                    Rectangle {
                        id: key
                        required property var modelData
                        readonly property string k: typeof modelData === "string" ? modelData : modelData.k
                        readonly property bool isChar: typeof modelData === "string"
                        readonly property real w: isChar ? 1 : (modelData.w || 1)
                        readonly property bool pad: k === "pad"
                        readonly property bool repeats: k === "bksp" || k === "left" || k === "right"
                        readonly property bool active: (k === "shift" && (kb.shift || kb.caps)) || (k === "ctrl" && kb.ctrl)
                        readonly property bool special: !isChar && k !== "space"
                        readonly property string variant: isChar && kb.page === "abc" ? (kb.variants[k] || "") : ""
                        property bool consumed: false
                        width: kb.unit * w + (w - 1) * kb.gap
                        height: (kb.height - 5 * kb.gap) / 4
                        opacity: pad ? 0 : 1
                        color: tap.pressed ? KTheme.accent : active ? Qt.darker(KTheme.accent, 1.2)
                               : special ? "#26262c" : "#33333a"
                        border.color: kb.caps && k === "shift" ? "white" : "transparent"
                        border.width: 2

                        // Shift i Enter rysowane (znaki ⇧/⏎ czcionki zamieniają na kolorowe emoji)
                        Canvas {
                            id: icon
                            visible: key.k === "shift" || key.k === "enter"
                            anchors.centerIn: parent
                            width: Math.round(key.height * 0.36); height: width
                            property bool filled: key.k === "shift" && kb.caps
                            onFilledChanged: requestPaint()
                            onWidthChanged: requestPaint()
                            onPaint: {
                                const c = getContext("2d"), s = width
                                c.reset()
                                c.strokeStyle = "white"; c.fillStyle = "white"; c.lineWidth = Math.max(1.5, s / 12); c.lineJoin = "round"
                                c.beginPath()
                                if (key.k === "shift") {
                                    c.moveTo(s / 2, s * 0.08); c.lineTo(s * 0.92, s * 0.52); c.lineTo(s * 0.68, s * 0.52)
                                    c.lineTo(s * 0.68, s * 0.9); c.lineTo(s * 0.32, s * 0.9); c.lineTo(s * 0.32, s * 0.52)
                                    c.lineTo(s * 0.08, s * 0.52); c.closePath()
                                    if (filled) c.fill(); else c.stroke()
                                } else {
                                    c.moveTo(s * 0.88, s * 0.15); c.lineTo(s * 0.88, s * 0.62); c.lineTo(s * 0.15, s * 0.62); c.stroke()
                                    c.beginPath(); c.moveTo(s * 0.34, s * 0.42); c.lineTo(s * 0.12, s * 0.62); c.lineTo(s * 0.34, s * 0.82); c.stroke()
                                }
                            }
                        }
                        Text {
                            anchors.centerIn: parent
                            visible: !key.pad && !icon.visible
                            text: {
                                if (key.isChar) return (kb.shift || kb.caps) && kb.page === "abc" ? key.k.toUpperCase() : key.k
                                switch (key.k) {
                                case "bksp": return "⌫"
                                case "left": return "←"
                                case "right": return "→"
                                case "space": return ""
                                case "hide": return "⌨ ▾"
                                default: return key.modelData.label || ""
                                }
                            }
                            color: "white"
                            font.family: KTheme.font
                            font.pixelSize: key.isChar ? Math.round(key.height * 0.38) : Math.round(key.height * 0.3)
                        }
                        // polski znak pod przytrzymaniem
                        Text {
                            visible: key.variant !== ""
                            anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 4
                            text: (kb.shift || kb.caps) ? key.variant.toUpperCase() : key.variant
                            color: "#9a9aa6"; font.family: KTheme.font; font.pixelSize: Math.round(key.height * 0.2)
                        }

                        TapHandler {
                            id: tap
                            enabled: !key.pad
                            gesturePolicy: TapHandler.ReleaseWithinBounds
                            longPressThreshold: 0.45
                            onPressedChanged: {
                                if (pressed) {
                                    key.consumed = false
                                    if (key.repeats) {          // od razu i powtarzanie przy przytrzymaniu
                                        key.consumed = true
                                        kb.sendKey(key.k === "bksp" ? Qt.Key_Backspace : key.k === "left" ? Qt.Key_Left : Qt.Key_Right)
                                        repeat.interval = 450
                                        repeat.start()
                                    }
                                } else {
                                    repeat.stop()
                                }
                            }
                            onLongPressed: {
                                if (key.variant !== "") {
                                    key.consumed = true
                                    kb.typeText((kb.shift || kb.caps) ? key.variant.toUpperCase() : key.variant)
                                    if (kb.shift && !kb.caps) kb.shift = false
                                } else if (key.isChar && !key.consumed) {
                                    key.consumed = true
                                    kb.letter(key.k)                // długie naciśnięcie bez wariantu: zwykły znak
                                }
                            }
                            onTapped: {
                                if (key.consumed) return
                                if (key.isChar) kb.letter(key.k)
                                else kb.action(key.k)
                            }
                        }
                        Timer {
                            id: repeat
                            repeat: true
                            onTriggered: {
                                interval = 60
                                kb.sendKey(key.k === "bksp" ? Qt.Key_Backspace : key.k === "left" ? Qt.Key_Left : Qt.Key_Right)
                            }
                        }
                    }
                }
            }
        }
    }
}
