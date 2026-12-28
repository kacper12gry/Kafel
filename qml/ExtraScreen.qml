import QtQuick
import Kafel.Ui
import QtQuick.Window
import QtWayland.Compositor
import Kafel.Core

// Okno dodatkowego ekranu (monitor obok głównego): tapeta i okna programów, które na nim stoją.
// Ekran Start, pasek zadań i paski boczne są na ekranie głównym (ShellWindow); stan okien (lista, fokus,
// pulpity wirtualne, blokada) też trzyma powłoka. WindowChrome okna na tym ekranie ma host = to okno.
Window {
    id: host
    property var shell
    property string screenName
    property WaylandOutput output
    readonly property bool isPrimary: false
    readonly property real pixelRatio: Displays.scales[screenName] || Displays.pixelRatio      // skala tego ekranu
    color: "black"
    title: qsTr("Kafel – ") + screenName
    // Pokazuje je dopiero Displays.place – na właściwym ekranie. eglfs (tryb KMS) ma jedno okno OpenGL na ekran:
    // okno pokazane choć na chwilę na ekranie głównym (obok okna powłoki) kończy program.
    visible: false

    Component.onCompleted: Displays.place(host, screenName)

    // obszar dla okien (bez paska zadań – ten jest tylko na ekranie głównym)
    readonly property rect workArea: Qt.rect(0, 0, width, height)
    readonly property alias windowLayer: layer
    property point lensOrigin             // środek lupy (Magnifier)
    readonly property alias contentRoot: root

    // podgląd przyciągnięcia okna przeciąganego na tym ekranie
    property string snapPreviewZone: ""
    function zoneRect(zone) { return WindowGeometry.zoneRect(zone, Qt.rect(0, 0, workArea.width, workArea.height)) }
    function showSnapPreview(zone) {
        if (zone === snapPreviewZone) return
        if (zone) snapPreview.rect = zoneRect(zone)
        snapPreviewZone = zone
    }
    // okna, które tu stoją (np. przed odłączeniem monitora)
    function hostedWindows() { return shell ? shell.windows.filter(w => w.host === host) : [] }

    Item {
        id: root
        readonly property var hostWindow: host       // w ShareFrame „host” to jego własna właściwość
        anchors.fill: parent
        transform: Scale { origin.x: host.lensOrigin.x; origin.y: host.lensOrigin.y; xScale: host.shell ? host.shell.magnifier.level : 1; yScale: xScale }

        WaylandMouseTracker {
            id: mouseTracker
            anchors.fill: parent
            windowSystemCursorEnabled: true

            // kursor ustawiony przez program (jak w ShellWindow)
            onMouseXChanged: if (host.shell) { host.shell.reportPointer(host, mouseTracker); host.shell.checkCursorOwner(mouseTracker) }
            onMouseYChanged: if (host.shell) { host.shell.reportPointer(host, mouseTracker); host.shell.checkCursorOwner(mouseTracker) }

            ClientCursor {
                pixelRatio: host.pixelRatio
                z: 500000
                seat: host.shell ? host.shell.compositor.defaultSeat : null
                cursorShape: host.shell ? host.shell.cursorShape : null
                inputEventsEnabled: false
                x: mouseTracker.mouseX
                y: mouseTracker.mouseY
                // jak powierzchnie okien (WindowChrome.surfaceScale): kursor programu w rozmiarze powłoki
                transformOrigin: Item.TopLeft
                scale: host.output && host.output.scaleFactor > 0 ? host.pixelRatio / host.output.scaleFactor : 1
                readonly property bool wanted: !!mouseTracker.mouseInside && !!host.shell && host.shell.clientUnderCursor
                                               && !host.shell.locked && host.shell.clientShape < 0 && host.shell.clientHasCursor && !host.shell.capturing
                visible: wanted && !InputCapture.active
                onWantedChanged: if (host.shell) host.shell.clientCursorShown = wanted
            }

            Wallpaper {
                anchors.fill: parent
                image: host.shell ? (host.shell.settings.wallpaper || "") : ""
            }

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                // kliknięcie w pulpit zabiera klawiaturę oknom programów i chowa menu powłoki
                onPressed: if (host.shell) host.shell.closeOverlays()
            }

            Item {
                id: layer
                visible: !!host.shell && !host.shell.locked
                x: host.workArea.x
                y: host.workArea.y
                width: host.workArea.width
                height: host.workArea.height

                Rectangle {
                    id: snapPreview
                    property rect rect
                    z: 99999
                    x: rect.x + 8; y: rect.y + 8
                    width: Math.max(0, rect.width - 16); height: Math.max(0, rect.height - 16)
                    color: Qt.rgba(1, 1, 1, 0.18)
                    border.color: Qt.rgba(1, 1, 1, 0.6)
                    border.width: 2
                    opacity: host.snapPreviewZone ? 1 : 0
                    visible: opacity > 0
                    Behavior on opacity { NumberAnimation { duration: Style.ms(120) } }
                }
            }
        }

        InputPopups { host: root.hostWindow; shell: root.hostWindow.shell; z: 290000 }
        ShareFrame { host: root.hostWindow; shell: root.hostWindow.shell; z: 276000 }

        // ekran zablokowany: na dodatkowym ekranie tylko zasłona z godziną (logowanie jest na głównym)
        Rectangle {
            anchors.fill: parent
            z: 300000
            visible: !!host.shell && host.shell.locked
            color: "black"
            Wallpaper {
                anchors.fill: parent
                opacity: 0.45
                image: host.shell ? (host.shell.settings.wallpaper || "") : ""
            }
            MinuteClock { id: clock }
            Column {
                x: 60
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 80
                Text {
                    text: Qt.formatTime(clock.now, SystemConfig.timeFormat)
                    color: "white"; font.family: KTheme.font; font.pixelSize: 96; font.weight: Font.Light
                }
                Text {
                    text: Qt.locale().toString(clock.now, qsTr("dddd, d MMMM"))
                    color: "white"; font.family: KTheme.font; font.pixelSize: 28; font.weight: Font.Light
                }
            }
            MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons }
        }

        // wygaszenie poza trybem KMS (w trybie KMS ekran wyłącza DPMS)
        Rectangle {
            anchors.fill: parent
            z: 400000
            color: "black"
            visible: ScreenPower.blanked && !ScreenPower.hardware
        }
    }
}
