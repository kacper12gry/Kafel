import QtQuick
import Kafel.Core
import Kafel.Ui

// Zasobnik systemowy na pasku zadań: sieć, głośność, bateria. Kliknięcie otwiera panel (ShellWindow.trayPanel).
Row {
    id: tray
    property var shell
    height: parent.height

    // testy: środek każdej ikony na ekranie
    function slots() {
        const out = {}
        for (const c of children) if (c.panel && c.visible) out[c.panel] = Math.round(c.mapToItem(null, c.width / 2, 0).x)
        return out
    }

    component Slot: Rectangle {
        id: slot
        property string panel
        property alias area: ma
        default property alias content: holder.data
        width: 30
        height: tray.height
        color: ma.containsMouse || tray.shell.trayPanel === panel ? Qt.rgba(1, 1, 1, 0.15) : "transparent"
        Item { id: holder; anchors.fill: parent }
        MouseArea {
            id: ma
            anchors.fill: parent
            hoverEnabled: true
            onClicked: {
                if (tray.shell.trayPanel === slot.panel) { tray.shell.hideTrayPanel(); return }
                tray.shell.showTrayPanel(slot.panel, slot.mapToItem(tray.shell.contentRoot, slot.width / 2, 0).x)
            }
        }
    }

    // klawisze trwałe, które czekają (wypełnione = zatrzaśnięte), i wskaźnik na strzałkach
    Row {
        id: assist
        height: tray.height
        visible: KeyAssist.held.length > 0 || KeyAssist.pointerMode
        spacing: 4
        rightPadding: 6
        Repeater {
            model: KeyAssist.held
            Rectangle {
                required property var modelData
                anchors.verticalCenter: parent.verticalCenter
                width: heldName.implicitWidth + 12; height: 22
                color: modelData.locked ? "white" : "transparent"; border.color: "white"; border.width: 1
                Text { id: heldName; anchors.centerIn: parent; text: parent.modelData.name; color: parent.modelData.locked ? "black" : "white"
                       font.family: KTheme.font; font.pixelSize: 12; font.bold: true }
            }
        }
        Item {
            visible: KeyAssist.pointerMode
            width: 26; height: parent.height
            Icon { anchors.centerIn: parent; name: "mouse"; size: 18; color: "white" }
            MouseArea { anchors.fill: parent; onClicked: KeyAssist.pointerMode = false }
        }
    }

    // klawiatura ekranowa (ekran dotykowy / tryb tabletu): pokaż lub schowaj
    Rectangle {
        visible: Osk.touchscreen || Osk.tabletMode
        width: visible ? 32 : 0
        height: tray.height
        color: oskMa.containsMouse || tray.shell.oskShown ? Qt.rgba(1, 1, 1, 0.15) : "transparent"
        Rectangle {
            anchors.centerIn: parent; width: 20; height: 13; radius: 2
            color: "transparent"; border.color: "white"; border.width: 1.5
            Row {
                anchors.centerIn: parent; anchors.verticalCenterOffset: -2; spacing: 2
                Repeater { model: 4; Rectangle { width: 2; height: 2; color: "white" } }
            }
            Rectangle { anchors.horizontalCenter: parent.horizontalCenter; anchors.bottom: parent.bottom; anchors.bottomMargin: 3
                        width: 10; height: 1.5; color: "white" }
        }
        MouseArea {
            id: oskMa
            anchors.fill: parent
            hoverEnabled: true
            onClicked: tray.shell.oskShown ? tray.shell.oskHide() : tray.shell.oskShow(false)
        }
    }

    // tryb tabletu: szybkie przełączenie (urządzenia z ekranem dotykowym; w Ustawieniach także „automatycznie”)
    Rectangle {
        visible: Osk.touchscreen || Osk.tabletMode || SystemConfig.tabletMode !== "auto"
        width: visible ? 32 : 0
        height: tray.height
        color: tabMa.containsMouse || tray.shell.tabletMode ? Qt.rgba(1, 1, 1, 0.15) : "transparent"
        Rectangle {
            anchors.centerIn: parent; width: 12; height: 17; radius: 2
            color: "transparent"; border.color: "white"; border.width: 1.5
            Rectangle { anchors.horizontalCenter: parent.horizontalCenter; anchors.bottom: parent.bottom; anchors.bottomMargin: 2
                        width: 3; height: 1.5; color: "white" }
        }
        MouseArea {
            id: tabMa
            anchors.fill: parent
            hoverEnabled: true
            onClicked: tray.shell.toggleTabletMode()
        }
    }

    // blokada obrotu: tylko gdy obraz obraca czujnik (złożony laptop 2 w 1)
    Rectangle {
        visible: ScreenRotation.automatic
        width: visible ? 32 : 0
        height: tray.height
        color: rotMa.containsMouse || ScreenRotation.locked ? Qt.rgba(1, 1, 1, 0.15) : "transparent"
        Icon { anchors.centerIn: parent; name: ScreenRotation.locked ? "lock" : "refresh"; size: 16; color: "white" }
        MouseArea {
            id: rotMa
            anchors.fill: parent
            hoverEnabled: true
            onClicked: {
                ScreenRotation.locked = !ScreenRotation.locked
                tray.shell.toast(ScreenRotation.locked ? qsTr("Obrót ekranu zablokowany") : qsTr("Obrót ekranu odblokowany"),
                                 ScreenRotation.locked ? qsTr("Obraz zostaje w tym położeniu.") : qsTr("Obraz obraca się razem z urządzeniem."))
            }
        }
    }

    // pulpity wirtualne
    Slot {
        panel: "workspaces"
        width: 30
        Rectangle {
            anchors.centerIn: parent; width: 20; height: 16
            color: "transparent"; border.color: "white"; border.width: 1
            Text { anchors.centerIn: parent; text: tray.shell.currentWorkspace + 1; color: "white"; font.family: KTheme.font; font.pixelSize: 11; font.bold: true }
        }
    }

    // powiadomienia
    Slot {
        panel: "notifications"
        width: 32
        Canvas {
            anchors.centerIn: parent
            width: 18; height: 18
            property bool dnd: tray.shell.dnd
            onDndChanged: requestPaint()
            onPaint: {
                var c = getContext("2d")
                c.reset()
                c.fillStyle = "white"; c.strokeStyle = "white"; c.lineWidth = 1.6
                c.globalAlpha = dnd ? 0.5 : 1
                c.beginPath(); c.moveTo(3, 13); c.quadraticCurveTo(4, 12, 4.5, 8); c.bezierCurveTo(4.5, 3, 13.5, 3, 13.5, 8)
                c.quadraticCurveTo(14, 12, 15, 13); c.closePath(); c.fill()
                c.beginPath(); c.arc(9, 14.5, 1.8, 0, Math.PI); c.fill()
                if (dnd) { c.beginPath(); c.moveTo(2, 16); c.lineTo(16, 2); c.stroke() }
            }
        }
        CountBadge { x: 18; y: 8; count: tray.shell.unread; limit: 9 }
        Rectangle {     // trwa kopiowanie albo inna długa operacja programu – szczegóły na liście
            visible: tray.shell.jobProgress >= 0
            anchors.horizontalCenter: parent.horizontalCenter; anchors.bottom: parent.bottom; anchors.bottomMargin: 6
            width: 20; height: 3
            color: Qt.rgba(1, 1, 1, 0.3)
            Rectangle { height: parent.height; width: parent.width * Math.max(0, tray.shell.jobProgress); color: "white" }
        }
    }

    // ikony aplikacji (StatusNotifierItem)
    Repeater {
        model: TrayHost
        delegate: Rectangle {
            id: ti
            required property int index
            required property string icon
            required property string title
            required property string status
            visible: status !== "Passive"
            width: visible ? 30 : 0
            height: tray.height
            color: tma.containsMouse ? Qt.rgba(1, 1, 1, 0.15) : "transparent"
            Image {
                anchors.centerIn: parent
                width: 20; height: 20
                sourceSize: Qt.size(20, 20)
                source: ti.icon
                cache: false
            }
            MouseArea {
                id: tma
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                onClicked: (m) => {
                    var p = ti.mapToItem(tray.shell.contentRoot, ti.width / 2, 0)
                    var gy = tray.shell.height - 20
                    tray.shell.hideTrayPanel()
                    if (m.button === Qt.RightButton) {
                        tray.shell.trayMenuX = p.x
                        TrayHost.showMenu(ti.index, p.x, gy)
                    } else if (m.button === Qt.MiddleButton) {
                        TrayHost.secondaryActivate(ti.index, p.x, gy)
                    } else {
                        TrayHost.activate(ti.index, p.x, gy)
                    }
                }
            }
            Rectangle {
                visible: tma.containsMouse && ti.title !== ""
                y: -height - 6
                x: (parent.width - width) / 2
                width: Math.min(260, tt.implicitWidth + 16); height: tt.implicitHeight + 10
                color: KTheme.surface; border.color: KTheme.outline
                Text { id: tt; anchors.centerIn: parent; width: parent.width - 16; elide: Text.ElideRight
                       textFormat: Text.PlainText
                       text: ti.title; font.family: KTheme.font; font.pixelSize: 12; color: KTheme.text }
            }
        }
    }

    // nośniki wymienne (tylko gdy jakiś jest podłączony)
    Slot {
        panel: "disks"
        visible: Disks.drives.length > 0
        width: visible ? 30 : 0
        Icon { anchors.centerIn: parent; name: "usb"; size: 19; color: "white" }
    }

    // układ klawiatury (tylko przy kilku układach)
    Slot {
        panel: "layout"
        visible: SystemConfig.layoutCodes.length > 1
        width: visible ? 34 : 0
        Text {
            anchors.centerIn: parent
            text: tray.shell.layoutCode
            color: "white"; font.family: KTheme.font; font.pixelSize: 13; font.bold: true
        }
    }

    // nagrywanie do pliku: przerwa i czerwony zegar, którego kliknięcie kończy
    Rectangle {
        readonly property string panel: "recordPause"
        readonly property bool paused: Recorder.state === "paused"
        visible: paused || Recorder.state === "recording"
        width: visible ? 32 : 0
        height: tray.height
        color: pauseMa.containsMouse ? "#e0352b" : "#a02316"
        Icon { anchors.centerIn: parent; name: parent.paused ? "play" : "pause"; size: 16; color: "white" }
        MouseArea { id: pauseMa; anchors.fill: parent; hoverEnabled: true; onClicked: Recorder.togglePause() }
    }
    Rectangle {
        id: rec
        readonly property string panel: "record"          // położenie dla testów (slots)
        readonly property bool saving: Recorder.state === "saving"
        visible: Recorder.state !== ""
        width: visible ? recRow.width + 20 : 0
        height: tray.height
        color: recMa.containsMouse && !saving ? "#e0352b" : "#c42b1c"
        Row {
            id: recRow
            anchors.centerIn: parent
            spacing: 7
            Rectangle { anchors.verticalCenter: parent.verticalCenter; width: 10; height: 10; radius: recMa.containsMouse ? 0 : 5; color: "white"
                        opacity: Recorder.state === "paused" && !recMa.containsMouse ? 0.4 : 1 }
            Text { anchors.verticalCenter: parent.verticalCenter; color: "white"; font.family: KTheme.font; font.pixelSize: 13
                   text: rec.saving ? qsTr("Zapis…") : Math.floor(Recorder.seconds / 60) + ":" + String(Recorder.seconds % 60).padStart(2, "0") }
        }
        MouseArea { id: recMa; anchors.fill: parent; hoverEnabled: true; onClicked: Recorder.stop() }
    }

    // mikrofon, kamera i położenie w użyciu: ikony tylko wtedy, gdy ktoś z nich korzysta; klik otwiera Prywatność
    readonly property var micUsers: Audio.recorders.map((id) => (Audio.items[id] || {}).name).filter((n) => n)
    readonly property var cameraUsers: Audio.cameras.map((id) => (Audio.items[id] || {}).name).concat(CameraWatch.users.map(appName)).filter((n, i, all) => n && all.indexOf(n) === i)
    function appName(id) { return Apps.nameForAppId(id) || id }
    readonly property string privacyText: [
        micUsers.length ? qsTr("Mikrofon: ") + micUsers.filter((n, i) => micUsers.indexOf(n) === i).join(", ") : "",
        cameraUsers.length ? qsTr("Kamera: ") + cameraUsers.join(", ") : "",
        LocationAgent.inUse ? qsTr("Położenie") + (LocationAgent.lastApp && LocationAgent.lastApp !== "xdg-desktop-portal" ? ": " + appName(LocationAgent.lastApp) : "") : ""].filter((s) => s).join("\n")
    Rectangle {
        readonly property string panel: "privacy"
        visible: tray.privacyText !== ""
        width: visible ? privacyRow.width + 14 : 0
        height: tray.height
        color: privacyMa.containsMouse ? Qt.rgba(1, 1, 1, 0.15) : "transparent"
        Row {
            id: privacyRow
            anchors.centerIn: parent
            spacing: 5
            Icon { visible: tray.micUsers.length > 0; name: "microphone"; size: 18; color: "white" }
            Icon { visible: tray.cameraUsers.length > 0; name: "camera"; size: 18; color: "white" }
            Icon { visible: LocationAgent.inUse; name: "location"; size: 18; color: "white" }
        }
        MouseArea { id: privacyMa; anchors.fill: parent; hoverEnabled: true; onClicked: tray.shell.openSettings("privacy") }
        Rectangle {
            visible: privacyMa.containsMouse
            y: -height - 6; x: (parent.width - width) / 2
            width: privacyTip.implicitWidth + 16; height: privacyTip.implicitHeight + 10
            color: KTheme.surface; border.color: KTheme.outline
            Text { id: privacyTip; anchors.centerIn: parent; text: tray.privacyText; textFormat: Text.PlainText; font.family: KTheme.font; font.pixelSize: 12; color: KTheme.text }
        }
    }

    // wspólna mysz i klawiatura (Deskflow): krawędź ekranu prowadzi na drugi komputer
    Rectangle {
        id: capture
        visible: InputCapture.programs.length > 0
        width: visible ? 30 : 0; height: tray.height
        color: InputCapture.active ? KTheme.accentLight : "transparent"
        Icon { anchors.centerIn: parent; name: "mouse"; size: 18; color: "white" }
        MouseArea { id: captureMa; anchors.fill: parent; hoverEnabled: true; onClicked: InputCapture.stop() }
        Rectangle {
            visible: captureMa.containsMouse && !InputCapture.active
            y: -height - 6; x: (parent.width - width) / 2
            width: captureTip.implicitWidth + 16; height: captureTip.implicitHeight + 10
            color: KTheme.surface; border.color: KTheme.outline
            Text { id: captureTip; anchors.centerIn: parent; textFormat: Text.PlainText; font.family: KTheme.font; font.pixelSize: 12; color: KTheme.text
                   text: qsTr("Mysz i klawiaturę dzieli z innym komputerem: %1").arg(InputCapture.programs.map(a => a ? Apps.nameForAppId(a) : qsTr("nieznany program")).join(", ")) + " – " + qsTr("kliknij, aby zakończyć") }
        }
    }

    // udostępnianie ekranu trwa (nagrywanie / transmisja)
    Rectangle {
        id: sharing
        readonly property string controlledBy: ScreenCastPortal.controllers.map(a => a ? Apps.nameForAppId(a) : qsTr("nieznany program")).join(", ")
        visible: tray.shell.screenSharing || controlledBy !== ""
        width: visible ? 30 : 0
        height: tray.height
        color: "transparent"
        Rectangle {
            id: recDot
            anchors.centerIn: parent; width: 12; height: 12; radius: 6; color: "#ff3b30"
            SequentialAnimation on opacity {
                running: sharing.visible; loops: Animation.Infinite
                NumberAnimation { to: 0.35; duration: 700 }
                NumberAnimation { to: 1; duration: 700 }
            }
        }
        MouseArea { id: recArea; anchors.fill: parent; hoverEnabled: true
                    onClicked: ScreenCastPortal.stopAll() }
        Rectangle {
            visible: recArea.containsMouse
            y: -height - 6; x: (parent.width - width) / 2
            width: rt.implicitWidth + 16; height: rt.implicitHeight + 10
            color: KTheme.surface; border.color: KTheme.outline
            Text { id: rt; anchors.centerIn: parent
                   textFormat: Text.PlainText
                   text: sharing.controlledBy !== "" ? qsTr("Komputerem steruje: %1").arg(sharing.controlledBy) + " – " + qsTr("kliknij, aby zakończyć")
                         : qsTr("Ekran jest udostępniany") + (tray.shell.screenSharingBy ? " (" + tray.shell.screenSharingBy + ")" : "")
                         + (ScreenCastPortal.capturing ? " – " + qsTr("kliknij, aby zakończyć") : "")
                   font.family: KTheme.font; font.pixelSize: 12; color: KTheme.text }
        }
    }

    // jasność (laptopy)
    Slot {
        panel: "brightness"
        visible: SysStatus.hasBrightness || NightLight.available
        width: visible ? 30 : 0
        Canvas {
            anchors.centerIn: parent
            width: 18; height: 18
            onPaint: {
                var c = getContext("2d")
                c.reset()
                c.strokeStyle = "white"; c.fillStyle = "white"; c.lineWidth = 1.6
                c.beginPath(); c.arc(9, 9, 3.5, 0, 2 * Math.PI); c.fill()
                for (var i = 0; i < 8; ++i) {
                    var a = i * Math.PI / 4
                    c.beginPath(); c.moveTo(9 + Math.cos(a) * 6, 9 + Math.sin(a) * 6); c.lineTo(9 + Math.cos(a) * 8.5, 9 + Math.sin(a) * 8.5); c.stroke()
                }
            }
        }
    }

    // sieć
    Slot {
        panel: "network"
        Canvas {
            id: net
            anchors.centerIn: parent
            width: 18; height: 18
            readonly property string kind: SysStatus.networkKind
            onKindChanged: requestPaint()
            onPaint: {
                var c = getContext("2d")
                c.reset()
                c.strokeStyle = "white"; c.fillStyle = "white"; c.lineWidth = 2
                if (kind === "wifi") {
                    for (var i = 1; i <= 3; ++i) {
                        c.beginPath(); c.arc(9, 16, i * 5, -Math.PI * 0.8, -Math.PI * 0.2); c.stroke()
                    }
                    c.beginPath(); c.arc(9, 15, 1.6, 0, 2 * Math.PI); c.fill()
                } else if (kind === "ethernet") {
                    c.strokeRect(3, 3, 12, 8)
                    c.fillRect(8, 11, 2, 3); c.fillRect(4, 14, 10, 2)
                } else {
                    c.globalAlpha = 0.5
                    c.strokeRect(3, 3, 12, 8)
                    c.fillRect(8, 11, 2, 3); c.fillRect(4, 14, 10, 2)
                    c.globalAlpha = 1
                    c.beginPath(); c.moveTo(2, 16); c.lineTo(16, 2); c.stroke()
                }
            }
        }
    }

    // głośność
    Slot {
        panel: "volume"
        visible: Audio.sink !== 0
        width: visible ? 30 : 0
        Canvas {
            id: vol
            anchors.centerIn: parent
            width: 18; height: 18
            readonly property real level: Audio.muted ? 0 : Audio.volume
            readonly property bool muted: Audio.muted
            onLevelChanged: requestPaint()
            onMutedChanged: requestPaint()
            onPaint: {
                var c = getContext("2d")
                c.reset()
                c.fillStyle = "white"; c.strokeStyle = "white"; c.lineWidth = 2
                c.beginPath(); c.moveTo(2, 7); c.lineTo(6, 7); c.lineTo(10, 3); c.lineTo(10, 15); c.lineTo(6, 11); c.lineTo(2, 11); c.closePath(); c.fill()
                if (muted) {
                    c.beginPath(); c.moveTo(12, 6); c.lineTo(17, 12); c.moveTo(17, 6); c.lineTo(12, 12); c.stroke()
                } else {
                    if (level > 0) { c.beginPath(); c.arc(10, 9, 4, -0.9, 0.9); c.stroke() }
                    if (level > 0.5) { c.beginPath(); c.arc(10, 9, 7.5, -0.9, 0.9); c.stroke() }
                }
            }
        }
    }

    // bateria / tryb zasilania (komputer bez baterii: ikona trybu, panel z wyborem trybu)
    Slot {
        panel: "battery"
        visible: SysStatus.hasBattery || PowerProfiles.available
        width: visible ? 40 : 0
        Canvas {
            visible: !SysStatus.hasBattery
            anchors.centerIn: parent
            width: 20; height: 16
            property string mode: PowerProfiles.active
            onModeChanged: requestPaint()
            onPaint: {
                var c = getContext("2d")
                c.reset()
                c.strokeStyle = "white"; c.fillStyle = "white"; c.lineWidth = 1.6
                c.beginPath(); c.arc(10, 13, 8, Math.PI, 2 * Math.PI); c.stroke()      // tarcza
                var a = Math.PI * (mode === "power-saver" ? 1.2 : mode === "performance" ? 1.8 : 1.5)
                c.beginPath(); c.moveTo(10, 13); c.lineTo(10 + 6 * Math.cos(a), 13 + 6 * Math.sin(a)); c.stroke()   // wskazówka
                c.beginPath(); c.arc(10, 13, 1.8, 0, 2 * Math.PI); c.fill()
            }
        }
        Row {
            visible: SysStatus.hasBattery
            anchors.centerIn: parent
            spacing: 3
            Item {
                width: 20; height: 12
                anchors.verticalCenter: parent.verticalCenter
                Rectangle {
                    x: 0; y: 0; width: 18; height: 12
                    color: "transparent"; border.color: "white"; border.width: 1
                    Rectangle {
                        x: 2; y: 2; height: 8
                        width: Math.max(1, (parent.width - 4) * SysStatus.batteryPercent / 100)
                        color: SysStatus.charging ? "#7be07b" : SysStatus.batteryPercent <= 15 ? "#ff5a4d" : "white"
                    }
                }
                Rectangle { x: 18; y: 4; width: 2; height: 4; color: "white" }
            }
        }
    }
}
