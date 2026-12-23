import QtQuick
import Kafel.Core
import Kafel.Ui

// Wybór na ekranie dla zrzutów i nagrań (src/screenshots.*): obszar (przeciągnięcie na zamrożonym ekranie), okno (kliknięcie),
// ekran (kliknięcie), kolor (kliknięcie, z lupą). Zamawiają go Shift+Print, Spectacle (CaptureInteractive) i portal
// Screenshot / PickColor. Esc albo prawy przycisk – anulowanie.
Item {
    id: picker
    property var shell
    property int pickId: 0
    property string mode: ""            // "" | area | window | screen | color
    property string source: ""          // image://shot/N – zamrożony ekran (obszar, kolor)
    readonly property bool active: mode !== ""
    visible: active
    anchors.fill: parent

    property point pressAt: Qt.point(-1, -1)
    property rect selection: Qt.rect(0, 0, 0, 0)
    property var hovered: null          // okno pod kursorem (tryb okna)
    property point pointer: Qt.point(-1, -1)

    function start(id, m, src) {
        if (active) Screenshots.pickFinished(pickId, { cancelled: true })    // poprzedni wybór przerwany
        if (shell.locked) { Screenshots.pickFinished(id, { cancelled: true }); return }
        pickId = id
        source = src
        selection = Qt.rect(0, 0, 0, 0)
        pressAt = Qt.point(-1, -1)
        hovered = null
        mode = m
        shell.closeOverlays()
        shell.startOpen = false
        shell.takeKeyboard()
        picker.forceActiveFocus()
    }
    function finish(result) {
        if (!active) return
        var id = pickId
        mode = ""
        source = ""
        Screenshots.pickFinished(id, result)
    }
    function cancel() { finish({ cancelled: true }) }
    function accept() {
        if (mode === "area") finish(selection.width >= 2 && selection.height >= 2 ? { rect: selection } : {})
        else if (mode === "window" && hovered) finish({ window: hovered })
        else if (mode === "screen") finish({ screen: shell.screenName })
        else if (mode === "color" && pointer.x >= 0) finish({ x: pointer.x, y: pointer.y })
    }

    Keys.onEscapePressed: cancel()
    Keys.onReturnPressed: accept()
    Keys.onEnterPressed: accept()

    // zamrożony ekran
    Image {
        id: frozen
        anchors.fill: parent
        source: picker.source
        visible: picker.source !== ""
        cache: false
        smooth: false
        fillMode: Image.Stretch
    }

    // przyciemnienie poza zaznaczeniem (obszar), całości (ekran, kolor – lekko)
    readonly property color shade: Qt.rgba(0, 0, 0, mode === "area" ? 0.45 : mode === "color" ? 0 : 0.25)
    readonly property rect hole: mode === "area" ? selection
                                : mode === "window" && hovered ? hoveredRect() : Qt.rect(0, 0, 0, 0)
    function hoveredRect() {
        var p = hovered.mapToItem(picker, 0, 0)
        return Qt.rect(p.x, p.y, hovered.width, hovered.height)
    }
    Rectangle { color: picker.shade; x: 0; y: 0; width: parent.width; height: picker.hole.y }
    Rectangle { color: picker.shade; x: 0; y: picker.hole.y + picker.hole.height; width: parent.width; height: parent.height - y }
    Rectangle { color: picker.shade; x: 0; y: picker.hole.y; width: picker.hole.x; height: picker.hole.height }
    Rectangle { color: picker.shade; x: picker.hole.x + picker.hole.width; y: picker.hole.y; width: parent.width - x; height: picker.hole.height }
    Rectangle {
        visible: picker.hole.width > 0
        x: picker.hole.x - 1; y: picker.hole.y - 1
        width: picker.hole.width + 2; height: picker.hole.height + 2
        color: "transparent"
        border.color: KTheme.accentLight; border.width: 2
    }
    // rozmiar zaznaczenia
    Rectangle {
        visible: picker.mode === "area" && picker.selection.width > 0
        x: Math.min(picker.selection.x, parent.width - width)
        y: picker.selection.y + picker.selection.height + 6 + height > parent.height ? picker.selection.y - height - 6
                                                                                    : picker.selection.y + picker.selection.height + 6
        width: sizeText.implicitWidth + 16; height: sizeText.implicitHeight + 8
        color: KTheme.overlay
        Text {
            id: sizeText
            anchors.centerIn: parent
            text: Math.round(picker.selection.width * Displays.pixelRatio) + " × " + Math.round(picker.selection.height * Displays.pixelRatio)
            color: KTheme.text; font.family: KTheme.font; font.pixelSize: 12
        }
    }

    // podpowiedź
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 24
        width: hint.implicitWidth + 32; height: hint.implicitHeight + 16
        color: KTheme.overlay
        border.color: KTheme.accent; border.width: 2
        Text {
            id: hint
            anchors.centerIn: parent
            color: KTheme.text; font.family: KTheme.font; font.pixelSize: 14
            text: picker.mode === "area" ? qsTr("Przeciągnij, aby zaznaczyć obszar  ·  Enter – cały ekran  ·  Esc – anuluj")
                : picker.mode === "window" ? qsTr("Kliknij okno  ·  Esc – anuluj")
                : picker.mode === "screen" ? qsTr("Kliknij ekran do zrzutu  ·  Esc – anuluj")
                : qsTr("Kliknij, aby wybrać kolor  ·  Esc – anuluj")
        }
    }

    // lupa (kolor): powiększone otoczenie kursora i kod koloru
    Rectangle {
        id: loupe
        visible: picker.mode === "color" && picker.pointer.x >= 0
        width: 132; height: 156
        x: Math.min(picker.pointer.x + 20, picker.width - width - 4)
        y: Math.min(picker.pointer.y + 20, picker.height - height - 4)
        color: KTheme.overlay
        border.color: KTheme.accent; border.width: 2
        clip: true
        Item {
            x: 6; y: 6; width: 120; height: 120
            clip: true
            Image {
                source: picker.source
                cache: false
                smooth: false
                width: picker.width * 8; height: picker.height * 8
                x: -picker.pointer.x * 8 + 60; y: -picker.pointer.y * 8 + 60
            }
            Rectangle { x: 56; y: 56; width: 8; height: 8; color: "transparent"; border.color: "white"; border.width: 1 }
        }
        Text {
            x: 6; y: 130
            readonly property color c: picker.mode === "color" && picker.pointer.x >= 0
                                       ? Screenshots.frozenColorAt(picker.pointer.x, picker.pointer.y) : "black"
            text: c.toString().toUpperCase()
            color: KTheme.text; font.family: KTheme.font; font.pixelSize: 13
        }
    }

    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onPositionChanged: (mouse) => {
            picker.pointer = Qt.point(mouse.x, mouse.y)
            if (picker.mode === "window") picker.hovered = picker.shell.windowAt(mouse.x, mouse.y)
            if (picker.mode === "area" && picker.pressAt.x >= 0) {
                var x1 = Math.max(0, Math.min(picker.pressAt.x, mouse.x)), y1 = Math.max(0, Math.min(picker.pressAt.y, mouse.y))
                var x2 = Math.min(picker.width, Math.max(picker.pressAt.x, mouse.x)), y2 = Math.min(picker.height, Math.max(picker.pressAt.y, mouse.y))
                picker.selection = Qt.rect(x1, y1, x2 - x1, y2 - y1)
            }
        }
        onPressed: (mouse) => {
            if (mouse.button === Qt.RightButton) { picker.cancel(); return }
            picker.pointer = Qt.point(mouse.x, mouse.y)
            if (picker.mode === "area") { picker.pressAt = Qt.point(mouse.x, mouse.y); picker.selection = Qt.rect(mouse.x, mouse.y, 0, 0) }
            if (picker.mode === "window") picker.hovered = picker.shell.windowAt(mouse.x, mouse.y)
        }
        onReleased: (mouse) => {
            if (mouse.button !== Qt.LeftButton) return
            if (picker.mode === "area") {
                picker.pressAt = Qt.point(-1, -1)
                if (picker.selection.width >= 4 && picker.selection.height >= 4) picker.accept()
                else picker.selection = Qt.rect(0, 0, 0, 0)          // samo kliknięcie – zaznaczaj dalej
            } else {
                picker.accept()
            }
        }
    }
}
